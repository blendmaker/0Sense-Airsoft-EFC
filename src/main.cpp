/*
 * 0Sense Airsoft EFC - Sensorless Valley-Tracking Firmware
 * Targets: ATtiny85 (Rev 1) / ATtiny412 (Rev 2) @ 8 MHz
 */
#include <Arduino.h>
#include <EEPROM.h>
#include <avr/sleep.h>
#include <avr/interrupt.h>

// --- Revision 2 (ATtiny412) pinout & hardware setup ---
#if defined(__AVR_ATtiny412__)
  const uint8_t TRIGGER_PIN = PIN_PA3; // Pin 3
  const uint8_t MOTOR_PIN   = PIN_PA1; // Pin 7
  const uint8_t VOLTAGE_PIN = PIN_PA2; // Pin 2

  constexpr int   ADC_MAX_TICKS = 1023;
  constexpr long  ADC_REF_MV    = 4300; // INTERNAL4V3 (covers up to 24.5 V with 47k/10k divider)
  #define ADC_REF_MODE INTERNAL4V3
// --- Revision 1 (ATtiny85) pinout & hardware setup ---
#elif defined(__AVR_ATtiny85__)
  #include <avr/wdt.h>
  const uint8_t TRIGGER_PIN = 0;  // PB0 (Pin 5)
  const uint8_t MOTOR_PIN   = 1;  // PB1 (Pin 6)
  const uint8_t VOLTAGE_PIN = A1; // PB2 (Pin 7)

  constexpr int   ADC_MAX_TICKS = 1023;
  constexpr long  ADC_REF_MV    = 2560; // INTERNAL2V56
  #define ADC_REF_MODE INTERNAL2V56
#else
  #error "Unsupported target MCU. Compile for ATtiny85 or ATtiny412."
#endif

// Voltage divider ratio: 10k / (47k + 10k)
constexpr long DIV_NUM = 10;
constexpr long DIV_DEN = 57;

// Convenience functions to convert battery voltage to ADC ticks
constexpr int mvToTicks(long batteryMv) {
  return (int)(((batteryMv * DIV_NUM * ADC_MAX_TICKS) + (DIV_DEN * ADC_REF_MV / 2)) / (DIV_DEN * ADC_REF_MV));
}
constexpr int voltsToTicks(float batteryVolts) {
  return mvToTicks((long)(batteryVolts * 1000.0f));
}

// EEPROM addresses
const int EE_ADDR_SENSITIVITY = 0; // 1..10 lest to highest sensitivity
const int EE_ADDR_FIREMODE    = 1; // 1 = Semi, 2 = Binary, 3 = 3-Burst, 4 = Full-Auto
const int EE_ADDR_PRECOCK     = 2; // 1..5 (0% to 40%)
const int EE_ADDR_UVP_MODE    = 3; // 1 = Full UVP, 2 = Idle-only UVP, 3 = UVP off

int g_sensitivity = 5;
int g_fireMode    = 1;
int g_precockLvl  = 1;
int g_uvpMode     = 1;

int g_deltaThreshold               = mvToTicks(455);
unsigned long g_inrushDelayMs      = 35;
unsigned long g_lastCycleDuration  = 60;
const unsigned long MAX_RUNTIME_MS = 150;

bool g_lowBatteryLockout  = false;
int g_loadCutoffThreshold = voltsToTicks(3.7f);
int g_uvpThreshold        = voltsToTicks(6.4f);

volatile bool g_timerWakeup = false;

// --- MCU-SPECIFIC HARDWARE ABSTRACTION ---
#if defined(__AVR_ATtiny412__)

ISR(PORTA_PORT_vect) {
  PORTA.INTFLAGS = PORT_INT3_bm;
}

ISR(RTC_PIT_vect) {
  RTC.PITINTFLAGS = RTC_PI_bm;
  g_timerWakeup = true;
}

void initHardwareADC() {
  // Set ADC clock to 500 kHz @ 8 MHz (DIV16)
  ADC0.CTRLC = (ADC0.CTRLC & ~ADC_PRESC_gm) | ADC_PRESC_DIV16_gc;
  analogReference(ADC_REF_MODE);
  delay(20);
}

void setupSleep() {
  PORTA.PIN3CTRL = PORT_PULLUPEN_bm | PORT_ISC_BOTHEDGES_gc;
  SLPCTRL.CTRLA = SLPCTRL_SMODE_PDOWN_gc;

  if (g_uvpMode != 3) {
    while (RTC.STATUS > 0 || RTC.PITSTATUS > 0);
    RTC.CLKSEL = RTC_CLKSEL_INT1K_gc;
    RTC.PITINTCTRL = RTC_PI_bm;
    RTC.PITCTRLA = RTC_PERIOD_CYC8192_gc | RTC_PITEN_bm; // 8 s periodic wake-up
  }
}

void enterSleep() {
  cli();
  if (digitalRead(TRIGGER_PIN) == HIGH) {
    g_timerWakeup = false;
    ADC0.CTRLA &= ~ADC_ENABLE_bm;
    sleep_enable();
    sei();
    sleep_cpu();
    sleep_disable();
    ADC0.CTRLA |= ADC_ENABLE_bm;
  } else {
    sei();
  }
}

#elif defined(__AVR_ATtiny85__)

EMPTY_INTERRUPT(PCINT0_vect);

ISR(WDT_vect) {
  g_timerWakeup = true;
}

void initHardwareADC() {
  // Set ADC clock to 500 kHz @ 8 MHz (DIV16)
  ADCSRA = (ADCSRA & ~((1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0))) | (1 << ADPS2);
  analogReference(ADC_REF_MODE);
  delay(20);
}

void setupSleep() {
  GIMSK |= (1 << PCIE);
  PCMSK |= (1 << PCINT0);
  set_sleep_mode(SLEEP_MODE_PWR_DOWN);

  if (g_uvpMode != 3) {
    cli();
    MCUSR &= ~(1 << WDRF);
    // Timed sequence required to enable 8 s interrupt-only WDT without system reset
    WDTCR |= (1 << WDCE) | (1 << WDE);
    WDTCR = (1 << WDIE) | (1 << WDP3) | (1 << WDP0);
    sei();
  }
}

void enterSleep() {
  cli();
  if (digitalRead(TRIGGER_PIN) == HIGH) {
    g_timerWakeup = false;
    wdt_reset();
    ADCSRA &= ~(1 << ADEN);
    sleep_enable();
    sei();
    sleep_cpu();
    sleep_disable();
    ADCSRA |= (1 << ADEN);
  } else {
    sei();
  }
}

#endif

// --- CORE EFC LOGIC ---
// Read 5 ADC samples and return only the median value / noise filtering
int readVoltageMedian() {
  int samples[5];
  for (int i = 0; i < 5; i++) {
    samples[i] = analogRead(VOLTAGE_PIN);
    delayMicroseconds(25);
  }
  for (int i = 0; i < 4; i++) {
    for (int j = i + 1; j < 5; j++) {
      if (samples[i] > samples[j]) {
        int temp = samples[i];
        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }
  return samples[2];
}

// Software debounce for stable trigger release
void waitForTriggerState(uint8_t targetState, unsigned long stableMs) {
  unsigned long stableStart = millis();
  while (millis() - stableStart < stableMs) {
    if (digitalRead(TRIGGER_PIN) != targetState) {
      stableStart = millis();
    }
  }
}

// Software debounce for stable trigger press
bool isTriggerStillPressed() {
  unsigned long start = millis();
  while (millis() - start < 4) {
    if (digitalRead(TRIGGER_PIN) == LOW) return true;
  }
  return false;
}

// --- Motor beeping functions for user feedback ---
void beepMotor(int frequency, int duration_ms) {
  int period_us = 1000000 / frequency;
  int high_time_us = 35;
  int low_time_us = period_us - high_time_us;
  if (low_time_us < 10) low_time_us = 10;

  unsigned long start = millis();
  while (millis() - start < (unsigned long)duration_ms) {
    digitalWrite(MOTOR_PIN, HIGH);
    delayMicroseconds(high_time_us);
    digitalWrite(MOTOR_PIN, LOW);
    delayMicroseconds(low_time_us);
  }
}

void beepShort() {
  beepMotor(1800, 80);
  delay(120);
}

void beepLong() {
  beepMotor(1300, 400);
  delay(150);
}

void beepCount(int count) {
  for (int i = 0; i < count; i++) {
    beepShort();
  }
}

// --- Battery voltage monitoring and low battery lockout ---
void checkUnderVoltage() {
  if (g_uvpMode == 3 || g_lowBatteryLockout) return;

  if (readVoltageMedian() < g_uvpThreshold) {
    g_lowBatteryLockout = true;
    beepLong();
    beepLong();
    beepLong();
  }
}

// Wait for the trigger to be pressed and held for 500 ms within a given time window (in ms) / programming mode
bool checkTriggerSelection(unsigned long wait_window_ms) {
  unsigned long start = millis();

  while (millis() - start < wait_window_ms) {
    if (digitalRead(TRIGGER_PIN) == LOW) {
      unsigned long pressStart = millis();
      while (digitalRead(TRIGGER_PIN) == LOW) {
        if (millis() - pressStart >= 500) {
          beepLong();
          waitForTriggerState(HIGH, 30);
          return true;
        }
      }
    }
  }
  return false;
}

void runSubMenu(int option) {
  int maxValues = 10;
  if (option == 2) maxValues = 4;
  if (option == 3) maxValues = 5;
  if (option == 4) maxValues = 3;

  bool selected = false;
  while (!selected) {
    for (int v = 1; v <= maxValues; v++) {
      beepCount(v);
      if (checkTriggerSelection(2000)) {
        if (option == 1) EEPROM.update(EE_ADDR_SENSITIVITY, v);
        if (option == 2) EEPROM.update(EE_ADDR_FIREMODE, v);
        if (option == 3) EEPROM.update(EE_ADDR_PRECOCK, v);
        if (option == 4) EEPROM.update(EE_ADDR_UVP_MODE, v);

        delay(200);
        beepLong();
        beepLong();
        selected = true;
        break;
      }
    }
  }
}

void runProgrammingMode() {
  beepLong();
  beepLong();
  delay(500);

  while (true) {
    beepCount(1);
    if (checkTriggerSelection(2000)) { runSubMenu(1); break; }

    beepCount(2);
    if (checkTriggerSelection(2000)) { runSubMenu(2); break; }

    beepCount(3);
    if (checkTriggerSelection(2000)) { runSubMenu(3); break; }

    beepCount(4);
    if (checkTriggerSelection(2000)) { runSubMenu(4); break; }
  }
}

// Load configuration from EEPROM and apply sanity checks
void loadEEPROM() {
  g_sensitivity = EEPROM.read(EE_ADDR_SENSITIVITY);
  g_fireMode    = EEPROM.read(EE_ADDR_FIREMODE);
  g_precockLvl  = EEPROM.read(EE_ADDR_PRECOCK);
  g_uvpMode     = EEPROM.read(EE_ADDR_UVP_MODE);

  if (g_sensitivity < 1 || g_sensitivity > 10) g_sensitivity = 5;
  if (g_fireMode < 1    || g_fireMode > 4)     g_fireMode = 1;
  if (g_precockLvl < 1  || g_precockLvl > 5)   g_precockLvl = 1;
  if (g_uvpMode < 1     || g_uvpMode > 3)      g_uvpMode = 1;

  // Map sensitivity (1..10) to required battery voltage rebound (640 mV .. 215 mV)
  int baseThreshold = map(g_sensitivity, 1, 10, mvToTicks(640), mvToTicks(215));
  int idleTicks = readVoltageMedian();
  int scalePercent = 100;

  if (idleTicks < voltsToTicks(8.7f)) {
    // 2S LiPo
    scalePercent          = 100;
    g_inrushDelayMs       = 35;
    g_uvpThreshold        = voltsToTicks(6.4f);
    g_loadCutoffThreshold = voltsToTicks(3.7f);
  } else if (idleTicks <= voltsToTicks(13.0f)) {
    // 3S LiPo
    scalePercent          = 95;
    g_inrushDelayMs       = 26;
    g_uvpThreshold        = voltsToTicks(9.6f);
    g_loadCutoffThreshold = voltsToTicks(5.5f);
  } else {
    // 4S LiPo
    scalePercent          = 85;
    g_inrushDelayMs       = 20;
    g_uvpThreshold        = voltsToTicks(12.8f);
    g_loadCutoffThreshold = voltsToTicks(7.3f);
  }

  g_deltaThreshold = (baseThreshold * scalePercent) / 100;
  int minDelta = mvToTicks(115);
  if (g_deltaThreshold < minDelta) g_deltaThreshold = minDelta;
}

// Fire a single cycle of the motor, stop motor when valey detected after spring compression
void fireSingleCycle(bool isFirstShot = true) {
  unsigned long startTime = millis();
  unsigned long blankingMs = isFirstShot ? g_inrushDelayMs : 3;

  int minVoltage = ADC_MAX_TICKS;
  bool inrushPassed = false;
  bool gearboxJammed = false;
  uint8_t releaseConfirmations = 0;

  digitalWrite(MOTOR_PIN, HIGH);

  while (true) {
    int currentVoltage = readVoltageMedian();
    unsigned long elapsed = millis() - startTime;

    if (g_uvpMode == 1) {
      int activeFloor = inrushPassed ? g_loadCutoffThreshold : voltsToTicks(3.5f);
      if (currentVoltage < activeFloor) {
        digitalWrite(MOTOR_PIN, LOW);
        g_lowBatteryLockout = true;
        delay(50);
        beepLong();
        beepLong();
        beepLong();
        return;
      }
    }

    if (!inrushPassed) {
      if (elapsed >= blankingMs) {
        inrushPassed = true;
        minVoltage = currentVoltage;
      }
    } else {
      // Software debounce, when voltage rises 3 times in a row above threshold, spring is released
      if (currentVoltage < minVoltage) {
        minVoltage = currentVoltage;
        releaseConfirmations = 0;
      } else if (currentVoltage >= (minVoltage + g_deltaThreshold)) {
        releaseConfirmations++;
        if (releaseConfirmations >= 3) break;
      } else {
        releaseConfirmations = 0;
      }
    }

    if (elapsed > MAX_RUNTIME_MS) {
      gearboxJammed = true;
      break;
    }

    delayMicroseconds(250);
  }

  unsigned long duration = millis() - startTime;
  if (!gearboxJammed) {
    g_lastCycleDuration = duration;
  }

  if (!gearboxJammed && g_precockLvl > 1 && g_lastCycleDuration > 0) {
    int percent = (g_precockLvl - 1) * 10;
    unsigned long precockTime = (g_lastCycleDuration * percent) / 100;
    if (precockTime > 0) {
      delay(precockTime);
    }
  }

  digitalWrite(MOTOR_PIN, LOW);
  delay(5);
}

void setup() {
  pinMode(TRIGGER_PIN, INPUT_PULLUP);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  initHardwareADC();

  if (digitalRead(TRIGGER_PIN) == LOW) {
    unsigned long holdStart = millis();
    unsigned long highStart = 0;
    while (true) {
      if (digitalRead(TRIGGER_PIN) == LOW) {
        highStart = 0;
        if (millis() - holdStart >= 2000) {
          runProgrammingMode();
          break;
        }
      } else {
        if (highStart == 0) highStart = millis();
        if (millis() - highStart > 30) break;
      }
    }
  }

  loadEEPROM();
  checkUnderVoltage();
  setupSleep();
}

void loop() {
  if (readVoltageMedian() < voltsToTicks(1.0f)) return;
  if (g_lowBatteryLockout) return;

  if (g_timerWakeup) {
    g_timerWakeup = false;
    checkUnderVoltage();
    if (g_lowBatteryLockout) return;
  }

  if (digitalRead(TRIGGER_PIN) == LOW) {
    unsigned long pressCheck = millis();
    while (millis() - pressCheck < 12) {
      if (digitalRead(TRIGGER_PIN) == HIGH) return;
    }

    if (g_fireMode == 1) {
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
    } else if (g_fireMode == 2) {
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
    } else if (g_fireMode == 3) {
      for (int i = 0; i < 3; i++) {
        fireSingleCycle(i == 0);
        if (!isTriggerStillPressed()) break;
      }
      waitForTriggerState(HIGH, 20);
    } else if (g_fireMode == 4) {
      bool firstShot = true;
      while (isTriggerStillPressed()) {
        fireSingleCycle(firstShot);
        firstShot = false;
      }
      waitForTriggerState(HIGH, 20);
    }
  }

  enterSleep();
}
