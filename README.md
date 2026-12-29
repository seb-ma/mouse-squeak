# Squeak

<p align="center">
  <img src="squeak.svg" alt="Squeak logo: a mouse topped with a telephone handset" width="240">
</p>

A Bluetooth mouse that makes noises and vibrates. The electronics of a Logitech M300 are replaced by a custom board driven by a XIAO ESP32-S3: the mouse plays sounds from a microSD card, vibrates in patterns, lights an LED and reacts to its own events (clicks, wheel, movement, ambient noise).

Hardware and software are tied together: the firmware pins come from the schematic.

```
mouse-squeak/
├── images/     pictures of this README
├── hardware/   KiCad 10 project (schematic, PCB, libraries) and manufacturing files
└── software/   PlatformIO firmware (Arduino-ESP32)
```

## Hardware: [hardware/](hardware/)

<p align="center">
  <img src="images/pcb_3d.png" alt="3D view of the prototype board, rendered by KiCad" width="600">
</p>

| Function | Part |
|---|---|
| Microcontroller, Bluetooth LE | XIAO ESP32-S3 |
| Inputs (buttons, wheel), controls | MCP23S17 port expander (SPI) |
| Motion sensor | PMW3360 (powered with 2 V by an AP7331) |
| Audio | MAX98357A (I²S) and speaker |
| Microphone | electret and MAX9814 |
| Vibration | motor driven by Q1 (MMBTA06) and D3 |
| Storage | microSD over SPI (CS through a NAND gate, U7) |
| LED | WS2812B |

Useful files:

- [ASSEMBLY.md](hardware/ASSEMBLY.md): assembly guide, the order to hand-solder the parts, with a test at each step.
- [squeak.kicad_pro](hardware/squeak.kicad_pro): KiCad project; [schematic](hardware/squeak.kicad_sch), [PCB](hardware/squeak.kicad_pcb).
- [production/](hardware/production/): [squeak_gerbers.zip](hardware/production/squeak_gerbers.zip) (gerbers and drill files), [bom.csv](hardware/production/bom.csv) and [positions.csv](hardware/production/positions.csv) (JLCPCB assembly), [not_assembled.csv](hardware/production/not_assembled.csv) (parts to order separately).

Good to know:

- U1 (XIAO), D2 and DPT1 (infrared LED and phototransistor of the wheel, salvaged from the Logitech mouse) are not in the assembly BOM. The vibration motor M1 must be ordered separately.
- **Battery**: 3.7 V LiPo **with a protection circuit** (mandatory: the board does not measure the voltage and has no low battery cut-off). 2-pin JST PH connector on J1. Wire order is not standardized between sellers: **check the polarity with a multimeter** before plugging it in (the “+” is marked on the board). It is charged through the XIAO USB port, with switch SW2 ON.
- **Vibration motor**: use a flat **brushed** 3 V motor of about 80 mA, such as the Seeed 316040001 (Mouser 713-316040001, 10 mm across, 2 mm thick) or the LEADER LCM0834A1195F (LCSC C2759983, 8 mm across, 3.4 mm thick). Do not take a brushless (BLDC) motor, which is poorly suited to pulse width modulation (PWM) control.
- Before generating the gerbers from KiCad, fill the ground zones (`B` key in the PCB editor). The DRC check does not do it.
- The manufacturing outputs were produced with `kicad-cli`; the rotations of positions.csv follow the rules of the Fabrication Toolkit plugin, completed by the `FT Rotation Offset` and `FT Position Offset` fields of J1, J2, MK1, U2, U4, U6 and U8 (checked in the JLCPCB preview). Regenerate gerbers and positions together, as the plugin uses the auxiliary origin of the board.

## Software: [software/](software/)

Firmware for the XIAO: Bluetooth HID mouse, vibration (12 patterns), WAV playback, LED, microphone and a “listener” which maps each event to sounds and vibrations stored on the SD card. Details, SD card layout, pairing and sleep: [software/README.md](software/README.md).

PlatformIO is installed with `uv tool install platformio`.

```bash
cd software
pio run -t upload      # build and flash
pio run -t clean       # remove build files
```

Pins are defined in [software/src/config.h](software/src/config.h); any change to the schematic (net, expander pin) must be reported there.

## Status

- **Hardware**: schematic without ERC errors, PCB routed with no missing connection nor clearance violation (the DRC only reports silkscreen warnings and incomplete thermal reliefs on D2 and U3). Nothing has been manufactured yet.
- **Software**: it compiles, but **has never run on the board**. To check at first boot: PMW3360 firmware blob (not provided), SD card selection through the expander, motor start threshold, sound trigger threshold, middle button.


## Licence

- Software, documentation and sample files: [MIT](LICENSE).
- Hardware design (in [hardware/](hardware/)): [CERN-OHL-P-2.0](hardware/LICENSE).

Copyright © 2026 Sébastien Mazzon. Third-party symbols, footprints and 3D models (in `hardware/lib/`) remain under the licences of their authors. The Seeed Studio XIAO symbols and footprints come from [Seeed’s KiCad library](https://github.com/Seeed-Studio/OPL_Kicad_Library), under CC BY-SA 4.0. The XIAO ESP32S3 3D model (`hardware/lib/footprints/XIAO-ESP32S3 v2.step`) is by Seeed Studio, unmodified, from the [3D model archive](https://files.seeedstudio.com/wiki/SeeedStudio-XIAO-ESP32S3/res/seeed-studio-xiao-esp32s3-3d_model.zip) linked on its wiki; no licence is stated for it, and this repository’s licences do not cover it. The WS2812B-2020 model (`LED_WS2812_2020.step`) comes unmodified from [marbastlib](https://github.com/ebastler/marbastlib) by ebastler, under CERN-OHL-P-2.0. The `squeak_*.step` models (D2F-01, 95C06B2 and PMW3360 with its lens) are simplified models drawn from the manufacturers’ datasheet dimensions by [make_models.py](hardware/lib/make_models.py); they are part of the hardware design. The regulator uses the SOT-23-5 model shipped with KiCad.
