// Router health on the Overview page. Lines hold only readings this page has
// received. They live in the browser and are cleared at sign-out.
const healthSpan = 1800000, healthGap = 90000, healthSoon = 5000;
let healthPoints = [];
const healthTiles = new Map();

const healthPanel = document.createElement("section");
{
  const title = node("h2", "Router health"), tiles = document.createElement("div");
  title.id = "healthTitle";
  healthPanel.id = "health";
  healthPanel.className = "panel";
  healthPanel.setAttribute("aria-labelledby", title.id);
  tiles.className = "meters";
  const line = "http://www.w3.org/2000/svg";
  for (const [key, label] of [["memory","Memory"], ["storage","Storage for records"], ["wan","Internet (WAN)"],
      ["customer","Customer network"]]) {
    const tile = document.createElement("div"), now = node("b", ""), note = node("span", "");
    const plot = document.createElementNS(line, "svg"), path = document.createElementNS(line, "path");
    plot.setAttribute("viewBox", "0 0 200 40");
    plot.setAttribute("preserveAspectRatio", "none");
    plot.setAttribute("aria-hidden", "true");
    plot.append(path);
    tile.append(node("h3", label), now, plot, note);
    tiles.append(tile);
    healthTiles.set(key, {now, note, path});
  }
  healthPanel.append(title, tiles, node("p",
    "Lines cover up to the last 30 minutes while this page is open. A break means no reading. " +
    "Memory and storage lines run from 0 to 100%. Speed lines run from 0 to the highest speed shown, and speeds are averages between readings."));
}

const healthMbps = value => value.toFixed(value < 10 ? 2 : 1) + " Mbps";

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

function renderHealth(router, links) {
  const now = performance.now(), last = healthPoints.at(-1);
  if (last && now - last.at < healthSoon) return;
  const point = {at:now, links:{}}, notes = {};
  for (const [key, total, free] of [["memory","memory","memoryFree"], ["storage","storage","storageFree"]]) {
    const missing = router[total] === null || router[free] === null || !Number(router[total]);
    point[key] = missing ? null : 100 * (1 - Number(router[free]) / Number(router[total]));
    notes[key] = missing ? "" : point[key] >= 85 ? "High" : point[key] >= 70 ? "Busy" : "Normal";
  }
  for (const link of links) {
    if (!healthTiles.has(link.role)) continue;
    const speeds = healthSpeed(link, last && last.links[link.role], last ? now - last.at : 0);
    point.links[link.role] = link;
    point[link.role] = speeds && speeds[0] + speeds[1];
    notes[link.role] = speeds ? "Received " + healthMbps(speeds[0]) + " · sent " + healthMbps(speeds[1]) :
      link.state === "unset" ? "Not configured" : link.received === null || link.sent === null ? "" :
      "Waiting for the next reading";
  }
  healthPoints = healthPoints.filter(old => now - old.at <= healthSpan);
  healthPoints.push(point);
  for (const [key, tile] of healthTiles) {
    const percent = key === "memory" || key === "storage", value = point[key];
    const top = Math.max(...healthPoints.map(one => one[key] === null ? 0 : one[key]));
    const text = one => percent ? Math.round(one) + "%" : healthMbps(one);
    tile.now.textContent = value === null ? "—" : text(value);
    tile.note.textContent = notes[key] ? notes[key] + (value === null ? "" : " · highest " + text(top)) : "Unavailable";
    tile.path.setAttribute("d", healthLine(key, now, percent ? 100 : top));
  }
}

function clearHealth() {
  healthPoints = [];
  for (const {now, note, path} of healthTiles.values()) {
    now.textContent = "—";
    note.textContent = "Checking…";
    path.removeAttribute("d");
  }
}
