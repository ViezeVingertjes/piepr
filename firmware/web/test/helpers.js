/* For the tests of the pages' scripts. Run: node --test "firmware/web/test/*.test.js" */
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const WEB = path.join(__dirname, "..");

/* What these files of web/ define, run in order as the English page has them:
 * [[text]] is the text itself. `language` is the page's. */
function load(files, language) {
  const document = { documentElement: { lang: language || "en" } };
  const context = vm.createContext({ document, Intl, TextEncoder });
  for (const file of files) {
    const source = fs.readFileSync(path.join(WEB, file), "utf8").replace(/\[\[(.+?)\]\]/g, "$1");
    vm.runInContext(source, context, { filename: file });
  }
  return context;
}

module.exports = { load };
