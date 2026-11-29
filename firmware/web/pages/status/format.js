/* How the status page writes a value. */

var NONE = "–";
var formats = {}; /* a number format per number of decimals, made once */

var missing = function (value) { return value === undefined; };
var scaled = function (value, by) { return missing(value) ? value : value / by; };

/* 1234.5 the way the page's language writes it, with `digits` decimals (but no
 * fewer than `least`) and `unit` after it; a dash for a value that isn't there.
 * − is a minus sign,   a space that keeps the unit on the number's line. */
function number(value, unit, digits, least) {
  if (missing(value)) { return NONE; }
  if (missing(least)) { least = digits; }
  var key = digits * 10 + least;
  formats[key] = formats[key] || new Intl.NumberFormat(document.documentElement.lang,
    { minimumFractionDigits: least, maximumFractionDigits: digits });
  return formats[key].format(value).replace("-", "−") + (unit ? " " + unit : "");
}

/* Power, given in watts: whole watts up to a kilowatt, kilowatts in two decimals
 * from there. So no figure has a thousands mark: "1,846 W" reads as under two
 * watts to someone used to "1.846 W", and the other way round. */
function watts(value) {
  return missing(value) || Math.abs(value) < 1000 ? number(value, "W", 0) : number(value / 1000, "kW", 2);
}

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
