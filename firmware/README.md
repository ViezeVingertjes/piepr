# Piepr firmware

Reads the smart meter's P1 port, checks each telegram's CRC16 and serves valid
telegrams raw on **TCP port 8088** (up to 5 readers; a 6th replaces the one connected longest). mDNS name:
**`piepr.local`** (`_dsmr._tcp`). A status page at `http://piepr.local` shows what it
reads. WiFi is set up from a phone (setup portal).

This guide is for building and changing the firmware; using a Piepr is in the
[main README](../README.md).

- Stack: ESP-IDF 6.1.1 via PlatformIO (`espressif32 @ 8.0.0`), C. Only extra
  dependency: Espressif's `mdns` component.
- Meters: DSMR 4.x and 5.x, and Belgian e-MUCS P1; see the [meters table](../README.md#meters).
- Boards: see [Boards](#boards).
- Hardware: see the [build guide](../hardware/README.md).

## Where is what
| Path | Contents |
|---|---|
| `src/main.c` | Start-up (normal or setup boot) and the wiring between the modules: who gets each telegram, the 125 ms UI tick for the light and the button; the supervisor's loop (heartbeat, recovery, restarts) |
| `src/config.h` | Tunables: hostname, port, limits, timings (when it gives up on a network or restarts: `recovery.h` and `supervisor.h` in `lib/runcore/include/`) |
| `src/board.h`, `src/boards/` | The board being built (from its env in `platformio.ini`): pins, LED, setup button |
| `src/meter/p1_reader.c` | UART on the board's P1 pin (inverted) → framer → the sinks `main.c` gives it (the telegram port, the light), then `meter_status`; per-minute stats in the log |
| `src/meter/meter_status.c` | What is known about the meter: the counts and the values of the last telegram, for the status page |
| `src/meter/history.c` | The usage history on the device: `histcore`'s rings on the flash partition `store`, the minutes of the last hour in memory, and reading them back for `/api/history` |
| `src/net/station.c` | WiFi as a station: the connection to the saved network, with back-off and the counters recovery reads |
| `src/net/saved_network.c` | The saved network (NVS, written by the setup portal) |
| `src/net/tcp_server.c` | TCP server: the sockets around `client_table` (the oldest client makes room when full), non-blocking sends |
| `src/net/mdns_announce.c` | mDNS hostname + service |
| `src/net/hotspot.c` | The setup hotspot, on the quietest channel |
| `src/net/network_scan.c` | Scans: the survey behind the setup page's list, and the quietest channel |
| `src/net/wifi_driver.c` | Brings up the network stack and the WiFi driver, for the station or the hotspot |
| `src/setup/setup_portal.c` | The setup boot: hotspot, the setup page and its requests, the timeout |
| `src/setup/setup_request.c` | A request for setup (button, recovery), carried across the restart into the setup boot |
| `src/setup/captive.c` | What makes a phone open the page by itself: the hotspot's DHCP options and a DNS that answers every name |
| `src/web/status_page.c` | Normal mode: web server with the status page, `/api/status` ([status API](docs/status-api.md)) and `/api/history` ([history API](docs/history-api.md)) |
| `src/web/web.c` | What both web servers share: the built pages, the language choice, sending |
| `src/ui/status_led.c` | The light: an even blink (2 Hz) without WiFi, a double blink a second in setup mode, on when connected, a short flicker per valid telegram |
| `src/ui/setup_button.c` | BOOT long-press, looked at on every UI tick (nothing on a board without a button) |
| `src/gen/` | Written by the build, not kept in git: the setup password, the version, the pages as C arrays |
| `web/` | The pages, in the look of piepr.nl, written once in English. `pages/<name>/` is a page: its `.html` in sections, its `.css` and its scripts. `shared/` is what pages have in common: `layout.html` (what every page is), `html/`, `css/`, `js/` and `svg/`. `lang/nl.json` has the Dutch for every sentence marked `[[like this]]`. Limits, the port and names come from the firmware's headers (`[[@TCP_PORT]]`), never typed twice. `test/` tests the scripts that work things out (`node --test`). Built into the firmware in English and Dutch, each page one file, minified (comments and spare whitespace out) and gzipped; the rules are at the top of `scripts/build/web_pages.py` |
| `lib/p1core/` | Plain C, the meter: `crc16`, `p1_framer`, `p1_ident` (the meter's type name, for the log), `p1_parse` (the values in a telegram: readings, power, voltage, current, gas), `p1_status` (what the reader knows at one moment) |
| `lib/histcore/` | Plain C, the usage history: `hist_time` (the meter's clock in minutes), `hist_record` (a reading of the counters in 32 bytes), `hist_ring` (records in flash sectors that survive a power cut at any moment), `hist_budget` (how often the flash may be written), `hist_day` (a day's standby and peak), `hist_minutes` (the last hour) and `hist_keeper` (the rules: which telegram becomes a record) |
| `lib/textcore/` | Plain C, text: `ascii.h` (digits, letters, hex), `utf8`, `json_escape`, `json_writer` |
| `lib/setupcore/` | Plain C, WiFi setup: `wifi_credentials.h` (a network's name and password, and WiFi's limits on them), `wifi_form`, `captive_dns`, `channel_pick`, `setup_reason` (why setup started), `setup_networks` (the list of nearby networks), `setup_survey` (a few scans averaged), `setup_json` (the setup page's JSON) |
| `lib/webcore/` | Plain C, what the pages need: `lang_pick`, `status_json` (the status page's JSON), `history_json` (the history's), `host_check` (was a request meant for this device) |
| `lib/runcore/` | Plain C, the rules of normal running: `recovery` (when to offer WiFi setup again), `supervisor` (when to restart), `client_table` (who has a place on the telegram port) |
| `test/` | Unity tests, a folder per library and in it one per module (`pio test -e native`) |
| `fuzz/` | libFuzzer harnesses: `fuzz/run.sh <target> [seconds]` |
| `scripts/` | `build/`: the steps of every build, `gen_secrets.py`, `gen_version.py`, `gen_web.py` (with `web_pages.py` and `web_minify.py`), their helpers `gen_common.py` and `native_sanitizers.py`, and the tests in `tests/`. `dev/format.sh` formats the C code and `dev/lint.sh` looks for mistakes the builds don't catch. `release/release_image.sh` makes the release files |
| `sdkconfig.defaults` | ESP-IDF options for every board (explained in the file) |
| `dependencies.lock.<chip>` | Pinned component versions, one file per chip (`esp32c3`, `esp32s3`) |
| `partitions.csv` | Flash layout, the same on every board: two firmware slots, the settings and the usage history |
| `requirements-dev.txt` | The tools the checks use, with their versions (`pip install -r requirements-dev.txt`) |

Conventions: a file is named after its module, and what the module makes public starts
with that name: functions (`tcp_server_start`), types (`client_table_t`) and constants
(`SUPERVISOR_MIN_HEAP_BLOCK`). The values of a telegram, shared by all of `p1core`, are
`p1_`. File-static state is `s_`, a type ends in `_t`. In `src/` a header is included
with its folder (`"net/tcp_server.h"`), a library's by its name alone. Names stay clear
of the WiFi driver's own (`wifi_station_*`, `wifi_scan_*`). Format with
`scripts/dev/format.sh`.

## Flash a release (nothing to install)
Open [piepr.nl/en/install](https://piepr.nl/en/install/) in Chrome or Edge on a
computer, plug in the board with a USB cable that carries data, click **Install Piepr**
and pick the board's port. Not listed? Hold BOOT while plugging it in.

By hand: download your board's file from the
[latest release](https://github.com/ViezeVingertjes/piepr/releases/latest) and write it
at address `0x0`, for example with
`esptool --chip esp32c3 write-flash 0x0 piepr-supermini-<version>.bin` or
`esptool --chip esp32s3 write-flash 0x0 piepr-xiao-s3-<version>.bin`. To check that a
file was built by this repository from its tag:
`gh attestation verify piepr-supermini-<version>.bin -R ViezeVingertjes/piepr`.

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

Reading it: host `piepr.local`, port `8088`; the steps for Home Assistant are under
[Using Piepr](../README.md#using-piepr). If `.local` doesn't resolve, use the IP of
`piepr` from your router's device list (or the log line `net: connected, ip=…`).

## WiFi setup
The steps on the phone are under [Using Piepr](../README.md#using-piepr). What is behind them:

- With no network saved, the device starts in setup mode and stays there until one is
  saved. Holding BOOT for about 5 s (not RST, and not during power-up) starts it again later.
- The hotspot is `Piepr-Setup`, with **piepr1234** on release firmware or your own
  `setup_pass`. The page is at `http://192.168.4.1`, Piepr's own address on that hotspot;
  a phone opens it by itself.
- The list has the strongest usable networks, after a scan of about 10 s; ↻ scans again.
  2.4 GHz only. *Other network…* is for hidden or weak ones; an open network skips the
  password step.
- The page is in Dutch on a phone set to Dutch and in English otherwise; the links at the
  top switch between the two. It works offline (gzipped in flash, about 6 KB per language).
- Name 1–32 bytes, password empty or 8–63 bytes; checked on the page and again on the
  device. Without JavaScript, or on an old browser, the page is one plain form.
- Saving restarts the device, which then joins the network. To leave without saving (only
  when a network was saved before): press RST, or wait 10 minutes without page activity.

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

Under the band, **Usage** shows what the house used today, yesterday, this week and
this month, the standby of last night, and bars: the last hour per minute, a day per
quarter-hour (per hour on a narrow screen, and for days longer ago), a month per day,
three months back. With a gas meter the same for gas, and in a house that returns
energy what was returned next to what was used. Piepr keeps this history itself, in a
part of the flash of its own: a reading of the meter's counters every quarter-hour,
hour and day, so the split over the two tariffs is exact. That costs the flash about
a hundred erases a year of the hundred thousand it is good for. A figure the page had
to estimate, because Piepr was without power for a while, has `≈` before it and a
dimmed bar. The history stays through a firmware update and a WiFi change.

The same facts as JSON are at `/api/status`: see the [status API](docs/status-api.md).
The history is at `/api/history`: see the [history API](docs/history-api.md).

## Automatic recovery
When the saved network can't be used, the setup hotspot comes back and the page says why:

| Situation | When | Page says |
|---|---|---|
| Never connected since start-up | after 5 min | *Couldn't connect to "X"* |
| Password rejected 3× in a row | right away | *"X" rejected the password* |
| Connected before, then lost | keeps retrying; restarts after 15 min offline, then the rules above apply | |

After recovery the hotspot stays up 5 minutes after the last page activity, then the
device retries the saved network. A temporary outage needs no action.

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

## Testing
- `pio test -e native` (Linux/macOS, gcc or clang): unit tests for all pure-C
  modules, with AddressSanitizer and UndefinedBehaviorSanitizer.
- `fuzz/run.sh <target> [seconds]` (needs clang); the targets are the `fuzz/fuzz_*.c` files.
- `python3 -m unittest discover -s scripts/build`: tests of the build steps.
- `node --test "web/test/*.test.js"` (needs Node.js 22 or newer): tests of the pages' scripts.
- `python3 ../tools/p1sim/p1sim.py --tcp --start "2026-12-01 23:40" --speed 2`: a
  [pretend meter](../tools/p1sim) whose clock starts before midnight and runs twice as
  fast, to see a day of usage history end and the next begin.
- `scripts/dev/lint.sh`: strict compiler warnings for `lib/`, ruff for the Python scripts,
  shellcheck for the shell scripts.

## Security
- The TCP stream is **plain text without authentication** on your LAN, by design.
  The status page shows the same readings, also without a sign-in, and can't change
  anything. It answers only to `piepr.local`, `piepr` and its IP address, so a website
  can't read it through someone's browser.
- The usage history is as readable on your network as the stream is, and like the
  passwords it is in flash. It stays on the board through an update; before you give a
  Piepr away, erase the whole flash (`esptool erase-flash`) and install it again.
- WiFi and setup passwords are in flash; physical USB access can read them.
- The setup hotspot (WPA2) only exists in setup mode.

## Troubleshooting
The log lines are explained in the [log reference](docs/log-reference.md).

| Symptom | Check |
|---|---|
| `ok 0`, uart errors 0 | pin 2 (Data Request) at 5 V? cable seated? |
| `crc`, `cut off` or `uart errors` high | 2.2 kΩ pull-up to 3V3; data wire on the P1 pin ([Boards](#boards)) |
| LED keeps blinking evenly | WiFi details; weak signal (RSSI). Setup appears after 5 min |
| Network missing from the setup list | 5 GHz only, weak signal, hidden SSID (use *Other network…*), or a non-UTF-8 name (rename it) |
| Setup page doesn't open | forget `Piepr-Setup` on the phone and rejoin, or browse to `http://192.168.4.1` |
| Build fails: `setup_pass … must be 8-63 bytes` | set `setup_pass` in `secrets.ini` |
| No values in your software | does `http://piepr.local` show a last telegram of seconds ago? Then: right DSMR version, port 8088; does `nc piepr.local 8088` work? |
| Status page doesn't open | only in normal mode (light on, not blinking); try the IP address instead of `piepr.local` |
| `/api/status` answers `403` | ask for it at `piepr.local` or the IP address, not at a name your router made up. The page itself sends such a name on to the address, so it won't open where that address can't be reached (through a proxy, from another network) |
| Build fails after an ESP-IDF / `sdkconfig.defaults` change | clean build (see Configuration) |

## More
- [Status API](docs/status-api.md): what `/api/status` answers
- [History API](docs/history-api.md): what `/api/history` answers
- [Log reference](docs/log-reference.md): every log line and what it means
- [How Piepr stays up](docs/internals.md): the rules the firmware keeps to
- [Testing without a meter](../tools/p1sim): a pretend meter, to set up your software first
- [Security](../SECURITY.md): what is protected and what is not
