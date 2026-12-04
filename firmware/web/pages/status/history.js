/* The usage history as the page counts with it: the rows of /api/history and the
 * live counters as one line of readings, and the usage over any span of it.
 * Nothing here touches the page.
 *
 * A moment is an instant in milliseconds ("at"); the meter's clock said at + off
 * then. Days, weeks and months are worked out on that clock, as a date and time
 * written as if it were UTC ("wall"), whatever time zone the browser is in. */

var MINUTE_MS = 60000, QUARTER_MS = 15 * MINUTE_MS, HOUR_MS = 60 * MINUTE_MS, DAY_MS = 24 * HOUR_MS;
var COUNTERS = ["delivered_t1_wh", "delivered_t2_wh", "returned_t1_wh", "returned_t2_wh"];
var MONTHS_BACK = 2;            /* the views reach back to the first of the month, two months ago */
var LATE_MS = MINUTE_MS;        /* the record after a clock was set back is stamped this much late */
var GAS_MAX_L_PER_HOUR = 50000; /* more than a house's gas meter passes */
var NIGHT_FIRST_END = QUARTER_MS, NIGHT_LAST_END = 5 * HOUR_MS; /* the night's quarters end 00:15 to 05:00 */
var POWER_MAX_W = 65535;        /* where the device's own figures stop */
var ROWS_MAX = 400;             /* a ring holds 381 */

var known = function (value) { return value !== null && value !== undefined; };

/* "2026-12-04T15:00:00+01:00" as {at, off}; null for anything else. */
function parseTime(text) {
  var m = /^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d):(\d\d)([+-])(\d\d):(\d\d)$/.exec(text || "");
  if (!m) { return null; }
  var off = (m[7] === "-" ? -1 : 1) * (m[8] * 60 + +m[9]) * MINUTE_MS;
  return { at: Date.UTC(m[1], m[2] - 1, m[3], m[4], m[5], m[6]) - off, off: off };
}

function dayStart(wall) { return wall - wall % DAY_MS; }
/* Monday. */
function weekStart(wall) { return dayStart(wall) - (new Date(wall).getUTCDay() + 6) % 7 * DAY_MS; }
function monthStart(wall) { return addMonths(wall, 0); }
/* The first of the month, `n` months from `wall`'s. */
function addMonths(wall, n) {
  var date = new Date(wall);
  return Date.UTC(date.getUTCFullYear(), date.getUTCMonth() + n, 1);
}

/* A reading: the counters `values` names, a gas reading with its own time, the
 * day figures. `values` are the row of a ring by column name, or the live ones. */
function point(time, values, cut) {
  var gasTime = known(values.gas_l) ? parseTime(values.gas_time) : null;
  return { at: time.at, off: time.off, cut: cut,
    v: COUNTERS.map(function (name) { return known(values[name]) ? values[name] : null; }),
    gas: gasTime && { at: gasTime.at, off: gasTime.off, cut: false, v: [values.gas_l] },
    lowest: values.lowest_w, peak: values.peak_w };
}

/* The rows of a ring with those of a newer answer joined on: the ones after the
 * last row that both have. null when they have none in common: the ring is to
 * be asked for whole again. Never more rows than a ring holds. */
function joinRows(rows, newer) {
  var last = JSON.stringify(rows[rows.length - 1]);
  for (var i = newer.length - 1; i >= 0 && rows.length; i--) {
    if (JSON.stringify(newer[i]) === last) { return rows.concat(newer.slice(i + 1)).slice(-ROWS_MAX); }
  }
  return rows.length ? null : newer;
}

/* The rows of a ring as readings, as they were written. An answer is read once
 * and kept with it: the page draws with every telegram, a ring changes every
 * quarter of an hour. What comes back are copies, since the line sets its marks
 * on them. */
function ringPoints(ring) {
  if (!ring) { return []; }
  if (!ring.points) {
    ring.points = [];
    ring.rows.forEach(function (row) {
      var values = {};
      ring.columns.forEach(function (name, i) { values[name] = row[i]; });
      var time = parseTime(values.time);
      if (time) { ring.points.push(point(time, values, !!values.new_series)); }
    });
  }
  return ring.points.map(function (p) {
    return { at: p.at, off: p.off, cut: p.cut, v: p.v, gas: p.gas, lowest: p.lowest, peak: p.peak };
  });
}

/* What of a ring the page counts with. Rows from before `reach` (on the meter's
 * clock) or after `now` are left out, and so is a row that isn't earlier than
 * one written after it: the newest series wins. The mark of a row that was left
 * out moves to the next. */
function kept(points, reach, now) {
  var line = [], mark = false;
  points.forEach(function (p) {
    if (p.at + p.off < reach || p.at > now.at + LATE_MS) {
      mark = mark || p.cut;
      return;
    }
    while (line.length && line[line.length - 1].at >= p.at) { mark = line.pop().cut || mark; }
    p.cut = p.cut || mark;
    mark = false;
    line.push(p);
  });
  return line;
}

/* The gas readings of `points`, each at its own time. A new series, a reading
 * that fell and one that rose by more than a gas meter passes all start again. */
function gasLine(points) {
  var gas = [], cut = false;
  points.forEach(function (p) {
    cut = cut || p.cut;
    var g = p.gas, last = gas[gas.length - 1];
    if (!g) { return; }
    if (last && last.at === g.at) { return; } /* the same reading, in the next row too */
    while (gas.length && gas[gas.length - 1].at >= g.at) { gas.pop(); }
    last = gas[gas.length - 1];
    var rose = last ? g.v[0] - last.v[0] : 0;
    g.cut = cut || rose < 0 || !!last && rose > GAS_MAX_L_PER_HOUR * Math.max(1, (g.at - last.at) / HOUR_MS);
    cut = false;
    gas.push(g);
  });
  return gas;
}

/* One line of readings from the rings' rows ({quarter, hour, day}: answers of
 * /api/history, any of them may be missing) and the live values (the meter of
 * /api/status, or null): {points, gas, days, now, quarterFrom, hourFrom}.
 * `points` and `gas` are in time; `cut` on one says that what happened since
 * the one before it isn't known. `days`: the lowest and peak power of a day, by
 * its wall-clock start. `now`: the moment of the newest reading. */
function timeline(rings, live) {
  var written = [ringPoints(rings.day), ringPoints(rings.hour), ringPoints(rings.quarter)];
  var time = live && parseTime(live.time);
  /* Without live values, now is the newest row of the ring that is written most. */
  var now = time || (written[2].length ? written[2] : written[1].length ? written[1] : written[0]).slice(-1)[0];
  var line = { points: [], gas: [], days: {}, now: now ? { at: now.at, off: now.off } : null,
    quarterFrom: null, hourFrom: null };
  if (!now) { return line; }

  var reach = addMonths(now.at + now.off, -MONTHS_BACK);
  var rows = written.map(function (points) { return kept(points, reach, now); });
  line.hourFrom = rows[1].length ? rows[1][0].at : null;
  line.quarterFrom = rows[2].length ? rows[2][0].at : null;
  rows[0].forEach(function (p) {
    if (known(p.lowest) || known(p.peak)) {
      line.days[dayStart(p.at + p.off) - DAY_MS] = { lowest: known(p.lowest) ? p.lowest : null, peak: known(p.peak) ? p.peak : null };
    }
  });

  /* The same moment in two rings is one reading: the line is only cut there
   * when every ring says so (a ring may have had to bring its mark later). */
  var points = line.points;
  rows[0].concat(rows[1], rows[2]).sort(function (a, b) { return a.at - b.at; }).forEach(function (p) {
    var last = points[points.length - 1];
    if (last && last.at === p.at) {
      p.cut = p.cut && last.cut;
      points[points.length - 1] = p;
    } else {
      points.push(p);
    }
  });
  if (time && (!points.length || time.at > points[points.length - 1].at)) {
    var here = point(time, live, false);
    if (here.v.some(known)) { points.push(here); }
  }
  /* A counter that fell without a mark: nothing is subtracted across it. */
  points.forEach(function (p, i) {
    p.cut = p.cut || i > 0 && p.v.some(function (value, k) { return known(value) && value < points[i - 1].v[k]; });
  });
  line.gas = gasLine(points);
  return line;
}

/* How far the meter's clock was ahead of UTC around a moment: as the reading
 * nearest to it says, since the readings know whether it was summer time.
 * `wall`: the moment is on the meter's clock; else it is an instant. */
function offsetAt(line, moment, wall) {
  var off = line.now ? line.now.off : 0, nearest = Infinity;
  line.points.forEach(function (p) {
    var away = Math.abs(p.at + (wall ? p.off : 0) - moment);
    if (away < nearest) {
      nearest = away;
      off = p.off;
    }
  });
  return off;
}
/* The instant at which the meter's clock said `wall`, and the other way round. */
function instantOf(line, wall) { return wall - offsetAt(line, wall, true); }
function wallOf(line, at) { return at + offsetAt(line, at, false); }

/* What the counters of `points` (a line's points or its gas) rose by from
 * `from` to `to`: {v, estimate, since, any}. `v` has a figure per counter, null
 * for one that isn't there. Between two readings it is read in proportion to
 * time, and across a cut it is the sum of both sides: `estimate` says a figure
 * leans on either. A span that starts before the first reading counts from
 * there (`since`: that moment); one that ends after the last ends there.
 * `any` is false when the span has nothing in it. A reading taken at most
 * `lead` before `from` or `to` stands for it. */
function rise(points, from, to, lead) {
  var result = { v: [], estimate: false, since: null, any: false };
  var last = points.length - 1;
  if (last < 1) { return result; }
  var edge = function (at) {
    for (var i = last; lead && i >= 0; i--) {
      if (points[i].at <= at) { return at - points[i].at <= lead ? points[i].at : at; }
    }
    return at;
  };
  from = edge(from);
  to = Math.min(edge(to), points[last].at);
  var since = from < points[0].at ? points[0].at : null;
  from = Math.max(from, points[0].at);
  var v = points[0].v.map(function () { return null; }), estimate = false, any = false;
  for (var i = 1; i <= last; i++) {
    var a = points[i - 1], b = points[i];
    var lo = Math.max(from, a.at), hi = Math.min(to, b.at);
    if (hi <= lo) { continue; }
    if (b.cut || lo > a.at || hi < b.at) { estimate = true; }
    if (b.cut) { continue; }
    for (var k = 0; k < v.length; k++) {
      if (known(a.v[k]) && known(b.v[k])) {
        v[k] += (b.v[k] - a.v[k]) * (hi - lo) / (b.at - a.at);
        any = true;
      }
    }
  }
  return any ? { v: v, estimate: estimate, since: since, any: true } : result;
}

/* Today, yesterday, this week (from Monday) and this month, up to now. */
function totals(line, points, lead) {
  var now = line.now ? line.now.at : 0, wall = line.now ? now + line.now.off : 0, day = dayStart(wall);
  var since = function (start) { return rise(points, instantOf(line, start), now, lead); };
  return { today: since(day), yesterday: rise(points, instantOf(line, day - DAY_MS), instantOf(line, day), lead),
    week: since(weekStart(wall)), month: since(monthStart(wall)) };
}

/* A bar: the rise over a span, with the span. */
function bar(points, from, to, lead) {
  var b = rise(points, from, to, lead);
  b.from = from;
  b.to = to;
  return b;
}

/* How long a bar of the day that starts at `day` (wall) stands for: a quarter of
 * an hour while the quarter rows reach it, or are all there is; else an hour. */
function dayStep(line, day) {
  var quarters = line.quarterFrom, hours = line.hourFrom;
  return quarters !== null && (quarters <= instantOf(line, day) || hours === null || hours >= quarters) ?
    QUARTER_MS : HOUR_MS;
}

/* The bars of a day, each `step` long: 23 or 25 hours of them when the clock changes. */
function dayBars(line, points, day, step, lead) {
  var bars = [], end = instantOf(line, day + DAY_MS);
  for (var at = instantOf(line, day); at < end; at += step) { bars.push(bar(points, at, Math.min(at + step, end), lead)); }
  return bars;
}

/* A bar per day of the month that starts at `month` (wall). */
function monthBars(line, points, month, lead) {
  var bars = [];
  for (var day = month; day < addMonths(month, 1); day += DAY_MS) {
    bars.push(bar(points, instantOf(line, day), instantOf(line, day + DAY_MS), lead));
  }
  return bars;
}

/* Standby as the device works it out: the lowest whole quarter-hour without
 * return that ended from 00:15 to 05:00, here of the latest night that has
 * one: {w, day}. Without such a quarter, what the newest day row says; else null. */
function standby(line) {
  var best = null;
  line.points.forEach(function (b, i) {
    var a = line.points[i - 1], end = b.at + b.off, time = end % DAY_MS;
    if (!a || b.cut || b.at - a.at !== QUARTER_MS || end % QUARTER_MS ||
        time < NIGHT_FIRST_END || time > NIGHT_LAST_END) {
      return;
    }
    var used = rise([a, b], a.at, b.at, 0).v;
    if (!known(used[0]) && !known(used[1]) || used[2] + used[3] > 0) { return; }
    var w = Math.min((used[0] + used[1]) * 4, POWER_MAX_W), day = end - time;
    if (!best || day > best.day || day === best.day && w < best.w) { best = { w: w, day: day }; }
  });
  if (best) { return best; }
  Object.keys(line.days).forEach(function (day) {
    var lowest = line.days[day].lowest;
    if (known(lowest) && (!best || +day > best.day)) { best = { w: lowest, day: +day }; }
  });
  return best;
}
