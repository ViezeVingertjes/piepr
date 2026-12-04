/* How the status page writes a value. */

var NONE = "–";
var formats = {}; /* the formats of numbers and dates, each made once */

var missing = function (value) { return value === undefined; };
var scaled = function (value, by) { return missing(value) ? value : value / by; };

/* 1234.5 the way the page's language writes it, with `digits` decimals (but no
 * fewer than `least`) and `unit` after it; a dash for a value that isn't there.
 * `plain`: without a thousands mark.
 * − is a minus sign,   a space that keeps the unit on the number's line. */
function number(value, unit, digits, least, plain) {
  if (missing(value)) { return NONE; }
  if (missing(least)) { least = digits; }
  var key = (plain ? "plain" : "") + (digits * 10 + least);
  if (!formats[key]) {
    var options = { minimumFractionDigits: least, maximumFractionDigits: digits };
    if (plain) { options.useGrouping = false; }
    formats[key] = new Intl.NumberFormat(document.documentElement.lang, options);
  }
  return formats[key].format(value).replace("-", "−") + (unit ? " " + unit : "");
}

/* Power, given in watts: whole watts up to a kilowatt, kilowatts in two decimals
 * from there. So no figure has a thousands mark: "1,846 W" reads as under two
 * watts to someone used to "1.846 W", and the other way round. */
function watts(value) {
  return missing(value) || Math.abs(value) < 1000 ? number(value, "W", 0) : number(value / 1000, "kW", 2);
}

/* An amount used, in kWh or m³: two decimals below 100, one below 1000, none
 * from there, and no thousands mark either (see watts). */
function amount(value, unit) {
  var size = Math.abs(value), digits = size < 99.995 ? 2 : size < 999.95 ? 1 : 0;
  return number(value, unit, digits, digits, true);
}

/* Energy used, given in watt-hours, written as power is: whole watt-hours up to
 * a kilowatt-hour, kilowatt-hours from there. */
function wattHours(value) {
  return missing(value) || Math.abs(Math.round(value)) < 1000 ? number(missing(value) ? value : Math.round(value), "Wh", 0) : amount(value / 1000, "kWh");
}

/* How far apart the lines behind the bars are when the bars reach `size`: 1, 2
 * or 5 times a power of ten, so that there are four lines at most, and `least`
 * at least: what the counters can tell apart. */
function roundStep(size, least) {
  var rough = size / 4;
  if (!(rough > least)) { return least; }
  var power = Math.pow(10, Math.floor(Math.log(rough) / Math.LN10)), part = rough / power - 1e-9;
  return (part <= 1 ? 1 : part <= 2 ? 2 : part <= 5 ? 5 : 10) * power;
}

/* A value on a scale with lines `step` apart: with the decimals of the step, so
 * that the values line up, and no thousands mark (see watts). */
function onScale(value, step, unit) {
  var digits = value && step < 1 ? Math.ceil(-Math.log(step) / Math.LN10 - 1e-9) : 0;
  return number(value, unit, digits, digits, true);
}

/* Dates and times are the meter's clock's: `wall` is that clock's date and time
 * as if it were UTC (see history.js). */
var two = function (n) { return (n < 10 ? "0" : "") + n; };

/* "15:23" */
function clock(wall) {
  var date = new Date(wall);
  return two(date.getUTCHours()) + ":" + two(date.getUTCMinutes());
}

/* The words of a date in the page's language, in the order asked for. `name`
 * is what the format with these options is kept as. */
function dateWords(wall, name, options, order) {
  options.timeZone = "UTC";
  formats[name] = formats[name] || new Intl.DateTimeFormat(document.documentElement.lang, options);
  var words = {};
  formats[name].formatToParts(wall).forEach(function (part) {
    words[part.type] = part.value.replace(".", "");
  });
  return order.map(function (type) { return words[type]; }).join(" ");
}

/* "Fri 4 Dec", or "4 Dec" when `bare`. */
function dateText(wall, bare) {
  return dateWords(wall, "date", { weekday: "short", day: "numeric", month: "short" }, (bare ? [] : ["weekday"]).concat("day", "month"));
}

/* "December 2026" */
function monthText(wall) { return dateWords(wall, "month", { month: "long", year: "numeric" }, ["month", "year"]); }

/* A length of time: "42 s", "12 min", "4 h 12 min", "3 d 4 h". */
function span(s) {
  if (s < 60) { return s + " s"; }
  if (s < 3600) { return Math.floor(s / 60) + " min"; }
  if (s < 86400) { return fill("[[{h} h {m} min]]", { h: Math.floor(s / 3600), m: Math.floor(s % 3600 / 60) }); }
  return fill("[[{d} d {h} h]]", { d: Math.floor(s / 86400), h: Math.floor(s % 86400 / 3600) });
}

/* Power is returned when the meter says so and nothing is being used. */
function returning(m) { return m.power_returned_w > 0 && !(m.power_delivered_w > 0); }

/* A phase's power (less than zero when it is returned), voltage and current. */
function phaseValues(p) {
  var power = missing(p.delivered_w) && missing(p.returned_w) ? undefined :
    (p.delivered_w || 0) - (p.returned_w || 0);
  return [power, scaled(p.voltage_dv, 10), scaled(p.current_ma, 1000)];
}
