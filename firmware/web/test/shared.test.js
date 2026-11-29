"use strict";
const assert = require("node:assert/strict");
const { test } = require("node:test");
const { load } = require("./helpers.js");

const s = load(["shared/js/text.js", "shared/js/bars.js"]);

test("fill puts values in their places", () => {
  assert.equal(s.fill("a {x} b {y}", { x: 1, y: "z" }), "a 1 b z");
});

test("fill leaves a place without a value as it is written", () => {
  assert.equal(s.fill("{x} {missing}", { x: 1 }), "1 {missing}");
});

test("a signal gets one to four bars", () => {
  assert.deepEqual([-90, -76, -75, -67, -55, -30].map(s.barLevel), [1, 1, 2, 3, 4, 4]);
});
