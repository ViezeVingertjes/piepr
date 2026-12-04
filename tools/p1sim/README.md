# Testing without a meter

`p1sim.py` is a pretend smart meter. It writes valid telegrams, with a correct
checksum, rising counters and a serial number that is plainly fake, the way a DSMR 4
or DSMR 5 meter does. It needs Python 3.9 or newer and nothing else.

## Set up your software before you build anything

```bash
python3 tools/p1sim/p1sim.py --tcp
```

This serves telegrams on port 8088, like a Piepr does. Point Home Assistant, Domoticz
or DSMR-reader at this computer's address instead of `piepr.local` and check that the
values come in. Once your Piepr is built you only change the host.

`--version 4` sends a telegram every 10 seconds, as a DSMR 4 meter does; the default
is DSMR 5, one a second. `--interval` and `--count` set the pace and the number, and
`--stdout` just prints them.

## A meter whose clock runs fast

Piepr keeps a history of usage: a reading every quarter-hour, hour and day. To see
midnight or the first of the month come by without waiting up for it, give the pretend
meter its own clock:

```bash
python3 tools/p1sim/p1sim.py --tcp --start "2026-12-01 23:40" --speed 2
```

`--start` is what the meter's clock says at the first telegram, `--speed` how many
times faster than a real meter its clock and counters run: at 2, an hour passes in half
an hour. Go no faster than 2 for a history without gaps: to spare its flash, a Piepr
writes records at twice the normal rate at most, on its own clock. Faster still shows
the last hour, which is kept in memory, and how Piepr holds back: it writes what it is
allowed, says so in its log, and the page marks what it had to estimate. Beyond 300 with
DSMR 5 and 30 with DSMR 4 nothing counts any more: a telegram more than five minutes
after the one before it is not trusted.

## Tests

```bash
python3 -m unittest discover -s tools/p1sim
```
