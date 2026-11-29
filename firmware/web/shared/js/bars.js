var BAR_DBM = [-75, -67, -55]; /* signal needed for bars 2, 3 and 4 */

function barLevel(rssi) {
  return 1 + BAR_DBM.filter(function (dbm) { return rssi >= dbm; }).length;
}

/* WiFi signal as four bars, with the number of bars for a screen reader. */
function bars(rssi) {
  var level = barLevel(rssi), e = el("span", "bars");
  e.setAttribute("role", "img");
  e.setAttribute("aria-label", fill("[[Signal {level} of 4]]", { level: level }));
  for (var i = 1; i <= 4; i++) { e.appendChild(el("b", i <= level ? "on" : "")); }
  return e;
}
