"use strict";
const assert = require("node:assert/strict");
const { test } = require("node:test");
const { load } = require("./helpers.js");

const h = load(["pages/status/history.js"]);
const plain = (value) => JSON.parse(JSON.stringify(value));

const COLUMNS = ["time", "delivered_t1_wh", "delivered_t2_wh", "returned_t1_wh", "returned_t2_wh",
  "gas_l", "gas_time", "lowest_w", "peak_w", "new_series"];
const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR;

/* "12-04 15:00" in December 2026, winter time; "S10-25 02:00" is summer time. */
function stamp(text) {
  const summer = text[0] === "S";
  const [date, time] = text.replace("S", "").split(" ");
  return "2026-" + date + "T" + time + ":00+0" + (summer ? 2 : 1) + ":00";
}
const at = (text) => h.parseTime(stamp(text)).at;
const wall = (text) => Date.UTC(2026, text.slice(0, 2) - 1, +text.slice(3, 5), +text.slice(6, 8), +text.slice(9, 11));

/* A row: the time, tariff 1 used, and whatever else is given. */
function row(time, used, more) {
  more = more || {};
  return [stamp(time), used, more.t2 === undefined ? 1000 : more.t2, more.r1 === undefined ? 0 : more.r1, 0,
    more.gas === undefined ? null : more.gas, more.gasTime ? stamp(more.gasTime) : null,
    more.lowest === undefined ? null : more.lowest, more.peak === undefined ? null : more.peak, !!more.mark];
}
const ring = (...rows) => ({ columns: COLUMNS, rows });
const live = (time, used, more) => Object.assign({ time: stamp(time), delivered_t1_wh: used, delivered_t2_wh: 1000,
  returned_t1_wh: 0, returned_t2_wh: 0 }, more || {});
const times = (points) => plain(points).map((p) => new Date(p.at + p.off).toISOString().slice(5, 16).replace("T", " "));
const used = (r) => r.v[0];

test("a time is read as the meter wrote it", () => {
  assert.deepEqual(plain(h.parseTime("2026-12-04T15:00:00+01:00")), { at: Date.UTC(2026, 11, 4, 14), off: HOUR });
  assert.deepEqual(plain(h.parseTime("2026-07-15T14:31:00+02:00")), { at: Date.UTC(2026, 6, 15, 12, 31), off: 2 * HOUR });
  assert.equal(h.parseTime(null), null);
  assert.equal(h.parseTime("yesterday"), null);
});

test("the three rings are one line of readings, and now is its last", () => {
  const line = h.timeline({
    quarter: ring(row("12-04 14:45", 130), row("12-04 15:00", 140), row("12-04 15:15", 150)),
    hour: ring(row("12-04 13:00", 110), row("12-04 14:00", 120), row("12-04 15:00", 140)),
    day: ring(row("12-03 00:00", 10), row("12-04 00:00", 50, { lowest: 68, peak: 1840 })),
  }, live("12-04 15:20", 153));
  assert.deepEqual(times(line.points), ["12-03 00:00", "12-04 00:00", "12-04 13:00", "12-04 14:00",
    "12-04 14:45", "12-04 15:00", "12-04 15:15", "12-04 15:20"]);
  assert.deepEqual(plain(line.points[5].v), [140, 1000, 0, 0]);
  assert.deepEqual(plain(line.points[7].v), [153, 1000, 0, 0]);
  assert.deepEqual(plain(line.now), { at: at("12-04 15:20"), off: HOUR });
  assert.equal(line.quarterFrom, at("12-04 14:45"));
  assert.deepEqual(plain(line.days), { [wall("12-03 00:00")]: { lowest: 68, peak: 1840 } });
});

test("without an answer from Piepr the newest row is now", () => {
  const line = h.timeline({ hour: ring(row("12-04 13:00", 110), row("12-04 14:00", 120)) }, null);
  assert.equal(line.now.at, at("12-04 14:00"));
  assert.equal(h.timeline({}, null).now, null);
  assert.equal(h.timeline({ day: ring() }, null).points.length, 0);
});

test("a record stamped a minute late is not behind now", () => {
  const rings = { quarter: ring(row("12-04 14:45", 130), row("12-04 15:01", 141)) };
  let line = h.timeline(rings, live("12-04 15:00", 141));
  assert.deepEqual(times(line.points), ["12-04 14:45", "12-04 15:01"]);
  line = h.timeline(rings, live("12-04 15:02", 143));
  assert.deepEqual(times(line.points), ["12-04 14:45", "12-04 15:01", "12-04 15:02"]);
});

test("rows ahead of now are left out: a clock that ran ahead", () => {
  const line = h.timeline({ quarter: ring(row("12-04 14:45", 130), row("12-04 15:00", 140), row("12-04 15:15", 150)) },
    live("12-04 14:50", 152));
  assert.deepEqual(times(line.points), ["12-04 14:45", "12-04 14:50"]);
});

test("the newest series wins where two overlap", () => {
  const line = h.timeline({
    day: ring(row("11-25 00:00", 10), row("11-26 00:00", 20), row("11-27 00:00", 30), row("11-28 00:00", 40),
      row("11-26 12:00", 45, { mark: true }), row("11-27 00:00", 50), row("11-29 00:00", 60)),
  }, null);
  assert.deepEqual(times(line.points), ["11-25 00:00", "11-26 00:00", "11-26 12:00", "11-27 00:00", "11-29 00:00"]);
  assert.deepEqual(plain(line.points).map((p) => p.cut), [false, false, true, false, false]);
  assert.equal(line.points[3].v[0], 50);
});

test("a row from before what the page can show speaks for nothing, and its mark moves on", () => {
  const old = ["2000-01-01T00:05:00+01:00", 5, 1000, 0, 0, null, null, null, null, true];
  const line = h.timeline({
    day: ring(row("09-30 00:00", 1), row("10-01 00:00", 10), row("12-01 00:00", 100), old, row("12-04 00:00", 400)),
  }, live("12-04 15:20", 450));
  assert.deepEqual(times(line.points), ["10-01 00:00", "12-01 00:00", "12-04 00:00", "12-04 15:20"]);
  assert.deepEqual(plain(line.points).map((p) => p.cut), [false, false, true, false]);
});

test("a mark that came late in one ring doesn't cut where another ring went on", () => {
  const line = h.timeline({
    quarter: ring(row("12-04 12:00", 100), row("12-04 12:07", 5000, { mark: true }), row("12-04 12:15", 5002),
      row("12-04 13:00", 5010)),
    hour: ring(row("12-04 11:00", 90), row("12-04 12:00", 100), row("12-04 13:00", 5010, { mark: true })),
  }, null);
  assert.deepEqual(times(line.points), ["12-04 11:00", "12-04 12:00", "12-04 12:07", "12-04 12:15", "12-04 13:00"]);
  assert.deepEqual(plain(line.points).map((p) => p.cut), [false, false, true, false, false]);
  const alone = h.timeline({ hour: ring(row("12-04 12:00", 100), row("12-04 13:00", 5010, { mark: true })) }, null);
  assert.equal(alone.points[1].cut, true);
});

test("the mark of a row that a later one replaces is not lost", () => {
  /* A series that started on a clock that was ahead; the next row is from before it. */
  const line = h.timeline({ hour: ring(row("12-04 10:00", 100), row("12-04 14:00", 5000, { mark: true }),
    row("12-04 11:00", 5005)) }, null);
  assert.deepEqual(times(line.points), ["12-04 10:00", "12-04 11:00"]);
  assert.equal(line.points[1].cut, true);
  const later = h.timeline({ hour: ring(row("12-04 10:00", 100), row("12-04 14:00", 5000, { mark: true }),
    row("12-04 11:00", 5005)) }, live("12-04 15:00", 5050));
  assert.deepEqual(times(later.points), ["12-04 10:00", "12-04 11:00", "12-04 15:00"]);
  assert.deepEqual(plain(later.points).map((p) => p.cut), [false, true, false]);
});

test("live values without a time, or without counters, add nothing", () => {
  const rings = { hour: ring(row("12-04 13:00", 110), row("12-04 14:00", 120)) };
  let line = h.timeline(rings, { delivered_t1_wh: 500 });
  assert.equal(line.points.length, 2);
  assert.equal(line.now.at, at("12-04 14:00"));
  line = h.timeline(rings, { time: stamp("12-04 15:00") });
  assert.equal(line.points.length, 2);
  assert.equal(line.now.at, at("12-04 15:00"));
});

test("usage is the difference of two readings, per counter", () => {
  const line = h.timeline({ hour: ring(row("12-04 13:00", 110, { t2: 500, r1: 7 }), row("12-04 14:00", 120, { t2: 530, r1: 7 }),
    row("12-04 15:00", 140, { t2: 530, r1: 9 })) }, null);
  let r = h.rise(line.points, at("12-04 13:00"), at("12-04 15:00"), 0);
  assert.deepEqual(plain(r), { v: [30, 30, 2, 0], estimate: false, since: null, any: true });
  r = h.rise(line.points, at("12-04 14:00"), at("12-04 15:00"), 0);
  assert.deepEqual(plain(r.v), [20, 0, 2, 0]);
});

test("between two readings it is read in proportion to time, and is an estimate", () => {
  const line = h.timeline({ hour: ring(row("12-04 13:00", 100), row("12-04 14:00", 160), row("12-04 15:00", 200)) }, null);
  const r = h.rise(line.points, at("12-04 13:30"), at("12-04 15:00"), 0);
  assert.equal(used(r), 70);
  assert.equal(r.estimate, true);
  assert.equal(h.rise(line.points, at("12-04 13:00"), at("12-04 14:00"), 0).estimate, false);
  assert.equal(used(h.rise(line.points, at("12-04 13:15"), at("12-04 13:45"), 0)), 30);
});

test("a span that starts before the history counts from its first reading and says so", () => {
  const line = h.timeline({ quarter: ring(row("12-04 15:23", 100), row("12-04 15:30", 104), row("12-04 15:45", 110)) }, null);
  const r = h.rise(line.points, at("12-04 00:00"), at("12-04 15:45"), 0);
  assert.equal(used(r), 10);
  assert.equal(r.since, at("12-04 15:23"));
  assert.equal(r.estimate, false);
  assert.equal(h.rise(line.points, at("12-04 15:23"), at("12-04 15:45"), 0).since, null);
});

test("a span with nothing in it has no figure", () => {
  const line = h.timeline({ quarter: ring(row("12-04 15:30", 104), row("12-04 15:45", 110)) }, null);
  for (const [from, to] of [["12-04 10:00", "12-04 11:00"], ["12-04 16:00", "12-04 17:00"], ["12-04 15:45", "12-04 16:00"]]) {
    const r = h.rise(line.points, at(from), at(to), 0);
    assert.equal(r.any, false);
    assert.deepEqual(plain(r.v), []);
    assert.equal(r.since, null);
  }
});

test("across a new series it is the sum of both sides, an estimate", () => {
  const line = h.timeline({ quarter: ring(row("12-04 14:00", 100), row("12-04 14:15", 110),
    row("12-04 14:40", 5000, { mark: true }), row("12-04 14:45", 5003), row("12-04 15:00", 5010)) }, null);
  let r = h.rise(line.points, at("12-04 14:00"), at("12-04 15:00"), 0);
  assert.equal(used(r), 20);
  assert.equal(r.estimate, true);
  r = h.rise(line.points, at("12-04 14:40"), at("12-04 15:00"), 0); /* from the mark on: nothing missing */
  assert.equal(used(r), 10);
  assert.equal(r.estimate, false);
  r = h.rise(line.points, at("12-04 14:00"), at("12-04 14:15"), 0);
  assert.equal(r.estimate, false);
});

test("a counter that fell without a mark is not subtracted", () => {
  const line = h.timeline({ quarter: ring(row("12-04 14:00", 100), row("12-04 14:15", 110), row("12-04 14:30", 20),
    row("12-04 14:45", 25)) }, null);
  const r = h.rise(line.points, at("12-04 14:00"), at("12-04 14:45"), 0);
  assert.equal(used(r), 15);
  assert.equal(r.estimate, true);
});

test("a counter the meter doesn't have stays out of it", () => {
  const rows = [row("12-04 14:00", 100), row("12-04 14:15", 110)];
  rows[0][2] = rows[1][2] = null;
  const r = h.rise(h.timeline({ quarter: ring(...rows) }, null).points, at("12-04 14:00"), at("12-04 14:15"), 0);
  assert.equal(r.v[0], 10);
  assert.equal(r.v[1] == null, true);
});

test("days, weeks and months are the meter's, in any time zone of the browser", () => {
  const friday = wall("12-04 15:20");
  assert.equal(h.dayStart(friday), wall("12-04 00:00"));
  assert.equal(h.dayStart(wall("12-04 00:00")), wall("12-04 00:00"));
  assert.equal(h.weekStart(friday), wall("11-30 00:00")); /* a Monday */
  assert.equal(h.weekStart(wall("11-30 00:00")), wall("11-30 00:00"));
  assert.equal(h.weekStart(wall("12-06 23:59")), wall("11-30 00:00")); /* Sunday */
  assert.equal(h.monthStart(friday), wall("12-01 00:00"));
  assert.equal(h.addMonths(wall("12-01 00:00"), -2), wall("10-01 00:00"));
  assert.equal(h.addMonths(wall("12-01 00:00"), 1), Date.UTC(2027, 0, 1));
  assert.equal(h.addMonths(Date.UTC(2027, 0, 1), -2), wall("11-01 00:00"));

  const before = process.env.TZ;
  process.env.TZ = "Pacific/Auckland";
  const far = load(["pages/status/history.js"]);
  assert.equal(far.dayStart(friday), wall("12-04 00:00"));
  assert.equal(far.weekStart(friday), wall("11-30 00:00"));
  assert.equal(far.monthStart(friday), wall("12-01 00:00"));
  assert.equal(far.parseTime(stamp("12-04 15:00")).at, Date.UTC(2026, 11, 4, 14));
  if (before === undefined) { delete process.env.TZ; } else { process.env.TZ = before; }
});

test("a moment on the meter's clock, in summer and in winter", () => {
  const line = h.timeline({ day: ring(row("S10-24 00:00", 10), row("S10-25 00:00", 20), row("10-26 00:00", 30),
    row("10-27 00:00", 40)) }, null);
  assert.equal(h.instantOf(line, wall("10-24 00:00")), Date.UTC(2026, 9, 23, 22));
  assert.equal(h.instantOf(line, wall("10-25 00:00")), Date.UTC(2026, 9, 24, 22));
  assert.equal(h.instantOf(line, wall("10-26 00:00")), Date.UTC(2026, 9, 25, 23));
  assert.equal(h.instantOf(line, wall("10-27 00:00")), Date.UTC(2026, 9, 26, 23));
});

test("the meter's clock at an instant", () => {
  const line = h.timeline({ quarter: ring(row("S10-25 02:45", 110), row("10-25 02:00", 120)) }, null);
  assert.equal(h.wallOf(line, at("S10-25 02:45")), wall("10-25 02:45"));
  assert.equal(h.wallOf(line, at("S10-25 02:45") + 15 * MIN), wall("10-25 02:00"));
  assert.equal(h.wallOf(line, at("10-25 02:00") + 5 * HOUR), wall("10-25 07:00"));
  assert.equal(h.wallOf(h.timeline({}, null), 5 * HOUR), 5 * HOUR);
});

test("newer rows are joined on after the last row both have", () => {
  const rows = [row("12-04 14:00", 1), row("12-04 14:15", 2), row("12-04 14:30", 3)];
  const newer = [row("12-04 14:15", 2), row("12-04 14:30", 3), row("12-04 14:45", 4), row("12-04 15:00", 5)];
  assert.deepEqual(plain(h.joinRows(rows, newer)).map((r) => r[1]), [1, 2, 3, 4, 5]);
  assert.deepEqual(plain(h.joinRows(rows, rows.slice(1))).map((r) => r[1]), [1, 2, 3]);
  assert.equal(h.joinRows(rows, newer.slice(2)), null); /* a gap: ask for the whole ring again */
  assert.equal(h.joinRows(rows, []), null);
  assert.deepEqual(plain(h.joinRows([], newer)).map((r) => r[1]), [2, 3, 4, 5]);
  /* A page that stays open doesn't keep more than a ring holds. */
  const many = [];
  for (let i = 0; i < 400; i++) { many.push([i]); }
  const joined = h.joinRows(many, [[399], [400], [401]]);
  assert.equal(joined.length, 400);
  assert.deepEqual(plain([joined[0], joined[399]]), [[2], [401]]);
});

/* A day of quarter rows from 00:00 on, `wh` more in each. */
function quarters(day, count, wh, startAt) {
  const rows = [];
  for (let i = 0; i <= count; i++) {
    const minute = i * 15;
    const hh = String(Math.floor(minute / 60) % 24).padStart(2, "0"), mm = String(minute % 60).padStart(2, "0");
    const date = minute >= 1440 ? day.slice(0, 3) + String(+day.slice(3) + 1).padStart(2, "0") : day;
    rows.push(row(date + " " + hh + ":" + mm, (startAt || 0) + i * wh));
  }
  return rows;
}

test("the totals of today, yesterday, this week and this month", () => {
  const line = h.timeline({
    day: ring(row("11-28 00:00", 100), row("11-29 00:00", 200), row("11-30 00:00", 300), row("12-01 00:00", 400),
      row("12-02 00:00", 500), row("12-03 00:00", 600), row("12-04 00:00", 700)),
  }, live("12-04 15:20", 742));
  const t = h.totals(line, line.points, 0);
  assert.equal(used(t.today), 42);
  assert.equal(used(t.yesterday), 100);
  assert.equal(used(t.week), 442);
  assert.equal(used(t.month), 342);
  assert.equal(t.today.estimate || t.week.estimate || t.month.estimate || t.yesterday.estimate, false);
  assert.equal(t.month.since, null);
});

test("a total that starts before the history says since when", () => {
  const line = h.timeline({ quarter: ring(row("12-04 15:23", 100), row("12-04 15:30", 104)) }, live("12-04 15:40", 110));
  const t = h.totals(line, line.points, 0);
  assert.equal(used(t.today), 10);
  assert.equal(t.today.since, at("12-04 15:23"));
  assert.equal(t.month.since, at("12-04 15:23"));
  assert.equal(t.yesterday.any, false);
});

test("a day has a bar per quarter-hour while the quarters reach it", () => {
  const line = h.timeline({ quarter: ring(...quarters("12-03", 96, 25), ...quarters("12-04", 61, 30, 2425).slice(1)) },
    live("12-04 15:20", 2425 + 61 * 30 + 9));
  assert.equal(h.dayStep(line, wall("12-03 00:00")), 15 * MIN);
  let bars = h.dayBars(line, line.points, wall("12-03 00:00"), 15 * MIN, 0);
  assert.equal(bars.length, 96);
  assert.deepEqual(plain(bars[0]), { from: at("12-03 00:00"), to: at("12-03 00:15"), v: [25, 0, 0, 0], estimate: false,
    since: null, any: true });
  assert.equal(used(bars[95]), 25);

  bars = h.dayBars(line, line.points, wall("12-04 00:00"), 15 * MIN, 0);
  assert.equal(bars.length, 96);
  assert.equal(used(bars[60]), 30);
  assert.equal(used(bars[61]), 9); /* the quarter that is running: what there is so far */
  assert.equal(bars[61].estimate, false);
  assert.equal(bars[62].any, false);
});

test("a day the quarters no longer reach has a bar per hour", () => {
  const hours = [];
  for (let i = 0; i <= 24; i++) {
    hours.push(row(i < 24 ? "12-01 " + String(i).padStart(2, "0") + ":00" : "12-02 00:00", i * 100));
  }
  const line = h.timeline({ hour: ring(...hours), quarter: ring(...quarters("12-03", 96, 25, 5000)) }, null);
  assert.equal(h.dayStep(line, wall("12-01 00:00")), HOUR);
  assert.equal(h.dayStep(line, wall("12-03 00:00")), 15 * MIN);
  const bars = h.dayBars(line, line.points, wall("12-01 00:00"), HOUR, 0);
  assert.equal(bars.length, 24);
  assert.equal(used(bars[23]), 100);
  assert.equal(bars[23].estimate, false);
});

test("on the first day the quarters are all there is", () => {
  const line = h.timeline({ quarter: ring(row("12-04 15:23", 100), row("12-04 15:30", 104)),
    hour: ring(row("12-04 15:23", 100)) }, live("12-04 15:40", 110));
  assert.equal(h.dayStep(line, wall("12-04 00:00")), 15 * MIN);
});

test("the days the clock changes have 23 and 25 hours", () => {
  const rows = [];
  for (let i = 0; i <= 12; i++) { /* 00:00 to 02:45 summer time, then 02:00 winter time */
    const minute = i * 15;
    rows.push(row((i < 12 ? "S" : "") + "10-25 0" + (i < 12 ? Math.floor(minute / 60) : 2) + ":" +
      String(i < 12 ? minute % 60 : 0).padStart(2, "0"), i * 10));
  }
  rows.push(row("10-25 02:15", 130), row("10-26 00:00", 1000));
  const line = h.timeline({ quarter: ring(row("S10-24 23:45", -10), ...rows) }, null);
  const bars = h.dayBars(line, line.points, wall("10-25 00:00"), 15 * MIN, 0);
  assert.equal(bars.length, 100);
  assert.equal(used(bars[11]), 10); /* 02:45 summer time to 02:00 winter time */
  assert.equal(used(bars[12]), 10);
  assert.equal(bars[11].estimate, false);

  const spring = h.timeline({ day: ring(["2026-03-29T00:00:00+01:00", 0, 0, 0, 0, null, null, null, null, false],
    ["2026-03-30T00:00:00+02:00", 230, 0, 0, 0, null, null, null, null, false]) }, null);
  assert.equal(h.dayBars(spring, spring.points, Date.UTC(2026, 2, 29), HOUR, 0).length, 23);
});

test("a month has a bar per day", () => {
  const line = h.timeline({
    day: ring(row("12-02 00:00", 500), row("12-03 00:00", 600), row("12-04 00:00", 750)),
  }, live("12-04 15:20", 792));
  const bars = h.monthBars(line, line.points, wall("12-01 00:00"), 0);
  assert.equal(bars.length, 31);
  assert.equal(bars[0].any, false);
  assert.deepEqual(plain(bars.slice(1, 4)).map((b) => b.v[0]), [100, 150, 42]);
  assert.equal(bars[3].from, at("12-04 00:00"));
  assert.equal(bars[4].any, false);
  assert.equal(h.monthBars(line, line.points, wall("11-01 00:00"), 0).length, 30);
  assert.equal(h.monthBars(line, line.points, Date.UTC(2028, 1, 1), 0).length, 29);
});

test("time away is one amount, spread and marked as an estimate", () => {
  const line = h.timeline({
    day: ring(row("12-01 00:00", 100), row("12-04 00:00", 400)),
  }, null);
  const bars = h.monthBars(line, line.points, wall("12-01 00:00"), 0);
  assert.deepEqual(plain(bars.slice(0, 3)).map((b) => [Math.round(b.v[0]), b.estimate]), [[100, true], [100, true], [100, true]]);
});

test("gas is placed at its own time: a meter that reads it on the hour", () => {
  const line = h.timeline({
    hour: ring(row("12-04 13:00", 1, { gas: 1000, gasTime: "12-04 12:00" }), row("12-04 14:00", 2, { gas: 1040, gasTime: "12-04 13:00" }),
      row("12-04 15:00", 3, { gas: 1100, gasTime: "12-04 14:00" })),
    quarter: ring(row("12-04 15:15", 4, { gas: 1100, gasTime: "12-04 14:00" })),
  }, live("12-04 15:20", 5, { gas_l: 1130, gas_time: stamp("12-04 15:00") }));
  assert.deepEqual(plain(line.gas).map((p) => [new Date(p.at + HOUR).toISOString().slice(11, 16), p.v[0]]),
    [["12:00", 1000], ["13:00", 1040], ["14:00", 1100], ["15:00", 1130]]);
  const bars = h.dayBars(line, line.gas, wall("12-04 00:00"), HOUR, 15 * MIN);
  assert.equal(bars.length, 24);
  assert.deepEqual(plain(bars.slice(11, 16)).map((b) => [b.any ? b.v[0] : null, b.estimate]),
    [[null, false], [40, false], [60, false], [30, false], [null, false]]); /* the hour that is running: no figure yet */
});

test("gas that is read every few minutes counts for the hour it was read before", () => {
  const line = h.timeline({
    hour: ring(row("12-04 13:00", 1, { gas: 1000, gasTime: "12-04 12:55" }), row("12-04 14:00", 2, { gas: 1040, gasTime: "12-04 13:55" }),
      row("12-04 15:00", 3, { gas: 1100, gasTime: "12-04 14:50" })),
  }, live("12-04 15:20", 5, { gas_l: 1112, gas_time: stamp("12-04 15:15") }));
  const bars = h.dayBars(line, line.gas, wall("12-04 00:00"), HOUR, 15 * MIN);
  assert.deepEqual(plain(bars.slice(13, 16)).map((b) => [b.v[0], b.estimate]), [[40, false], [60, false], [12, false]]);
  /* Without that leeway every one of them would be read between. */
  assert.equal(h.dayBars(line, line.gas, wall("12-04 00:00"), HOUR, 0)[13].estimate, true);
});

test("a day of gas from day rows runs from the last reading before midnight", () => {
  const line = h.timeline({
    day: ring(row("12-02 00:00", 1, { gas: 5000, gasTime: "12-01 23:00" }), row("12-03 00:00", 2, { gas: 5900, gasTime: "12-02 23:00" }),
      row("12-04 00:00", 3, { gas: 7000, gasTime: "12-03 23:00" })),
  }, null);
  const bars = h.monthBars(line, line.gas, wall("12-01 00:00"), HOUR);
  assert.deepEqual(plain(bars.slice(1, 3)).map((b) => [b.v[0], b.estimate]), [[900, false], [1100, false]]);
});

test("gas that fell, or rose more than a meter can pass, is no figure", () => {
  const line = h.timeline({
    hour: ring(row("12-04 10:00", 1, { gas: 1000, gasTime: "12-04 10:00" }), row("12-04 11:00", 2, { gas: 1040, gasTime: "12-04 11:00" }),
      row("12-04 12:00", 3, { gas: 40, gasTime: "12-04 12:00" }), row("12-04 13:00", 4, { gas: 90, gasTime: "12-04 13:00" }),
      row("12-04 14:00", 5, { gas: 50091, gasTime: "12-04 14:00" }), row("12-04 16:00", 6, { gas: 150091, gasTime: "12-04 16:00" })),
  }, null);
  const r = (from, to) => h.rise(line.gas, at(from), at(to), 0);
  assert.equal(r("12-04 10:00", "12-04 11:00").v[0], 40);
  assert.equal(r("12-04 11:00", "12-04 12:00").any, false); /* another gas meter */
  assert.equal(r("12-04 12:00", "12-04 13:00").v[0], 50);
  assert.equal(r("12-04 13:00", "12-04 14:00").any, false); /* 50.001 m³ in an hour */
  assert.equal(r("12-04 14:00", "12-04 16:00").v[0], 100000); /* 50 m³ an hour for two */
  assert.equal(r("12-04 10:00", "12-04 16:00").v[0], 100090);
  assert.equal(r("12-04 10:00", "12-04 16:00").estimate, true);

  /* Per hour, an hour at least: 5 m³ in five minutes is a boiler heating up. */
  const quick = h.timeline({ quarter: ring(row("12-04 10:00", 1, { gas: 1000, gasTime: "12-04 09:55" }),
    row("12-04 10:15", 2, { gas: 6000, gasTime: "12-04 10:00" })) }, null);
  assert.equal(h.rise(quick.gas, at("12-04 09:55"), at("12-04 10:00"), 0).v[0], 5000);
});

test("a new series is a period without a gas figure too", () => {
  let line = h.timeline({
    hour: ring(row("12-04 10:00", 1, { gas: 1000, gasTime: "12-04 10:00" }), row("12-04 11:00", 2, { gas: 1040, gasTime: "12-04 11:00" }),
      row("12-04 11:20", 3, { gas: 2000, gasTime: "12-04 11:15", mark: true }), row("12-04 12:00", 4, { gas: 2030, gasTime: "12-04 12:00" })),
  }, null);
  const r = (from, to) => h.rise(line.gas, at(from), at(to), 0);
  assert.equal(r("12-04 10:00", "12-04 11:00").v[0], 40);
  assert.equal(r("12-04 11:00", "12-04 11:15").any, false);
  assert.equal(r("12-04 11:15", "12-04 12:00").v[0], 30);
  assert.deepEqual([r("12-04 10:00", "12-04 12:00").v[0], r("12-04 10:00", "12-04 12:00").estimate], [70, true]);

  /* The marked row may repeat the gas reading that was already there: the next one is cut. */
  line = h.timeline({
    hour: ring(row("12-04 11:00", 2, { gas: 1040, gasTime: "12-04 10:00" }), row("12-04 11:20", 3, { gas: 1040, gasTime: "12-04 10:00", mark: true }),
      row("12-04 12:00", 4, { gas: 1100, gasTime: "12-04 11:00" })),
  }, null);
  assert.equal(line.gas.length, 2);
  assert.equal(r("12-04 10:00", "12-04 11:00").any, false);
});

test("standby is the lowest whole night quarter without return of the latest night", () => {
  const night = (day, values) => values.map((wh, i) => row(day + " 0" + Math.floor(i / 4) + ":" + String(i % 4 * 15).padStart(2, "0"), wh));
  let line = h.timeline({ quarter: ring(...night("12-03", [0, 10, 20, 30, 40]), ...night("12-04", [1000, 1030, 1050, 1075, 1100])) }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 80, day: wall("12-04 00:00") });

  /* A quarter in which something was returned doesn't count, nor one after 05:00. */
  line = h.timeline({ quarter: ring(row("12-04 04:30", 100), row("12-04 04:45", 105, { r1: 1 }), row("12-04 05:00", 135, { r1: 1 }),
    row("12-04 05:15", 136, { r1: 1 })) }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 120, day: wall("12-04 00:00") });

  /* Not the quarter that ends at midnight, and not half an hour between two rows. */
  line = h.timeline({ quarter: ring(row("12-03 23:45", 100), row("12-04 00:00", 101), row("12-04 00:15", 121),
    row("12-04 02:00", 500), row("12-04 02:30", 502)) }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 80, day: wall("12-04 00:00") });

  /* A record off the quarter, or a new series, breaks its quarters. */
  line = h.timeline({ quarter: ring(row("12-04 01:00", 100), row("12-04 01:16", 101), row("12-04 01:30", 102),
    row("12-04 01:45", 103, { mark: true }), row("12-04 02:00", 140)) }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 148, day: wall("12-04 00:00") });
});

test("without such a quarter standby is the newest day row's, or nothing", () => {
  let line = h.timeline({
    day: ring(row("12-03 00:00", 1, { lowest: 70, peak: 900 }), row("12-04 00:00", 2, { lowest: 68, peak: 1840 })),
    quarter: ring(row("12-04 12:00", 3), row("12-04 12:15", 4)),
  }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 68, day: wall("12-03 00:00") });
  line = h.timeline({ day: ring(row("12-03 00:00", 1, { lowest: 70 }), row("12-04 00:00", 2, { peak: 1840 })) }, null);
  assert.deepEqual(plain(h.standby(line)), { w: 70, day: wall("12-02 00:00") });
  line = h.timeline({ quarter: ring(row("12-04 12:00", 3), row("12-04 12:15", 4)) }, null);
  assert.equal(h.standby(line), null);
});

test("a mark the line set on a reading doesn't stay for the next line", () => {
  /* The day's reading is lower than the hour before it, until that hour is read again. */
  const day = ring(row("12-04 00:00", 100, { gas: 400, gasTime: "12-04 00:00" }));
  let line = h.timeline({ day, hour: ring(row("12-03 23:00", 900, { gas: 500, gasTime: "12-03 23:00" })) }, live("12-04 00:05", 101));
  assert.deepEqual([line.points[1].cut, line.gas[1].cut], [true, true]);
  line = h.timeline({ day, hour: ring(row("12-03 23:00", 90, { gas: 300, gasTime: "12-03 23:00" })) }, live("12-04 00:05", 101));
  assert.deepEqual([line.points[1].cut, line.gas[1].cut], [false, false]);
});
