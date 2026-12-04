# Changelog

## Unreleased

- Usage on the status page writes energy as it writes power: whole watt-hours up to a
  kilowatt-hour (`90 Wh`), kilowatt-hours from there (`3.32 kWh`), on the scale behind the
  bars too. Gas stays in m³
- Usage, three touch-ups: without a gas meter the rules under *Usage* and the bars are
  level again; a history that started within the period says so once, under the totals
  (*Counted since 21:08*), not on every row; and there is room around the dash of a time
  span: `21:15 – 21:30`

## 2.1.0 - 2026-12-04

- **Usage on the status page.** What the house used today, yesterday, this week and this
  month, the standby of last night, and bars against a scale: the last hour per minute, a
  day per quarter-hour, a month per day, three months back. For electricity and gas, and
  with what was returned in a house with solar panels. Piepr keeps the history itself, in
  a part of the flash that an update leaves alone, at about a hundred erases a year. It
  starts counting from the moment this version is installed
- The history is also at `/api/history`, per tariff, for scripts: see the
  [history API](firmware/docs/history-api.md)
- `tools/p1sim` can start its clock at a given moment and run it up to twice as fast
  (`--start`, `--speed`), to see midnight and a new day of history come by sooner
- The [circuit board](hardware/pcb), still revision B, joins its ground on the top and the
  bottom with vias every few millimetres
- Installing 2.1.0 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 2.0.1 - 2026-12-01

- From 1000 W the status page writes power in kilowatts: `1.85 kW`, or `1,85 kW` in Dutch.
  Before, `1,846 W` in English and `1.846 W` in Dutch could each be read as under two watts
- The [circuit board](hardware/pcb) is at revision B: a resistor between the cable and the
  SuperMini against static, the pads for the checks named on the bottom, and the circuit
  as a drawing. A revision A board works the same
- The pulse line at the top of the status page is a little quieter, so that it no longer
  competes with the rules and buttons in the same colour. The same goes for piepr.nl
- Installing 2.0.1 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 2.0.0 - 2026-11-29

- The status page answers only to `piepr.local`, `piepr` and its IP address, so that a
  website can't read your meter through your browser. Opened by a name your router made
  up, the page sends you on to the address; a script that asks `/api/status` by such a
  name gets `403` and should use `piepr.local` or the address
- The version on the status page, in `/api/status` and in the log is written like the
  release's: `2.0.0`, not `v2.0.0`
- Telegrams that are cut off halfway are counted too: in *Rejected as damaged* on the status
  page, as `truncated` in `/api/status` and as `cut off` in the log's line per minute
- Piepr no longer restarts 30 minutes after the last reader left while someone is looking
  at the status page: a page that loads shows the network works
- Installing 2.0.0 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

For those who build the firmware themselves: the source is reorganised. Scripts, tests
and the pages have moved; the [firmware guide](firmware/README.md) starts with a map.

## 1.4.2 - 2026-11-28

- The Dutch texts are rewritten to read naturally: the pages on the device, the README, the
  build guide and its diagrams
- The status page no longer ends with the line about `piepr.local` and port `8088`
- In Dutch, the row that shows a lost connection to Piepr fits on one line on a phone
- The hand-wired build has a second diode, in the wire of pin 6, as on the circuit board:
  nothing gets damaged when the wires turn out to be mirrored. The
  [build guide](hardware/README.md) has the new diagrams and checks
- Installing 1.4.2 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.4.1 - 2026-11-28

- The heading of the setup page is *Connect to WiFi*: one line on a phone in English and
  in Dutch, where it took two
- Installing 1.4.1 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.4.0 - 2026-11-28

- A status page on the device: open `http://piepr.local` for the power right now, per
  phase, the meter readings and gas, and how Piepr itself is doing: when the last
  telegram came, how many arrived and how many were rejected, readers, WiFi signal,
  uptime. Old values are dimmed and what is wrong is shown in red. In English and
  Dutch, on a phone and on a computer; the same facts as JSON at `/api/status`
- The setup page looks like [piepr.nl](https://piepr.nl) now, and so does the status
  page: the same colours, type, buttons and pulse line, in light and dark
- After saving WiFi, the setup page points at the status page
- The pages are built from shared pieces, and comments and spare whitespace are left
  out of what goes into the firmware
- Installing 1.4.0 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.3.0 - 2026-11-28

- A circuit board for the same parts, with an RJ12 socket: [hardware/pcb](hardware/pcb)
- Also runs on the Seeed Studio XIAO ESP32-S3 ([build guide](hardware/README.md))
- The release has one file per board, such as `piepr-supermini-<version>.bin`
- Installing 1.3.0 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.2.1 - 2026-11-27

- Switching language on the setup page keeps the step you were on, the network list
  and what you typed, instead of starting over with a new scan
- A single WiFi attempt that fails and is followed by a connection is no longer logged
  as a warning
- The Dutch README and build guide have their banner and drawings in Dutch
- Installing 1.2.1 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.2.0 - 2026-11-27

- A link at the top of the setup page switches between Dutch and English
- A shorter, clearer log: only Piepr's own lines, with the reason for a start-up or a
  lost WiFi connection in words, a line when telegrams start arriving and when a
  device joins the setup hotspot. The WiFi lines are now tagged `net:`
- Installing 1.2.0 goes over USB, from [piepr.nl/installeren](https://piepr.nl/installeren/)
  or by hand, and clears the saved WiFi network: set it up again from your phone

## 1.1.0 - 2026-11-27

- The setup page is in Dutch on a phone set to Dutch, and in English otherwise
- Room for two firmware versions on the board, as groundwork for updates without
  a USB cable. Because of this, 1.1.0 itself is installed over USB like before,
  which clears the saved WiFi network: set it up again from your phone
- New tab icon on the setup page

Around the firmware: automated builds and tests, release images built from tags,
a Dutch README and build guide, and a P1 simulator.

## 1.0.0 - 2026-11-27

First release.

- Reads every telegram from the P1 port (DSMR 4 and 5), checks it and serves it
  at `piepr.local`, port `8088`, to up to 5 programs at once
- WiFi setup from your phone, with a list of nearby networks
- Brings the setup hotspot back by itself when the saved network can't be used
