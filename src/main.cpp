/*
 * Airsoft EFC - Advanced Firmware with Fast ADC, Auto-Battery Scaling, UVP & Debounce
 * MCU: ATtiny85 @ 8 MHz (Core: ATTinyCore by SpenceKonde)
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
const int EE_ADDR_PRECOCK     = 2; // [1..5] (0% bis 40%) precocking

// --- GLOBAL CONFIGURATION VARIABLES ---
int g_sensitivity = 5;
int g_fireMode    = 1;
int g_precockLvl  = 1;

int g_deltaThreshold = 12; 
int g_uvpThreshold   = 449; // Default 2S (6,4 V)
unsigned long g_inrushDelayMs     = 35;
unsigned long g_lastCycleDuration = 60; 

// --- UVP & ACTIVITY TRACKING ---
bool g_lowBatteryLockout = false;
unsigned long g_lastActivityTime = 0;
const unsigned long UVP_CHECK_INTERVAL_MS = 30000; // 30 Sekunden Ruhezeit
const unsigned long MAX_RUNTIME_MS        = 150;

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

  int baseThreshold = map(g_sensitivity, 1, 10, 22, 4);

  int idleTicks = readVoltageMedian();
  int scalePercent = 100;

  if (idleTicks < 610) {
    // 2S LiPo (< 8,7 V) -> UVP bei 6,4 V
    scalePercent    = 100;
    g_inrushDelayMs = 35;
    g_uvpThreshold  = 449;
  } else if (idleTicks <= 910) {
    // 3S LiPo (8,7 V - 13,0 V) -> UVP bei 9,6 V
    scalePercent    = 70;
    g_inrushDelayMs = 22;
    g_uvpThreshold  = 673;
  } else {
    // 4S LiPo (> 13,0 V) -> UVP bei 12,8 V
    scalePercent    = 50;
    g_inrushDelayMs = 15;
    g_uvpThreshold  = 897;
  }

  g_deltaThreshold = (baseThreshold * scalePercent) / 100;
  if (g_deltaThreshold < 2) g_deltaThreshold = 2;
}

// --- DELTA CYCLE DETECTION ---
void fireSingleCycle() {
  unsigned long startTime = millis();
  bool inrushPassed = false;
  bool gearbox_jammed = false;

  digitalWrite(MOTOR_PIN, HIGH);
  int lastVoltage = readVoltageMedian();

  while (true) {
    int currentVoltage = readVoltageMedian();
    unsigned long elapsed = millis() - startTime;
    int delta = currentVoltage - lastVoltage;

    if (!inrushPassed) {
      if ((delta > (g_deltaThreshold * 2)) || (elapsed > g_inrushDelayMs)) {
        inrushPassed = true;
      }
    } else {
      if (delta > g_deltaThreshold) {
        int verifyVoltage = readVoltageMedian();
        if ((verifyVoltage - currentVoltage) >= 0) {
          break; // Bestätigter Piston Release
        }
      }
    }

    lastVoltage = currentVoltage;

    if (elapsed > MAX_RUNTIME_MS) {
      gearbox_jammed = true;
      break; 
    }
    
    delay(1); 
  }

  unsigned long duration = millis() - startTime;
  if (!gearbox_jammed) {
    g_lastCycleDuration = duration;
  }

  // Pre-cocking
  if (!gearbox_jammed && g_precockLvl > 1 && g_lastCycleDuration > 0) {
    int percent = (g_precockLvl - 1) * 10; 
    unsigned long precockTime = (g_lastCycleDuration * percent) / 100;
    if (precockTime > 0) {
      delay(precockTime);
    }
  }

  digitalWrite(MOTOR_PIN, LOW);
  delay(5); // Abklingzeit für induktive Abschaltspitze
}

void setup() {
  pinMode(TRIGGER_PIN, INPUT_PULLUP);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  // ADC Prescaler auf 16 setzen (500 kHz bei 8 MHz Takt -> ~26 µs pro ADC-Read)
  ADCSRA = (ADCSRA & ~((1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0))) | (1 << ADPS2);

  analogReference(INTERNAL2V56);
  delay(20);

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
  checkUnderVoltage(); // Sofortprüfung beim Anstecken
  g_lastActivityTime = millis();
}

void loop() {
  // Dauerhafte Sperre nach ausgelöster Under-Voltage Protection
  if (g_lowBatteryLockout) {
    return;
  }

  // Alle 30 Sekunden ohne Schussaktivität Akkuspannung prüfen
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
        fireSingleCycle();
        if (!isTriggerStillPressed()) break;
      }
      waitForTriggerState(HIGH, 20);
    }
    
    // MODE 4: FULL AUTO
    else if (g_fireMode == 4) {
      while (isTriggerStillPressed()) {
        fireSingleCycle();
      }
      waitForTriggerState(HIGH, 20);
    }

    // Timer für UVP-Ruheprüfung nach jedem Schussvorgang zurücksetzen
    g_lastActivityTime = millis();
  }
}
