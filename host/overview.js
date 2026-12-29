// Read-only router overview for the packaged panels. Polling never extends a
// session. The worker ends it after 15 minutes and app.js then calls closeOverview.
const overviewEvery = 30000;
let overviewBusy = false, overviewTimer, overviewAt = 0, overviewLoaded = false;
const overviewText = new Map(), overviewMeters = new Map(), overviewTiles = new Map();

function overviewButton(text, action) {
  const el = node("button", text);
  el.type = "button";
  el.onclick = action;
  return el;
}

const overview = document.createElement("section");
overview.id = "overview";
overview.hidden = true;
const overviewUpdated = node("p", "");
const overviewStatus = node("p", "");
overviewStatus.setAttribute("role", "status");
const overviewWarning = node("p", "");
overviewWarning.className = "overview-warning";
overviewWarning.hidden = true;
const overviewRefresh = iconButton("refresh", "Refresh", () => refreshOverview(true));
// The river at the top and the bar below it. Other files add their links to
// the bar, and live.js makes the water from the measured speed.
const heroState = chip("", "plain"), heroName = node("h2", "Router"), heroNote = node("p", ""), heroLinks = block("hero-links");
const heroSun = (width, height) => width > 700 ? [width * .68, height * .25, 54] : [width * .9, height * .445, 24];
const heroPicture = scenery((width, height) => riverScene(width, height, {far:height * .56, sun:heroSun(width, height), town:width * .5,
  clouds:width > 700 ? [[width * .8, 96, 1.3], [width * .5, 128, .9]] : [], boat:[width * .5, .3, .9], friends:width > 1000 ? [1.25, 26] : width > 700 ? [.92, 26] : [Math.min(.72, width / 540), 0]}));
const hero = block("hero", heroPicture, block("hero-text", block("hub-state", heroState, heroName, heroNote)));
const overviewBar = block("bar", heroLinks, overviewRefresh), quay = block("quay");
// Accounts by state as one long bar, then the counts beside it.
const overviewAccounts = block("accounts"), overviewFacts = block("facts");
const overviewTilesBox = block("tiles"), overviewNote = node("p",
  "Accounts are counted for today in Dhaka. Registered devices are saved MAC addresses, not devices online.");

function overviewRow(list, key, label, metered) {
  const row = document.createElement("div"), value = document.createElement("dd");
  const text = node("span", "");
  overviewText.set(key, text);
  value.append(text);
  if (metered) {
    // The text states the same numbers, so assistive technology skips the bar.
    const bar = document.createElement("meter");
    Object.assign(bar, {min:0, max:100, low:70, high:85, optimum:0, hidden:true});
    bar.setAttribute("aria-hidden", "true");
    overviewMeters.set(key, bar);
    value.append(bar);
  }
  row.append(node("dt", label), value);
  list.append(row);
}

function overviewTile(label, look, color, action, small) {
  const tile = action ? overviewButton("", action) : document.createElement("div");
  const count = node("b", ""), badge = node("i", ""), text = node("span", "");
  tile.className = small ? "tile small" : "tile";
  badge.className = color;
  badge.append(icon(look));
  text.append(count, " ", node("span", label));
  tile.append(badge, text);
  if (action) tile.append(icon("right"));
  return {tile, count};
}

function overviewPanel(title, note, ...rows) {
  const panel = document.createElement("section"), heading = node("h2", title);
  const list = document.createElement("dl");
  panel.className = "panel";
  heading.id = "overview" + title.replace(/ /g, "");
  panel.setAttribute("aria-labelledby", heading.id);
  for (const row of rows) overviewRow(list, ...row);
  panel.append(heading, list);
  if (note) panel.append(node("p", note));
  return panel;
}

{
  const tiles = overviewTilesBox;
  tiles.setAttribute("role", "group");
  tiles.setAttribute("aria-label", "Customers");
  for (const [key, label, look, color, state, small] of [["total","All customers","users","blue",""],
      ["active","Active","check","good","Active"], ["grace","Grace","clock","warn","Grace"],
      ["expired","Expired","lock","bad","Expired"], ["free","Free","gift","blue","Free"], ["blocked","Blocked","ban","plain","Blocked"],
      ["devices","Registered","devices","plain",undefined,true], ["attention","Needs attention","bell","warn","Needs attention",true]]) {
    const {tile, count} = overviewTile(label, look, color, state === undefined ? null : () => showState(state), small);
    overviewTiles.set(key, count);
    tile.dataset.count = key;
    (key === "total" ? tiles : key === "attention" || key === "devices" ? overviewFacts : overviewAccounts).append(tile);
  }

  tiles.append(overviewAccounts, overviewFacts);

  const links = [["management","Management"], ["customer","Customer network"], ["wan","Internet (WAN)"]];
  const columns = document.createElement("div");
  columns.className = "overview-columns";
  columns.append(
    overviewPanel("Router", "", ["model","Model"], ["release","System"], ["version","Kahaf OS"], ["uptime","Uptime"],
      ["load","Load (1, 5, 15 min)"], ["memory","Memory",true], ["storage","Storage for records",true],
      ["heat","Temperature"], ["clock","Router clock"], ["synced","Clock sync"],
      ["certificate","Panel certificate"]),
    overviewPanel("Connections",
      "Totals count all traffic on each interface since it was created, usually at startup. " +
      "They are not customer usage. Link state does not test internet access.",
      ...links.flatMap(([key, label]) => [[key,label], [key + "Bytes","Received / sent"]])));
  heroLinks.hidden = true;
  const title = node("h1", "Overview");
  title.id = "overviewTitle";
  overview.setAttribute("aria-labelledby", title.id);
  overviewUpdated.className = "updated";
  overviewBar.prepend(title);
  overviewBar.append(overviewUpdated);
  quay.append(portPanel, healthPanel, columns);
  overview.append(hero, overviewBar, overviewStatus, overviewWarning, tiles, overviewNote, quay);
  byId("directory").before(overview);
}
// The customers in one state, as every number on the Overview opens them.
function showState(state) {
  showView(byId("directory"));
  find.value = "";
  accountState.value = state;
  changeFilters();
  accountState.focus();
}
addView("Overview", overview, () => { if (typeof loadToday === "function") loadToday(); }, "home", "Workspace", true);
addView("Customers", byId("directory"), null, "users", "Workspace", true);

// Poll only while the overview is on screen. Refresh at once when it is stale.
function scheduleOverview() {
  clearTimeout(overviewTimer);
  if (!csrf || overview.hidden || document.hidden || overviewBusy) return;
  const wait = overviewAt ? overviewEvery - (performance.now() - overviewAt) : 0;
  overviewTimer = setTimeout(() => refreshOverview(false), Math.max(0, wait));
}

// After a saved change: read again when the page opens, not half a minute later.
function staleOverview() {
  overviewAt = 0;
  if (typeof closeToday === "function") todayAt = 0;
}

function overviewSize(bytes) {
  let value = Number(bytes), unit = 0;
  for (; value >= 1024 && unit < 5; unit++) value /= 1024;
  return value.toFixed(unit && value < 100 ? 1 : 0) + " " + ["B","KB","MB","GB","TB","PB"][unit];
}

function overviewUptime(seconds) {
  const minutes = Math.floor(Number(seconds) / 60), hours = Math.floor(minutes / 60);
  const days = Math.floor(hours / 24);
  return days ? days + " d " + hours % 24 + " h" : hours ? hours + " h " + minutes % 60 + " min" : minutes + " min";
}

function overviewPut(key, text) {
  overviewText.get(key).textContent = text === null ? "Unavailable" : text;
}

function overviewUsed(key, total, free) {
  const bar = overviewMeters.get(key);
  bar.hidden = total === null || free === null;
  if (bar.hidden) return overviewPut(key, null);
  const used = Number(total) - Number(free), percent = Math.round(100 * used / Number(total));
  bar.value = percent;
  overviewPut(key, overviewSize(used) + " of " + overviewSize(total) + " used (" + percent + "%)");
}

// The certificate of this very page. The router renews it 45 days before its
// end, so less than 30 means that this has failed for two weeks.
function renderCertificate({certificate, clock}) {
  const known = certificate !== null && clock !== null, left = Math.floor((Number(certificate) - Number(clock)) / 86400);
  overviewPut("certificate", known ? "Valid until " + new Date(Number(certificate) * 1000).toLocaleDateString("en-GB",
    {timeZone:"Asia/Dhaka", dateStyle:"medium"}) : null);
  overviewWarning.hidden = !known || left >= 30;
  overviewWarning.textContent = overviewWarning.hidden ? "" : "The certificate of this panel " +
    (left < 0 ? "has expired" : left < 1 ? "ends today" : "ends in " + left + (left === 1 ? " day" : " days")) +
    ", and the automatic renewal has not worked. Renew it in LuCI under Services, Kahaf OS. Your browser asks about the panel once more after that.";
}

function renderOverview({router, links, ports = [], customers}) {
  renderHealth(router, links);
  renderPorts(ports);
  const {state:wan, name:line} = links.find(link => link.role === "wan") || {};
  heroState.textContent = {up:"WAN link up", down:"WAN link down", missing:"WAN not found",
    unset:"No internet line found"}[wan] || "WAN unknown";
  if (line?.startsWith("pppoe-")) heroState.textContent += " · PPPoE";
  heroState.className = "chip " + ({up:"good", down:"bad", missing:"bad"}[wan] || "plain");
  heroName.textContent = router.model || "Router";
  heroNote.textContent = [router.release, location.hostname].filter(Boolean).join(" · ");
  customers = {...customers, attention:customers.grace === null || customers.expired === null ? null :
    String(Number(customers.grace) + Number(customers.expired))};
  for (const [key, count] of overviewTiles) {
    count.textContent = customers[key] === null ? "Unavailable" : customers[key];
    count.classList.toggle("missing", customers[key] === null);
    // The width of its part of the bar, and on phones of its own line.
    count.closest(".tile").style.setProperty("--n", Number(customers[key]) || 0);
  }
  overviewAccounts.style.setProperty("--most", Math.max(1, ...["active","grace","expired","free","blocked"].map(key => Number(customers[key]) || 0)));
  overviewPut("model", router.model);
  overviewPut("release", router.release);
  overviewPut("version", kahafVersion);
  overviewPut("uptime", router.uptime === null ? null : overviewUptime(router.uptime));
  const load = [router.load1, router.load5, router.load15];
  overviewPut("load", load.includes(null) ? null : load.map(v => (Number(v) / 100).toFixed(2)).join(" · "));
  overviewUsed("memory", router.memory, router.memoryFree);
  overviewUsed("storage", router.storage, router.storageFree);
  // The worker sends thousandths of a kelvin so a cold sensor stays positive.
  overviewPut("heat", router.heat === null ? null : ((Number(router.heat) - 273150) / 1000).toFixed(1) + " °C");
  const clock = router.clock === null ? NaN : Number(router.clock) * 1000;
  overviewPut("clock", Number.isNaN(new Date(clock).getTime()) ? null :
    new Date(clock).toLocaleString("en-GB", {timeZone:"Asia/Dhaka", dateStyle:"medium", timeStyle:"short"}));
  overviewPut("synced", router.synced === null ? null :
    router.synced === "1" ? "Synchronized" : "Not synchronized. Check the date before billing.");
  renderCertificate(router);
  const states = {up:"Link up", down:"Link down", missing:"Not found on this router", unset:"Not configured", unknown:null};
  for (const {role, state, name, received, sent} of links) {
    overviewPut(role, state === "unset" && role === "wan" ? "No internet line found" : states[state] && name ? states[state] + " · " + name : states[state]);
    const size = value => value === null ? "Unavailable" : overviewSize(value);
    overviewPut(role + "Bytes", state === "unset" ? "Not configured" :
      received === null && sent === null ? null : size(received) + " / " + size(sent));
  }
}

function blankOverview(text) {
  for (const el of [...overviewText.values(), ...overviewTiles.values()]) el.textContent = text;
  for (const bar of overviewMeters.values()) bar.hidden = true;
  heroState.textContent = "WAN unknown";
  heroState.className = "chip plain";
  heroName.textContent = "Router";
  heroNote.textContent = location.hostname;
}

async function refreshOverview(manual) {
  if (overviewBusy || !csrf) return;
  const session = generation;
  clearTimeout(overviewTimer);
  overviewBusy = overviewRefresh.ariaDisabled = true;
  if (manual) overviewStatus.textContent = "Checking…";
  try {
    renderOverview(await post("status", {}));
    overviewLoaded = true;
    overviewUpdated.textContent = "Last updated " + new Date().toLocaleTimeString("en-GB", {timeZone:"Asia/Dhaka"});
    // Announce only a requested refresh or the end of an earlier failure.
    overviewStatus.textContent = manual ? "Status updated." : "";
  } catch (e) {
    if (session === generation) {
      if (!overviewLoaded) blankOverview("Unavailable");
      overviewStatus.textContent = "Could not refresh." + (overviewLoaded ? " The values below are from the last update." : "");
    }
  } finally {
    if (session === generation) {
      overviewBusy = overviewRefresh.ariaDisabled = false;
      overviewAt = performance.now();
      scheduleOverview();
    }
  }
}

function openOverview() {
  showShell(true);
  showView(overview);
  if (typeof loadToday === "function") loadToday();
}

function closeOverview() {
  clearTimeout(overviewTimer);
  overviewBusy = overviewRefresh.ariaDisabled = overviewLoaded = false;
  overviewAt = 0;
  showShell(false);
  for (const {section} of views) section.hidden = true;
  if (typeof closeLive === "function") closeLive();
  if (typeof closeForeign === "function") closeForeign();
  if (typeof closeNearby === "function") closeNearby();
  if (typeof closeTotals === "function") closeTotals();
  if (typeof closeToday === "function") closeToday();
  if (typeof closeSystem === "function") closeSystem();
  if (typeof closeDatabase === "function") closeDatabase();
  if (typeof closeWifi === "function") closeWifi();
  if (typeof closePreview === "function") closePreview();
  overviewWarning.hidden = true;
  overviewUpdated.textContent = overviewStatus.textContent = "";
  blankOverview("Checking…");
  clearHealth();
}

document.addEventListener("visibilitychange", scheduleOverview);
blankOverview("Checking…");
clearHealth();
