# Contributing

Bug reports, meter reports and pull requests are welcome.

Looking for something to work on? The issues labelled
[help wanted](https://github.com/ViezeVingertjes/piepr/issues?q=is%3Aissue+is%3Aopen+label%3A%22help+wanted%22)
are ready to pick up, and
[roadmap](https://github.com/ViezeVingertjes/piepr/issues?q=is%3Aissue+is%3Aopen+label%3Aroadmap)
shows what is planned. For anything bigger, say in the issue what you intend before
you start, so the approach can be agreed first.

## Meter reports

Reports about the meter you use it on help a lot, also when everything just
works: open a
[meter report](https://github.com/ViezeVingertjes/piepr/issues/new?template=meter-report.yml).
Remove the serial numbers from anything you paste: every line with `96.1.0` or
`96.1.1` in it (such as `0-0:96.1.1`, `0-1:96.1.0` and `0-1:96.1.1`).

## Working on the firmware

Everything runs from `firmware/`; the [firmware guide](firmware/README.md) has
the layout and the conventions.

```bash
pip install -r requirements-dev.txt   # the tools below, at the versions the checks use
pio test -e native                    # unit tests, with sanitizers
pio run                               # build (needs secrets.ini, see the guide)
fuzz/run.sh p1_framer 60              # one fuzzer for a minute (needs clang)
scripts/dev/format.sh                 # format the C code (--check only reports)
scripts/dev/lint.sh                   # strict compiler warnings, ruff, shellcheck
```

`format.sh` wants exactly the clang-format of `requirements-dev.txt`: other versions lay
the code out differently.

Outside `firmware/`:

```bash
python3 -m unittest discover -s tools/p1sim             # tests of the pretend meter
python3 -m unittest discover -s firmware/scripts/build  # tests of the build steps
node --test "firmware/web/test/*.test.js"               # tests of the pages' scripts (Node.js 22+)
python -m playwright install chromium                   # once, for the real-browser setup flows
python -m unittest discover -s firmware/scripts/browser # setup page against the board API stub
tools/images/render_images.sh                           # after editing an image in a src/ folder (Linux)
```

The images are edited in `assets/src/` and `hardware/src/`; the script turns their
text into outlines, so they look the same on a machine without the Ubuntu font. An
image with text has a Dutch twin, `name.nl.svg`, for the Dutch pages: change both.

A change to the parsing code in `lib/` comes with a test. The same checks run
on every pull request.
