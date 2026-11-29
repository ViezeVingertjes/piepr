# PlatformIO pre-build script: web/ -> the pages as C arrays (gzipped, in English
# and Dutch). Page "setup" becomes WEB_PAGE_SETUP: defined in
# src/gen/web_pages_gen.inc, which only src/web/web.c includes, and declared in
# src/gen/web_pages_gen.h, for src/web/web.h. The work is done by web_pages.py; a problem
# in web/ stops the build with its message.
import os
import sys

Import("env")  # noqa: F821  (provided by PlatformIO)
sys.path.insert(0, env.subst("$PROJECT_DIR/scripts/build"))  # noqa: F821
from gen_common import write_if_changed  # noqa: E402
from web_pages import PageError, build, firmware_values  # noqa: E402

PROJECT = env.subst("$PROJECT_DIR")  # noqa: F821
BYTES_PER_LINE = 16


def c_array(name, data):
    rows = [
        "    " + " ".join("0x%02x," % byte for byte in data[i : i + BYTES_PER_LINE])
        for i in range(0, len(data), BYTES_PER_LINE)
    ]
    return "static const uint8_t %s[] = {\n%s\n};\n" % (name, "\n".join(rows))


try:
    pages = build(os.path.join(PROJECT, "web"), firmware_values(PROJECT))
except (PageError, ValueError) as error:
    raise SystemExit(str(error))

GENERATED = "/* Generated from web/ by scripts/build/gen_web.py - do not edit or commit. */\n"
defined = [GENERATED]
declared = [GENERATED]
for name, versions in pages.items():
    page = name.replace("-", "_")  # a file name as a C name
    defined.append(c_array("PAGE_%s_en" % page, versions["en"]))
    defined.append(c_array("PAGE_%s_nl" % page, versions["nl"]))
    defined.append(
        "const web_page_t WEB_PAGE_%s = {\n"
        "    { PAGE_%s_en, sizeof(PAGE_%s_en) },\n"
        "    { PAGE_%s_nl, sizeof(PAGE_%s_nl) },\n"
        "};\n" % ((page.upper(),) + (page,) * 4)
    )
    declared.append("extern const web_page_t WEB_PAGE_%s;\n" % page.upper())
write_if_changed(os.path.join(PROJECT, "src", "gen", "web_pages_gen.inc"), "\n".join(defined))
write_if_changed(os.path.join(PROJECT, "src", "gen", "web_pages_gen.h"), "".join(declared))
