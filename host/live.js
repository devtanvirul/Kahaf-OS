// Packaged billing only. Live speeds of the router, the customers and their
// devices. The router measures once for all open pages and only while a page
// asks. Every number is bytes counted by the router over the time that really
// passed between two readings. Nothing is guessed: without a reading the page
// says so. The lines live in this page and are gone when it closes.
const liveMost = 300, liveModes = ["Data usage collection is off", "", "The router clock is not set yet", "Flow offloading is on, so speeds would be too low",
  "The counters of the router are not available", "The usage or billing records cannot be read", "No registered devices to measure"];
let live = null, liveBusy = false, livePaused = false, liveTimer, liveFailed = 0, liveAskedAt = 0, liveClock = 0;
let liveWan = [], liveNames = new Map(), liveNamesAt = 0, liveWindow = 60, liveAll = false, liveTouched = 0;
let liveOwners = new Map(), liveDevices = new Map();
const liveScopes = new Set();

const liveNumber = n => n.toFixed(n < 100 ? 2 : n < 1000 ? 1 : 0);
const liveSpan = s => s < 60 || s % 60 ? s + " s" : s / 60 + " min";
const liveTime = at => new Date(Date.now() - performance.now() + at).toLocaleTimeString("en-GB", {timeZone:"Asia/Dhaka"});

function liveReply(frame) {
  if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid live reply");
  // Offsets count the status byte that the listener takes off.
  const n = (at, size) => parseInt(frame.slice(2 * (at - 1), 2 * (at - 1 + size)), 16);
  const reply = {flags:n(1, 1), interval:n(2, 2), history:n(4, 2), mode:n(6, 1), settling:n(7, 1) === 1, link:n(8, 1),
    wan:{serial:n(9, 4), age:n(13, 4), span:n(17, 4), down:n(21, 6), up:n(27, 6)},
    serial:n(33, 4), age:n(37, 4), span:n(41, 4), counted:n(45, 2), next:n(47, 2), rows:[]};
  if (reply.mode > 6 || reply.link > 3 || reply.interval < 1) throw new Error("Invalid live reply");
  for (let at = 52; at < 1611 && n(at, 1); ) {
    const kind = n(at, 1), row = {kind, mac:frame.slice(2 * at, 2 * at + 12).toUpperCase().match(/../g).join(":"), owner:String(n(at + 7, 4)), down:0, up:0};
    if (kind > 3) throw new Error("Invalid live reply");
    if (kind === 2) Object.assign(row, {up:n(at + 11, 5), down:n(at + 16, 5)});
    at += kind === 2 ? 21 : 11;
    reply.rows.push(row);
  }
  return reply;
}

// All rows of one reading. A new reading between two pages starts over once.
async function readLive() {
  const hex = (n, size) => n.toString(16).padStart(size, "0");
  for (let attempt = 0; ; attempt++) {
    let first = null;
    for (let serial = 0, next = 0, page = 0; page < 64; page++) {
      const answer = await post("live", {frame:hex(serial, 8) + hex(next, 4)});
      if (!answer) { first = null; break; }
      const reply = liveReply(answer.frame);
      if (first) first.rows.push(...reply.rows);
      else first = reply;
      if (!reply.next) return first;
      serial = reply.serial;
      next = reply.next;
    }
    if (attempt === 2) throw new Error("The reading changed while it was read");
  }
}

function livePush(points, point, most) {
  const last = points.at(-1);
  // A line breaks where readings are missing.
  point.broken = !last || point.at - last.at > 1.6 * point.span + 700;
  points.push(point);
  while (points.length > most || (points.length && point.at - points[0].at > live.history * 1000 + 2 * point.span)) points.shift();
}

const liveMbps = (bytes, span) => bytes * 8 / (span * 1000);

function takeLive(reply) {
  const now = performance.now(), earlier = live;
  // The page slept, or the settings changed. Old points no longer fit the time line.
  if (Math.abs(Date.now() - now - liveClock) > 2000) { liveWan = []; liveOwners.clear(); liveDevices.clear(); }
  liveClock = Date.now() - now;
  live = reply;
  live.at = now;
  if (reply.link === 2 && reply.wan.span && earlier?.wan.serial !== reply.wan.serial)
    livePush(liveWan, {at:now - reply.wan.age, span:reply.wan.span, down:liveMbps(reply.wan.down, reply.wan.span), up:liveMbps(reply.wan.up, reply.wan.span)}, 1200);
  if (reply.serial && earlier?.serial === reply.serial) return;
  const at = now - reply.age, owners = new Map(), devices = new Map();
  for (const {kind, mac, owner, down, up} of reply.rows) {
    const sum = owners.get(owner) || {state:"wait", down:0, up:0, count:0};
    sum.count++;
    if (kind !== 3) {
      sum.state = "ready";
      sum.down += down;
      sum.up += up;
    }
    owners.set(owner, sum);
    devices.set(mac, {state:kind === 3 ? "wait" : "ready", owner, down, up});
  }
  const merge = (fresh, old) => {
    for (const [key, item] of fresh) {
      item.points = old.get(key)?.points || [];
      if (item.state !== "ready" || !reply.span) continue;
      item.down = liveMbps(item.down, reply.span);
      item.up = liveMbps(item.up, reply.span);
      livePush(item.points, {at, span:reply.span, down:item.down, up:item.up}, liveMost);
    }
    return fresh;
  };
  liveOwners = merge(owners, liveOwners);
  liveDevices = merge(devices, liveDevices);
}

// Why there is no speed now, or nothing.
function liveReason(scope) {
  if (livePaused) return "Paused";
  if (!live) return liveFailed ? "Unavailable" : "Waiting for data";
  if (!(live.flags & 1)) return "Live monitoring is off";
  if (liveFailed > 1 || performance.now() - live.at > 3000 * live.interval + 4000) return "Unavailable";
  if (scope === "wan") return live.link === 2 ? "" : live.link === 1 ? "Waiting for data" : live.link === 0 ? "No internet line found" : "Unavailable";
  if (!(live.flags & (scope === "owner" ? 2 : 4))) return scope === "owner" ? "Customer speeds are off" : "Device speeds are off";
  if (live.mode !== 1) return live.mode === 6 ? "Not measured" : "Unavailable";
  return live.settling ? "Waiting for data" : "";
}

function liveItem(scope, key) {
  const reason = liveReason(scope);
  if (reason) return {reason, points:[]};
  if (scope === "wan") return {...liveWan.at(-1), points:liveWan, reason:liveWan.length ? "" : "Waiting for data"};
  const item = (scope === "owner" ? liveOwners : liveDevices).get(key);
  return !item ? {reason:"Unavailable", points:[]} : item.state === "wait" ? {reason:"Waiting for data", points:item.points} : {...item, reason:""};
}

// ---- Pictures ----

const liveTops = [1, 2, 4, 8, 12, 20, 40, 60, 80, 100, 160, 200, 400, 600, 800, 1000, 2000, 4000, 10000];

function livePath(points, now, span, top, key, width, height) {
  const x = at => (width * (1 - (now - at) / span)).toFixed(1), y = n => (height - height * Math.min(1, n / top)).toFixed(1);
  let path = "", last = null;
  for (const point of points) {
    if (now - point.at > span) continue;
    path += !path || point.broken ? "M" + x(point.at) + " " + y(point[key]) + "h.1" : "L" + x(point.at) + " " + y(point[key]);
    last = point;
  }
  return last ? path : "";
}

const liveArea = (path, height) => path.split("M").slice(1).filter(part => part.includes("L")).map(part => {
  const points = part.replace("h.1", "").split("L").map(one => one.split(" "));
  return "M" + points[0][0] + " " + height + "L" + points.map(one => one.join(" ")).join("L") + "L" + points.at(-1)[0] + " " + height + "Z";
}).join("");

// Windows that hold at least five readings and are not longer than the history.
function liveWindows() {
  const {interval, history} = live || {interval:3, history:300};
  const fit = [30, 60, 300, 600, 900, 1800, 3600].filter(s => s <= history && s >= 5 * interval);
  if (!fit.includes(history)) fit.push(history);
  return fit.slice(-4).length < fit.length ? [...fit.slice(0, 3), fit.at(-1)] : fit;
}

// One graph with its numbers. scope is wan, owner or mac.
function liveGraph(scope, key, title) {
  const ranges = block("tabs"), duo = {}, stats = {}, chart = livePlot();
  const state = node("span", ""), time = node("time", ""), pause = iconButton("pause", "Pause", () => pauseLive(!livePaused));
  const settings = iconButton("gear", "Settings", () => openMonitor());
  const box = document.createElement("section"), numbers = block("live-duo");
  box.className = "panel live-graph";
  ranges.setAttribute("role", "group");
  ranges.setAttribute("aria-label", "Time shown");
  for (const [way, text] of [["down", "Download"], ["up", "Upload"]]) {
    const value = node("strong", "—"), side = block(way === "down" ? "rx" : "tx", node("span", ""), value, node("em", "Mbps")), about = node("small", "");
    side.firstChild.append(icon(way), text);
    side.append(about);
    duo[way] = value;
    stats[way] = about;
    numbers.append(side);
  }
  state.className = "live-state";
  settings.setAttribute("aria-label", "Monitoring settings");
  box.append(block("panel-head", node("h2", title), ranges), numbers, chart.box, block("live-foot", state, time, pause, settings));
  if (scope !== "wan") settings.remove();
  const paint = () => {
    const item = liveItem(scope, key), windows = liveWindows();
    if (!windows.includes(liveWindow)) liveWindow = windows.includes(60) ? 60 : windows[0];
    if (ranges.dataset.windows !== windows.join()) {
      ranges.dataset.windows = windows.join();
      ranges.replaceChildren(...windows.map(s => overviewButton(s < 60 || s % 60 ? s + "s" : s === 60 ? "60s" : s / 60 + "m", () => { liveWindow = s; paintLive(); })));
      [...ranges.children].forEach((tab, i) => tab.setAttribute("aria-label", "Last " + liveSpan(windows[i])));
    }
    [...ranges.children].forEach((tab, i) => tab.setAttribute("aria-pressed", String(windows[i] === liveWindow)));
    const points = item.points, last = points.at(-1), span = liveWindow * 1000, clock = performance.now();
    // The newest reading stands at the right edge while readings arrive.
    const now = last && clock - last.at < 2500 * (live?.interval || 3) + 2000 ? last.at : clock;
    const shown = points.filter(point => now - point.at <= span);
    const most = Math.max(0, ...shown.map(point => Math.max(point.down, point.up))), top = liveTops.find(n => n >= most) || most;
    chart.paint(shown, now, span, top, !item.reason && now === last?.at, item.reason);
    // An average over time, so a long reading weighs more than a short one.
    const total = shown.reduce((sum, point) => sum + point.span, 0);
    for (const way of ["down", "up"]) {
      duo[way].textContent = item.reason ? "—" : liveNumber(item[way]);
      stats[way].textContent = !total ? "" : "Average " + liveNumber(shown.reduce((sum, point) => sum + point[way] * point.span, 0) / total) +
        " · peak\u00a0" + liveNumber(Math.max(...shown.map(point => point[way])));
    }
    state.textContent = item.reason || "Live · every " + liveSpan(live.interval);
    state.classList.toggle("on", !item.reason);
    time.textContent = last ? "Last reading " + liveTime(last.at) : "";
    pause.firstChild.replaceWith(icon(livePaused ? "play" : "pause"));
    pause.lastChild.textContent = livePaused ? "Resume" : "Pause";
    pause.hidden = Boolean(live && !(live.flags & 1));
  };
  return {box, paint, ranges, numbers, plot:chart.box, foot:[state, time, pause, settings]};
}

// ---- The plot ----

// Download as a filled line, upload as a second one, on one scale. The curve
// goes through every reading and never above or below its neighbours. A gap
// shows where a reading is missing, a ring marks the newest one.
let livePlots = 0;
const plotSizes = new ResizeObserver(list => { for (const {target} of list) target.drawPlot(); });
function livePlot() {
  const serial = ++livePlots, path = name => drawing("path", {class:name}), shade = way => drawing("linearGradient", {id:"shade-" + way + serial, x1:0, y1:0, x2:0, y2:1},
    drawing("stop", {offset:0, class:"shade-" + way}), drawing("stop", {offset:1, class:"shade-" + way, "stop-opacity":0}));
  const area = path("area rx"), down = path("line rx"), deep = path("area tx"), up = path("line tx"), lines = drawing("g", {}, area, deep, up, down);
  const window = drawing("rect", {}), clip = drawing("clipPath", {id:"plot-" + serial}, window), grid = drawing("g", {class:"grid"}), cross = drawing("g", {class:"cross"});
  const mark = way => drawing("g", {class:"now " + way}, drawing("circle", {r:9}), drawing("circle", {r:4})), marks = [mark("tx"), mark("rx")];
  const svg = drawing("svg", {role:"img", "aria-label":"Download and upload in Mbps over time. The numbers stand beside it."},
    drawing("defs", {}, shade("down"), shade("up"), clip), grid, drawing("g", {"clip-path":"url(#plot-" + serial + ")"}, lines), ...marks, cross);
  const tip = block("tip"), empty = block("plot-empty"), box = block("live-plot", svg, empty, tip), calm = matchMedia("(prefers-reduced-motion:reduce)");
  let state = null, pointer = null, seen = 0;
  area.style.fill = "url(#shade-down" + serial + ")";
  deep.style.fill = "url(#shade-up" + serial + ")";
  tip.hidden = empty.hidden = true;
  const n = value => +value.toFixed(1);
  const frame = () => {
    const {width, height} = svg.getBoundingClientRect(), left = 38, right = width - 12, roof = 12, floor = height - 26;
    return {width, height, left, right, roof, floor, x:at => n(left + (right - left) * (1 - (state.now - at) / state.span)),
      y:value => n(floor - (floor - roof) * Math.min(1, value / (state.top || 1)))};
  };

  function draw() {
    if (!state) return;
    const {points, span, top, on, reason} = state, {width, height, left, right, roof, floor, x, y} = frame();
    if (!width || !height) return;
    const parts = [];
    for (const point of points) {
      if (!parts.length || point.broken) parts.push([]);
      parts.at(-1).push(point);
    }
    const line = key => parts.map(part => part.map((point, i) => {
      const at = x(point.at), level = y(point[key]);
      if (!i) return "M" + at + " " + level + (part.length > 1 ? "" : "h.1");
      const before = part[i - 1], middle = n((x(before.at) + at) / 2);
      return "C" + middle + " " + y(before[key]) + " " + middle + " " + level + " " + at + " " + level;
    }).join(""));
    const fill = key => line(key).map((one, i) => one.replace("h.1", "") + "V" + floor + "H" + x(parts[i][0].at) + "Z").join("");
    down.setAttribute("d", line("down").join(""));
    up.setAttribute("d", line("up").join(""));
    area.setAttribute("d", fill("down"));
    deep.setAttribute("d", fill("up"));
    for (const [name, value] of Object.entries({x:left, y:0, width:Math.max(0, right - left), height})) window.setAttribute(name, value);
    const label = (text, at, level, anchor) => { const el = drawing("text", {x:n(at), y:n(level), "text-anchor":anchor}); el.textContent = text; return el; };
    const ago = part => part ? "−" + (span < 180000 ? span * part / 1000 + " s" : +(span * part / 60000).toFixed(1) + " min") : "Now";
    const times = width > 620 ? [1, .75, .5, .25, 0] : [1, .5, 0], levels = height > 200 ? [0, 1, 2, 3, 4] : [0, 2, 4];
    grid.replaceChildren(...levels.flatMap(i => [drawing("path", {d:"M" + left + " " + (Math.round(floor - (floor - roof) * i / 4) + .5) + "H" + right}),
      label(String(+((top || 1) * i / 4).toFixed(2)), left - 10, floor - (floor - roof) * i / 4 + 4, "end")]),
      ...times.map(part => label(ago(part), right - (right - left) * part, height - 6, part === 1 ? "start" : part ? "middle" : "end")));
    const last = points.at(-1);
    marks.forEach((one, i) => {
      one.style.display = on ? "" : "none";
      one.style.transition = seen ? "" : "none";
      if (on) one.style.transform = "translate(" + right + "px," + y(last[i ? "down" : "up"]) + "px)";
    });
    empty.hidden = points.length > 0;
    empty.textContent = reason || "Waiting for data";
    if (on && seen && last.at > seen && !calm.matches && last.at - seen < span / 4)
      lines.animate([{transform:"translateX(" + n((right - left) * (last.at - seen) / span) + "px)"}, {transform:"none"}], {duration:700, easing:"cubic-bezier(.3,0,.2,1)"});
    seen = last?.at || 0;
    point();
  }

  // The reading under the pointer.
  function point() {
    tip.hidden = true;
    cross.replaceChildren();
    if (!pointer || !state?.points.length) return;
    const {width, left, right, roof, floor, x, y} = frame();
    if (pointer.x < left - 8 || pointer.x > right + 12) return;
    const at = state.now - state.span * (1 - (pointer.x - left) / (right - left));
    const near = state.points.reduce((best, one) => Math.abs(one.at - at) < Math.abs(best.at - at) ? one : best), place = x(near.at);
    cross.replaceChildren(drawing("path", {d:"M" + place + " " + roof + "V" + floor}), drawing("circle", {cx:place, cy:y(near.up), r:4.5, class:"tx"}), drawing("circle", {cx:place, cy:y(near.down), r:4.5, class:"rx"}));
    tip.replaceChildren(node("small", liveTime(near.at)), plotLine("down", "Download", liveNumber(near.down) + " Mbps"), plotLine("up", "Upload", liveNumber(near.up) + " Mbps"));
    tip.hidden = false;
    tip.style.left = Math.max(4, place > width / 2 ? place - tip.offsetWidth - 14 : place + 14) + "px";
    tip.style.top = roof + "px";
  }
  box.onpointermove = box.onpointerdown = event => {
    pointer = {x:event.clientX - svg.getBoundingClientRect().left};
    point();
  };
  box.onpointerleave = () => { pointer = null; point(); };
  svg.drawPlot = () => { seen = 0; draw(); };
  plotSizes.observe(svg);
  return {box, paint:(points, now, span, top, on, reason) => { state = {points, now, span, top, on, reason}; draw(); }};
}

function liveMini() {
  return drawing("svg", {class:"trend", viewBox:"0 0 60 24", preserveAspectRatio:"none", "aria-hidden":"true"}, drawing("path", {class:"area"}), drawing("path", {}));
}

function paintMini(svg, item) {
  const on = item.points.length > 1 && (!live || live.flags & 8), span = 1000 * Math.max(60, 20 * (live?.interval || 3));
  svg.classList.toggle("off", !on);
  const last = item.points.at(-1);
  const top = Math.max(.1, ...item.points.map(point => point.down));
  const line = on && last && !item.reason ? livePath(item.points, last.at, span, top, "down", 60, 21) : "";
  svg.firstChild.setAttribute("d", liveArea(line, 24));
  svg.lastChild.setAttribute("d", line);
}

// The strip on the card of a customer or a device.
function liveStrip(scope, key, title) {
  const strip = overviewButton("", () => openLive(scope, key, title)), state = node("span", ""), numbers = node("span", "");
  const down = node("b", ""), up = node("b", ""), mini = liveMini();
  strip.className = "live-strip";
  state.className = "live-state";
  numbers.className = "live-numbers";
  down.className = "rx";
  up.className = "tx";
  numbers.append(down, up, node("em", "Mbps"));
  strip.append(state, mini, numbers);
  strip.setAttribute("aria-label", "Live speed of " + title);
  strip.paintLive = () => {
    const item = liveItem(scope, key);
    state.textContent = item.reason || "Live";
    state.classList.toggle("on", !item.reason);
    numbers.hidden = Boolean(item.reason);
    if (!item.reason) {
      down.textContent = "↓ " + liveNumber(item.down);
      up.textContent = "↑ " + liveNumber(item.up);
    }
    paintMini(mini, item);
  };
  strip.paintLive();
  return strip;
}

// ---- The Overview ----

const liveRouter = liveGraph("wan", "", "Live bandwidth"), liveBoard = document.createElement("section"), liveList = block("speed-list");
const liveSort = document.createElement("select"), liveMore = overviewButton("", () => { liveAll = !liveAll; paintBoard(true); }), liveNote = node("small", "");
const liveOrders = [["down","Download"], ["up","Upload"], ["both","Combined"], ["name","Name"], ["online","Online first"]];
{
  liveBoard.className = "panel speeds";
  for (const [value, text] of liveOrders) liveSort.add(new Option(text, value));
  liveSort.setAttribute("aria-label", "Sort customer speeds by");
  liveSort.onchange = () => { liveTouched = 0; paintBoard(true); };
  liveMore.className = "link";
  const head = block("speed-head", node("span", "Customer"), node("span", "Trend"), node("span", "↓ Mbps"), node("span", "↑ Mbps"));
  head.setAttribute("aria-hidden", "true");
  liveBoard.append(block("panel-head", node("h2", "Customer speeds"), block("speed-tools", liveSort, linkButton("View all", () => showView(directory)))), head, liveList, block("speed-foot", liveNote, liveMore));
  // Rows do not move away from under a finger or a pointer.
  for (const name of ["pointermove", "pointerdown", "wheel", "touchstart", "focusin"])
    liveList.addEventListener(name, () => { liveTouched = performance.now(); }, {passive:true});
  // The numbers and the graph stand in the card, the state of the reading under the title.
  const [state, time, pause, settings] = liveRouter.foot;
  hero.classList.add("live");
  heroText.append(liveRouter.numbers);
  hero.append(block("hero-tools", liveRouter.ranges, pause, settings), liveRouter.plot);
  overviewBar.firstElementChild.after(block("bar-text", state, time, overviewUpdated));
  todayBest.parentElement.before(block("overview-columns wide", liveBoard));
  const link = overviewButton("", () => views.find(view => view.section === wifi).tabs[0].click());
  link.className = "hardware";
  link.setAttribute("aria-label", "Network settings");
  link.append(icon("router"), node("span", "Network"));
  heroLinks.append(link);
}

function liveOnline(owner) {
  return (presence || []).filter(row => row.owner === owner && row.state === 1).length;
}

function paintBoard(sort) {
  const reason = liveReason("owner"), ids = new Set([...liveNames.keys(), ...liveOwners.keys()]);
  const rows = [...ids].map(id => ({id, name:liveNames.get(id) || customerId(id), item:liveItem("owner", id), online:liveOnline(id)}));
  const speed = ({item}, way) => item.reason ? -1 : way === "both" ? item.down + item.up : item[way];
  // Beside the longer list of a wide window there is room for more lines.
  const few = innerWidth > 1100 ? 8 : 5, by = liveSort.value, busy = !sort && performance.now() - liveTouched < 4000;
  rows.sort((a, b) => (by === "name" ? 0 : by === "online" ? Math.min(b.online, 1) - Math.min(a.online, 1) || speed(b, "both") - speed(a, "both") : speed(b, by) - speed(a, by)) ||
    a.name.localeCompare(b.name) || Number(a.id) - Number(b.id));
  const old = new Map([...liveList.children].filter(el => el.dataset.owner).map(el => [el.dataset.owner, el]));
  const chosen = busy && old.size ? [...old.keys()].map(id => rows.find(row => row.id === id)).filter(Boolean) : rows.slice(0, liveAll ? rows.length : few);
  const elements = chosen.map(row => {
    let el = old.get(row.id);
    if (!el) {
      el = overviewButton("", () => openLive("owner", row.id, liveNames.get(row.id) || customerId(row.id)));
      el.dataset.owner = row.id;
      const badge = node("i", ""), who = node("span", "");
      badge.setAttribute("aria-hidden", "true");
      badge.className = ["good", "blue", "warn"][Number(row.id) % 3];
      who.append(node("strong", ""), node("small", ""));
      el.append(badge, who, liveMini(), node("b", ""), node("b", ""));
      el.children[3].className = "rx";
      el.children[4].className = "tx";
    }
    const [badge, who, mini, down, up] = el.children, {item} = row;
    badge.textContent = [...row.name][0].toUpperCase();
    who.firstChild.textContent = row.name;
    who.lastChild.textContent = customerId(row.id) + (presence ? row.online ? " · Online" : " · Offline" : "");
    down.textContent = item.reason ? "—" : liveNumber(item.down);
    up.textContent = item.reason ? "—" : liveNumber(item.up);
    el.title = item.reason;
    paintMini(mini, item);
    return el;
  });
  if (elements.length !== liveList.children.length || elements.some((el, i) => liveList.children[i] !== el)) liveList.replaceChildren(...elements);
  if (!elements.length) liveList.append(node("p", "No customer has a registered device yet."));
  liveList.classList.toggle("all", liveAll);
  liveNote.textContent = reason ? reason + (live && live.mode !== 1 && liveModes[live.mode] ? ". " + liveModes[live.mode] + "." : ".") : "Tap a name for live details";
  liveMore.hidden = rows.length <= few;
  liveMore.textContent = liveAll ? "Show fewer" : "Show all " + rows.length;
}

// ---- One customer or one device ----

function openLive(scope, key, title) {
  if (!csrf || document.querySelector("dialog")) return;
  const box = document.createElement("dialog"), graph = liveGraph(scope, key, title), rows = document.createElement("dl"), parts = block("speed-parts");
  const show = (name, value) => { const line = document.createElement("div"); line.append(node("dt", name), node("dd", value)); rows.append(line); };
  box.className = "customer-editor live-dialog";
  box.id = "liveDetails";
  box.setAttribute("aria-label", "Live speed of " + title);
  graph.box.className = "live-graph";
  const seen = new Map((presence || []).map(row => [row.mac, row])), place = seen.get(key);
  if (scope === "mac") {
    show("MAC address", key);
    if (place) show("Connection", (["", "Online", "Seen recently", "Not seen now"][place.state] || "Not here now") + (place.address ? " · " + place.address : "") +
      (place.via ? " · " + (place.via === 2 ? "Wi-Fi" : "Cable") : ""));
  }
  const paint = () => {
    graph.paint();
    if (scope !== "owner") return;
    const devices = [...liveDevices].filter(([, item]) => item.owner === key);
    parts.replaceChildren(...devices.map(([mac]) => {
      const item = liveItem("mac", mac), line = block("speed-part", node("code", mac), node("b", item.reason || "↓ " + liveNumber(item.down)));
      if (!item.reason) line.append(node("b", "↑ " + liveNumber(item.up)));
      line.children[1].className = "rx";
      if (line.children[2]) line.children[2].className = "tx";
      return line;
    }));
  };
  const actions = block("actions"), leave = action => () => { box.close(); action(); };
  if (scope === "owner") actions.append(iconButton("users", "Open customer", leave(() => showCustomer(key))),
    iconButton("wallet", "Pay bill", leave(() => withCustomer(key, payCustomer))));
  box.append(graph.box, rows, parts, node("p", scope === "owner" ? "All registered devices of this customer together, measured by the router." :
    "Everything that passes the router under this MAC address. Devices behind a customer's own router or access point with address sharing count as this one device."),
    actions, overviewButton("Close", () => box.close()));
  liveScopes.add(paint);
  box.onclose = () => { liveScopes.delete(paint); box.remove(); };
  document.body.append(box);
  paint();
  box.showModal();
  if (scope === "owner") showLimits(key, show).catch(() => {});
  scheduleLive();
}

async function showLimits(owner, show) {
  const rates = await post("rates", {owner});
  if (!rates) return;
  const limit = value => Number(value) ? value + " Mbps" : "No limit";
  show("Speed limit", "↓ " + limit(rates.down) + " · ↑ " + limit(rates.up));
}

// Reads the present record first, so an action never starts from an old one.
async function withCustomer(id, action) {
  const row = await post("customers", {after:(BigInt(id) - 1n).toString()}).catch(() => null);
  if (row?.id === String(id)) action(row);
  else message.textContent = "Could not read this customer. Try again.";
}

// ---- The clock ----

function paintLive() {
  if (!overview.hidden) { liveRouter.paint(); paintBoard(false); }
  for (const strip of document.querySelectorAll("section:not([hidden]) .live-strip")) if (strip.offsetParent) strip.paintLive();
  for (const paint of liveScopes) paint();
}

const liveNeeded = () => Boolean(csrf) && !document.hidden && !livePaused &&
  (!overview.hidden || !directory.hidden || !nearby.hidden || liveScopes.size > 0);

// The next question comes just after the router's next reading. One at a time.
function scheduleLive() {
  clearTimeout(liveTimer);
  if (!liveNeeded() || liveBusy) return;
  let wait = 0;
  if (liveFailed) wait = Math.min(30000, 1000 * 2 ** liveFailed);
  else if (live && !(live.flags & 1)) return;
  else if (live) {
    const every = 1000 * live.interval, waiting = live.link === 1 || live.settling;
    wait = waiting ? Math.min(every, 1500) : Math.max(200, every - (live.link === 2 ? live.wan.age : live.age) + 120);
    wait -= performance.now() - live.at;
  }
  liveTimer = setTimeout(pollLive, Math.max(0, Math.min(wait, 60500)));
}

async function pollLive() {
  if (liveBusy || !liveNeeded()) return;
  const session = generation;
  liveBusy = true;
  try {
    const reply = await readLive();
    if (session !== generation) return;
    liveFailed = 0;
    takeLive(reply);
    if (!liveNamesAt || performance.now() - liveNamesAt > 60000 && [...liveOwners.keys()].some(id => !liveNames.has(id))) await nameLive(session);
  } catch {
    if (session !== generation) return;
    liveFailed++;
  } finally {
    if (session === generation) {
      liveBusy = false;
      paintLive();
      scheduleLive();
    }
  }
}

async function nameLive(session) {
  const names = await readNames().catch(() => null);
  if (session !== generation) return;
  liveNamesAt = performance.now();
  if (names) liveNames = names;
}

function pauseLive(on) {
  livePaused = on;
  paintLive();
  if (!on) wakeLive();
}

// A page that opens, or changed settings: ask at once.
function wakeLive() {
  if (live && !(live.flags & 1)) live = null;
  if (liveFailed) liveFailed = 0;
  if (live && performance.now() - live.at > 1000 * live.interval) live.age = live.wan.age = 1000 * live.interval;
  scheduleLive();
}

const showSection = showView;
showView = function showLiveView(section) {
  showSection(section);
  if (csrf) { paintLive(); wakeLive(); }
};
document.addEventListener("visibilitychange", () => { if (csrf && !document.hidden) { paintLive(); wakeLive(); } });

function closeLive() {
  clearTimeout(liveTimer);
  byId("liveDetails")?.close();
  live = null;
  liveBusy = livePaused = liveAll = false;
  liveFailed = liveNamesAt = liveTouched = 0;
  liveWan = [];
  liveNames = new Map();
  liveOwners = new Map();
  liveDevices = new Map();
  liveList.replaceChildren();
  liveRouter.paint();
}
closeLive();

// The order of the cards changes only when the owner asks for it.
const cardOrder = document.createElement("select");
{
  cardOrder.id = "cardOrder";
  cardOrder.setAttribute("aria-label", "Sort customers by");
  for (const [value, text] of [["", "Customer number"], ...liveOrders]) cardOrder.add(new Option("Sort: " + text.toLowerCase(), value));
  cardOrder.onchange = orderCards;
  byId("results").append(cardOrder);
  const load = loadCustomers;
  loadCustomers = async search => { await load(search); if (cardOrder.value) orderCards(); };
}

function orderCards() {
  const by = cardOrder.value, speed = (id, way) => { const item = liveItem("owner", id); return item.reason ? -1 : way === "both" ? item.down + item.up : item[way]; };
  const number = (a, b) => BigInt(a.row.id) < BigInt(b.row.id) ? -1 : 1;
  const sorted = [...records].sort((a, b) => (!by ? 0 : by === "name" ? a.row.name.localeCompare(b.row.name) :
    by === "online" ? liveOnline(b.row.id) - liveOnline(a.row.id) : speed(b.row.id, by) - speed(a.row.id, by)) || number(a, b));
  cards.append(...sorted.map(item => item.el));
}
