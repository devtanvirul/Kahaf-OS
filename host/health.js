// Router health on the Overview page. Lines hold only readings this page has
// received. They live in the browser and are cleared at sign-out.
const healthSpan = 1800000, healthGap = 90000, healthSoon = 5000;
let healthPoints = [];
const healthTiles = new Map();

const healthPanel = document.createElement("section");
{
  const title = node("h2", "Router health"), tiles = block("meters");
  title.id = "healthTitle";
  healthPanel.id = "health";
  healthPanel.className = "panel";
  healthPanel.setAttribute("aria-labelledby", title.id);
  for (const [key, label, look] of [["memory","Memory","ram"], ["storage","Storage for records","drive"],
      ["wan","Internet (WAN)","globe"], ["customer","Customer network","port"]]) {
    const now = node("b", ""), note = node("span", ""), state = chip("", "plain");
    const path = drawing("path", {}), area = drawing("path", {class:"area"});
    const plot = drawing("svg", {viewBox:"0 0 200 40", preserveAspectRatio:"none", "aria-hidden":"true", class:"plot"}, area, path);
    const bar = block("bar", node("i", "")), top = block("meter-top", icon(look), node("h3", label), state);
    bar.hidden = key === "wan" || key === "customer";
    const tile = block("", top, plot, now, bar, note);
    tiles.append(tile);
    healthTiles.set(key, {tile, now, note, path, area, state, bar:bar.firstChild});
    const point = event => pointHealth(key, plot, event);
    plot.onpointermove = plot.onpointerdown = point;
    plot.onpointerleave = () => pointHealth(key);
  }
  healthPanel.append(title, tiles, node("p",
    "The last 30 minutes while this page is open. A break means no reading. Memory and storage run from 0 to 100%: " +
    "normal below 70, busy from 70, high from 85. Speed runs from 0 to the highest shown and is an average between readings."));
}

const healthMbps = value => value.toFixed(value < 10 ? 2 : 1) + " Mbps";

// A socket with a plug in it or without one.
function socketArt(plug) {
  return drawing("svg", {class:"socket", viewBox:"0 0 120 92", "aria-hidden":"true"},
    drawing("path", {fill:plug ? "url(#kl-c)" : "url(#kl-e)", d:"M14 0h92a14 14 0 0 1 14 14v64a14 14 0 0 1-14 14H14A14 14 0 0 1 0 78V14A14 14 0 0 1 14 0z"}),
    drawing("path", {fill:"#050f1e", d:"M22 17h76a4 4 0 0 1 4 4v50a4 4 0 0 1-4 4H79v5a3 3 0 0 1-3 3H44a3 3 0 0 1-3-3v-5H22a4 4 0 0 1-4-4V21a4 4 0 0 1 4-4z"}),
    ...(plug ? [drawing("path", {fill:"url(#kl-d)", d:"M36 38h48a3 3 0 0 1 3 3v28a3 3 0 0 1-3 3h-6v19H42V72h-6a3 3 0 0 1-3-3V41a3 3 0 0 1 3-3z"}), drawing("path", {fill:"#ffffff40", d:"M36 38h48a3 3 0 0 1 3 3v3H33v-3a3 3 0 0 1 3-3z"}), drawing("path", {fill:"#0000002e", d:"M42 72h36v5H42z"})] : []),
    drawing("path", {stroke:"#f2c25a", "stroke-width":3.4, "stroke-linecap":"round", d:"M36 23v8m8-8v8m8-8v8m8-8v8m8-8v8m8-8v8m8-8v8"}),
    drawing("circle", {cx:11, cy:11, r:4, class:"lamp"}));
}

// The sockets of the router with the speed that both ends of the cable agreed on.
const portPanel = document.createElement("section"), portList = block("ports");
portPanel.id = "ports";
portPanel.className = "panel";
portPanel.hidden = true;
portPanel.setAttribute("aria-label", "Network ports");
portPanel.append(node("h2", "Network ports"), portList, node("p",
  "The speed that this router and the device at the other end of the cable agreed on, not a speed test. " +
  "100 Mbps comes from an older device or router, or from a damaged cable or one with only four wires."));

function renderPorts(ports) {
  portPanel.hidden = !ports.length;
  portList.replaceChildren(...ports.map(({name, state, speed, half}) => {
    const label = /^lan\d+$/.test(name) ? "LAN " + name.slice(3) : name === "wan" ? "WAN" : name;
    const slow = state === "up" && speed && (half || speed < 1000);
    const text = state === "empty" ? "No cable" : state !== "up" ? "Switched off" : speed ? speed + " Mbps" : "Connected";
    const note = state !== "up" ? "" : !speed ? "Speed unknown" : half ? "Half duplex" : speed >= 1000 ? "Gigabit" : "Below gigabit";
    const tile = block(state === "up" ? slow ? "slow" : "fast" : "", socketArt(state === "up"), block("", node("h3", label), node("b", text), node("span", note)));
    return tile;
  }));
}

// A speed needs two close readings of the same interface, both rising.
function healthSpeed(link, last, elapsed) {
  if (!last || elapsed > healthGap || link.name === null || link.name !== last.name) return null;
  const speeds = ["received", "sent"].map(way => link[way] === null || last[way] === null ? -1 :
    (Number(link[way]) - Number(last[way])) * 8 / elapsed / 1000);
  return Math.min(...speeds) < 0 ? null : speeds;
}

function healthLine(key, now, top) {
  let path = "", drawing = false, last = 0;
  const x = point => (200 * (1 - (now - point.at) / healthSpan)).toFixed(1);
  for (const point of healthPoints) {
    const value = point[key];
    if (value === null) { drawing = false; continue; }
    const y = (38 - 36 * Math.min(1, top ? value / top : 0)).toFixed(1);
    if (point.at - last > healthGap) drawing = false;
    // A lone reading still needs a visible mark.
    path += drawing ? "L" + x(point) + " " + y : "M" + x(point) + " " + y + "h.1";
    drawing = true;
    last = point.at;
  }
  return path;
}

// The same line closed down to the ground, one shape for each unbroken part.
const healthArea = line => line.split("M").slice(1).filter(part => part.includes("L")).map(part => {
  const points = part.replace("h.1", "").split("L").map(one => one.split(" "));
  return "M" + points[0][0] + " 40L" + points.map(one => one.join(" ")).join("L") + "L" + points.at(-1)[0] + " 40Z";
}).join("");

const healthText = (key, value) => key === "memory" || key === "storage" ? Math.round(value) + "%" : healthMbps(value);

// Name the reading under the pointer. Without a pointer the note returns.
function pointHealth(key, plot, event) {
  const tile = healthTiles.get(key);
  let near = null;
  if (plot) {
    const box = plot.getBoundingClientRect(), last = healthPoints.at(-1);
    const at = last ? last.at - healthSpan * (1 - (event.clientX - box.left) / box.width) : 0;
    for (const point of healthPoints)
      if (point[key] !== null && (!near || Math.abs(point.at - at) < Math.abs(near.at - at))) near = point;
  }
  tile.note.textContent = near ? healthText(key, near[key]) + " at " + new Date(Date.now() - performance.now() + near.at)
    .toLocaleTimeString("en-GB", {timeZone:"Asia/Dhaka"}) : tile.text;
}

function renderHealth(router, links) {
  const now = performance.now(), last = healthPoints.at(-1);
  if (last && now - last.at < healthSoon) return;
  const point = {at:now, links:{}}, notes = {}, looks = {};
  for (const [key, total, free] of [["memory","memory","memoryFree"], ["storage","storage","storageFree"]]) {
    const missing = router[total] === null || router[free] === null || !Number(router[total]);
    point[key] = missing ? null : 100 * (1 - Number(router[free]) / Number(router[total]));
    looks[key] = missing ? "" : point[key] >= 85 ? "High" : point[key] >= 70 ? "Busy" : "Normal";
    notes[key] = missing ? "" : overviewSize(Number(router[total]) - Number(router[free])) + " of " + overviewSize(router[total]);
  }
  for (const link of links) {
    if (!healthTiles.has(link.role)) continue;
    const speeds = healthSpeed(link, last && last.links[link.role], last ? now - last.at : 0);
    if (link.role === "wan" && link.name?.startsWith("pppoe-")) looks.wan = "PPPoE";
    point.links[link.role] = link;
    point[link.role] = speeds && speeds[0] + speeds[1];
    notes[link.role] = speeds ? "Received " + healthMbps(speeds[0]) + " · sent " + healthMbps(speeds[1]) :
      link.state === "unset" ? link.role === "wan" ? "No internet line found" : "Not configured" : link.received === null || link.sent === null ? "" :
      "Waiting for the next reading";
  }
  healthPoints = healthPoints.filter(old => now - old.at <= healthSpan);
  healthPoints.push(point);
  for (const [key, tile] of healthTiles) {
    const percent = key === "memory" || key === "storage", value = point[key];
    const top = Math.max(...healthPoints.map(one => one[key] === null ? 0 : one[key]));
    const line = healthLine(key, now, percent ? 100 : top), look = looks[key] || "";
    tile.now.textContent = value === null ? "—" : healthText(key, value);
    tile.text = notes[key] ? notes[key] + (value === null ? "" : " · highest " + healthText(key, top)) : "Unavailable";
    tile.note.textContent = tile.text;
    tile.state.textContent = look;
    tile.state.hidden = !look;
    tile.state.className = "chip " + ({Normal:"good", Busy:"warn", High:"bad"}[look] || "plain");
    tile.tile.className = look.toLowerCase();
    tile.bar.style.width = (percent && value !== null ? value : 0) + "%";
    tile.path.setAttribute("d", line);
    tile.area.setAttribute("d", healthArea(line));
  }
}

function clearHealth() {
  renderPorts([]);
  healthPoints = [];
  for (const tile of healthTiles.values()) {
    tile.now.textContent = "—";
    tile.note.textContent = tile.text = "Checking…";
    tile.state.hidden = true;
    tile.tile.className = "";
    tile.bar.style.width = "0";
    tile.path.removeAttribute("d");
    tile.area.removeAttribute("d");
  }
}
