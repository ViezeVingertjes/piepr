# The pages of web/, built for the firmware: every page in English and in Dutch,
# minified (web_minify.py) and gzipped. Plain Python, used by gen_web.py and
# tested in tests/test_web_pages.py.
#
#   web/pages/<name>/<name>.html   a page, in sections: a line [[#title]], [[#css]],
#                                  [[#header]], [[#main]] or [[#js]] starts one;
#                                  only main has to be there
#   web/shared/layout.html         what every page is: [[+title]] and so on mark where
#                                  a section goes; a line whose section the page
#                                  leaves out is dropped
#   web/lang/nl.json               the Dutch for every English text
#
# In any of them:
#   [[English text]]   text to translate
#   [[>path]]          the file web/<path>, put in here; it may put in others
#   [[@lang]]          this page's language ("en" or "nl"), and [[@lang-name]] its name
#   [[@other]]         the other language, and [[@other-name]] its name
#   [[@TCP_PORT]]      a value of the firmware (FIRMWARE_VALUES below)
# A text is translated as a whole sentence. In it, {TCP_PORT} is filled in with the
# firmware's value (a name in capitals nobody gave is a mistake), any other {name}
# is left for the page's script (fill() in shared/js/text.js), and <code> and <b>
# are the tags allowed. Its Dutch must have the same of each.
# Write pages to be read: indentation, blank lines and comments are left out of
# what the device serves. The pages contain no <pre>.
import gzip
import json
import pathlib
import re

from gen_common import c_defines
from web_minify import minify_html

# language: its own name
LANGUAGES = {"en": "English", "nl": "Nederlands"}
INCLUDE = re.compile(r"\[\[>([a-z0-9][a-z0-9./-]*)\]\]")
INCLUDE_DEPTH = 8  # files within files; more than this is a file that uses itself
SECTION = re.compile(r"^\[\[#([a-z]+)\]\]$", re.MULTILINE)
SLOT_LINE = re.compile(r"^.*\[\[\+([a-z]+)\]\].*\n?", re.MULTILINE)
MARKED = re.compile(r"\[\[(.+?)\]\]")
PLACEHOLDER = re.compile(r"\{(\w+)\}")
TAG = re.compile(r"</?(?:code|b)>")  # the tags a text may have
PLACEHOLDER_OR_TAG = re.compile(r"\{\w+\}|" + TAG.pattern)
# What the pages show of the firmware: a header, from the firmware folder, and its defines.
FIRMWARE_VALUES = {
    "lib/setupcore/include/wifi_credentials.h": ("WIFI_SSID_MAX_LEN", "WIFI_PASS_MIN_LEN", "WIFI_PASS_MAX_LEN"),
    "src/config.h": ("HOSTNAME", "TCP_PORT", "SETUP_AP_SSID"),
}
# Marked text lands inside HTML text, attributes and JavaScript strings alike.
NOT_IN_MARKED_TEXT = ('"', "'", "\\", "<", ">", "\n")
NOT_IN_A_TRANSLATION = NOT_IN_MARKED_TEXT + ("[[", "]]")


class PageError(Exception):
    """Something in web/ that has to be fixed before the pages can be built."""


def _read(web, path):
    try:
        return (web / path).read_text(encoding="utf-8")
    except FileNotFoundError:
        raise PageError("web/%s is missing" % path) from None


def _check(where, text, not_allowed):
    for bad in not_allowed:
        if bad in TAG.sub("", text):
            raise PageError("%s: %r may not contain %r" % (where, text, bad))


def _translations(web):
    try:
        dutch = json.loads(_read(web, "lang/nl.json"))
    except json.JSONDecodeError as error:
        raise PageError("web/lang/nl.json: %s" % error) from None
    for english, translation in dutch.items():
        _check("web/lang/nl.json", translation, NOT_IN_A_TRANSLATION)
        wanted, found = (sorted(PLACEHOLDER_OR_TAG.findall(text)) for text in (english, translation))
        if found != wanted:
            raise PageError("web/lang/nl.json: %r has %s where %r has %s"
                            % (translation, ", ".join(found) or "nothing", english, ", ".join(wanted) or "nothing"))
    return dutch


def _in_layout(layout, page, text):
    """The layout with the page's sections in their places."""
    before, *pieces = SECTION.split(text)
    if before.strip():
        raise PageError("web/%s: text before the first section" % page)
    names = pieces[::2]
    sections = dict(zip(names, pieces[1::2]))
    for name in names:
        if names.count(name) > 1:
            raise PageError("web/%s: [[#%s]] twice" % (page, name))
    if "main" not in sections:
        raise PageError("web/%s: no [[#main]]" % page)

    def place(line):
        name = line.group(1)
        return line.group().replace("[[+%s]]" % name, sections.pop(name).strip()) if name in sections else ""

    text = SLOT_LINE.sub(place, layout)
    if sections:
        raise PageError("web/%s: the layout has no place for [[#%s]]" % (page, "]], [[#".join(sections)))
    return text


def _with_includes(web, page, text):
    def included(include):
        path = include.group(1)
        if ".." in path.split("/"):
            raise PageError("web/%s: [[>%s]] leaves web/" % (page, path))
        return _read(web, path).strip()

    for _ in range(INCLUDE_DEPTH + 1):
        if not INCLUDE.search(text):
            return text
        text = INCLUDE.sub(included, text)
    raise PageError("web/%s: more than %d files within files" % (page, INCLUDE_DEPTH))


def _in_language(page, text, language, dutch, values, used):
    other = next(name for name in LANGUAGES if name != language)
    fixed = {"lang": language, "lang-name": LANGUAGES[language], "other": other, "other-name": LANGUAGES[other], **values}

    def filled(place):
        name = place.group(1)
        if name not in values and name.isupper():  # the firmware's names are in capitals
            raise PageError("web/%s: nothing is known as {%s}" % (page, name))
        return values.get(name, place.group())

    def swap(match):
        text = match.group(1)
        if text.startswith("@"):
            if text[1:] not in fixed:
                raise PageError("web/%s: nothing is known as [[%s]]" % (page, text))
            return fixed[text[1:]]
        _check("web/" + page, text, NOT_IN_MARKED_TEXT)
        if language != "en":
            if text not in dutch:
                raise PageError("web/lang/nl.json: no translation for %r" % text)
            used.add(text)
            text = dutch[text]
        return PLACEHOLDER.sub(filled, text)

    return MARKED.sub(swap, text)


def firmware_values(firmware_dir):
    """The firmware's own values the pages show, read from its headers."""
    values = {}
    for header, names in FIRMWARE_VALUES.items():
        values.update(c_defines(pathlib.Path(firmware_dir) / header, names))
    return values


def build(web_dir, values=None):
    """All pages of `web_dir`: {page name: {"en": gzipped bytes, "nl": gzipped bytes}}.
    `values`: what [[@NAME]] and {NAME} stand for."""
    web = pathlib.Path(web_dir)
    dutch = _translations(web)
    layout = _read(web, "shared/layout.html")
    used = set()
    pages = {}
    for folder in sorted(folder for folder in (web / "pages").iterdir() if folder.is_dir()):
        page = "pages/%s/%s.html" % (folder.name, folder.name)
        text = _with_includes(web, page, _in_layout(layout, page, _read(web, page)))
        versions = pages[folder.name] = {}
        for language in LANGUAGES:
            try:
                small = minify_html(_in_language(page, text, language, dutch, values or {}, used))
            except ValueError as error:
                raise PageError("web/%s: %s" % (page, error)) from None
            versions[language] = gzip.compress(small.encode("utf-8"), compresslevel=9, mtime=0)

    unused = sorted(set(dutch) - used)
    if unused:
        raise PageError("web/lang/nl.json: not used by any page: %r" % unused)
    return pages
