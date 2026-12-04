/* The Usage section: totals and bars of what the house used, from the history
 * Piepr keeps (/api/history) and the live counters. history.js does the counting. */

var HISTORY_TIMEOUT_MS = 10000; /* a whole ring takes longer than the status does */
var HISTORY_RETRY_MS = 30000;   /* after a request that failed */
/* How many rows are asked of a ring the first time (the days as far as the views
 * reach, the others whole), and from then on: its newest. */
var FIRST = { day: 100 };
var NEWEST = { day: 3, quarter: 8, hour: 4 };
/* How long before its bar ends the gas of that bar may have been read: a day's
 * or a month's up to an hour (history.js), an hour's up to a quarter. */
var GAS_LEAD_MS = HOUR_MS, GAS_HOUR_LEAD_MS = QUARTER_MS;
var FINE_PX = 4;                /* a bar per quarter-hour needs this much room */
var UNIT = { e: "kWh", g: "m³" };

var rings = {};                 /* the answers so far, by resolution */
var due = { day: 0, quarter: 0, hour: 0 }; /* when each is asked for again, as Date.now() says it */
var asking = false;
var live = null, counted = null; /* the meter's values, and the telegram count they came with */
var line = null;                /* the line of readings on the page */
var quarterSeen = null, minuteSeen = null;
var kind = "e", view = "day";   /* electricity or gas; hour, day or month */
var when = null;                /* the day or month in view, wall clock; null: the one now */
var picked = -1;                /* the bar whose figures are shown, or none */
var fine = true;                /* there is room for a bar per quarter-hour */
var marked = "", lined = "";    /* what stands under the bars, and behind them */
/* Worked out with every draw: */
var now = 0;                    /* the newest reading's time, wall clock */
var returns = false;            /* the house returns energy: a second column, a second colour */
var night = null;               /* the standby of the latest night */
var inView = null;              /* the bars in view: {list, whole, start, write} */
var barCount = 0;

/* One request at a time, none while nobody is looking, and the status waits for
 * it (status.js): Piepr answers one at a time, and a whole ring over weak WiFi
 * takes seconds. A failure leaves what is on the page and tries again later. */
function ask() {
  var name = Object.keys(due).filter(function (n) { return due[n] <= Date.now(); })[0];
  if (asking || document.hidden || !name) { return; }
  asking = true;
  due[name] = Infinity; /* until a new quarter-hour or minute, which may well start before the answer is in */
  var had = name !== "minute" && rings[name], rows = had ? NEWEST[name] : FIRST[name];
  getJson("api/history?resolution=" + name + (rows ? "&rows=" + rows : ""), HISTORY_TIMEOUT_MS)
    .then(function (answer) {
      var rows = had ? joinRows(had.rows, answer.rows) : answer.rows;
      if (rows) {
        answer.rows = rows;
        rings[name] = answer;
      } else { /* the page slept through more than the newest rows: the whole ring again */
        delete rings[name];
        due[name] = 0;
      }
      draw();
    })
    .catch(function () { /* no answer: the other rings wait as well, and the status is asked first */
      var later = Date.now() + HISTORY_RETRY_MS;
      due[name] = later;
      Object.keys(due).forEach(function (n) { due[n] = due[n] < later ? later : due[n]; });
    })
    .then(function () {
      asking = false;
      ask();
    });
}

/* Called with every answer of /api/status: the meter's values (null without a
 * telegram yet) and the count of telegrams. A new quarter-hour on the meter's
 * clock has new records; a new minute a new bar for the last hour. */
function usage(meter, count) {
  var time = meter && parseTime(meter.time);
  if (time) {
    var quarter = Math.floor((time.at + time.off) / QUARTER_MS), minute = Math.floor(time.at / MINUTE_MS);
    if (quarter !== quarterSeen && quarterSeen !== null) {
      Object.keys(NEWEST).forEach(function (name) { due[name] = 0; });
    }
    if (minute !== minuteSeen && view === "hour") { due.minute = 0; }
    quarterSeen = quarter;
    minuteSeen = minute;
  }
  ask();
  if (count !== counted) {
    counted = count;
    live = meter;
    draw();
  }
}

/* The sum of two counters' figures; null when neither is there. */
function both(a, b) { return known(a) || known(b) ? (a || 0) + (b || 0) : null; }

/* A figure as the page writes it, with its mark when it is an estimate. */
function figure(r, value, write) {
  return !r.any || value === null ? NONE : (r.estimate ? "≈ " : "") + write(value);
}
/* An amount given in Wh or litres: gas in m³, as the bill has it, electricity in
 * Wh up to a kWh, as the power at the top is in W up to a kW. And the same for
 * an amount in kWh or m³. */
function energy(value) { return kind === "g" ? amount(value / 1000, UNIT.g) : wattHours(value); }
function sizeText(value) { return energy(value * 1000); }

/* The pressed one of a row of choices. */
function press(id, value) {
  [].forEach.call($(id).children, function (button) { button.setAttribute("aria-pressed", button.value === value); });
}

function drawTotals() {
  var gas = kind === "g", today = dayStart(now);
  var all = totals(line, gas ? line.gas : line.points, gas ? GAS_LEAD_MS : 0);
  $("totals").className = returns ? "totals" : "totals one";
  var since = null; /* the first reading, when a total starts before it: the same moment for each */
  ["today", "yesterday", "week", "month"].forEach(function (name) {
    var r = all[name], cells = $("total-" + name).children;
    if (r.since !== null) { since = wallOf(line, r.since); }
    show(cells[1], figure(r, gas ? r.v[0] : both(r.v[0], r.v[1]), energy));
    show(cells[2], figure(r, both(r.v[2], r.v[3]), energy));
  });
  $("since").hidden = since === null;
  if (since !== null) {
    show("since", fill("[[Counted since {time}]]", { time: (dayStart(since) === today ? "" : dateText(since, true) + " ") + clock(since) }));
  }
  var lowest = gas ? null : night, row = $("total-standby");
  row.hidden = !lowest;
  if (lowest) {
    show(row.children[0].lastChild, lowest.day === today ? "" : " " + dateText(lowest.day, true));
    show(row.children[1], watts(lowest.w));
  }
}

/* The bars of the last hour: the mean power of each of its minutes. */
function minuteBars() {
  var rows = {}, list = [], end = line.now.at - line.now.at % MINUTE_MS;
  (rings.minute ? rings.minute.rows : []).forEach(function (row) {
    var time = parseTime(row[0]);
    if (time) { rows[time.at] = row; }
  });
  for (var at = end - HOUR_MS; at < end; at += MINUTE_MS) {
    var row = rows[at];
    list.push({ from: at, to: at + MINUTE_MS, any: !!row, estimate: false, up: row ? row[1] || 0 : 0, down: row ? row[2] || 0 : 0 });
  }
  return list;
}

/* A rise as a bar: `up` and `down` in what the view draws, energy or mean power.
 * The mean is over the part of the bar there are readings of, so the bar of the
 * quarter that is running doesn't look like a drop; a minute at least, since a
 * counter in whole Wh says little about less. */
function sized(b, power) {
  var gas = kind === "g", had = Math.min(b.to, line.now.at) - Math.max(b.from, line.points[0].at);
  var per = power && !gas ? HOUR_MS / Math.max(had, MINUTE_MS) : .001;
  b.up = b.any ? (gas ? b.v[0] : both(b.v[0], b.v[1]) || 0) * per : 0;
  b.down = b.any && !gas ? (both(b.v[2], b.v[3]) || 0) * per : 0;
  return b;
}

/* The colour of a kind of bar, with the word for it for a screen reader. */
function key(name, word) {
  var e = el("i", name);
  e.appendChild(el("span", "sr", word));
  return e;
}

/* Writes in `e` what was used and, when `back` isn't empty, what was returned,
 * each with its colour. What is already there is left alone. */
function pair(e, used, back) {
  if (e.pair === used + "/" + back) { return; }
  e.pair = used + "/" + back;
  e.textContent = "";
  if (back) { e.appendChild(key("key", "[[Used]]")); }
  e.appendChild(document.createTextNode(used));
  if (back) {
    e.appendChild(key("key back", "[[Returned]]"));
    e.appendChild(document.createTextNode(back));
  }
}

/* The figures of a bar, or of the whole period in view, on the line under the bars. */
function tell(b, period, write) {
  show("bar-when", period);
  pair($("bar-what"), figure(b, b.up, write), returns && b.any && known(b.down) ? write(b.down) : "");
}

/* There is room for a bar per quarter-hour of a day. */
function roomy() { return $("plot").clientWidth >= 96 * FINE_PX; }

/* The bars in view, the figures of all of them together, where the view
 * starts and how a figure of a bar is written. */
function barsInView() {
  var gas = kind === "g", points = gas ? line.gas : line.points, month = view === "month";
  var start = when === null ? month ? monthStart(now) : dayStart(now) : when;
  var list, whole;
  if (view === "hour") {
    list = minuteBars();
    var had = list.filter(function (b) { return b.any; });
    whole = { any: had.length > 0, estimate: false,
      up: Math.round(had.reduce(function (sum, b) { return sum + b.up - b.down; }, 0) / (had.length || 1)) };
  } else {
    list = month ? monthBars(line, points, start, gas ? GAS_LEAD_MS : 0) :
      dayBars(line, points, start, gas || !fine ? HOUR_MS : dayStep(line, start), gas ? GAS_HOUR_LEAD_MS : 0);
    whole = sized(bar(points, list[0].from, list[list.length - 1].to, gas ? GAS_LEAD_MS : 0), false);
    list.forEach(function (b) { sized(b, !month); });
  }
  return { list: list, whole: whole, start: start, write: month || gas ? sizeText : watts };
}

/* What a column of the bars is called: dimmed for an estimate, lit when picked. */
function mark(i) {
  var column = $("plot").children[i + 1], b = inView.list[i];
  var name = b ? (b.estimate ? "est" : "") + (i === picked ? " on" : "") : "";
  if (b && column.className !== name) { column.className = name; }
}

/* A bar's place and height, written only when it changed. */
function place(e, css) {
  if (e.css !== css) {
    e.css = css;
    e.style.cssText = css;
  }
}

/* The lines the bars are measured against, `up` above the line they stand on
 * and `down` under it, each with its value; above them, what they are in. */
function drawLines(up, down, step, power) {
  var top = Math.max(up, down) * step;
  var big = power && top >= 1000, small = !power && kind === "e" && top < 1; /* in kW from a kW, in Wh under a kWh */
  var by = big ? 1000 : small ? .001 : 1;
  var unit = power ? big ? "kW" : "W" : small ? "Wh" : UNIT[kind];
  var all = [up, down, step, unit].join();
  if (lined === all) { return; }
  lined = all;
  var lines = $("lines");
  show("unit", unit);
  lines.textContent = "";
  for (var k = up; k >= -down; k--) {
    lines.appendChild(el("span", k ? "" : "zero", onScale(Math.abs(k) * step / by, step / by))).style.top =
      ((up + down ? (up - k) / (up + down) : 1) * 100).toFixed(2) + "%"; /* nothing to show: the 0 is at the bottom, as the line is */
  }
}

/* The bars. Used stands on the line, returned hangs under it, on one scale of
 * round steps: of watts for power, of what a counter can tell apart for an amount. */
function drawPlot() {
  var list = inView.list, top = 0, bottom = 0, power = inView.write === watts;
  list.forEach(function (b) {
    top = Math.max(top, b.up);
    bottom = Math.max(bottom, b.down);
  });
  var step = roundStep(top + bottom, power ? 1 : .001);
  var up = Math.ceil(top / step - 1e-9), down = Math.ceil(bottom / step - 1e-9);
  var all = (up + down) * step || 1, part = function (value) { return (value / all * 100).toFixed(2) + "%"; };
  var plot = $("plot");
  while (plot.children.length - 1 > barCount) { plot.removeChild(plot.lastChild); }
  while (plot.children.length - 1 < barCount) {
    var column = plot.appendChild(el("span"));
    column.appendChild(el("b"));
    column.appendChild(el("b"));
  }
  plot.className = barCount > 48 ? "plot dense" : "plot";
  list.forEach(function (b, i) {
    var column = plot.children[i + 1];
    mark(i);
    place(column.firstChild, "bottom:" + part(down * step) + ";height:" + (b.up > 0 ? "max(1px," + part(b.up) + ")" : 0));
    place(column.lastChild, "top:" + part(up * step) + ";height:" + (b.down > 0 ? "max(1px," + part(b.down) + ")" : 0));
  });
  /* Nothing to show yet: the line the bars will stand on is at the bottom. */
  place($("base"), "top:" + (up + down ? part(up * step) : "100%"));
  drawLines(up, down, step, power);
}

/* Under the bars: the hours of a day and the quarters of an hour, each under the
 * moment it starts; the days of a month, each under its bar. */
function drawAxis() {
  var marks = [], middle = view === "month" ? .5 : 0;
  inView.list.forEach(function (b, i) {
    var wall = wallOf(line, b.from), date = new Date(wall);
    var text = view === "month" ? date.getUTCDate() % 7 === 1 && date.getUTCDate() :
      view === "day" ? wall % (6 * HOUR_MS) === 0 && date.getUTCHours() : wall % QUARTER_MS === 0 && clock(wall);
    if (text !== false && i / barCount < .92) { marks.push([i, String(text)]); }
  });
  var all = barCount + JSON.stringify(marks);
  if (marked === all) { return; }
  marked = all;
  var axis = $("axis");
  axis.textContent = "";
  marks.forEach(function (m) { axis.appendChild(el("span", "", m[1])).style.left = ((m[0] + middle) / barCount * 100).toFixed(2) + "%"; });
}

/* The day or month in view, and how far ‹ and › go: the days as far back as
 * the hours and quarters do, the months as far as the line. */
function drawWalk() {
  var month = view === "month", start = inView.start, from = line.points[0].at;
  if (!month) { from = Math.min(known(line.hourFrom) ? line.hourFrom : Infinity, known(line.quarterFrom) ? line.quarterFrom : line.now.at); }
  var first = month ? monthStart(wallOf(line, from)) : dayStart(wallOf(line, from));
  $("back").disabled = view === "hour" || start <= first;
  $("on").disabled = when === null;
  $("back").value = month ? addMonths(start, -1) : start - DAY_MS;
  var next = month ? addMonths(start, 1) : start + DAY_MS;
  $("on").value = next >= (month ? monthStart(now) : dayStart(now)) ? "" : next;
  show("when", view === "hour" ? "[[Last hour]]" : month ? monthText(start) : dateText(start));
}

/* "08:00 – 08:15": from one moment of the meter's clock to another. */
function fromTo(from, to) { return clock(wallOf(line, from)) + " – " + clock(wallOf(line, to)); }

/* Under the bars: the figures of the bar that is picked, or of all of them. */
function drawDetail() {
  var month = view === "month", list = inView.list, b = list[picked];
  if (b) {
    tell(b, month ? dateText(wallOf(line, b.from)) : fromTo(b.from, b.to), inView.write);
  } else if (view === "hour") {
    tell(inView.whole, fromTo(list[0].from, list[barCount - 1].to), watts);
  } else {
    tell(inView.whole, month ? monthText(inView.start) : dateText(inView.start), sizeText);
  }
}

/* Everything again, from the rows there are and the live values. */
function draw() {
  if (!rings.day || !rings.quarter) { return; }
  line = timeline(rings, live);
  $("usage").hidden = line.points.length < 2;
  if ($("usage").hidden) {
    inView = null;
    return;
  }
  /* Gas is a choice with a gas meter; the last hour is about electricity only. */
  if (!line.gas.length) { kind = "e"; }
  if (kind === "g" && view === "hour") { view = "day"; }
  $("kind").hidden = !line.gas.length;
  $("view").firstElementChild.hidden = kind === "g";
  press("kind", kind);
  press("view", view);
  fine = roomy();
  now = line.now.at + line.now.off;
  var last = line.points[line.points.length - 1].v;
  returns = kind === "e" && (last[2] > 0 || last[3] > 0); /* a house that never returned has no use for that column */
  night = standby(line);
  drawTotals();
  inView = barsInView();
  barCount = inView.list.length;
  if (picked >= barCount) { picked = -1; }
  drawPlot();
  drawAxis();
  drawWalk();
  drawDetail();
}

/* Another bar is picked, or none: only its light and the figures change. */
function pick(i) {
  if (i === picked || !inView) { return; }
  var was = picked;
  picked = i;
  mark(was);
  mark(i);
  drawDetail();
}

/* A choice, or a step to another day or month. */
function choose(change) {
  return function (event) {
    var button = event.target;
    if (button.tagName !== "BUTTON" || !line) { return; }
    change(button.value);
    picked = -1;
    if (view === "hour") { due.minute = 0; }
    ask();
    draw();
  };
}
$("kind").addEventListener("click", choose(function (value) { kind = value; }));
$("view").addEventListener("click", choose(function (value) {
  view = value;
  when = null;
}));
$("back").addEventListener("click", choose(function (value) { when = +value; }));
$("on").addEventListener("click", choose(function (value) { when = value === "" ? null : +value; }));

/* Pointing at a bar, tapping it, or the arrow keys with the bars in focus. */
function pointed(event) {
  var box = $("plot").getBoundingClientRect();
  pick(Math.max(0, Math.min(barCount - 1, Math.floor((event.clientX - box.left) / box.width * barCount))));
}
$("plot").addEventListener("pointermove", pointed);
$("plot").addEventListener("pointerdown", pointed);
$("plot").addEventListener("pointerleave", function (event) { if (event.pointerType === "mouse") { pick(-1); } });
$("chart").addEventListener("blur", function () { pick(-1); });
$("chart").addEventListener("keydown", function (event) {
  var to = { ArrowLeft: picked < 0 ? barCount - 1 : Math.max(0, picked - 1), ArrowRight: picked < 0 ? 0 : Math.min(barCount - 1, picked + 1),
    Home: 0, End: barCount - 1, Escape: -1 }[event.key];
  if (to !== undefined) {
    event.preventDefault();
    pick(to);
  }
});
window.addEventListener("resize", function () {
  if (line && fine !== roomy()) { draw(); }
});
