# Contributing

Contributions from the DIY airsoft and electronics community—such as firmware improvements, bug fixes, KiCad layout optimizations, or 3D-printable mounting adapters—are very welcome!

## Contributor License Agreement (CLA)

To keep this project open for private makers while allowing **Klaus Daume** to offer small-batch hardware runs or commercial units in the future, all contributions are subject to the following terms:

By submitting a Pull Request, patch, or other contribution to this repository, you certify that:
1. **Original Work:** You are the sole author of the contribution, or you have the legal right to submit it under these terms.
2. **Public Non-Commercial License:** You agree that your contribution will be distributed to the public under the repository's existing licenses (**CC BY-NC-SA 4.0** for hardware/documentation and **PolyForm Noncommercial 1.0.0** for firmware/software).
3. **Grant of Rights to the Maintainer:** You grant **Klaus Daume** a perpetual, worldwide, non-exclusive, no-charge, royalty-free, irrevocable license to use, reproduce, modify, distribute, and **commercially sell** products or services incorporating your contribution.

If you do not agree to these terms, please do not submit a Pull Request.

## Guidelines for Pull Requests
* **Firmware:** Ensure your code compiles cleanly with PlatformIO without warnings and document any changes to timing-critical or ADC/comparator parameters.
* **Hardware (KiCad):** Run a Design Rule Check (DRC) before committing PCB changes and keep the board outline within the existing mechanical constraints unless discussed in an issue first.