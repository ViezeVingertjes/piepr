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

test("power is whole watts up to a kilowatt", () => {
  assert.equal(f.watts(0), "0\u00a0W");
  assert.equal(f.watts(412), "412\u00a0W");
  assert.equal(f.watts(999), "999\u00a0W");
  assert.equal(f.watts(-250), "\u2212250\u00a0W");
});

test("from a kilowatt, power is kilowatts in two decimals, the way the page's language writes them", () => {
  assert.equal(f.watts(1000), "1.00\u00a0kW");
  assert.equal(f.watts(1846), "1.85\u00a0kW");
  assert.equal(nl.watts(1846), "1,85\u00a0kW");
  assert.equal(nl.watts(17250), "17,25\u00a0kW");
  assert.equal(nl.watts(-2500), "\u22122,50\u00a0kW");
});

test("power that isn't there is a dash", () => {
  assert.equal(f.watts(undefined), "–");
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

test("an amount used has three figures or so, and no thousands mark", () => {
  assert.equal(f.amount(6.4249, "kWh"), "6.42\u00a0kWh");
  assert.equal(f.amount(0, "kWh"), "0.00\u00a0kWh");
  assert.equal(f.amount(41.3, "kWh"), "41.30\u00a0kWh");
  assert.equal(f.amount(99.996, "kWh"), "100.0\u00a0kWh");
  assert.equal(f.amount(182.36, "kWh"), "182.4\u00a0kWh");
  assert.equal(f.amount(1234.4, "kWh"), "1234\u00a0kWh");
  assert.equal(nl.amount(3.214, "m\u00b3"), "3,21\u00a0m\u00b3");
  assert.equal(f.amount(undefined, "kWh"), "–");
});

test("a time and a date on the meter's clock, in the page's language", () => {
  const wall = Date.UTC(2026, 11, 4, 15, 23);
  assert.equal(f.clock(wall), "15:23");
  assert.equal(f.clock(Date.UTC(2026, 11, 4, 0, 5)), "00:05");
  assert.equal(f.dateText(wall), "Fri 4 Dec");
  assert.equal(nl.dateText(wall), "vr 4 dec");
  assert.equal(f.dateText(wall, true), "4 Dec");
  assert.equal(f.monthText(wall), "December 2026");
  assert.equal(nl.monthText(wall), "december 2026");
});

test("the lines behind the bars are a round step apart, four of them at most", () => {
  assert.equal(f.roundStep(656, 1), 200);
  assert.equal(f.roundStep(446, 1), 200);
  assert.equal(f.roundStep(400, 1), 100);
  assert.equal(f.roundStep(1900, 1), 500);
  assert.equal(f.roundStep(1000, 1), 500);
  assert.equal(f.roundStep(4000, 1), 1000);
  assert.equal(f.roundStep(13.43, .001), 5);
  assert.equal(f.roundStep(.43, .001), .2);
  assert.equal(f.roundStep(.08, .001), .02);
});

test("a step is no smaller than what the counters can tell apart", () => {
  assert.equal(f.roundStep(3, 1), 1);
  assert.equal(f.roundStep(.4, 1), 1);
  assert.equal(f.roundStep(.0012, .001), .001);
  assert.equal(f.roundStep(0, 1), 1);
});

test("a value on the scale has the decimals of the step, and no thousands mark", () => {
  assert.equal(f.onScale(600, 200, "W"), "600\u00a0W");
  assert.equal(f.onScale(2000, 1000), "2000");
  assert.equal(f.onScale(1.5, .5, "kW"), "1.5\u00a0kW");
  assert.equal(nl.onScale(1.5, .5), "1,5");
  assert.equal(f.onScale(1, .5), "1.0");
  assert.equal(f.onScale(.2 * 3, .2, "m³"), "0.6\u00a0m³");
  assert.equal(f.onScale(.15, .05), "0.15");
  assert.equal(f.onScale(.003, .001), "0.003");
  assert.equal(f.onScale(0, .2), "0");
});


test("energy used is whole watt-hours up to a kilowatt-hour, kilowatt-hours from there, as power is", () => {
  assert.equal(f.wattHours(0), "0\u00a0Wh");
  assert.equal(f.wattHours(90.4), "90\u00a0Wh");
  assert.equal(f.wattHours(999.4), "999\u00a0Wh");
  assert.equal(f.wattHours(999.6), "1.00\u00a0kWh");
  assert.equal(f.wattHours(3321), "3.32\u00a0kWh");
  assert.equal(nl.wattHours(244900), "244,9\u00a0kWh");
  assert.equal(f.wattHours(undefined), "–");
});
