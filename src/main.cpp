/*
 * 0Sense Airsoft EFC - Advanced Firmware with Fast ADC, Auto-Battery Scaling, UVP (under-voltage protection) & Debounce
 * MCU: ATtiny85 @ 8 MHz (Core: ATTinyCore by SpenceKonde) / Rev 2 PCB runs of a ATtiny412
 * Pins: PB0 = Trigger (Pullup), PB1 = Motor (FET Driver), PB2/A1 = ADC Voltage (47k / 10k)
 */
#include <Arduino.h>
#include <EEPROM.h>

// --- PINS ---
const int TRIGGER_PIN = 0;   // PB0 (Pin 5) - Trigger
const int MOTOR_PIN   = 1;   // PB1 (Pin 6) - Motor output
const int VOLTAGE_PIN = A1;  // PB2 (Pin 7) - Battery voltage

// --- EEPROM ADDRESSES ---
const int EE_ADDR_SENSITIVITY = 0; // [1..10], 1 = least sensitive, 10 = most sensitive
const int EE_ADDR_FIREMODE    = 1; // 1 = Semi, 2 = Binary, 3 = 3-Burst, 4 = Full-Auto
const int EE_ADDR_PRECOCK     = 2; // [1..5] (0% to 40%) precocking

// --- GLOBAL CONFIGURATION VARIABLES ---
int g_sensitivity = 5;
int g_fireMode    = 1;
int g_precockLvl  = 1;

// --- VALLEY-TRACKING CONFIGURATION ---
int g_deltaThreshold               = 12;
unsigned long g_inrushDelayMs      = 35;
unsigned long g_lastCycleDuration  = 60;  // precocking will be calculated based on the last cycle duration
const unsigned long MAX_RUNTIME_MS = 150; // gearbox jam detection (150 ms = 400 RPM)

// --- UVP & ACTIVITY TRACKING ---
bool g_lowBatteryLockout                  = false;
int g_loadCutoffThreshold                 = 316;   // Default 2S (4,5 V)
int g_uvpThreshold                        = 449;   // Default 2S (6,4 V)
unsigned long g_lastActivityTime          = 0;     // used to determine when to check for under-voltage protection (UVP)
const unsigned long UVP_CHECK_INTERVAL_MS = 30000; // Only check for under voltage after 30 seconds of inactivity

// --- ADC MEDIAN FILTER (FAST PRESCALER) ---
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

// --- SOFTWARE DEBOUNCE HELPERS ---
void waitForTriggerState(uint8_t targetState, unsigned long stableMs) {
  unsigned long stableStart = millis();
  while (millis() - stableStart < stableMs) {
    if (digitalRead(TRIGGER_PIN) != targetState) {
      stableStart = millis();
    }
  }
}

bool isTriggerStillPressed() {
  unsigned long start = millis();
  while (millis() - start < 4) {
    if (digitalRead(TRIGGER_PIN) == LOW) return true;
  }
  return false;
}

// --- MOTOR BEEPER FUNCTIONS ---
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

// --- UNDER VOLTAGE PROTECTION ---
// when battery voltage drops below the threshold, the system will lock out further operation and emit 3 long beeps
void checkUnderVoltage() {
  if (g_lowBatteryLockout) return;

  if (readVoltageMedian() < g_uvpThreshold) {
    g_lowBatteryLockout = true;
    beepLong();
    beepLong();
    beepLong();
  }
}

// --- HELPER: MENU SELECTION ---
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

// --- PROGRAMMING MENU SYSTEM ---
void runSubMenu(int option) {
  int maxValues = 10;
  if (option == 2) maxValues = 4;
  if (option == 3) maxValues = 5;

  bool selected = false;
  while (!selected) {
    for (int v = 1; v <= maxValues; v++) {
      beepCount(v);
      if (checkTriggerSelection(2000)) {
        if (option == 1) EEPROM.update(EE_ADDR_SENSITIVITY, v);
        if (option == 2) EEPROM.update(EE_ADDR_FIREMODE, v);
        if (option == 3) EEPROM.update(EE_ADDR_PRECOCK, v);
        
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
  }
}

// --- EEPROM, BATTERY SCALING & UVP THRESHOLDS ---
void loadEEPROM() {
  g_sensitivity = EEPROM.read(EE_ADDR_SENSITIVITY);
  g_fireMode    = EEPROM.read(EE_ADDR_FIREMODE);
  g_precockLvl  = EEPROM.read(EE_ADDR_PRECOCK);

  if (g_sensitivity < 1 || g_sensitivity > 10) g_sensitivity = 5;
  if (g_fireMode < 1    || g_fireMode > 4)     g_fireMode = 1;
  if (g_precockLvl < 1  || g_precockLvl > 5)   g_precockLvl = 1;

  // Needed voltage rise after spring compression (Valley-Tracking)
  // 1 = 45 Ticks (~640 mV, least sensitive)
  // 5 = 32 Ticks (~455 mV, default)
  // 10 = 15 Ticks (~215 mV, most sensitive)
  int baseThreshold = map(g_sensitivity, 1, 10, 45, 15);

  int idleTicks = readVoltageMedian();
  int scalePercent = 100;

  if (idleTicks < 610) {
    // 2S LiPo (< 8,7 V) -> Unloaded-UVP 6,4 V | Loaded-Cutoff 4,5 V
    scalePercent          = 100;
    g_inrushDelayMs       = 35;
    g_uvpThreshold        = 449;
    g_loadCutoffThreshold = 316;
  } else if (idleTicks <= 910) {
    // 3S LiPo (8,7 V - 13,0 V) -> Unloaded-UVP 9,6 V | Loaded-Cutoff 7,2 V
    scalePercent          = 95;
    g_inrushDelayMs       = 26;
    g_uvpThreshold        = 673;
    g_loadCutoffThreshold = 505;
  } else {
    // 4S LiPo (> 13,0 V) -> Unloaded-UVP 12,8 V | Loaded-Cutoff 9,6 V
    scalePercent          = 85;
    g_inrushDelayMs       = 20;
    g_uvpThreshold        = 897;
    g_loadCutoffThreshold = 674;
  }

  g_deltaThreshold = (baseThreshold * scalePercent) / 100;
  if (g_deltaThreshold < 8) g_deltaThreshold = 8;
}

// --- VALLEY-TRACKING CYCLE DETECTION ---
void fireSingleCycle(bool isFirstShot = true) {
  unsigned long startTime = millis();
  unsigned long blankingMs = isFirstShot ? g_inrushDelayMs : 3;

  int minVoltage = 1023;
  bool inrushPassed = false;
  bool gearbox_jammed = false;
  uint8_t releaseConfirmations = 0;

  digitalWrite(MOTOR_PIN, HIGH);

  while (true) {
    int currentVoltage = readVoltageMedian();
    unsigned long elapsed = millis() - startTime;

    // Cut-off battery when voltage drops below g_loadCutoffThreshold. Battery might be damaged and Mosfet may run in linear mode (immediate thermal destruction)
    int activeFloor = inrushPassed ? g_loadCutoffThreshold : 246; // 246 Ticks = 3,5 V
    if (currentVoltage < activeFloor) {
      digitalWrite(MOTOR_PIN, LOW);
      g_lowBatteryLockout = true;
      delay(50);
      beepLong();
      beepLong();
      beepLong();
      return;
    }

    if (!inrushPassed) {
      // Phase 1: Wait for Inrush to pass until motor current stabilizes (blanking time)
      if (elapsed >= blankingMs) {
        inrushPassed = true;
        minVoltage = currentVoltage; // read voltage at beginning of compression
      }
    } else {
      // Phase 2: While compressing voltage drops until the piston releases
      if (currentVoltage < minVoltage) {
        minVoltage = currentVoltage;
        releaseConfirmations = 0;
      }
      // Phase 3: Piston release lets voltage jump back up again
      else if (currentVoltage >= (minVoltage + g_deltaThreshold)) {
        releaseConfirmations++;
        if (releaseConfirmations >= 3) {
          break; // 3 times success debounce
        }
      } else {
        releaseConfirmations = 0;
      }
    }

    if (elapsed > MAX_RUNTIME_MS) {
      gearbox_jammed = true;
      break;
    }

    delayMicroseconds(250);
  }

  unsigned long duration = millis() - startTime;
  if (!gearbox_jammed) {
    g_lastCycleDuration = duration;
  }

  // Pre-cocking (spin the motor for a percentage of the last cycle duration before cutting power to the motor)
  if (!gearbox_jammed && g_precockLvl > 1 && g_lastCycleDuration > 0) {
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

  // Set ADC Prescaler to 16 (500 kHz @ 8 MHz Clock -> ~26 µs per ADC-Read)
  ADCSRA = (ADCSRA & ~((1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0))) | (1 << ADPS2);

  analogReference(INTERNAL2V56);
  delay(20);

  // Check for programming mode entry (hold trigger for 2 seconds)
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
  g_lastActivityTime = millis();
}

void loop() {
  if (readVoltageMedian() < 250) return;

  // When UVP is triggered, the system will lock out further operation and emit 3 long beeps. The user must disconnect the battery to reset the lockout.
  if (g_lowBatteryLockout) {
    return;
  }

  // Check for under-voltage protection (UVP) after a period of inactivity to avoid false triggers during active shooting
  if (millis() - g_lastActivityTime >= UVP_CHECK_INTERVAL_MS) {
    checkUnderVoltage();
    g_lastActivityTime = millis();
    if (g_lowBatteryLockout) return;
  }

  if (digitalRead(TRIGGER_PIN) == LOW) {
    unsigned long pressCheck = millis();
    while (millis() - pressCheck < 12) {
      if (digitalRead(TRIGGER_PIN) == HIGH) return;
    }

    // MODE 1: SEMI AUTO
    if (g_fireMode == 1) {
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
    }

    // MODE 2: BINARY TRIGGER
    else if (g_fireMode == 2) {
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
      fireSingleCycle();
      waitForTriggerState(HIGH, 20);
    }

    // MODE 3: 3-ROUND BURST
    else if (g_fireMode == 3) {
      for (int i = 0; i < 3; i++) {
        fireSingleCycle(i == 0); // Nur Schuss 0 hat Kaltstart-Inrush
        if (!isTriggerStillPressed()) break;
      }
      waitForTriggerState(HIGH, 20);
    }
    
    // MODE 4: FULL AUTO
    else if (g_fireMode == 4) {
      bool firstShot = true;
      while (isTriggerStillPressed()) {
        fireSingleCycle(firstShot);
        firstShot = false;
      }
      waitForTriggerState(HIGH, 20);
    }

    // Reset UVP timer after any trigger activity to avoid false triggers during active shooting
    g_lastActivityTime = millis();
  }
}
