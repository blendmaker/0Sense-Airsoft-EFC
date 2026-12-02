# User Guide: EFC Programming Mode & Acoustic Signals (English)

## 1. Entering & Navigating Programming Mode
1. **Clear and safe the replica, then disconnect the battery.**
2. **Wait a few seconds (approx. 3–5 s):** After unplugging the battery, the onboard buffer capacitor keeps the microcontroller powered for a few seconds. If you reconnect the battery too quickly, the board will not fully discharge and will boot into normal firing mode instead of programming mode.
3. **Pull and hold the trigger**, then **connect the battery**.
4. Keep holding the trigger (approx. 2 seconds) until the motor emits **2 long beeps** confirming programming mode is active, then release the trigger.
5. **Select a submenu:** The EFC cycles through the three submenus using short beeps (**1×**, **2×**, or **3×** short beeps). To enter a submenu, pull and **hold the trigger for about 0.5 seconds** right after its beep sequence.
6. **Select & save an option:** Inside the chosen submenu, the EFC counts through the available options with short beeps. Right after the desired number of short beeps, pull and **hold the trigger for about 0.5 seconds**. The setting is saved and programming mode exits automatically with **2 long beeps**.

---

## 2. The 3 Submenus in Detail

### Menu 1 (1× Short Beep): Sensitivity – 10 Options
Adjusts the sensitivity of the sensorless cycle detection from **Level 1 (least sensitive)** to **Level 10 (most sensitive)**:
* **Motor cuts off too early** (the motor stops mid-cycle while pulling the spring before a shot is fired):
  $\rightarrow$ **Reduce sensitivity** (select a lower value).
* **AEG overspins** (the piston stops too far back or the replica fires double shots in semi-auto):
  $\rightarrow$ **Increase sensitivity** (select a higher value).

### Menu 2 (2× Short Beeps): Fire Selection – 4 Options
* **1× Short Beep:** Semi
* **2× Short Beeps:** Binary (fires on both trigger pull and release)
* **3× Short Beeps:** 3-Round Burst
* **4× Short Beeps:** Auto (Full-Auto)

### Menu 3 (3× Short Beeps): Pre-Cocking – 5 Options
* **1× to 5× Short Beeps:** Piston pre-cocking in 5 steps from **0% to 40%** (Level 1 = 0% / off, Level 5 = 40%).

---

## 3. Acoustic Signals Overview
* **Normal Startup (connecting battery without holding the trigger):** No sound.
* **2× Long Beeps:** Entering programming mode, and exiting programming mode after saving an option.
* **1× to 3× Short Beeps (Main Menu):** Indicates the current submenu.
* **1× to 10× Short Beeps (Submenu):** Indicates the current option/level within the selected submenu.