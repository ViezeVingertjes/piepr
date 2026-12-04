"use strict";
/* The scripts of a page share one scope: a name defined twice is a function lost. */
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { test } = require("node:test");

const WEB = path.join(__dirname, "..");

/* The names a script defines at its top: its functions and its vars. */
function names(source) {
  const found = [];
  for (const m of source.matchAll(/^function\s+(\w+)/gm)) { found.push(m[1]); }
  for (const m of source.matchAll(/^var\s+([\s\S]*?);\s*(?:\/\*.*)?$/gm)) {
    let depth = 0, name = true, word = "";
    for (const c of m[1].replace(/"[^"]*"/g, '""')) {
      if ("([{".includes(c)) { depth++; }
      if (")]}".includes(c)) { depth--; }
      if (depth === 0 && c === ",") { name = true; word = ""; continue; }
      if (name && /\w/.test(c)) { word += c; } else if (name && word) { found.push(word); name = false; }
    }
    if (name && word) { found.push(word); }
  }
  return found;
}

for (const page of ["status", "setup"]) {
  test("the scripts of the " + page + " page define every name once", () => {
    const html = fs.readFileSync(path.join(WEB, "pages", page, page + ".html"), "utf8");
    const files = [...html.matchAll(/\[\[>([\w./-]+\.js)\]\]/g)].map((m) => m[1]);
    assert.ok(files.length > 1);
    const seen = new Map();
    for (const file of files) {
      for (const name of names(fs.readFileSync(path.join(WEB, file), "utf8"))) {
        assert.equal(seen.get(name), undefined, name + " is defined in " + seen.get(name) + " and in " + file);
        seen.set(name, file);
      }
    }
    assert.ok(seen.size > 10);
  });
}

test("the names of a script are found", () => {
  assert.deepEqual(names('var A = 1, b = f(2, 3), c = { d: 4 }; /* why */\nfunction go() {}\nvar s = "x, y";\n  var inner = 1;\n'),
    ["go", "A", "b", "c", "s"]);
});
