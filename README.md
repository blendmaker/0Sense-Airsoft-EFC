# 0Sense - A compact sensorless, home buildable Airsoft EFC

A source-available (non-commercial), compact (28mm x 35mm) Electronic Fire Control (EFC) and MOSFET board designed for Airsoft Automatic Electric Guns (AEGs). Designed completely in **KiCad** using open-source tools, this project aims to provide a reliable, high-performance, programmable DIY alternative to commercial MOSFET units.

For informations about the DIY costs see the [Bill of materials](BOM.md)

---

## Key Features

* **Sensorless Cycle Detection:** Unlike standard EFC units that rely on delicate optical sensors or mechanical microswitches, this board performs cycle monitoring **without additional physical sensors**, minimizing internal moving parts and potential failure points.
  * Thus being 100% compatible with any custom AEG
* **Compact Round Design:** ~28 mm footprint tailored for tight spaces (e.g., buffer tubes or gearboxes).
* **High-Current Power Stage:** Engineered with massive copper traces, an active gate driver, and a low $R_{DS(on)}$ power MOSFET to easily handle peak motor currents (~40 A+).
* **100% Free & Source Available:** All schematics, PCB layouts, and firmware are freely available and built using open-source toolchains.
* **Programmable** through trigger menu, can select sensitivity of cycle detection, firemode and pre cocking
  * for instructions see [Instructions DE](./doc/instructions%20programming%20mode%20de.md) or [Instructions EN](./doc/instructions%20programming%20mode%20en.md)
* **LiPo battery under voltage protection**, when battery runs out of charge, the motor will beep 3 times and won't shoot anymore
* **4 available firemodes** - single, binary, 3round burst and autofire
* **Precocking** with 5 possible options, 0% - 40% of cycle time
* **Custom footprint for Mosfet** accepts many kinds of common Mosfets (D2PAK7, TO-263-3 and so on)
* **Rev.2 PCB breaks out unused ATTiny pins** for additional customizability

## Planned Features

* Alternate firemode - select your current firemode with fire selector on free pins
* 4s LiPo support - Hardware should be able to handle 4s voltages but i don't have a proper setup to test the threshold scaling

## What won't be implemented

* Active Breaking - would make the schematic more prone to errors and may introduce user error (most brushless motors can't handle active breaking)

## How It Compares

| Feature | Sensorless EFC (This Project) | Optical / Magnetic ETU | Time-Based Inline MOSFET |
| :--- | :--- | :--- | :--- |
| **Cycle Detection** | Motor electrical signature (Delta-V) | Optical / Hall sensors on sector gear | None (fixed millisecond timer) |
| **Gearbox Compatibility** | **Universal** (V2, V3, V6, V7, M249, custom) | Gearbox-specific (mostly V2 / V3) | **Universal** |
| **Installation** | Inline wiring (no gearbox teardown) | Full teardown & sensor alignment | Inline wiring (no gearbox teardown) |
| **Battery / Heat Drift** | **Compensated** (tracks actual piston release) | Immune (reads physical gear position) | Prone to overspin or incomplete cycles |
| **Grease & Dust** | **100 % immune** | Sensitive to grease, dirt & stray light | **100 % immune** |
| **Setup & Tuning** | Adjustable detection threshold | Plug & play / app calibration | Manual timing trial-and-error |
| **Availability & Cost** | **DIY / Source-Available** (low BOM cost) | Proprietary ($60–$150+) | Proprietary ($40–$80) |



## Technical Specifications

| Component | Specification | Update with Rev 2 |
| :--- | :--- | :--- |
| **Microcontroller** | Microchip ATtiny85-20SU | ATTiny412 |
| **Gate Driver** | TC4428EOA (High-speed dual MOSFET driver) | TC4428 or TC4427 compatible |
| **Power MOSFET** | IRFS7430TRLPBF ($1.3\text{ m}\Omega$, 40 V, D2PAK) | Custom Mosfet footprint to accept a variety of cheap mosfets **(for 2s lipo, logic level only)** |
| **Voltage Regulator** | HT7550-1 (5 V LDO, SOT-89) | --- |
| **Freewheel Diode** | SS510 (5 A / 100 V Schottky) | --- |
| **PCB Specs** | 2-layer, 28mm by 33mm size | 28mm by 35mm size |



## Firmware & Flashing

* ~~**Current Bootloader:** The current firmware revision utilizes the **Micronucleus bootloader** for flashing code via USB.~~
* **Rev 1:** Runs an ATtiny85-20 programmed with an ISP
* **Rev 2:** Runs an ATtiny412 programmed with UPDI

---

## Testing & Field Status

This hardware and firmware configuration is currently verified and field-tested under the following setups:

* **Gear Ratios:** Tested on **13:1** and **18:1** gear sets.
* **Power Source:** Tested with **2S LiPo** and **3s LiPo** battery packs

> **Note:** Testing for 4S LiPo setups and ultra-high-speed gear ratios (e.g., DSG / 12:1) is planned for future iterations.

---

## Project Structure

```text
├── schematics/        # KiCad PCB layout (.kicad_pcb)
├── src/               # Platform.io & Ardnuino compatible C++ source code
├── docs/              # TODO
└── README.md
```

---

## License

This project's hardware is licensed under the **CC BY-NC-SA 4.0 license** (Creative Commons Attribution-NonCommercial-ShareAlike 4.0) and the firmware under the **PolyForm Noncommercial 1.0.0 license**. Effectively, you are free to download, modify, share, and use everything you find here for personal, non-commercial purposes. However, you may not use any part of this project for commercial purposes. See [LICENSE.md](LICENSE.md) and [CONTRIBUTING.md](CONTRIBUTING.md) for more information.
