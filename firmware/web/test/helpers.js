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

/* ---- a page as its scripts see it: enough of a browser to run them in node */

function node(tag) {
  const e = { tagName: tag.toUpperCase(), nodes: [], style: {}, attributes: {}, className: "", hidden: false, value: "", clientWidth: 448 };
  const elements = () => e.nodes.filter((n) => n.tagName);
  const inside = () => elements().flatMap((n) => [n].concat(n.inside()));
  const matches = (selector) => (n) => (selector[0] === "." ? n.className.split(" ").includes(selector.slice(1)) : n.tagName === selector.toUpperCase());
  Object.defineProperties(e, {
    children: { get: elements },
    firstChild: { get: () => e.nodes[0] || null },
    lastChild: { get: () => e.nodes[e.nodes.length - 1] || null },
    firstElementChild: { get: () => elements()[0] || null },
    textContent: {
      get: () => e.nodes.map((n) => n.textContent).join(""),
      set: (text) => { e.nodes = text === "" ? [] : [{ textContent: String(text) }]; },
    },
  });
  e.inside = inside;
  e.appendChild = (n) => { e.nodes.push(n); return n; };
  e.removeChild = (n) => { e.nodes.splice(e.nodes.indexOf(n), 1); return n; };
  e.setAttribute = (name, value) => { e.attributes[name] = String(value); };
  e.getAttribute = (name) => (name in e.attributes ? e.attributes[name] : null);
  e.querySelectorAll = (selector) => inside().filter(matches(selector));
  e.querySelector = (selector) => e.querySelectorAll(selector)[0] || null;
  e.listeners = {};
  e.addEventListener = (type, listener) => { e.listeners[type] = listener; };
  e.getBoundingClientRect = () => ({ left: 0, width: e.clientWidth });
  e.classList = { add: () => {}, remove: () => {} };
  return e;
}

/* The elements of a page's own HTML, under one <body>. What it includes is left out. */
function parse(html) {
  const body = node("body"), open = [body];
  for (const m of html.matchAll(/<\/([\w-]+)>|<([\w-]+)((?:\s+[\w-]+(?:="[^"]*")?)*)\s*>|([^<]+)/g)) {
    const parent = open[open.length - 1];
    if (m[1]) {
      open.pop();
    } else if (m[2]) {
      const e = parent.appendChild(node(m[2]));
      for (const a of m[3].matchAll(/([\w-]+)(?:="([^"]*)")?/g)) {
        if (a[1] === "class") { e.className = a[2]; } else if (a[1] === "hidden") { e.hidden = true; } else if (a[1] === "id" || a[1] === "value") { e[a[1]] = a[2]; } else { e.setAttribute(a[1], a[2] || ""); }
      }
      open.push(e);
    } else if (m[4].trim()) {
      parent.appendChild({ textContent: m[4] });
    }
  }
  return body;
}

/* The page `name` in `language`, running: its own HTML and its scripts in the one
 * scope they share, as the English page has them. Nothing happens by itself:
 *   requests   what the page asked of Piepr so far; each has url, answer(json), fail()
 *   tick()     the moment the page looks again, then settle()
 *   settle()   lets what was answered sink in
 *   $(id)      an element; body is <body>
 *   click(e)   a click on element `e`, heard by the element around it */
function page(name, language) {
  const text = (source) => source.replace(/\[\[(?![#>@])(.+?)\]\]/g, "$1");
  const html = fs.readFileSync(path.join(WEB, "pages", name, name + ".html"), "utf8");
  const body = parse(text(html.slice(html.indexOf("[[#header]]"), html.indexOf("[[#js]]")).replace(/\[\[[#>].*?\]\]/g, "")));
  const all = [body].concat(body.inside());
  const requests = [], ticks = [];
  const document = {
    documentElement: { lang: language || "en" }, body, hidden: false,
    getElementById: (id) => all.find((e) => e.id === id) || null,
    querySelectorAll: body.querySelectorAll,
    createElement: node,
    createTextNode: (content) => ({ textContent: content }),
    addEventListener: () => {},
  };
  const fetch = (url) => new Promise((resolve, reject) => {
    requests.push({ url, answer: (json) => resolve({ ok: true, json: () => Promise.resolve(json) }), fail: () => reject(new Error("no answer")) });
  });
  const context = vm.createContext({
    document, fetch, Intl, TextEncoder, AbortController,
    setTimeout: () => 0, clearTimeout: () => {}, setInterval: (tick) => { ticks.push(tick); },
  });
  context.window = { fetch, AbortController, addEventListener: () => {} };
  const files = [...html.matchAll(/\[\[>([\w./-]+\.js)\]\]/g)].map((m) => m[1]);
  const source = files.map((file) => text(fs.readFileSync(path.join(WEB, file), "utf8"))).join("\n");
  vm.runInContext("(function () {\n" + source + "\n})();", context, { filename: name + ".js" });
  const settle = () => new Promise((resolve) => { setImmediate(resolve); });
  const click = (e) => { all.find((around) => around.nodes.includes(e)).listeners.click({ target: e }); };
  return { requests, settle, body, click, $: document.getElementById, tick: () => { ticks.forEach((tick) => tick()); return settle(); } };
}

module.exports = { load, page };
