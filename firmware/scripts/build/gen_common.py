# Shared helpers for the PlatformIO pre-build scripts in this folder.
import os
import re


def c_string(text):
    """C string literal; every byte that isn't plain printable ASCII becomes an
    octal escape (an octal escape never swallows the next character)."""
    out = []
    for b in text.encode("utf-8"):
        c = chr(b)
        out.append(c if 0x20 <= b < 0x7F and c not in '\\"?' else "\\%03o" % b)
    return '"' + "".join(out) + '"'


def c_defines(path, names):
    """The value of each `#define NAME 123` or `#define NAME "text"` in the C header
    `path`, as text without its quotes."""
    with open(path, encoding="utf-8") as f:
        header = f.read()
    values = {}
    for name in names:
        define = re.search(r'^#define\s+%s\s+(?:(\d+)|"([^"\\]*)")\s*(?:/\*.*)?$' % re.escape(name), header, re.MULTILINE)
        if not define:
            raise ValueError("%s: no #define %s with a plain number or text" % (path, name))
        values[name] = define.group(1) or define.group(2)
    return values


def version_from_describe(text):
    """The firmware's version from what `git describe --tags` says: a release tag
    without its "v" (v1.5.0 is 1.5.0), anything else as it is."""
    return re.sub(r"^v(?=\d)", "", text.strip()) or "unknown"


def write_if_changed(path, content, mode=None):
    """Rewrites `path` (text or bytes) only when its content changes, so builds
    stay incremental; its folder is made when it isn't there yet."""
    binary = isinstance(content, bytes)
    if os.path.exists(path):
        with open(path, "rb" if binary else "r", encoding=None if binary else "utf-8") as f:
            if f.read() == content:
                return
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "wb" if binary else "w", encoding=None if binary else "utf-8") as f:
        f.write(content)
    if mode is not None:
        os.chmod(path, mode)
