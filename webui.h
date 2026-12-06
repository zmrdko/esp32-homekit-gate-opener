// Status page served at http://<device-ip>:8080/
// One self-contained document: no external files, works without internet.
// It polls /api/status once a second and animates between polls.

#pragma once

static const char DIAG_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Garage Gate</title>
<style>
:root{
  --bg:#f2f4f7;--card:#ffffff;--ink:#17212b;--mute:#6a7684;--line:#e4e8ed;--track:#e9edf2;
  --blue:#2676e1;--green:#17966a;--amber:#c97f00;--red:#d14343;--s1:#257de0;--s2:#f47230;
  --shadow:0 1px 2px rgba(16,24,40,.06),0 6px 20px rgba(16,24,40,.05);
}
@media (prefers-color-scheme:dark){
  :root{
    --bg:#0e1319;--card:#171e27;--ink:#e7ecf2;--mute:#8b97a6;--line:#242f3c;--track:#222c38;
    --blue:#5ba3ff;--green:#3ccf90;--amber:#f0b03a;--red:#ff6f6f;--shadow:none;--s1:#338ced;--s2:#e76624;
  }
}
*{box-sizing:border-box}
html{-webkit-text-size-adjust:100%}
body{margin:0;background:var(--bg);color:var(--ink);
  font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,Helvetica,Arial,sans-serif}
.wrap{max-width:760px;margin:0 auto;padding:0 16px 32px}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:22px 0 14px}
.brand{display:flex;align-items:center;gap:12px;min-width:0}
.logo{flex:none;width:40px;height:40px;border-radius:11px;background:var(--ink);color:var(--bg);
  display:grid;place-items:center}
h1{margin:0;font-size:18px;font-weight:650;letter-spacing:-.01em}
#sub{margin:1px 0 0;color:var(--mute);font-size:12.5px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.pill{flex:none;display:inline-flex;align-items:center;gap:7px;padding:5px 11px;border-radius:99px;
  background:var(--card);border:1px solid var(--line);font-size:12.5px;font-weight:600;color:var(--mute)}
.pill i{width:8px;height:8px;border-radius:50%;background:var(--mute)}
.pill.on{color:var(--green)}.pill.on i{background:var(--green)}
.pill.off{color:var(--red)}.pill.off i{background:var(--red)}

.card{background:var(--card);border:1px solid var(--line);border-radius:16px;box-shadow:var(--shadow)}
.wrap>section+section,.wrap>section+details{margin-top:14px}

.hero{--accent:var(--mute);padding:22px 20px 20px;text-align:center;transition:opacity .3s}
.hero[data-state=closed]{--accent:var(--green)}
.hero[data-state=open],.hero[data-state=stopped]{--accent:var(--amber)}
.hero[data-state=opening],.hero[data-state=closing]{--accent:var(--blue)}
.hero.stale{opacity:.5}
.gate{display:block;width:100%;max-width:300px;height:auto;margin:0 auto 6px}
.gate .post{fill:var(--ink)}
.gate .wing{fill:var(--accent);transition:fill .4s}
.gate .arc{fill:none;stroke:var(--line);stroke-width:1.5;stroke-dasharray:3 5}
.state{display:flex;align-items:center;justify-content:center;gap:10px}
.state i{width:11px;height:11px;border-radius:50%;background:var(--accent);transition:background .4s}
.hero[data-state=opening] .state i,.hero[data-state=closing] .state i{animation:pulse 1.2s ease-in-out infinite}
@keyframes pulse{50%{opacity:.25}}
h2{margin:0;font-size:30px;font-weight:680;letter-spacing:-.02em}
#detail{margin:4px 0 16px;color:var(--mute);min-height:1.45em}
.bar{height:6px;border-radius:99px;background:var(--track);overflow:hidden;max-width:420px;margin:0 auto}
.bar b{display:block;height:100%;width:0;border-radius:99px;background:var(--accent);transition:background .4s}

.grid{display:grid;grid-template-columns:repeat(2,1fr);gap:14px}
@media (min-width:640px){.grid{grid-template-columns:repeat(4,1fr)}}
.tile{padding:14px 16px}
.tile small{display:block;color:var(--mute);font-size:12px;font-weight:600;letter-spacing:.04em;text-transform:uppercase}
.tile strong{display:block;margin-top:5px;font-size:19px;font-weight:650;letter-spacing:-.01em;
  font-variant-numeric:tabular-nums}
.tile span{display:block;color:var(--mute);font-size:12.5px;margin-top:1px;font-variant-numeric:tabular-nums}

.sec{padding:16px 18px 6px}
h3{margin:0 0 6px;font-size:13px;font-weight:650;letter-spacing:.04em;text-transform:uppercase;color:var(--mute)}
ul{list-style:none;margin:0;padding:0}
li{display:grid;grid-template-columns:auto 1fr auto;gap:12px;align-items:baseline;padding:10px 0;
  border-top:1px solid var(--line)}
li:first-child{border-top:0}
li i{width:9px;height:9px;border-radius:50%;background:var(--mute);transform:translateY(-1px)}
li i.closed{background:var(--green)}li i.open{background:var(--amber)}
li i.opening,li i.closing{background:var(--blue)}li i.warn{background:var(--red)}
li div b{font-weight:600}
li div span{color:var(--mute);margin-left:8px;font-size:13.5px}
li time{color:var(--mute);font-size:13px;white-space:nowrap;font-variant-numeric:tabular-nums}
.empty{color:var(--mute);padding:10px 0 14px}
.sechead{display:flex;justify-content:space-between;align-items:baseline;gap:12px}
.sechead span{color:var(--mute);font-size:12.5px}
.pills{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 4px}
.fp{border-radius:99px;padding:4px 11px;font-size:12.5px;color:var(--mute)}
.fp span{margin-left:6px;opacity:.7;font-variant-numeric:tabular-nums}
.fp.on{background:var(--ink);color:var(--bg);border-color:var(--ink)}
.inner{padding:0 18px 6px}
.count{margin-left:6px;opacity:.7}
.wrap>details+details{margin-top:14px}
.more{display:block;width:100%;margin:4px 0 12px}
.more[hidden]{display:none}
.note{color:var(--mute);font-size:12.5px;padding:0 18px 12px;margin:0}

.warnbox{display:inline-block;margin:-6px 0 16px;padding:7px 14px;border-radius:10px;font-weight:600;font-size:14px;
  color:var(--red);border:1px solid var(--red)}
.warnbox[hidden]{display:none}
#travel{margin:10px 0 0;color:var(--mute);font-size:12.5px}
.usage{padding-bottom:16px}
.figs{display:grid;grid-template-columns:repeat(3,1fr);gap:12px;margin:8px 0 4px}
.figs small{display:block;color:var(--mute);font-size:12px;font-weight:600;letter-spacing:.04em;text-transform:uppercase}
.figs strong{display:block;font-size:26px;font-weight:680;letter-spacing:-.02em;font-variant-numeric:tabular-nums}
.figs span{display:block;color:var(--mute);font-size:12.5px;font-variant-numeric:tabular-nums}
#lastopen{margin:10px 0 14px;padding-top:10px;border-top:1px solid var(--line);font-size:14px}
.chart{display:grid;grid-template-columns:repeat(14,1fr);gap:4px;align-items:end;
  border-bottom:1px solid var(--line)}
.col{display:flex;flex-direction:column;align-items:center;justify-content:flex-end;height:112px;min-width:0}
.col em{font-style:normal;font-size:11.5px;color:var(--mute);font-variant-numeric:tabular-nums;margin-bottom:3px}
.col b{display:block;width:70%;max-width:22px}
.col b:first-of-type{border-radius:4px 4px 0 0}
.col b+b{margin-top:2px}
.col .h,.legend .h{background:var(--s1)}
.col .r,.legend .r{background:var(--s2)}
.days{display:grid;grid-template-columns:repeat(14,1fr);gap:4px;margin-top:4px}
.days span{text-align:center;font-size:11.5px;color:var(--mute);font-variant-numeric:tabular-nums}
.days span.today{color:var(--ink);font-weight:650}
.legend{display:flex;gap:16px;margin-top:10px;font-size:12.5px;color:var(--mute)}
.legend span{display:inline-flex;align-items:center;gap:6px}
.legend i{width:10px;height:10px;border-radius:3px}

details summary{list-style:none;cursor:pointer;padding:16px 18px;display:flex;justify-content:space-between;
  align-items:center;font-size:13px;font-weight:650;letter-spacing:.04em;text-transform:uppercase;color:var(--mute)}
details summary::-webkit-details-marker{display:none}
details summary::after{content:"";width:8px;height:8px;border-right:2px solid var(--mute);
  border-bottom:2px solid var(--mute);transform:rotate(45deg);transition:transform .2s;margin-right:4px}
details[open] summary::after{transform:rotate(-135deg)}
.tools{display:flex;flex-wrap:wrap;gap:8px;padding:0 18px 12px}
button,.btn,input{font:inherit;font-size:13.5px;border-radius:9px;border:1px solid var(--line);
  background:var(--card);color:var(--ink);padding:7px 12px}
button,.btn{cursor:pointer;font-weight:600;text-decoration:none}
button:hover,.btn:hover{border-color:var(--mute)}
input{flex:1;min-width:120px}
pre{margin:0;padding:14px 18px;border-top:1px solid var(--line);max-height:440px;overflow:auto;
  font:12px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;white-space:pre;
  border-radius:0 0 16px 16px}
footer{color:var(--mute);font-size:12.5px;text-align:center;padding:18px 8px 0}
</style>
</head>
<body>
<div class="wrap">

<header>
  <div class="brand">
    <div class="logo" aria-hidden="true">
      <svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"
           stroke-linecap="round"><path d="M4 4v16M20 4v16M4 8h16M4 16h16M9 8v8M15 8v8"/></svg>
    </div>
    <div style="min-width:0">
      <h1>Garage Gate</h1>
      <p id="sub">Connecting&hellip;</p>
    </div>
  </div>
  <span id="conn" class="pill"><i></i><span>Connecting</span></span>
</header>

<section id="hero" class="card hero stale" data-state="">
  <svg class="gate" viewBox="0 0 300 152" role="img" aria-label="Gate position, seen from above">
    <path class="arc" d="M148 28A112 112 0 0 1 36 140"/>
    <path class="arc" d="M152 28A112 112 0 0 0 264 140"/>
    <rect id="wl" class="wing" x="36" y="25" width="112" height="6" rx="3"/>
    <rect id="wr" class="wing" x="152" y="25" width="112" height="6" rx="3"/>
    <rect class="post" x="26" y="18" width="20" height="20" rx="5"/>
    <rect class="post" x="254" y="18" width="20" height="20" rx="5"/>
  </svg>
  <div class="state"><i></i><h2 id="state">&mdash;</h2></div>
  <p id="detail">&nbsp;</p>
  <p id="warn" class="warnbox" hidden></p>
  <div class="bar"><b id="prog"></b></div>
</section>

<section class="grid">
  <div class="card tile"><small>Gate signal</small><strong id="sig">&mdash;</strong><span id="sig2">&nbsp;</span></div>
  <div class="card tile"><small>Wi-Fi</small><strong id="wifi">&mdash;</strong><span id="wifi2">&nbsp;</span></div>
  <div class="card tile"><small>Uptime</small><strong id="up">&mdash;</strong><span>since last restart</span></div>
  <div class="card tile"><small>Memory</small><strong id="mem">&mdash;</strong><span id="mem2">&nbsp;</span></div>
</section>

<section class="card sec usage">
  <div class="sechead"><h3>Openings</h3><span id="since"></span></div>
  <div class="figs">
    <div><small>Today</small><strong id="nToday">&mdash;</strong><span id="sToday">&nbsp;</span></div>
    <div><small>Last 7 days</small><strong id="nWeek">&mdash;</strong><span id="sWeek">&nbsp;</span></div>
    <div><small>All time</small><strong id="nAll">&mdash;</strong><span id="sAll">&nbsp;</span></div>
  </div>
  <p id="lastopen">&nbsp;</p>
  <div class="chart" id="chart" role="img" aria-label="Openings per day, last 14 days"></div>
  <div class="days" id="days"></div>
  <div class="legend"><span><i class="h"></i>Apple Home</span><span><i class="r"></i>Remote control</span>
    <span style="margin-left:auto">last 14 days</span></div>
  <p id="travel"></p>
</section>

<section class="card sec">
  <div class="sechead"><h3>Gate activity</h3><span id="evinfo"></span></div>
  <div class="pills" id="gpills"></div>
  <ul id="events"><li class="empty" style="display:block">Nothing yet.</li></ul>
  <button id="more" class="more" type="button" hidden>Show all</button>
</section>

<details class="card" id="devbox">
  <summary><span>Device <span id="devcount" class="count"></span></span></summary>
  <div class="inner">
    <p class="note" style="padding:0 0 4px">Restarts, firmware updates and Wi-Fi outages.</p>
    <div class="pills" id="dpills"></div>
    <ul id="devents"><li class="empty" style="display:block">Nothing yet.</li></ul>
    <button id="dmore" class="more" type="button" hidden>Show all</button>
  </div>
</details>

<details class="card" id="logbox">
  <summary>Diagnostics log</summary>
  <div class="tools">
    <button id="reload" type="button">Refresh</button>
    <button id="copy" type="button">Copy</button>
    <a class="btn" href="/log" target="_blank" rel="noopener">Plain text</a>
    <button id="clear" type="button">Clear</button>
  </div>
  <div class="tools">
    <input id="mark" maxlength="30" placeholder="Marker text, e.g. opening now" aria-label="Marker text">
    <button id="addmark" type="button">Add marker</button>
  </div>
  <p class="note" id="lognote">&nbsp;</p>
  <pre id="log">Open to load the log.</pre>
</details>

<footer>This page only shows status. The gate is operated from the Home app.</footer>
</div>

<script>
var $ = function (id) { return document.getElementById(id); };
var st = null, t0 = 0, fails = 0;
var evData = { gate: [], device: [] }, evSeq = -1, evAt = 0, evBusy = false;
var stats = null, statSeq = -1, statAt = 0, statBusy = false;
var LABEL = { OPEN: 'Open', CLOSED: 'Closed', OPENING: 'Opening', CLOSING: 'Closing', STOPPED: 'Stopped' };

function dur(x) {
  x = Math.max(0, Math.round(x));
  if (x < 60) return x + ' s';
  if (x < 3600) return Math.floor(x / 60) + ' min ' + (x % 60) + ' s';
  if (x < 86400) return Math.floor(x / 3600) + ' h ' + Math.floor(x % 3600 / 60) + ' min';
  return Math.floor(x / 86400) + ' d ' + Math.floor(x % 86400 / 3600) + ' h';
}
function text(id, v) { var e = $(id); if (e.textContent !== v) e.textContent = v; }

function setConn(ok) {
  var c = $('conn');
  c.className = 'pill ' + (ok ? 'on' : 'off');
  c.lastChild.textContent = ok ? 'Online' : 'Offline';
  $('hero').classList.toggle('stale', !ok);
}

function poll() {
  fetch('/api/status', { cache: 'no-store' })
    .then(function (r) { return r.json(); })
    .then(function (j) { st = j; t0 = performance.now(); fails = 0; setConn(true); renderSlow(); })
    .catch(function () { if (++fails >= 3) setConn(false); });
}

// Things that only change when new data arrives
function renderSlow() {
  text('sub', st.ip + ' - firmware ' + (st.version ? st.version + ', built ' : '') + st.build.replace(/\s+/g, ' '));
  text('wifi', st.rssi + ' dBm');
  text('wifi2', st.rssi > -60 ? 'good signal' : st.rssi > -72 ? 'fair signal' : 'weak signal');
  text('mem', Math.round(st.heap / 1024) + ' kB');
  text('mem2', 'free');

  text('lognote', st.storage
    ? 'Stored on the device and kept across restarts. Times are ' +
      (st.clock ? 'clock times.' : 'seconds since start-up until the clock is set.')
    : 'Storage is not available: the log is lost at a restart.');

  // The history is fetched only when it has changed
  if (st.evSeq !== evSeq && !evBusy) {
    evBusy = true;
    fetch('/api/events', { cache: 'no-store' })
      .then(function (r) { return r.json(); })
      .then(function (j) { evData = j; evSeq = j.seq; evAt = performance.now(); evBusy = false; renderEvents(); })
      .catch(function () { evBusy = false; });
  }
  if (st.statSeq !== statSeq && !statBusy) {
    statBusy = true;
    fetch('/api/stats', { cache: 'no-store' })
      .then(function (r) { return r.json(); })
      .then(function (j) { stats = j; statSeq = j.seq; statAt = performance.now(); statBusy = false; renderStats(); })
      .catch(function () { statBusy = false; });
  }
}

var WDAY = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
function dayKey(d) { return d.getFullYear() * 10000 + (d.getMonth() + 1) * 100 + d.getDate(); }
function split(h, r) { return h + ' Home, ' + r + ' remote'; }

// Dashboard: counters and the chart of the last 14 days
function renderStats() {
  if (!stats) return;
  var map = {}, days = [], max = 4, i, d, x;
  stats.days.forEach(function (x) { map[x.d] = x; });
  for (i = 13; i >= 0; i--) {
    d = new Date(); d.setDate(d.getDate() - i);
    x = map[dayKey(d)] || { h: 0, r: 0 };
    days.push({ date: d, h: x.h, r: x.r });
    max = Math.max(max, x.h + x.r);
  }
  var t = days[13], wh = 0, wr = 0;
  days.slice(7).forEach(function (x) { wh += x.h; wr += x.r; });
  text('nToday', String(t.h + t.r)); text('sToday', split(t.h, t.r));
  text('nWeek', String(wh + wr)); text('sWeek', split(wh, wr));
  text('nAll', String(stats.total[0] + stats.total[1])); text('sAll', split(stats.total[0], stats.total[1]));

  var s = 'counting starts with the next opening';
  if (stats.since) { d = new Date(stats.since * 1000); s = 'counted since ' + d.getDate() + ' ' + MON[d.getMonth()]; }
  else if (stats.total[0] + stats.total[1]) s = '';
  text('since', s);

  var l = stats.last, who = l.src === 'home' ? 'Apple Home' : 'remote control';
  s = 'No opening recorded yet.';
  if (l.src) {
    var w = when(l, statAt);
    s = w === 'time unknown' ? 'Last opened by ' + who : 'Last opened ' + w + ' by ' + who;
  }
  text('lastopen', s);

  var tr = stats.travel, parts = [];
  if (tr && tr.open[2]) parts.push('Opening takes about ' + tr.open[0].toFixed(1) + ' s (last ' + tr.open[1].toFixed(1) + ' s)');
  if (tr && tr.close[2]) parts.push((parts.length ? 'closing ' : 'Closing takes about ') + tr.close[0].toFixed(1) +
    ' s (last ' + tr.close[1].toFixed(1) + ' s)');
  text('travel', parts.length ? parts.join(', ') + ', measured on this gate.' : '');

  var chart = $('chart'), labels = $('days');
  chart.textContent = ''; labels.textContent = '';
  days.forEach(function (x, n) {
    var col = document.createElement('div'); col.className = 'col';
    col.title = WDAY[x.date.getDay()] + ' ' + x.date.getDate() + ' ' + MON[x.date.getMonth()] + ': ' +
      x.h + ' Apple Home, ' + x.r + ' remote control';
    if (x.h + x.r) { var em = document.createElement('em'); em.textContent = x.h + x.r; col.appendChild(em); }
    [['r', x.r], ['h', x.h]].forEach(function (p) {
      if (!p[1]) return;
      var b = document.createElement('b'); b.className = p[0];
      b.style.height = Math.max(3, Math.round(p[1] / max * 84)) + 'px';
      col.appendChild(b);
    });
    chart.appendChild(col);
    var sp = document.createElement('span'); sp.textContent = x.date.getDate();
    if (n === 13) sp.className = 'today';
    labels.appendChild(sp);
  });
}

var MON = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
function two(n) { return (n < 10 ? '0' : '') + n; }

// Clock time if the device knew it, otherwise how long ago
function when(e, at) {
  if (at === undefined) at = evAt;
  if (e.t) {
    var d = new Date(e.t * 1000), hm = two(d.getHours()) + ':' + two(d.getMinutes());
    if (d.toDateString() === new Date().toDateString()) return hm;
    return d.getDate() + ' ' + MON[d.getMonth()] + ' ' + hm;
  }
  if (e.age >= 0) return dur(e.age + (performance.now() - at) / 1000) + ' ago';
  return 'time unknown';
}

// The two history lists; f = active filter ('' = all), all = show every entry
var LISTS = [
  { key: 'gate', ul: 'events', more: 'more', pills: 'gpills', f: '', all: false,
    types: [['', 'All'], ['m', 'Movement'], ['h', 'Apple Home'], ['r', 'Remote'], ['w', 'Warnings']] },
  { key: 'device', ul: 'devents', more: 'dmore', pills: 'dpills', f: '', all: false,
    types: [['', 'All'], ['s', 'Restarts'], ['f', 'Firmware'], ['n', 'Wi-Fi']] }
];

function renderEvents() {
  LISTS.forEach(renderList);
  text('evinfo', st && st.storage ? 'kept across restarts' : '');
  text('devcount', evData.device.length ? String(evData.device.length) : '');
}

function renderList(L) {
  var items = evData[L.key];
  var shown = items.filter(function (e) { return !L.f || e.k === L.f; });

  // Filter pills, each with the number of entries of its type
  var box = $(L.pills);
  box.textContent = '';
  L.types.forEach(function (t) {
    var n = t[0] ? items.filter(function (e) { return e.k === t[0]; }).length : items.length;
    var b = document.createElement('button');
    b.type = 'button';
    b.className = 'fp' + (L.f === t[0] ? ' on' : '');
    b.setAttribute('aria-pressed', L.f === t[0] ? 'true' : 'false');
    b.textContent = t[1];
    var c = document.createElement('span'); c.textContent = n;
    b.appendChild(c);
    b.onclick = function () { L.f = t[0]; L.all = false; renderList(L); };
    box.appendChild(b);
  });

  var ul = $(L.ul);
  ul.textContent = '';
  if (!shown.length) {
    var none = document.createElement('li');
    none.className = 'empty'; none.style.display = 'block';
    none.textContent = items.length ? 'No entries of this type.' : 'Nothing yet.';
    ul.appendChild(none);
  }
  (L.all ? shown : shown.slice(0, 12)).forEach(function (e) {
    var li = document.createElement('li');
    var dot = document.createElement('i');
    var key = e.title.toLowerCase().split(' ')[0];
    var bad = /not verified|reversed|still open|wi-fi lost/i.test(e.title) || /crash|watchdog|brownout/i.test(e.detail);
    dot.className = bad || e.k === 'w' ? 'warn' : key;
    var div = document.createElement('div');
    var b = document.createElement('b'); b.textContent = e.title;
    var sp = document.createElement('span'); sp.textContent = e.detail;
    div.appendChild(b); div.appendChild(sp);
    var tm = document.createElement('time'); tm.textContent = when(e);
    if (e.t) tm.title = new Date(e.t * 1000).toLocaleString();
    li.appendChild(dot); li.appendChild(div); li.appendChild(tm);
    ul.appendChild(li);
  });
  var more = $(L.more);
  more.hidden = shown.length <= 12;
  more.textContent = L.all ? 'Show fewer' : 'Show all ' + shown.length;
  more.onclick = function () { L.all = !L.all; renderList(L); };
}

// Things that move between polls
function renderFast() {
  if (!st) return;
  var dt = (performance.now() - t0) / 1000;
  var d = st.door, age = d.stateAge + dt, s = d.state;
  var hero = $('hero');
  hero.dataset.state = s.toLowerCase();
  text('state', LABEL[s] || s);

  var open = 0, detail = '', prog = 0;
  if (s === 'CLOSED') {
    detail = 'Closed for ' + dur(age);
  } else if (s === 'OPEN') {
    open = d.pos > 0 && d.pos < 1 ? d.pos : 1;   // one wing can be open partway on purpose
    var left = d.tAuto - age;
    if (d.relayAge >= 0 && d.relayAge < d.stateAge) left = d.tAutoPulse - (d.relayAge + dt);
    if (left > 1) {
      detail = 'Closes by itself in about ' + Math.ceil(left) + ' s';
      prog = Math.min(1, left / d.tAuto);
    } else {
      detail = 'Open for ' + dur(age);
    }
    if (d.wing) detail += (detail ? ' - ' : '') + 'one wing';
  } else if (s === 'OPENING') {
    var p0 = d.pos || 0, needO = d.need || (1 - p0) * d.tOpen;
    var to = d.to || 1;
    open = Math.min(Math.min(.97, to), p0 + (to - p0) * age / needO); prog = Math.min(.97, age / needO);
    detail = age < needO ? 'About ' + Math.ceil(needO - age) + ' s left' : 'Almost open';
    if (d.wing) detail += ' - one wing';
  } else if (s === 'CLOSING') {
    var p1 = d.pos == null ? 1 : d.pos, needC = d.need || p1 * d.tClose;
    open = Math.max(.03, p1 * (1 - age / needC)); prog = Math.min(.97, age / needC);
    detail = age < needC ? 'About ' + Math.ceil(needC - age) + ' s left' : 'Almost closed';
  } else if (s === 'STOPPED') {
    open = d.pos || .5; prog = open;
    detail = 'Stopped partway for ' + dur(age) + ' - will not close by itself';
  }
  text('detail', detail || String.fromCharCode(160));
  $('warn').hidden = !d.warn;
  text('warn', d.warn || '');
  $('prog').style.width = (prog * 100).toFixed(1) + '%';

  var a = (open * 84).toFixed(1);
  $('wl').setAttribute('transform', 'rotate(' + a + ' 36 28)');
  // One wing: only the left leaf moves
  $('wr').setAttribute('transform', 'rotate(-' + (d.wing ? '0' : a) + ' 264 28)');

  text('sig', st.pulsing ? 'Pulsing' : (st.level === 'HIGH' ? 'High' : 'Low'));
  text('sig2', st.pulsing ? 'gate is moving' : 'steady for ' + dur(st.levelAge + dt));
  text('up', dur(st.uptime + dt));
}

function loadLog() {
  fetch('/log', { cache: 'no-store' })
    .then(function (r) { return r.text(); })
    .then(function (t) { var p = $('log'); p.textContent = t; p.scrollTop = p.scrollHeight; })
    .catch(function () { $('log').textContent = 'Could not load the log.'; });
}
$('logbox').addEventListener('toggle', function () { if (this.open) loadLog(); });
$('reload').onclick = loadLog;
$('copy').onclick = function () {
  var r = document.createRange(); r.selectNodeContents($('log'));
  var s = getSelection(); s.removeAllRanges(); s.addRange(r);
  try { document.execCommand('copy'); this.textContent = 'Copied'; } catch (e) { this.textContent = 'Select and copy'; }
  var b = this; setTimeout(function () { b.textContent = 'Copy'; }, 1500);
};
$('clear').onclick = function () {
  if (confirm('Clear the stored diagnostics log? The history is kept.')) fetch('/clear').then(loadLog);
};
$('addmark').onclick = function () {
  var m = $('mark');
  fetch('/mark?t=' + encodeURIComponent(m.value)).then(function () { m.value = ''; loadLog(); });
};
$('mark').addEventListener('keydown', function (e) { if (e.key === 'Enter') $('addmark').click(); });

poll();
setInterval(poll, 1000);
setInterval(renderFast, 100);
setInterval(function () { renderEvents(); renderStats(); }, 30000);   // keeps "x ago" and "today" current
</script>
</body>
</html>
)HTML";
