"use strict";
const assert = require("node:assert/strict");
const { test } = require("node:test");
const { load } = require("./helpers.js");

const FILES = ["shared/js/text.js", "pages/status/format.js"];
const f = load(FILES);
const nl = load(FILES, "nl");

test("a length of time", () => {
  assert.equal(f.span(42), "42 s");
  assert.equal(f.span(125), "2 min");
  assert.equal(f.span(15120), "4 h 12 min");
  assert.equal(f.span(273600), "3 d 4 h");
});

test("a number is written the way the page's language does", () => {
  assert.equal(f.number(1234.5, "kWh", 3), "1,234.500 kWh");
  assert.equal(nl.number(1234.5, "kWh", 3), "1.234,500 kWh");
});

test("a number that isn't there is a dash", () => {
  assert.equal(f.number(undefined, "W", 0), "–");
});

test("a negative number gets a real minus sign", () => {
  assert.equal(f.number(-61, "dBm", 0), "−61 dBm");
});

test("decimals can be left out down to a least number", () => {
  assert.equal(f.number(1.5, "A", 2, 0), "1.5 A");
  assert.equal(f.number(86062, "", 0), "86,062");
});

test("power is returned when the meter says so and nothing is used", () => {
  assert.equal(f.returning({ power_returned_w: 300, power_delivered_w: 0 }), true);
  assert.equal(f.returning({ power_returned_w: 300, power_delivered_w: 20 }), false);
  assert.equal(f.returning({ power_delivered_w: 412 }), false);
});

test("a phase's power, voltage and current", () => {
  assert.deepEqual(Array.from(f.phaseValues({ delivered_w: 301, returned_w: 0, voltage_dv: 2314, current_ma: 1000 })), [301, 231.4, 1]);
  assert.deepEqual(Array.from(f.phaseValues({ delivered_w: 0, returned_w: 250 })), [-250, undefined, undefined]);
  assert.deepEqual(Array.from(f.phaseValues({})), [undefined, undefined, undefined]);
});
