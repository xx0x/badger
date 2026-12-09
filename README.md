# The Badger

The Badger is an open-source synth that packs 18 presets – synths, drums, and drones – into a small, pocketable device. Use the knobs to steer its internal generative sequencer and tweak the melodies yourself, or hit the randomizer to discover new patterns and textures at the press of a button. It also comes with MIDI (both TRS and USB), USB Audio, CV, and clock connections for patching into a bigger setup – or chaining multiple Badgers together. The audio is not particularly hi-fi, but that's exactly where the fun lives. Take it with a grain of salt, but: “the cheapest, *fully featured* synth ever.”

<img src="./images/badger.png" width="300" alt="The Badger">

## Guide, manual

English Quick Guide: [badger-quick-guide-en.pdf](./manuals/badger-quick-guide-en.pdf)  
Czech Quick Guide: [badger-quick-guide-cz.pdf](./manuals/badger-quick-guide-cz.pdf)

English Full Manual (controls, presets, MIDI...):  
[badger-full-manual-en.md](./manuals/badger-full-manual-en.md) or [badger-full-manual-en.pdf](./manuals/badger-full-manual-en.pdf)

## Technical Specs

- PY32F071C1BU6TR ARM Cortex M0+
- 48 MHz clock speed
- 16 kB RAM, 128 kB FLASH
- 256 B I2C EEPROM to store settings
- MIDI in, MIDI out (TRS Jack, Type A)
- USB MIDI
- USB audio out with full 16-bit audio quality
- Stereo audio out using a 12-bit DAC
- Headphone amplifier with 200mW per channel at 32Ω load
- Patch points for analog clock in and out
- Banana-style holes for CV IN (0.25V to 5V), ground, True (“5V”), False (“0V”)

## Firmware update

Download the UF2 firmware from the *Releases*. Connect The Badger to your computer, hold *PREV* and turn the device on. The *PREV* LED should light red. Then just drag the UF2 file onto the *BADGERBOOT* drive. This applies to already built Badgers. When you build your own Badger from scratch, you need to flash the bootloader first. See [HOW_TO_DEVELOP.md](./HOW_TO_DEVELOP.md).

## Where to get it?

The Badger DIY kit is not available for purchase yet, so follow for updates.

You can already make your own Badger by having the boards manufactured by yourself:  
Gerber: <a href="./pcb/badger_v2/jlcpcb/production_files/GERBER-badger_v2.zip">GERBER-badger_v2.zip</a>  
BOM: <a href="./pcb/badger_v2/jlcpcb/production_files/BOM-badger_v2.csv">BOM-badger_v2.csv</a>  
CPL(PNP): <a href="./pcb/badger_v2/jlcpcb/production_files/CPL-badger_v2.csv">CPL-badger_v2.csv</a>

## Schematic

<a href="./pcb/badger_v2/badger_v2.pdf"><img src="./images/badger-schematic-preview.png" width="400" alt="The Badger: Schematic Preview"></a>

## BOM
| Item                             | Quantity | Link                                                                                                                                                                                                                                                                                                                                          |
| -------------------------------- | -------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Assembled PCB                    | 1        | *see above*                                                                                                                                                                                                                                                                                                                                   |
| Button Aratas (Omron) B3F-3000   | 3        | [TME](https://www.tme.eu/en/details/b3f-4000/microswitches-tact/aratas-formerly-omron-components/), [Mouser](https://eu.mouser.com/en/ProductDetail/Aratas/B3F-4000?qs=B3tblJ0Nlt8c5sbFRctxww%3D%3D), [DigiKey](https://www.digikey.com/en/products/detail/aratas-formerly-omron-components/B3F-4000/63961?s=N4IgTCBcDaIEIGYBiBaALABiyAugXyA) |
| Potentiometer RV09AF-40-20K-B10K | 3        | [Thonk](https://www.thonk.co.uk/shop/alpha-short-trimmers/) – preferred, [TME](https://www.tme.eu/en/details/r9011-1-10k/carbon-single-turn-potentiometers/sr-passives/) – no white marking                                                                                                                                                                                                                                                                     |
| Pin Socket 1x2                   | 2        | [TME](https://www.tme.eu/en/details/zl262-2sg/pin-headers/connfly/ds1023-1-2s21/), [Mouser](https://eu.mouser.com/en/ProductDetail/Adam-Tech/RS1-02-G?qs=HoCaDK9Nz5dxxZYtEwk7OQ%3D%3D), [DigiKey](https://www.digikey.com/en/products/detail/adam-tech/RS1-02-G/9832044); basically any pitch 2.54mm/0.1" socket                              |

## AI usage and transparency

All creative decisions – sound design, controls and layouts – were made by the author. AI tools (specifically Claude Opus 5 and 5.5) were used to help write parts of the code, fix bugs, validate the electronics design and write documentation. All AI-assisted work was reviewed and tested by the author.

## License

| What                                     | Where                                       | License                                                                |
| ---------------------------------------- | ------------------------------------------- | ---------------------------------------------------------------------- |
| Code                                     | `code/`, `utils/`                           | MIT, see [LICENSE](./LICENSE)                                          |
| Hardware design                          | `pcb/`                                      | CERN-OHL-P-2.0, see [LICENSE-CERN-OHL-P-2.0](./LICENSE-CERN-OHL-P-2.0) |
| Documentation, manuals, images, 3D files | `manuals/`, `images/`, `3d_models/`, `*.md` | CC BY 4.0, see [LICENSE-CC-BY-4.0](./LICENSE-CC-BY-4.0)                |

Third-party components listed below keep their own licenses.

## Third-party components

| Component                                                                   | Where                                                                         | License                                                             |
| --------------------------------------------------------------------------- | ----------------------------------------------------------------------------- | ------------------------------------------------------------------- |
| CMSIS (Arm)                                                                 | `code/lib/CMSIS` (except `Device`)                                            | Apache-2.0                                                          |
| PY32F071 HAL driver, CMSIS device files, linker script (Puya Semiconductor) | `code/lib/PY32F071_HAL_Driver`, `code/lib/CMSIS/Device`, `code/lib/LDScripts` | BSD-3-Clause, see [LICENSE](./code/lib/PY32F071_HAL_Driver/LICENSE) |
| PY32 J-Link device support files (Puya Semiconductor)                       | `code/misc/JLinkDevices`                                                      | © Puya Semiconductor                                                |
| TinyUSB                                                                     | `code/lib/tinyusb` (submodule)                                                | MIT                                                                 |
| UF2 (Microsoft)                                                             | `code/lib/uf2` (submodule)                                                    | MIT                                                                 |
| TinyUF2 bootloader (Badger port)                                            | `code/bootloader` (prebuilt)                                                  | MIT                                                                 |
| Dosis font                                                                  | `utils/fonts/Dosis`                                                           | SIL OFL 1.1, see [OFL.txt](./utils/fonts/Dosis/OFL.txt)             |
| UnifrakturCook font (j. 'mach' wust, Peter Wiegel)                          | `utils/fonts/UnifrakturCook`                                                  | SIL OFL 1.1, see [OFL.txt](./utils/fonts/UnifrakturCook/OFL.txt)    |
| Component 3D models (from their manufacturers)                              | `pcb/badger_v2/3d_models`                                                     | Their respective owners                                             |