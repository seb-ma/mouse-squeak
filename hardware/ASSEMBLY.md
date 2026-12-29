# Assembling Squeak

Order of assembly of a board, with a test after each step: a fault is then found as soon as it appears. The sensor, the most expensive part and the hardest to desolder, is soldered last.

“Top” is the side holding the buttons and the XIAO, “bottom” the one holding the microSD card and switch SW2.

The software has never run on the board yet: a failing test may come from the assembly as well as from the program.

## Before starting

**Tools and supplies**: fine tip soldering iron, solder, flux, desoldering braid, multimeter, flush cutters, thin wire, Kapton tape (optional), USB-C data cable, microSD card.

**MicroSD card**: format it in FAT32 or exFAT, then copy the content of [sdcard_example/](../software/sdcard_example/) to its root. In `squeak.cfg`, add `sleep_s=0` during tests: sleep mode cuts the USB serial link.

**Serial traces**: they are already enabled (`SQUEAK_DEBUG=1`). From `software/`:

```bash
pio run -t upload
pio device monitor
```

## 0. Incoming inspection

1. Compare each side with the JLCPCB preview: parts present, orientation of the integrated circuits, no solder bridges.
2. Break off the two tooling rails by bending them along the groove.
3. With a multimeter, on the bare board: **no short circuit** between TP4 (3.3 V) and the TP5 pad connected to ground (the one which is not square).

## 1. XIAO alone, then soldered

1. **Before soldering it**, plug the XIAO in and flash it: this validates the module and the cable.
2. Solder two short wires to the **BAT+** and **BAT−** pads, on the back of the XIAO.
3. Check that no other back pad can touch the board (use Kapton if needed).
4. Pass the wires through the window of the board, then solder the XIAO on top, USB port towards the rear.
5. On the back of the board, solder the **BAT+ wire to TP1 (B+)** and the **BAT− wire to TP2 (B−)**.

**Test**, without battery, powered by USB:

- LED D1 lights up for about 5 s;
- the traces show the processor frequency and the actions read from the SD card;
- “PMW3360 sensor not detected: no movement” is expected at this stage;
- pressing SYNCHRO (SW1) for 1.5 s opens pairing (blue LED): pair “Squeak Mouse”;
- the three clicks (SW3, SW4, SW5) act on the computer.

If the SD card is not read, start with the trace beginning with `SD:`.

## 2. Speaker

Cut the PicoBlade cable in two, solder the speaker wires to one half (insulate the splices), then plug it into **J2**.

**Test**: clicks and connection play their sounds. A silent file often has a sample rate the amplifier refuses (see the [software README](../software/README.md)).

## 3. Vibration motor

**Red wire on TP4 (BUZ+)**, the other on **TP3 (BUZ−)**.

Stick the motor just behind these pads, on the left side of the board, left of the middle button (red circle on the [template](templates/squeak_template.pdf)): no part is under it, and its wires stay short. Use double-sided foam tape, which also insulates its metal case from the board.

**Test**: a click makes it vibrate. If the motor does not start on weak vibrations, raise `vib_min_duty` in `squeak.cfg`.

## 4. LED and receiver of the wheel (D2 and DPT1)

They are salvaged from the Logitech mouse. **Before desoldering them, take a picture of their orientation and height.**

- D2: the square pad is the cathode.
- DPT1: three pins, collector in the middle.

Try the board and the wheel in the shell before soldering: the new board sits lower, so these two parts must **stand a bit higher** than on the old one. Tack only one pin of each first.

**Test**: the wheel scrolls both ways. If it is reversed, set `wheel_invert=1`; if a notch counts twice or one out of two, adjust `wheel_steps_per_notch`.

## 5. PMW3360 sensor and lens

1. Remove the film protecting the sensor opening, without touching the opening, and keep the area clean.
2. Put the sensor **on top**, pin 1 facing its mark. It must sit flat against the board.
3. Solder two opposite pins, check the seating, then solder the others without overheating.
4. Trim the pins flush on the back, so the lens can sit properly.
5. Fit the LM19-LSI lens **under the board**.

**Test**: the “not detected” trace is gone and the pointer moves. The lens must be 2.4 mm from the surface: test with the board on shims, or in the shell. Fix the direction with `invert_x`, `invert_y` or `swap_xy`.

Without the firmware blob (`src/srom_3360.h`, not provided), the sensor works in degraded mode: see the [software README](../software/README.md).

## 6. Battery

1. **Check the polarity with a multimeter**: the battery “+” must reach the “+” marked near J1. Otherwise, swap the wires in the connector. A reversed battery can destroy the XIAO.
2. SW2 **OFF**, plug into J1.
3. Switch SW2 to **ON/CHG**.

**Test**: the mouse boots without USB. Plug USB back, SW2 ON, to charge (XIAO indicator).

Never leave the first charge unattended, and do not pierce or crush the battery while mounting it.

## 7. Fitting in the shell

To do after the bench tests:

- shave the board supports by about **1.2 mm**;
- clear a seat of about **21 × 19 mm** for the lens;
- shave about **3 mm** of plastic at the rear, keeping the USB port accessible;
- do not encroach on the boss of the top cover near J1;
- glue the speaker in the hollow of the bottom shell, near the rear, and drill a few holes in front of its membrane;
- check the travel of the three clicks and of the wheel before closing.

Finally, set `sleep_s` back to the wanted value and tune the microphone `sound_threshold` in use.
