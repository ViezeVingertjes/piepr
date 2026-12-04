"use strict";
/* The Usage section as a whole: the page's own scripts, asking a pretend Piepr. */
const assert = require("node:assert/strict");
const { test } = require("node:test");
const { page } = require("./helpers.js");

const COLUMNS = ["time", "delivered_t1_wh", "delivered_t2_wh", "returned_t1_wh", "returned_t2_wh",
  "gas_l", "gas_time", "lowest_w", "peak_w", "new_series"];
/* "12-04 15:00" in December 2026, winter time. */
const stamp = (text) => "2026-" + text.replace(" ", "T") + ":00+01:00";
const row = (time, used) => [stamp(time), used, 1000, 0, 0, null, null, null, null, false];
const ring = (...rows) => ({ columns: COLUMNS, rows });

/* What /api/status says at `time`, with `used` Wh on the first counter. */
function status(time, ok, used) {
  return {
    firmware: "2.1.0", uptime_s: 4000, wifi: { rssi: -58 }, readers: { connected: 1, max: 5 },
    telegrams: { ok, last_ok_ms: 400, last_rejected_ms: null, crc_errors: 0, overflows: 0, truncated: 0 },
    meter: { time: stamp(time), name: "ISK5", dsmr_version: 50, tariff: 1, power_delivered_w: 412, power_returned_w: 0, phases: [],
      delivered_t1_wh: used, delivered_t2_wh: 1000, returned_t1_wh: 0, returned_t2_wh: 0 },
  };
}

const DAYS = ring(row("12-03 00:00", 1000), row("12-04 00:00", 5000));
const QUARTERS = ring(row("12-04 14:45", 8000), row("12-04 15:00", 8100));
const HOURS = ring(row("12-04 14:00", 7700), row("12-04 15:00", 8100));

/* A page that got its first answer at `time`, and asks for the days. */
async function opened(time, used) {
  const p = page("status");
  p.sent = (n) => p.requests.slice(n).map((r) => r.url);
  p.last = () => p.requests[p.requests.length - 1];
  p.requests[0].answer(status(time, 1, used));
  await p.settle();
  return p;
}
/* The same, with the three rings answered. */
async function filled(time, used, days, quarters, hours) {
  const p = await opened(time, used);
  for (const answer of [days, quarters, hours]) {
    p.last().answer(answer);
    await p.settle();
  }
  return p;
}

test("the page asks for the days, the quarters and the hours, and shows what was used", async () => {
  const p = await filled("12-04 15:05", 8150, DAYS, QUARTERS, HOURS);
  assert.deepEqual(p.sent(0), ["api/status", "api/history?resolution=day&rows=100", "api/history?resolution=quarter", "api/history?resolution=hour"]);
  assert.equal(p.$("usage").hidden, false);
  assert.equal(p.$("total-today").children[1].textContent, "3.15\u00a0kWh");
  assert.equal(p.$("unit").textContent, "W");
  assert.equal(p.$("bar-what").textContent, "3.15\u00a0kWh");
});

test("a minute that starts while the last hour is on its way is asked for again", async () => {
  const minutes = { resolution: "minute", columns: ["time", "power_delivered_w", "power_returned_w"], rows: [[stamp("12-04 15:04"), 400, 0]] };
  const p = await filled("12-04 15:05", 8150, DAYS, QUARTERS, HOURS);
  await p.tick(); /* the status is on its way */
  const asked = p.last();
  p.click(p.$("view").children[0]);
  assert.deepEqual(p.sent(5), ["api/history?resolution=minute"]);
  const first = p.last();
  asked.answer(status("12-04 15:06", 2, 8160));
  await p.settle();
  first.answer(minutes);
  await p.settle();
  assert.deepEqual(p.sent(5), ["api/history?resolution=minute", "api/history?resolution=minute"]);
  assert.equal(p.$("when").textContent, "Last hour");
  assert.equal(p.$("bar-when").textContent, "14:06 – 15:06"); /* with room around the dash */
});

test("the status isn't asked for while history is on its way: Piepr answers one at a time", async () => {
  const p = await opened("12-04 15:05", 8150);
  await p.tick();
  await p.tick();
  assert.deepEqual(p.sent(1), ["api/history?resolution=day&rows=100"]);
  p.last().answer(DAYS);
  await p.settle();
  p.last().answer(QUARTERS);
  await p.settle();
  p.last().answer(HOURS);
  await p.settle();
  await p.tick();
  assert.equal(p.last().url, "api/status");
});

test("after history that didn't come the other rings wait too, and Piepr is gone after two more", async () => {
  const p = await opened("12-04 15:05", 8150);
  p.last().fail();
  await p.settle();
  assert.deepEqual(p.sent(1), ["api/history?resolution=day&rows=100"]);
  await p.tick();
  p.last().fail();
  await p.settle();
  assert.equal(p.body.className, "reading");
  await p.tick();
  p.last().fail();
  await p.settle();
  assert.equal(p.body.className, "gone");
  assert.deepEqual(p.sent(1), ["api/history?resolution=day&rows=100", "api/status", "api/status"]);
});

test("with nothing used the 0 stands at the line the bars would stand on", async () => {
  const flat = (...times) => ring(...times.map((time) => row(time, 5000)));
  const p = await filled("12-04 15:05", 5000, flat("12-03 00:00", "12-04 00:00"), flat("12-04 14:45", "12-04 15:00"), flat("12-04 14:00", "12-04 15:00"));
  assert.equal(p.$("usage").hidden, false);
  assert.deepEqual(p.$("lines").children.map((e) => [e.textContent, e.style.top]), [["0", "100.00%"]]);
  assert.equal(p.$("base").style.cssText, "top:100%");
});

test("totals that start before the history say since when, once, under the table", async () => {
  const p = await filled("12-04 15:05", 8150, DAYS, QUARTERS, HOURS); /* the first reading: Thursday 3 December, in this week and month */
  assert.deepEqual(["today", "yesterday", "week", "month"].map((name) => p.$("total-" + name).children[0].textContent),
    ["Today", "Yesterday", "This week", "This month"]);
  assert.equal(p.$("since").hidden, false);
  assert.equal(p.$("since").textContent, "Counted since 3 Dec 00:00");
});

test("a history that started today says the time alone", async () => {
  const p = await filled("12-04 15:05", 8150, ring(row("12-04 14:40", 8000)),
    ring(row("12-04 14:40", 8000), row("12-04 14:45", 8020), row("12-04 15:00", 8100)), ring(row("12-04 14:40", 8000), row("12-04 15:00", 8100)));
  assert.equal(p.$("since").textContent, "Counted since 14:40");
  assert.equal(p.$("total-today").children[1].textContent, "150\u00a0Wh");
  p.click(p.$("view").children[2]); /* the month: its scale is in Wh too while it stays under a kWh */
  assert.equal(p.$("unit").textContent, "Wh");
  assert.deepEqual(p.$("lines").children.map((e) => e.textContent), ["150", "100", "50", "0"]);
  assert.equal(p.$("bar-what").textContent, "150\u00a0Wh");
});

test("with history from before this month nothing is said about since when", async () => {
  const p = await filled("12-04 15:05", 8150, ring(row("11-30 00:00", 500), row("12-03 00:00", 1000), row("12-04 00:00", 5000)), QUARTERS, HOURS);
  assert.equal(p.$("since").hidden, true);
});
