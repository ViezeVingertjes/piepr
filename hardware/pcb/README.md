# Piepr P1 board

A small board that replaces the hand-wired cable of the [build guide](../README.md):
the ESP32-C3 SuperMini, an RJ12 socket, two resistors and two diodes on one board,
connected to the meter with an ordinary RJ12 cable. Revision B.

![The board](board.png)

![The board from the top](board-top.png)
![The board from the bottom](board-bottom.png)

The pictures show the board with its small parts; the socket and the SuperMini are
left out so that what is under them stays visible.

65.6 × 22.6 mm, two layers, through-hole parts only. Made in KiCad 10; the files open
without anything else installed. The circuit is also there as a drawing:
[schematic.pdf](schematic.pdf).

## Parts

| Part | Notes |
|---|---|
| ESP32-C3 SuperMini (not "Plus") with its pin headers soldered on | the pins that are not used go through holes without tracks |
| RJ12 **6P6C** socket for PCBs, horizontal, unshielded: type `95001-6P6C` or `53-6P6C`, or Amphenol 54601-906 | |
| 2.2 kΩ resistor, 1/4 W | 1 to 4.7 kΩ works too |
| 470 Ω resistor, 1/4 W | 220 Ω to 1 kΩ works too. It sits between the cable and the SuperMini, so that a spark of static from the cable does not land on the chip directly. The hand-wired build goes without |
| 2 × 1N5819 Schottky diode (DO-41) | both with the band towards the capacitor, as printed. The one next to the socket keeps the meter's 5 V out of the board when the cable is the wrong kind; the other keeps USB power out of the meter |
| Optional: 470 µF electrolytic capacitor, 16 V, **8 mm wide, pins 3.5 mm apart** | extra reserve for a DSMR 5 meter that powers the board without USB. To go without, leave its place empty; never bridge it, that would short 5 V to ground |
| RJ12 cable 6P6C, **straight (1:1)** | see below |
| 4 × M3 standoffs and screws | optional; the holes are 58 × 15 mm apart, plated and not connected to anything. Take a nylon standoff and screw for the hole next to the cut-out: metal that close to the antenna can weaken the WiFi signal |

The value of each part is printed on the board under it. On the bottom, the pads that
the checks below use are named: `1` and `6` at the socket, `5V`, `G`, `3V3` and `4` at
the SuperMini.

## The cable must be straight

Pin 1 of one plug has to arrive at pin 1 of the other. Many flat telephone cords are
reversed (pin 1 to pin 6). With one of those Piepr does not work: it gets no data, or
stays dark without USB power. The diode next to the socket is there so that nothing
gets damaged. Check a new
cable with a multimeter on continuity before use: hold both plugs the same way, as in
[step 1 of the build guide](../README.md), and the contacts in the same position must
beep.

## Ordering

The board follows [AISLER](https://aisler.net)'s rules for their two-layer boards
(1.6 mm, HASL): upload `piepr.kicad_pcb` as it is. The rules are in the project
(`piepr.kicad_pro`, `piepr.kicad_dru`), so KiCad's own check (Inspect → Design Rules
Checker) tests against them.

## Soldering

The resistors and the diodes first, then the SuperMini, the socket, and last the
capacitor if you use it (long leg in the hole next to the +). The SuperMini goes in with its USB-C
socket over the box marked USB and its `5V` pin in the square pad. Solder everything
on the bottom.

Before plugging anything in, check both diodes with the multimeter's diode test, on the
bottom of the board:

| Red probe | Black probe | Reads |
|---|---|---|
| `G` | `6` | 0.15 to 0.35 V; with the probes swapped: no reading |
| `1` (the square pad) | `5V` | 0.15 to 0.35 V; with the probes swapped: no reading |

The first row matters most: the board also works with the diode next to the socket
the wrong way round, so this test is the only way to notice.

The SuperMini's pins stick out about 4.5 mm under the board: standoffs must be 5 mm
or longer.

Then [install the firmware](https://piepr.nl/en/install/) and connect it to the meter
as in [step 8 of the build guide](../README.md). With a DSMR 4 meter the board also
needs USB power.

## Revisions

- **B**: a 470 Ω resistor between the cable and the SuperMini. The pads for the checks
  are named on the bottom. Every pad widens into its track, which makes a joint more
  forgiving of a second go with the soldering iron. The ground on the top and the bottom
  is joined by vias every few millimetres, so the two act as one. The mounting holes are 58 × 15 mm
  apart and their rings sit further from the edge. The lettering is a size larger. The
  board is 3.9 mm longer.
- **A**: the first board. It works the same; there is no need to replace one.

## Licence

Copyright ViezeVingertjes 2026.

This source describes Open Hardware and is licensed under the CERN-OHL-P v2. You may
redistribute and modify it under the terms of the
[CERN-OHL-P v2](https://ohwr.org/cern_ohl_p_v2.txt). It is distributed WITHOUT ANY
EXPRESS OR IMPLIED WARRANTY, INCLUDING OF MERCHANTABILITY, SATISFACTORY QUALITY AND
FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE](LICENSE) for the conditions. The
firmware and the rest of this repository are under the MIT licence.
