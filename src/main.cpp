/*
 * Airsoft EFC - Advanced Firmware with EEPROM Menu & Pre-Cocking
 * MCU: ATtiny85 (Core: ATTinyCore by SpenceKonde)
 * Pins: PB0 = Trigger (Pullup), PB1 = Motor (FET Driver), PB2/A1 = ADC Voltage
 */
#include <Arduino.h>
#include <EEPROM.h>

// --- PINS ---
const int TRIGGER_PIN = 0;   // PB0 (Pin 5) - Trigger
const int MOTOR_PIN   = 1;   // PB1 (Pin 6) - Motor output
const int VOLTAGE_PIN = A1;  // PB2 (Pin 7) - Battery voltage (Voltage divider 47k / 10k)

// --- EEPROM ADDRESSES ---
const int EE_ADDR_SENSITIVITY = 0; // [1..10], 1 = least sensitive, 10 = most sensitive
const int EE_ADDR_FIREMODE    = 1; // 1 = Semi, 2 = Binary, 3 = 3-Burst, 4 = Full-Auto
const int EE_ADDR_PRECOCK     = 2; // [1..5] (0% bis 40%) precocking

// --- GLOBAL CONFIGURATION VARIABLES ---
int g_sensitivity = 5;
int g_fireMode    = 1;
int g_precockLvl  = 1;

int g_adcThreshold = 35;
unsigned long g_lastCycleDuration = 60; 

const unsigned long MAX_RUNTIME_MS  = 200; // Safety-Cutoff if detection fails
const unsigned long INRUSH_DELAY_MS = 25;   // Timeout für den Inrush-Bypass (wenn der Motor schon dreht)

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

// --- HELPER: WAITING & TRIGGER HOLD DETECTION ---
bool checkTriggerSelection(unsigned long wait_window_ms) {
  unsigned long start = millis();
  
  while (millis() - start < wait_window_ms) {
    if (digitalRead(TRIGGER_PIN) == LOW) {
      unsigned long pressStart = millis();
      while (digitalRead(TRIGGER_PIN) == LOW) {
        if (millis() - pressStart >= 500) {
          beepLong();
          while (digitalRead(TRIGGER_PIN) == LOW) { } // wait till release
          delay(50);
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
  if (option == 2) maxValues = 4; // 1=Semi, 2=Binary, 3=Burst, 4=Auto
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

  bool inMenu = true;
  while (inMenu) {
    beepCount(1);
    if (checkTriggerSelection(2000)) {
      runSubMenu(1);
      inMenu = false;
      break;
    }

    beepCount(2);
    if (checkTriggerSelection(2000)) {
      runSubMenu(2);
      inMenu = false;
      break;
    }

    beepCount(3);
    if (checkTriggerSelection(2000)) {
      runSubMenu(3);
      inMenu = false;
      break;
    }
  }
}

// --- EEPROM LOADER ---
void loadEEPROM() {
  g_sensitivity = EEPROM.read(EE_ADDR_SENSITIVITY);
  g_fireMode    = EEPROM.read(EE_ADDR_FIREMODE);
  g_precockLvl  = EEPROM.read(EE_ADDR_PRECOCK);

  if (g_sensitivity < 1 || g_sensitivity > 10) g_sensitivity = 5;
  if (g_fireMode < 1    || g_fireMode > 4)     g_fireMode = 1;
  if (g_precockLvl < 1  || g_precockLvl > 5)   g_precockLvl = 1;

  // 1 = 60 Ticks (~0,85V Drop, sehr unempfindlich)
  // 10 = 15 Ticks (~0,2V Drop, extrem empfindlich)
  g_adcThreshold = map(g_sensitivity, 1, 10, 120, 30);
}

// --- ADC MEDIAN FILTER ---
int readVoltageMedian() {
  int samples[5];
  for (int i = 0; i < 5; i++) {
    samples[i] = analogRead(VOLTAGE_PIN);
    delayMicroseconds(100);
  }
  // Bubblesort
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

// --- CYCLE DETECTION (STATE MACHINE) ---
void fireSingleCycle() {
  unsigned long startTime = millis();
  int minVoltage = 1023;
  bool inrushPassed = false;
  bool gearbox_jammed = false;
  
  // Der Inrush-Drop ist immer massiv. Wir nutzen den 3-fachen Threshold.
  int inrush_threshold = g_adcThreshold * 3;
  
  // Zähler, um Kommutator-Rauschen (Spikes) beim Piston-Release herauszufiltern
  uint8_t release_confirmations = 0; 

  digitalWrite(MOTOR_PIN, HIGH);

  while (true) {
    int currentVoltage = readVoltageMedian();
    unsigned long elapsed = millis() - startTime;

    if (!inrushPassed) {
      // Phase 1: Inrush (Spannung bricht stark ein)
      if (currentVoltage < minVoltage) {
        minVoltage = currentVoltage;
      }
      
      // Inrush ist beendet, wenn die Spannung sich signifikant (3x Threshold) erholt
      // ODER der Timeout greift (Motor drehte bereits)
      if ((currentVoltage > (minVoltage + inrush_threshold)) || (elapsed > INRUSH_DELAY_MS)) {
        inrushPassed = true;
        minVoltage = currentVoltage; // Reset für die Kompressionsphase
      }
    } 
    else {
      // Phase 2: Kompression (Spannung sinkt auf ein neues Minimum)
      if (currentVoltage < minVoltage) {
        minVoltage = currentVoltage;
        release_confirmations = 0; // Reset, da die Last weiter steigt
      }
      
      // Phase 3: Piston Release (Spannung springt nach oben)
      if (currentVoltage > (minVoltage + g_adcThreshold)) {
        release_confirmations++;
        
        // Die Spannung muss für 2 aufeinanderfolgende Median-Messungen 
        // oberhalb des Thresholds bleiben. Ein reiner Stör-Spike wird so ignoriert.
        if (release_confirmations >= 2) {
          break; 
        }
      } else {
        // War nur ein Spike, Zähler verwerfen
        release_confirmations = 0;
      }
    }

    if (elapsed > MAX_RUNTIME_MS) {
      gearbox_jammed = true; // Jam erkannt!
      break; 
    }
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
}

void setup() {
  pinMode(TRIGGER_PIN, INPUT_PULLUP);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  analogReference(INTERNAL2V56);

  if (digitalRead(TRIGGER_PIN) == LOW) {
    unsigned long holdStart = millis();
    while (digitalRead(TRIGGER_PIN) == LOW) {
      if (millis() - holdStart >= 2000) {
        runProgrammingMode();
        break;
      }
    }
  }

  loadEEPROM();
}

void loop() {
  if (digitalRead(TRIGGER_PIN) == LOW) {

    // MODE 1: SEMI AUTO
    if (g_fireMode == 1) {
      fireSingleCycle();
      delay(10);
      while (digitalRead(TRIGGER_PIN) == LOW) { }
      delay(10);
    }

    // MODE 2: BINARY TRIGGER
    else if (g_fireMode == 2) {
      fireSingleCycle();
      delay(10);
      while (digitalRead(TRIGGER_PIN) == LOW) { }
      delay(10);
      fireSingleCycle();
    }

    // MODE 3: 3-ROUND BURST
    else if (g_fireMode == 3) {
      for (int i = 0; i < 3; i++) {
        fireSingleCycle();
        if (digitalRead(TRIGGER_PIN) == HIGH) break;
      }
      delay(10);
      while (digitalRead(TRIGGER_PIN) == LOW) { }
      delay(10);
    }
    
    // MODE 4: FULL AUTO
    else if (g_fireMode == 4) {
      while (digitalRead(TRIGGER_PIN) == LOW) {
        fireSingleCycle();
      }
      delay(10); // Leichtes Entprellen nach dem Loslassen im Full Auto
    }
  }
}
