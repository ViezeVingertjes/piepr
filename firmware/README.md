# Piepr firmware

Reads the smart meter's P1 port, checks each telegram's CRC16 and serves valid
telegrams raw on **TCP port 8088** (up to 5 readers; a 6th replaces the one connected longest). mDNS name:
**`piepr.local`** (`_dsmr._tcp`). A status page at `http://piepr.local` shows what it
reads. WiFi is set up from a phone (setup portal).

- Stack: ESP-IDF 6.1.1 via PlatformIO (`espressif32 @ 8.0.0`), C. Only extra
  dependency: Espressif's `mdns` component.
- Meters: DSMR 4.x and 5.x, and Belgian e-MUCS P1; see the [meters table](../README.md#meters).
- Boards: see [Boards](#boards).
- Hardware: see the [build guide](../hardware/README.md).

## Flash a release (nothing to install)
Open [piepr.nl/en/install](https://piepr.nl/en/install/) in Chrome or Edge on a
computer, plug in the board with a USB cable that carries data, click **Install Piepr**
and pick the board's port. Not listed? Hold BOOT while plugging it in.

By hand: download your board's file from the
[latest release](https://github.com/ViezeVingertjes/piepr/releases/latest) and write it
at address `0x0`, for example with
`esptool --chip esp32c3 write-flash 0x0 piepr-supermini-<version>.bin` or
`esptool --chip esp32s3 write-flash 0x0 piepr-xiao-s3-<version>.bin`.

The release uses setup password **piepr1234**; for your own, build it yourself.
Flashing a release also clears the saved WiFi network: set it up again from your phone.

## Build it yourself
Needs [PlatformIO](https://platformio.org/install) (CLI or VS Code). The first build
downloads the toolchain.
```bash
cd firmware
cp secrets.ini.example secrets.ini   # set setup_pass (never committed)
pio run -e supermini -t upload       # build + flash over USB (or -e xiao-s3)
pio device monitor                   # log
nc piepr.local 8088                  # a telegram every 10 s (DSMR 4) / 1 s (DSMR 5)
```
Then set up WiFi from your phone (below).

Reading it: any DSMR software that connects over TCP, at host `piepr.local`,
port `8088`. Home Assistant: Settings → Devices & services → Add integration →
*DSMR Smart Meter* → *Network*; DSMR version 4 or 5, usually printed
on the front of the meter; 5B in Belgium. If `.local` doesn't resolve, use the IP of
`piepr` from your router's device list (or the log line `net: connected, ip=…`).

## WiFi setup (phone)
With no network configured, the device starts in setup mode and stays there until
you save one. To change the network later: **hold BOOT until the LED double-blinks**
(about 5 s; not RST, and not during power-up).

1. Join **`Piepr-Setup`** with **piepr1234** (release firmware) or your own `setup_pass`. The page opens
   by itself (or browse to `http://192.168.4.1`, Piepr's own address on that hotspot).
2. Pick your network from the list (the strongest usable ones, after a scan of about
   10 s; ↻ scans again). 2.4 GHz only. Use *Other network…* for hidden or weak ones.
3. Enter the password (shown while typing; skipped for open networks).
4. Save. The device restarts and joins.

The page is in Dutch on a phone set to Dutch and in English otherwise; the links at the
top switch between the two. It works
offline (gzipped in flash, about 6 KB per language). Name 1–32 bytes, password
empty or 8–63 bytes; checked on the page and again on the device. Without
JavaScript, or on old browsers, it falls back to a plain form.

To leave without saving (only when a network was saved before): press RST, or wait
10 minutes without page activity.

Android: if the page doesn't open on a phone that joined the hotspot before,
*forget* `Piepr-Setup` once and join again.

## Status page
`http://piepr.local` (port 80, normal mode only: during WiFi setup the setup page is
there) shows the power right now, per phase where the meter sends it, the meter
readings and gas, and how Piepr is doing: when the last telegram came, how many arrived
and how many were rejected as damaged, readers, WiFi signal, uptime and firmware
version. There is no headline that says whether things are fine: a last telegram longer
than 30 seconds ago and a telegram rejected in the last 30 seconds turn red, and values
that are old are dimmed. It follows the browser's language like the setup page, refreshes
every 2 seconds and changes nothing on the device. It needs no sign-in: it shows what
port 8088 already gives anyone on the network.

The same facts as JSON, for a script or a dashboard:
```bash
curl http://piepr.local/api/status
```
```json
{"firmware":"1.4.0","board":"ESP32-C3 SuperMini","uptime_s":86400,
 "wifi":{"rssi":-61},
 "readers":{"connected":2,"max":5},
 "telegrams":{"ok":86000,"crc_errors":2,"overflows":0,"uart_errors":0,
              "last_ok_ms":640,"last_rejected_ms":3600000},
 "meter":{"name":"ISK5\\2M550T-1013","dsmr_version":50,"time":"2026-11-28T15:33:42+01:00",
  "tariff":2,"delivered_t1_wh":4821377,"delivered_t2_wh":3907142,
  "returned_t1_wh":0,"returned_t2_wh":0,"power_delivered_w":412,"power_returned_w":0,
  "phases":[{"delivered_w":301,"returned_w":0,"voltage_dv":2314,"current_ma":1000},
            {"delivered_w":68,"returned_w":0,"voltage_dv":2298,"current_ma":0},
            {"delivered_w":43,"returned_w":0,"voltage_dv":2331,"current_ma":0}],
  "gas_l":2218934,"gas_time":"2026-11-28T15:30:00+01:00"}}
```
Whole numbers in the smallest unit: Wh, W, tenths of a volt (`_dv`), mA, litres. The
counts are since start-up; `last_ok_ms` is how long ago the last valid telegram
arrived and `last_rejected_ms` how long ago one failed its checksum or was too long. A
value that isn't known is left out: `rssi` without WiFi, `last_ok_ms` and everything in
`meter` until a telegram arrived, `last_rejected_ms` while none was rejected, and
whatever the meter doesn't send. The objects themselves, and three `phases`, are always
there.

## Automatic recovery
When the saved network can't be used, the setup hotspot comes back and the page says why:

| Situation | When | Page says |
|---|---|---|
| Never connected since start-up | after 5 min | *Couldn't connect to "X"* |
| Password rejected 3× in a row | right away | *"X" rejected the password* |
| Connected before, then lost | keeps retrying; restarts after 15 min offline, then the rules above apply | |

After recovery the hotspot stays up 5 minutes after the last page activity, then the
device retries the saved network. A temporary outage needs no action.

## Project layout
| Path | Contents |
|---|---|
| `src/main.c` | Start-up (normal or setup boot); supervisor (heartbeat, restarts) |
| `src/config.h` | Tunables: hostname, port, limits, timings (recovery thresholds: `lib/runcore/include/recovery.h`) |
| `src/board.h`, `src/boards/` | The board being built (from its env in `platformio.ini`): pins, LED, setup button |
| `src/meter/p1_reader.c` | UART on the board's P1 pin (inverted) → framer → broadcast, then the values for the status page; per-minute stats |
| `src/net/tcp_server.c` | TCP server: client slots (oldest evicted when full), non-blocking sends |
| `src/net/wifi.c` | Station with back-off and recovery counters; setup hotspot; scans |
| `src/net/wifi_credentials.c` | The saved network (NVS, written by the setup portal) |
| `src/ui/setup_button.c` | BOOT long-press, polled from the LED tick (nothing on a board without a button) |
| `src/setup/setup_portal.c` | Setup request/restart; setup boot: hotspot, web form, captive DNS, timeout |
| `src/web/status_page.c` | Normal mode: web server with the status page and `/api/status` |
| `src/web/web.c` | What both web servers share: the built pages, the language choice, sending |
| `src/net/mdns_announce.c` | mDNS hostname + service |
| `src/ui/status_led.c` | LED patterns; 125 ms tick also polls the button |
| `web/` | The pages, in the look of piepr.nl, written once in English: text marked `[[like this]]` is translated with `nl.json`; the head, stylesheets, pulse line and script helpers they share live in `parts/`. Built into the firmware in English and Dutch, minified (comments and spare whitespace out) and gzipped |
| `lib/p1core/` | Plain C, the meter: `crc16`, `p1_framer`, `p1_ident` (the meter's type name, for the log), `p1_parse` (the values in a telegram: readings, power, voltage, current, gas), `p1_status` (what the reader knows at one moment) |
| `lib/textcore/` | Plain C, text: `json_escape`, `json_writer` |
| `lib/setupcore/` | Plain C, WiFi setup: `wifi_form`, `captive_dns`, `channel_pick`, `setup_state` (network list, page JSON) |
| `lib/webcore/` | Plain C, what the pages need: `lang_pick`, `status_json` (the status page's JSON) |
| `lib/runcore/` | Plain C, the rules of normal running: `recovery` |
| `test/` | Unity tests, a folder per library and in it one per module (`pio test -e native`) |
| `fuzz/` | libFuzzer harnesses: `fuzz/run.sh <target> [seconds]` |
| `scripts/` | `build/`: the steps of every build, `gen_secrets.py`, `gen_version.py`, `gen_web.py` (with `web_pages.py` and `web_minify.py`), their helpers `gen_common.py` and `native_sanitizers.py`, and the tests in `tests/`. `dev/format.sh` formats the C code. `release/release_image.sh` makes the release files |
| `sdkconfig.defaults` | ESP-IDF options for every board (explained in the file) |
| `dependencies.lock.<chip>` | Pinned component versions, one file per chip (`esp32c3`, `esp32s3`) |
| `partitions.csv` | Flash layout, the same on every board: two firmware slots and the settings |

Conventions: module name as function prefix (`tcp_server_*`), file-static state `s_`,
constants `UPPER_CASE`. Format with `scripts/dev/format.sh`.

## Configuration
- `secrets.ini` (from `secrets.ini.example`):
  - `setup_pass`: hotspot password, 8–63 bytes (the build fails otherwise).
  - Value = everything after the first `=`, trimmed; spaces, quotes, `\`, `;`, `#` are fine.
- App settings: `src/config.h`; pins: `src/boards/<board>.h`.
- ESP-IDF options: `sdkconfig.defaults`. After changing it or the ESP-IDF version, for
  each board: `rm -rf .pio/build/<board> sdkconfig.<board>`.
- Compiler warnings in `src/` are errors.

## Boards
| Env (`-e`) | Board | Chip | P1 data | LED | Setup button |
|---|---|---|---|---|---|
| `supermini` | ESP32-C3 SuperMini | ESP32-C3 | GPIO4 (pad 4) | GPIO8 | BOOT (GPIO9) |
| `xiao-s3` | Seeed Studio XIAO ESP32-S3 | ESP32-S3 | GPIO9 (D10) | GPIO21 | BOOT (GPIO0) |

`pio run` builds every board. The release has `piepr-<board>-<version>.bin` per board,
and a `manifest.json` listing each board's chip and image: the installer at piepr.nl
picks the image by the chip it finds. Every board has the same flash layout.

Adding a board:
1. `src/boards/<board>.h` (the env name, `-` written as `_`) with the settings listed
   in `src/board.h`. It checks the chip (`CONFIG_IDF_TARGET_*`). Leave
   `BOARD_SETUP_BUTTON_GPIO` out if there is no button: WiFi setup then comes back only
   through [recovery](#automatic-recovery). Keep P1 off strapping pins and USB pins.
2. A line for it in `src/board.h`.
3. `[env:<board>]` in `platformio.ini` (`extends = esp32`, its `board`, and
   `build_flags = -DPIEPR_BOARD_<BOARD>`), added to `default_envs` so that CI builds it
   and the release includes it.
4. A new chip also gets a `dependencies.lock.<chip>`: the first build writes it; commit
   it. A second board with a chip that is already supported needs a board choice in
   the piepr.nl installer first, which tells boards apart by chip.
5. Its row in the table above, and its pads in the [build guide](../hardware/README.md).

## LED
| LED | Meaning |
|---|---|
| even blink (2 Hz) | no WiFi / no IP |
| double blink (once a second) | setup mode |
| on | connected |
| brief flicker | valid telegram |

## Testing
- `pio test -e native` (Linux/macOS, gcc or clang): unit tests for all pure-C
  modules, with AddressSanitizer and UndefinedBehaviorSanitizer.
- `fuzz/run.sh <target> [seconds]` (needs clang); the targets are the `fuzz/fuzz_*.c` files.
- `python3 -m unittest discover -s scripts/build`: tests of the build steps.

## Security
- The TCP stream is **plain text without authentication** on your LAN, by design.
  The status page shows the same readings, also without a sign-in, and can't change
  anything.
- WiFi and setup passwords are in flash; physical USB access can read them.
- The setup hotspot (WPA2) only exists in setup mode.

## Troubleshooting
The log lines are explained in the [log reference](docs/log-reference.md).

| Symptom | Check |
|---|---|
| `ok 0`, uart errors 0 | pin 2 (Data Request) at 5 V? cable seated? |
| `crc` / `uart errors` high | 2.2 kΩ pull-up to 3V3; data wire on the P1 pin ([Boards](#boards)) |
| LED keeps blinking evenly | WiFi details; weak signal (RSSI). Setup appears after 5 min |
| Network missing from the setup list | 5 GHz only, weak signal, hidden SSID (use *Other network…*), or a non-UTF-8 name (rename it) |
| Setup page doesn't open | forget `Piepr-Setup` on the phone and rejoin, or browse to `http://192.168.4.1` |
| Build fails: `setup_pass … must be 8-63 bytes` | set `setup_pass` in `secrets.ini` |
| No values in your software | does `http://piepr.local` show a last telegram of seconds ago? Then: right DSMR version, port 8088; does `nc piepr.local 8088` work? |
| Status page doesn't open | only in normal mode (light on, not blinking); try the IP address instead of `piepr.local` |
| Build fails after an ESP-IDF / `sdkconfig.defaults` change | clean build (see Configuration) |

## More
- [Log reference](docs/log-reference.md): every log line and what it means
- [How Piepr stays up](docs/internals.md): the rules the firmware keeps to
- [Testing without a meter](docs/simulator.md): a pretend meter, to set up your software first
- [Security](../SECURITY.md): what is protected and what is not
