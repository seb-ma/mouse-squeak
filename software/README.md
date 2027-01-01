# Squeak firmware

Firmware of the board’s XIAO ESP32-S3 (KiCad project in [../hardware/](../hardware/)): a Bluetooth mouse that makes noises and vibrates. Pins come from the schematic; the code compiles (PlatformIO, Arduino-ESP32 4.0), but **it has never run on the board**.

## Build and flash

PlatformIO is installed with `uv tool install platformio`.

```bash
pio run                 # build
pio run -t clean        # remove build files
pio run -t upload       # flash (XIAO plugged in USB, BOOT button if needed)
pio device monitor      # serial traces (SQUEAK_DEBUG=1 in platformio.ini)
```

Usual settings (CPI, axis inversion, volume, sleep…) are changed without rebuilding, in `squeak.cfg` on the SD card (see “General settings”); their default values and the pins are in [config.h](src/config.h).

## What the firmware does

| Module | Role |
|---|---|
| [input.cpp](src/input.cpp) | buttons, wheel (quadrature), movement; INTA interrupt of the expander; BLE reports at 125 Hz at most |
| [ble_mouse.cpp](src/ble_mouse.cpp) | HID mouse over Bluetooth LE, up to 3 remembered computers (see “Pairing”) |
| [pmw3360.cpp](src/pmw3360.cpp) | optical sensor, burst read |
| [expander.cpp](src/expander.cpp) | MCP23S17: inputs, amplifier (ACT_AMP), wheel IR LED (LD_VDD), microphone gain, CS selection |
| [sdcard.cpp](src/sdcard.cpp) | microSD (SdFat) whose CS goes through the expander |
| [audio.cpp](src/audio.cpp) | WAV playback (16-bit PCM, mono or stereo) to the MAX98357A; the amplifier is only powered while playing |
| [vibration.cpp](src/vibration.cpp) | 12 built-in patterns: `tap`, `double`, `triple`, `long`, `soft`, `ramp_up`, `ramp_down`, `heartbeat`, `buzz`, `sos`, `wave`, `alarm` |
| [mic.cpp](src/mic.cpp) | MAX9814 microphone: peak-to-peak amplitude over 10 ms windows (continuous ADC) |
| [led.cpp](src/led.cpp) | WS2812B on for 5 s at boot, then off; flash per action; pairing blink |
| [reactions.cpp](src/reactions.cpp) | the “listener”: action → sound and/or vibration |

## Pairing (SYNCHRO button)

- **Short press**: `button_sync` action (sound, vibration).
- **1.5 s press**: opens the pairing window for **1 minute** (blinking blue LED). During this time, a new computer can pair; after a successful pairing (green LED for 1 s), the window closes. The computer currently connected stays so in the meantime; the new one takes its place as soon as it connects. The mouse shows up as “Squeak Mouse”.
- **Outside the window**: an unknown computer trying to pair is rejected (the created key is destroyed and the link cut). Remembered computers reconnect freely, with no press.
- **Several computers**: **3** are remembered. If the memory is full when the window opens, the oldest is forgotten. Only one computer is connected at a time and, outside the pairing window, the others cannot take its place: to move from one to another, disable Bluetooth on the one you leave. Do the same to pair again a remembered computer while another one is connected.
- **Link without pairing**: a device which connects without pairing is disconnected after 10 s (30 s during the window), so that it does not block the mouse.
- **8 s press**: forgets all computers (red LED for 1 s). On the computer side, remove the mouse from the Bluetooth settings too, otherwise it keeps a stale key.

## General settings: `squeak.cfg`

Optional file at the root of the SD card, read at boot: one `key=value` line per setting, `#` for a comment. A missing, unknown or out of range key keeps the value of [config.h](src/config.h). A line has 95 characters at most (the rest is ignored). An [example](sdcard_example/squeak.cfg) is provided; it sets `cpu_mhz=80`, everything else is commented out.

| Key | Role | Values | Default |
|---|---|---|---|
| `cpu_mhz` | ESP32 frequency; lower draws less (sound gain and smoothness to check on the board) | 80, 160, 240 | 240 |
| `sleep_s` | seconds of inactivity before sleep, 0 = never | 0 to 86400 | 60 |
| `cpi` | sensor sensitivity | 100 to 12000 | 1600 |
| `invert_x`, `invert_y`, `swap_xy` | direction and orientation of the sensor | 0, 1 | 0 |
| `wheel_invert` | wheel direction | 0, 1 | 0 |
| `wheel_steps_per_notch` | quadrature steps per notch | 1 to 8 | 2 |
| `led_brightness` | LED brightness | 0 to 255 | 40 |
| `led_boot_ms` | how long the LED stays on at boot | 0 to 60000 | 5000 |
| `mic` | sound trigger | 0, 1 | 1 |
| `sound_threshold` | level triggering the `sound` action | 1 to 4095 | 1500 |
| `volume` | default volume | 0 to 100 | 70 |
| `vib_min_duty` | minimum power for the motor to start | 0 to 255 | 90 |
| `vib_pwm_hz` | motor control frequency | 200 to 20000 | 2000 |
| `fallback_vib` | built-in vibration if the directory of an action is empty | 0, 1 | 1 |
| `self_noise_quiet_ms` | microphone ignored after the end of a sound or vibration | 0 to 10000 | 700 |
| `hid_report_ms` | minimum interval between two Bluetooth reports | 1 to 100 | 8 |
| `debounce_ms` | button debounce | 1 to 100 | 10 |
| `pairing_hold_ms` | SYNCHRO press to pair | 500 to 5000 | 1500 |
| `pairing_window_s` | duration of the pairing window, in seconds | 10 to 600 | 60 |
| `erase_bonds_hold_ms` | SYNCHRO press to forget everything | 6000 to 30000 | 8000 |
| `probability` | chance that an action reacts, in percent (not `boot`, `connected`, `disconnected`) | 0 to 100 | 100 |
| `probability.<action>` | same for one action, e.g. `probability.click_left` | 0 to 100 | `probability` |

The `volume` and `threshold` of an `action.cfg` take precedence over these values: `sound_threshold` only has an effect if `/actions/sound/action.cfg` has no `threshold`. Thresholds, delays and windows specific to an action (including quick gestures) are set in its `action.cfg`. Pins stay in config.h: they come from the schematic.

### How often an action reacts

Two optional settings, independent of each other:

- **Whether it reacts**: `probability`, from the most specific to the most general: `probability=` in the `action.cfg` of the action, else `probability.<action>=` in `squeak.cfg`, else `probability=` in `squeak.cfg`, else 100. The general value leaves `boot`, `connected` and `disconnected` alone. When the draw fails, there is no sound, vibration nor LED, but `cooldown_ms` applies; a quick gesture which fails lets the simple actions play.
- **Which file it plays**: a weight in the file name, just before the extension. With `squeak@6.wav`, `meow@3.wav` and `roar.wav`, out of 10 reactions on average 6 play the squeak, 3 the meow and 1 the roar. A file without `@` weighs 1, `@0` disables it, and the same goes for `.vib` files. Sound and vibration are drawn separately. A name has 39 characters at most.

```ini
# squeak.cfg
probability=50
probability.click_left=30
probability.mouse_move=10
```

## The listener: one directory per action

Copy the content of [sdcard_example/](sdcard_example/) to the root of the SD card (FAT32 or exFAT). Each action has its directory `/actions/<action>/`:

| Action | Trigger |
|---|---|
| `boot` | startup |
| `connected`, `disconnected` | Bluetooth connection and disconnection |
| `mouse_move` | cumulated movement beyond a threshold (1,500 counts by default), at most once every 1.5 s |
| `click_left`, `click_right`, `click_middle` | button press |
| `scroll_up`, `scroll_down` | one wheel notch |
| `button_sync` | short press on SYNCHRO |
| `mouse_fast` | very fast movement: 3,000 counts in less than 100 ms (about 0.5 m/s at 1,600 CPI) |
| `scroll_fast` | fast scrolling: 6 notches in less than 500 ms |
| `click_fast` | quick clicks: 3 clicks in less than 800 ms, any button |
| `sound` | loud noise caught by the microphone (amplitude ≥ 1,500 out of 4,095, `threshold` in `action.cfg`), at most once every 2 s; the microphone ignores the sounds and vibrations of the mouse, and the 0.7 s after they end |

In each directory:

- `*.wav`: possible sounds, one is picked at random (see the weights above) each time the action reacts. 16-bit PCM, mono or stereo, at **8, 16, 32, 44.1 or 48 kHz**: the MAX98357A amplifier accepts neither 11.025, 12, 22.05 nor 24 kHz, and a file at another rate stays silent. Mono 16 kHz is advised (the SPI bus is shared with the sensor and the expander).
- `*.vib`: possible vibrations, one is picked at random. The file holds either the name of a built-in pattern (`heartbeat`), or `power duration_ms` lines (power from 0 to 255); `#` starts a comment. A `repeat=N` line (1 to 100, default 1) repeats the pattern N times, whether it is described by lines or by a built-in name; the total duration is that of the pattern times N, and the microphone ignores all of it. A step lasts 5,000 ms at most, a pattern described by lines has 48 steps at most (the following ones are ignored, the `repeat=` line is still read), and only the first kilobyte of the file is read.

  Examples: three 80 ms shakes separated by 60 ms, or the built-in alarm played twice.

  ```
  # three_shakes.vib
  repeat=3
  200 80
  0 60
  ```

  ```
  # double_alarm.vib
  alarm
  repeat=2
  ```
- `action.cfg` (optional): `cooldown_ms=300`, `threshold=4000` (`mouse_move` and quick gestures), `window_ms=500` (quick gestures: the threshold must be reached within this delay), `volume=0..100`, `probability=0..100`, `led=RRGGBB:duration_ms` (no effect during the pairing blink). An unreadable or out of range value (1 to 65535 for `threshold` and `window_ms`, 0 to 65535 for durations) is ignored; only the first 511 bytes of the file are read.

The three quick gestures come on top of the simple actions (the click or notch plays first) and take over them: while a gesture plays its sound or vibration, simple actions are ignored. With no file in their directory, they change nothing.

A sound and a vibration start together when the directory holds both. An empty or missing directory stays silent, except for a built-in fallback vibration for clicks, SYNCHRO, connection, disconnection and startup (`fallback_vib`). Without SD card, startup beeps. To read the card again after a change, restart the mouse.

## Things to know

- **PMW3360 firmware blob**: the SROM file is not redistributed here. To load it, create `src/srom_3360.h` with `const uint8_t SROM_3360[] = {…};` (file from the QMK or Ploopy repository). Without it, the sensor works but in degraded mode.
- **SD card and CS**: the CS is `NAND(CS_SDCARD, NCS_EXPANDER)`. Any read of the expander deselects the card and the sensor; a lock ([bus.h](src/bus.h)) makes each session atomic. The card CS therefore stays low during a whole access, which most cards accept; check it on yours.
- **Sleep**: after 60 s without click, movement nor wheel (`sleep_s`, 0 to disable), Bluetooth is turned off and the ESP32 goes to light sleep; INTA (click or movement) wakes it up; the wheel does not, its IR LED being off. Bluetooth is restarted on wake-up: the computer reconnects on its own in about one second, **so the click which wakes the mouse is lost on the computer side** (but it still triggers sound and vibration). The microphone does not listen while asleep. Deep sleep is impossible: INTA is on GPIO44, which is not an RTC pin. USB serial is cut during sleep (set `sleep_s=0` to debug).
- **Power consumption**: while asleep, the MAX9814 is shut down by the expander (SHDN); the PMW3360 in rest mode remains (32 µA at the deepest level according to its datasheet, versus 16 to 37 mA when running) as well as the WS2812B LED. The actual value is to be measured.
- **Battery level**: the board does not measure the battery voltage, so the computer always shows 100 %.
- **Microphone**: 50 dB gain and fast release (1:500), set in [main.cpp](src/main.cpp); the `SOUND_THRESHOLD` threshold is to be tuned by ear with the real mouse.
- **Motor**: below `VIB_MIN_DUTY` (90/255) the motor does not start; the value is to be tuned with the real motor.
- **Middle button**: the board reads SW5 (clickable wheel), to check with the Logitech mouse.
