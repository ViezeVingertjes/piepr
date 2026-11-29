var POLL_MS = 2000;    /* a meter sends a telegram every second, or every ten */
var TIMEOUT_MS = 4000; /* a request that takes longer has failed */
var FAILS = 2;         /* requests in a row that fail before the page says so */
var QUIET_MS = 30000;  /* without a telegram for this long, the meter isn't being read */
var LANG = "[[@lang]]";
var NONE = "–";
var busy = false, fails = 0;
var answeredAt = 0; /* when Piepr last answered */
var shown = null; /* the count of telegrams at which the meter's values on the page were filled in */
var rssi = null;  /* the signal the bars on the page stand for */
var formats = {}; /* a number format per number of decimals, made once */

if (!window.fetch || !window.AbortController) {
  $("old").hidden = false;
  return;
}

/* 1234.5 the way the reader's language writes it, with `digits` decimals (but no
 * fewer than `least`) and `unit` after it; a dash for a value that isn't there.
 * \u2212 is a minus sign, \u00a0 a space that keeps the unit on the number's line. */
function number(value, unit, digits, least) {
  if (value === undefined) { return NONE; }
  if (least === undefined) { least = digits; }
  var key = digits * 10 + least;
  formats[key] = formats[key] ||
    new Intl.NumberFormat(LANG, { minimumFractionDigits: least, maximumFractionDigits: digits });
  return formats[key].format(value).replace("-", "\u2212") + (unit ? "\u00a0" + unit : "");
}
var scaled = function (value, by) { return value === undefined ? value : value / by; };
var missing = function (value) { return value === undefined; };

/* A length of time: "42 s", "12 min", "4 h 12 min", "3 d 4 h". */
function span(s) {
  if (s < 60) { return s + " s"; }
  if (s < 3600) { return Math.floor(s / 60) + " min"; }
  if (s < 86400) { return Math.floor(s / 3600) + "[[ h]] " + Math.floor(s % 3600 / 60) + " min"; }
  return Math.floor(s / 86400) + " d " + Math.floor(s % 86400 / 3600) + "[[ h]]";
}

/* Text that is already there is left alone. */
function show(id, text) {
  var e = typeof id === "string" ? $(id) : id;
  if (e.textContent !== text) { e.textContent = text; }
}

/* Power is returned when the meter says so and nothing is being used. */
function returning(m) { return m.power_returned_w > 0 && !(m.power_delivered_w > 0); }

/* A phase's row and its cells: power, voltage and current, written like this. */
var phaseRows = [].slice.call(document.querySelectorAll(".phase"));
var phaseCells = phaseRows.map(function (row) { return [].slice.call(row.querySelectorAll("dd")); });
var PHASE_COLUMNS = [{ unit: "W", digits: 0 }, { unit: "V", digits: 1 }, { unit: "A", digits: 2, least: 0 }];
function phaseValues(p) {
  var power = missing(p.delivered_w) && missing(p.returned_w) ? undefined :
    (p.delivered_w || 0) - (p.returned_w || 0);
  return [power, scaled(p.voltage_dv, 10), scaled(p.current_ma, 1000)];
}

/* `m`: the meter's values; without them (no telegram since Piepr started) a dash. */
function power(m) {
  show("now-label", m && returning(m) ? "[[Returning now]]" : "[[Using now]]");
  show("now", m ? number(returning(m) ? m.power_returned_w : m.power_delivered_w, "W", 0) : NONE);
  /* A kind of value gets a column when any phase has it; a phase gets a row when it has any. */
  var phases = (m ? m.phases : []).map(phaseValues);
  var empty = phases.map(function (values) { return values.every(missing); });
  $("phases").hidden = empty.every(Boolean);
  phaseRows.forEach(function (row, n) {
    row.hidden = empty[n] !== false;
    if (row.hidden) { return; }
    phaseCells[n].forEach(function (cell, k) {
      var column = PHASE_COLUMNS[k];
      cell.hidden = phases.every(function (values) { return missing(values[k]); });
      show(cell, number(phases[n][k], column.unit, column.digits, column.least));
    });
  });
}

/* One counter of the meter. `counting`: it is the one that is running now. */
function reading(id, wh, wanted, counting) {
  var row = $("row-" + id);
  row.hidden = missing(wh) || !wanted;
  row.querySelector("span").hidden = !counting;
  show(id, number(scaled(wh, 1000), "kWh", 3));
}

function readings(m) {
  /* A house that never returned anything has no use for those two rows. */
  var returned = m.returned_t1_wh > 0 || m.returned_t2_wh > 0;
  reading("t1", m.delivered_t1_wh, true, m.tariff === 1 && !returning(m));
  reading("t2", m.delivered_t2_wh, true, m.tariff === 2 && !returning(m));
  reading("r1", m.returned_t1_wh, returned, m.tariff === 1 && returning(m));
  reading("r2", m.returned_t2_wh, returned, m.tariff === 2 && returning(m));
  $("row-gas").hidden = missing(m.gas_l);
  /* The gas meter reports now and then: say when. */
  show("gas-label", "Gas" + (m.gas_time ? "[[, at ]]" + m.gas_time.slice(11, 16) : ""));
  show("gas", number(scaled(m.gas_l, 1000), "m\u00b3", 3));
  show("meter-name", m.name);
  $("row-dsmr").hidden = missing(m.dsmr_version);
  show("dsmr", Math.floor(m.dsmr_version / 10) + "." + m.dsmr_version % 10); /* 50 is 5.0, in any language */
}

function device(s) {
  var t = s.telegrams;
  show("last", missing(t.last_ok_ms) ? "[[none yet]]" :
    t.last_ok_ms < 2500 ? "[[just now]]" : span(Math.round(t.last_ok_ms / 1000)) + "[[ ago]]");
  show("ok", number(t.ok, "", 0));
  show("bad", number(t.crc_errors + t.overflows, "", 0));
  $("bad").className = t.last_rejected_ms < QUIET_MS ? "bad" : "";
  show("readers", s.readers.connected + "[[ of ]]" + s.readers.max);
  if (s.wifi.rssi !== rssi) {
    rssi = s.wifi.rssi;
    $("wifi").textContent = missing(rssi) ? NONE : "";
    if (!missing(rssi)) {
      $("wifi").appendChild(bars(rssi));
      $("wifi").appendChild(document.createTextNode(number(rssi, "dBm", 0)));
    }
  }
  show("uptime", span(s.uptime_s));
  show("firmware", s.firmware);
}

/* The dot beats once for the telegrams that came since the last answer. */
$("dot").addEventListener("animationend", function () { $("dot").classList.remove("beat"); });

function render(s) {
  var t = s.telegrams, seen = !missing(t.last_ok_ms);
  var live = seen && t.last_ok_ms < QUIET_MS;
  /* The meter's values change with a telegram, not with every answer. A Piepr
   * that started again has none: what the page showed is from before. */
  if (!seen) {
    power(null);
    shown = null;
  } else if (t.ok !== shown) {
    power(s.meter);
    readings(s.meter);
    if (live && shown !== null) { $("dot").classList.add("beat"); }
    shown = t.ok;
  }
  $("meter").hidden = !seen;
  device(s);
  $("values").hidden = false;
  answeredAt = Date.now();
  document.body.className = live ? "reading" : !seen && s.uptime_s * 1000 < QUIET_MS ? "starting" : "quiet";
}

/* One request at a time, and none while nobody is looking. Piepr is gone when
 * FAILS requests in a row got no answer; what was shown stays, dimmed. */
function poll() {
  if (busy || document.hidden) { return; }
  busy = true;
  var stop = new AbortController();
  var timer = setTimeout(function () { stop.abort(); }, TIMEOUT_MS);
  fetch("api/status", { cache: "no-store", signal: stop.signal })
    .then(function (r) {
      if (!r.ok) { throw new Error(r.status); }
      return r.json();
    })
    .then(function (s) { fails = 0; render(s); })
    .catch(function () { if (++fails >= FAILS) { document.body.className = "gone"; } })
    .then(function () { clearTimeout(timer); busy = false; });
}

/* Back in sight: what is on the page may be hours old until Piepr answers. */
document.addEventListener("visibilitychange", function () {
  if (!document.hidden && answeredAt && Date.now() - answeredAt > 2 * POLL_MS) { document.body.className = "old"; }
  poll();
});
setInterval(poll, POLL_MS);
poll();
