"use strict";
const assert = require("node:assert/strict");
const { test } = require("node:test");
const { load } = require("./helpers.js");

const v = load(["shared/js/text.js", "pages/setup/validate.js"]);

test("a name is needed", () => {
  assert.equal(v.ssidError("", 32), "Enter a network name.");
});

test("a name may be as long as the limit", () => {
  assert.equal(v.ssidError("a".repeat(32), 32), "");
  assert.equal(v.ssidError("a".repeat(33), 32), "Too long: max 32 characters.");
});

test("the limit counts bytes, and says so when letters take more than one", () => {
  assert.equal(v.bytes("é"), 2);
  assert.equal(v.ssidError("é".repeat(16), 32), "");
  assert.equal(v.ssidError("é".repeat(17), 32), "Too long: max 32 characters (accents and emoji count extra).");
});

test("an open network needs no password, a secured one does", () => {
  assert.equal(v.passError("", 8, 63, false), "");
  assert.equal(v.passError("", 8, 63, true), "At least 8 characters.");
});

test("a password is 8 to 63 bytes", () => {
  assert.equal(v.passError("1234567", 8, 63, false), "At least 8 characters.");
  assert.equal(v.passError("12345678", 8, 63, true), "");
  assert.equal(v.passError("x".repeat(63), 8, 63, true), "");
  assert.equal(v.passError("x".repeat(64), 8, 63, false), "Too long: max 63 characters.");
});
