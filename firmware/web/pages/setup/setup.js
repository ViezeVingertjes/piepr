/* Old browsers get the plain form, which works without script. */
if (!window.fetch || !window.TextEncoder || !window.URLSearchParams) { return; }
document.documentElement.classList.add("js");
var SSID_MAX = 32, PASS_MIN = 8, PASS_MAX = 63; /* bytes, as checked on the device */
var SCAN_POLL_MS = 1000, SCAN_POLLS = 60, KEEPALIVE_MS = 60000;
var KEPT = "piepr-setup"; /* sessionStorage: what the language link carries over */
var ssid = $("ssid"), pass = $("pass");
var steps = ["step-network", "step-password", "step-confirm", "step-done"];
var picked = null; /* the listed network chosen; null for "Other network…" */
var bytes = function (s) { return new TextEncoder().encode(s).length; };
/* Limits count bytes: say so when the text has letters that take more than one. */
var tooLong = function (s, max) {
  return "[[Too long: max ]]" + max + "[[ characters]]" +
    (bytes(s) !== s.length ? "[[ (accents and emoji count extra).]]" : ".");
};
var current = function (id) { return $(id).classList.contains("current"); };
var openPick = function () { return picked !== null && !picked.secure; };
var otherOpen = function () { return !$("other").classList.contains("no-js"); };

function show(id) {
  var n = steps.indexOf(id);
  steps.forEach(function (s) { $(s).classList.toggle("current", s === id); });
  document.querySelectorAll(".steps li").forEach(function (step, i) { step.classList.toggle("on", i <= n); });
  (id === "step-password" ? pass : $(id).querySelector("h2")).focus();
  window.scrollTo(0, 0);
}

function setError(input, id, msg) {
  $(id).textContent = msg;
  if (input) { input.setAttribute("aria-invalid", String(!!msg)); }
  return !msg;
}

function checkSsid() {
  var n = bytes(ssid.value);
  return setError(ssid, "ssid-error", n === 0 ? "[[Enter a network name.]]" :
    n > SSID_MAX ? tooLong(ssid.value, SSID_MAX) : "");
}

function checkPass() {
  var n = bytes(pass.value), required = picked !== null && picked.secure;
  return setError(pass, "pass-error", n > PASS_MAX ? tooLong(pass.value, PASS_MAX) :
    (n > 0 || required) && n < PASS_MIN ? "[[At least ]]" + PASS_MIN + "[[ characters.]]" : "");
}

var LOCK = '<svg class="lock" viewBox="0 0 16 16" role="img" aria-label="[[Secured]]"><path d="M4 7V5a4 4 0 0 1 8 0v2h1v8H3V7h1zm2 0h4V5a2 2 0 0 0-4 0v2z"/></svg>';

function row(label, onPick, net) {
  var btn = el("button", "net");
  btn.type = "button";
  btn.appendChild(el("span", "name", label));
  if (net) {
    if (net.secure) { btn.insertAdjacentHTML("beforeend", LOCK); }
    btn.appendChild(bars(net.rssi));
  }
  if (net ? picked !== null && picked.ssid === net.ssid : otherOpen()) { btn.setAttribute("aria-current", "true"); }
  btn.addEventListener("click", function () {
    document.querySelectorAll(".net").forEach(function (b) { b.removeAttribute("aria-current"); });
    btn.setAttribute("aria-current", "true");
    onPick();
  });
  $("networks").appendChild(el("li")).appendChild(btn);
}

function list(nets) {
  $("networks").textContent = "";
  nets.forEach(function (net) { row(net.ssid, function () { pick(net); }, net); });
  row("[[Other network…]]", pickOther, null);
}

/* A password belongs to one network: switching networks clears it. */
function pick(net) {
  if (ssid.value !== net.ssid || !net.secure) { pass.value = ""; }
  picked = net;
  ssid.value = net.ssid;
  $("other").classList.add("no-js");
  if (openPick()) { confirm(); } else { askPass(); }
}

function pickOther() {
  if (picked) { ssid.value = pass.value = ""; }
  picked = null;
  $("other").classList.remove("no-js");
  ssid.focus();
}

function askPass() {
  $("password-for").textContent = "[[For “]]" + ssid.value + "”.";
  $("pass-hint").hidden = !!picked;
  setError(pass, "pass-error", "");
  show("step-password");
}

function confirm() {
  $("sum-ssid").textContent = ssid.value;
  $("sum-pass").textContent = pass.value || "[[None (open)]]";
  setError(null, "save-error", "");
  show("step-confirm");
}

var REASONS = {
  no_connect: function (s) { return "[[Couldn’t connect to “]]" + s + "[[”. If your router was off, just close this page: Piepr retries within 5 minutes.]]"; },
  auth: function (s) { return "“" + s + "[[” rejected the password, or the signal is too weak. Pick it and try again.]]"; }
};

function scanning(on, msg) {
  $("rescan").disabled = on;
  $("rescan").setAttribute("aria-busy", String(on));
  $("scan-status").textContent = msg;
}

/* Shows the networks: after a new scan, or (`fresh` false) the list the device has. */
function load(fresh) {
  var polls = 0;
  function failed() { scanning(false, "[[Scan failed. Still on Piepr-Setup? Tap ↻ to retry.]]"); }
  /* A poll can drop while the hotspot is off-channel: retry until SCAN_POLLS. */
  function poll() {
    if (++polls > SCAN_POLLS) { failed(); return; }
    setTimeout(function () { fetch("/api/state").then(check).catch(poll); }, SCAN_POLL_MS);
  }
  function check(r) {
    if (!r.ok) { throw new Error(r.status); }
    return r.json().then(function (state) {
      if (REASONS[state.reason]) {
        $("banner").textContent = REASONS[state.reason](state.reason_ssid);
        $("banner").hidden = false;
      }
      if (state.scanning) { fresh = true; poll(); return; }
      if (!fresh && !state.networks.length) { load(true); return; }
      list(state.networks);
      scanning(false, state.networks.length ? "" : "[[No networks with a good signal found.]]");
    });
  }
  scanning(true, "[[Looking for networks… (about 10 s)]]");
  (fresh ? fetch("/api/scan", { method: "POST" }) : fetch("/api/state")).then(check).catch(failed);
}

/* The language link loads the other page. It takes along where we are, so that
 * page opens on the same step with the same list instead of scanning again. */
$("lang").addEventListener("click", function (e) {
  try {
    sessionStorage.setItem(KEPT, JSON.stringify({
      step: steps.filter(current)[0], picked: picked, ssid: ssid.value, pass: pass.value, other: otherOpen()
    }));
  } catch (err) { return; } /* no storage: a plain link, which starts over */
  e.preventDefault();
  location.replace(e.currentTarget.href);
});

function takeKept() {
  try {
    var kept = JSON.parse(sessionStorage.getItem(KEPT));
    sessionStorage.removeItem(KEPT);
    return kept;
  } catch (err) { return null; }
}

$("rescan").addEventListener("click", function () { load(true); });
$("other-next").addEventListener("click", function () { if (checkSsid()) { askPass(); } else { ssid.focus(); } });
$("pass-next").addEventListener("click", function () { if (checkPass()) { confirm(); } else { pass.focus(); } });
$("pass-back").addEventListener("click", function () { show("step-network"); });
$("confirm-back").addEventListener("click", function () { show(openPick() ? "step-network" : "step-password"); });
ssid.addEventListener("input", function () { if (ssid.getAttribute("aria-invalid") === "true") { checkSsid(); } });
pass.addEventListener("input", function () { if (pass.getAttribute("aria-invalid") === "true") { checkPass(); } });

$("form").addEventListener("submit", function (e) {
  e.preventDefault();
  /* Enter/Go on the keyboard means "Next" until the confirm step. */
  if (!current("step-confirm")) {
    $(current("step-password") ? "pass-next" : "other-next").click();
    return;
  }
  var save = $("save");
  function fail(msg) { save.disabled = false; setError(null, "save-error", msg); }
  save.disabled = true;
  fetch($("form").action, { method: "POST", body: new URLSearchParams(new FormData($("form"))) })
    .then(function (r) {
      /* The device restarts now: the language link would lead nowhere. */
      if (r.ok) { $("done-ssid").textContent = ssid.value; $("lang").parentNode.hidden = true; show("step-done"); return; }
      fail(r.status === 400 ? "[[Name or password not accepted.]]" : "[[Saving failed. Try again.]]");
    })
    .catch(function () { fail("[[No reply. If Piepr’s light stays on, it’s saved; otherwise rejoin Piepr-Setup and try again.]]"); });
});

var kept = takeKept();
if (kept) {
  picked = kept.picked;
  ssid.value = kept.ssid;
  pass.value = kept.pass;
  $("other").classList.toggle("no-js", !kept.other);
}
list([]);
show("step-network");
if (kept && kept.step !== "step-network") {
  if (!openPick()) { askPass(); }
  if (kept.step === "step-confirm") { confirm(); }
}
load(!kept);
/* Page activity keeps the device's setup window open while someone types. */
setInterval(function () { fetch("/api/state").catch(function () {}); }, KEEPALIVE_MS);
