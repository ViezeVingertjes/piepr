var POLL_MS = 2000;    /* a meter sends a telegram every second, or every ten */
var TIMEOUT_MS = 4000; /* a request that takes longer has failed */
var FAILS = 2;         /* requests in a row that fail before the page says so */
var QUIET_MS = 30000;  /* without a telegram for this long, the meter isn't being read */
var busy = false, fails = 0;
var answeredAt = 0; /* when Piepr last answered */
var shown = null; /* the count of telegrams at which the meter's values on the page were filled in */
var rssi = null;  /* the signal the bars on the page stand for */

if (!window.fetch || !window.AbortController) {
  $("old").hidden = false;
  return;
}

/* Text that is already there is left alone. */
function show(id, text) {
  var e = typeof id === "string" ? $(id) : id;
  if (e.textContent !== text) { e.textContent = text; }
}

/* A phase's row and its cells: power, voltage and current, written like this. */
var phaseRows = [].slice.call(document.querySelectorAll(".phase"));
var phaseCells = phaseRows.map(function (row) { return [].slice.call(row.querySelectorAll("dd")); });
var PHASE_COLUMNS = [watts, function (v) { return number(v, "V", 1); }, function (v) { return number(v, "A", 2, 0); }];

/* `m`: the meter's values; without them (no telegram since Piepr started) a dash. */
function power(m) {
  show("now-label", m && returning(m) ? "[[Returning now]]" : "[[Using now]]");
  show("now", m ? watts(returning(m) ? m.power_returned_w : m.power_delivered_w) : NONE);
  /* A kind of value gets a column when any phase has it; a phase gets a row when it has any. */
  var phases = (m ? m.phases : []).map(phaseValues);
  var empty = phases.map(function (values) { return values.every(missing); });
  $("phases").hidden = empty.every(Boolean);
  phaseRows.forEach(function (row, n) {
    row.hidden = empty[n] !== false;
    if (row.hidden) { return; }
    phaseCells[n].forEach(function (cell, k) {
      cell.hidden = phases.every(function (values) { return missing(values[k]); });
      show(cell, PHASE_COLUMNS[k](phases[n][k]));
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
  show("gas-label", m.gas_time ? fill("[[Gas, at {time}]]", { time: m.gas_time.slice(11, 16) }) : "Gas");
  show("gas", number(scaled(m.gas_l, 1000), "m\u00b3", 3));
  show("meter-name", m.name);
  $("row-dsmr").hidden = missing(m.dsmr_version);
  show("dsmr", Math.floor(m.dsmr_version / 10) + "." + m.dsmr_version % 10); /* 50 is 5.0, in any language */
}

function device(s) {
  var t = s.telegrams;
  show("last", missing(t.last_ok_ms) ? "[[none yet]]" :
    t.last_ok_ms < 2500 ? "[[just now]]" : fill("[[{time} ago]]", { time: span(Math.round(t.last_ok_ms / 1000)) }));
  show("ok", number(t.ok, "", 0));
  show("bad", number(t.crc_errors + t.overflows + t.truncated, "", 0));
  $("bad").className = t.last_rejected_ms < QUIET_MS ? "bad" : "";
  show("readers", fill("[[{n} of {max}]]", { n: s.readers.connected, max: s.readers.max }));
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
  usage(seen ? s.meter : null, t.ok);
  $("meter").hidden = !seen;
  device(s);
  $("values").hidden = false;
  answeredAt = Date.now();
  document.body.className = live ? "reading" : !seen && s.uptime_s * 1000 < QUIET_MS ? "starting" : "quiet";
}

/* What Piepr answers at `url`, as JSON. Fails when it isn't a good answer, or
 * when none came within `ms`. */
function getJson(url, ms) {
  var stop = new AbortController();
  var timer = setTimeout(function () { stop.abort(); }, ms);
  var done = function () { clearTimeout(timer); };
  var answer = fetch(url, { cache: "no-store", signal: stop.signal }).then(function (r) {
    if (!r.ok) { throw new Error(r.status); }
    return r.json();
  });
  answer.then(done, done);
  return answer;
}

/* One request at a time, none while history is on its way (usage.js: its answer
 * would keep this one waiting), and none while nobody is looking. Piepr is gone when
 * FAILS requests in a row got no answer; what was shown stays, dimmed. */
function poll() {
  if (busy || asking || document.hidden) { return; }
  busy = true;
  getJson("api/status", TIMEOUT_MS)
    .then(function (s) { fails = 0; render(s); })
    .catch(function () { if (++fails >= FAILS) { document.body.className = "gone"; } })
    .then(function () { busy = false; });
}

/* Back in sight: what is on the page may be hours old until Piepr answers. */
document.addEventListener("visibilitychange", function () {
  if (!document.hidden && answeredAt && Date.now() - answeredAt > 2 * POLL_MS) { document.body.className = "old"; }
  poll();
});
setInterval(poll, POLL_MS);
poll();
