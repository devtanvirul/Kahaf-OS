// Packaged billing only. Devices that the router sees now on the customer
// network, on the owner's own one and on the guest Wi-Fi. A registered device carries the name of its customer. Other names come
// from the devices. All of them are shown as plain text only.
const nearby = document.createElement("section");
nearby.id = "nearby";
nearby.hidden = true;
const nearbyList = document.createElement("div"), nearbyStatus = node("p", "");
// One choice in each row: online or not, with a customer or not, Wi-Fi or cable.
const nearbyPick = {state:"", owner:"", via:""}, nearbyChoices = new Map();
const nearbyPeriod = document.createElement("select"), nearbyOrder = document.createElement("select"), nearbyAge = node("p", ""), nearbyMeaning = document.createElement("details");
const nearbyKinds = {here:["state", row => row.state === 1], gone:["state", row => row.state !== 1], known:["owner", row => row.owner !== "0"], new:["owner", row => row.owner === "0"],
  wifi:["via", row => row.via === 2], cable:["via", row => row.via === 1]};
const nearbyRefresh = iconButton("refresh", "Refresh", () => loadNearby());
const nearbyFind = document.createElement("input");
let nearbyRows = [], nearbyBusy = false, nearbyMost = 30;
let nearbyNet = 0; // 0 customers, 1 the owner's own network, 2 guests.
const nearbyTabs = block("tabs"), nearbyIntro = node("p", ""), nearbyHelp = block(""), nearbyOther = node("p", "");
const nearbyIntros = ["Seen by the router on the customer network.", "Seen by the router on your own network.", "Seen by the router on the guest Wi-Fi."];
let nearbyNames = new Map(); // Customer number to name, "" for a customer without one.
const nearbyMore = overviewButton("Show more devices", () => { nearbyMost += 30; renderNearby(); });

{
  const row = (key, label, parts) => {
    const group = block("tabs");
    group.setAttribute("role", "group");
    group.setAttribute("aria-label", label);
    group.append(...parts.map(([value, text]) => {
      const button = overviewButton(text, () => { nearbyPick[key] = value; nearbyMost = 30; renderNearby(); });
      nearbyChoices.set(button, {key, value, text});
      return button;
    }));
    return group;
  };
  const choice = (label, el, options, change) => {
    const box = node("label", label);
    options.forEach(([value, text]) => el.add(new Option(text, value)));
    el.onchange = change;
    box.append(el);
    return box;
  };
  nearbyList.className = "nearby-list";
  nearbyStatus.setAttribute("role", "status");
  nearbyMore.hidden = true;
  nearbyFind.oninput = () => { nearbyMost = 30; renderNearby(); };
  nearbyFind.type = "search";
  nearbyFind.maxLength = 60;
  nearbyFind.autocomplete = "off";
  nearbyFind.placeholder = "Name, KH number, MAC or IP";
  const find = node("label", "Search devices");
  find.append(nearbyFind);
  nearbyAge.className = "hint";
  nearbyMeaning.append(node("summary", "What the data numbers mean"), node("p", "Traffic that the router counted for registered devices, by the calendar of Dhaka. “No record” means that nothing was counted, which is not the same as 0.00 GB. " +
    "“Kept total” is not the lifetime of a device: it covers only the days that are still stored. Days without counting are missing, and days deleted on the Database or System page are gone. " +
    "A replaced device continues the count of the one before it. Unassigned devices are not counted."));
  nearbyTabs.setAttribute("role", "group");
  nearbyTabs.setAttribute("aria-label", "Network");
  ["Customers", "Home", "Guest"].forEach((text, i) => nearbyTabs.append(overviewButton(text, () => {
    if (i === nearbyNet) return;
    pickNetwork(i);
    loadNearby();
  })));
  nearbyHelp.append(node("p", "Online means that the router reached the device within about the last minute. A registered device shows the name of its customer. Names " +
      "of other devices come from the devices and can be wrong. Devices behind another router do not appear, and devices on a separate access point count as cable. When a device was last seen is kept only until the router or " +
      "the billing service restarts."),
    node("p", "Open router page works for a customer router that allows Remote Management from the address of this router there, usually 10.66.0.1, or for an access point. " +
      "Use your own network, or ZeroTier with \"Customer routers from outside\" on the Network page."));
  nearby.append(pageHead(nearby, "Devices", nearbyIntro, nearbyTabs, iconButton("clock", "Conflicts", () => showConflicts()), nearbyRefresh), foreignNote(),
    block("list-bar", block("device-fields", find, choice("Data in", nearbyPeriod, [[0, "Today"], [1, "This week"], [2, "This month"], [3, "This year"]], () => { loadDeviceData(false); }),
      choice("Sort by", nearbyOrder, [["", "Online first"], ["data", "Most data"]], () => renderNearby())),
    block("device-picks", row("state", "Online or offline", [["", "All"], ["here", "Online"], ["gone", "Offline"]]),
      row("owner", "With or without a customer", [["", "All"], ["known", "Assigned"], ["new", "Unassigned"]]), row("via", "Connection", [["", "Any link"], ["wifi", "Wi-Fi"], ["cable", "Cable"]])),
    nearbyStatus, nearbyAge, nearbyMeaning), nearbyList, nearbyMore,
    nearbyHelp, nearbyOther);
  pickNetwork(0);
  nearbyPeriod.value = "2";
  overview.after(nearby);
  addView("Devices", nearby, () => loadNearby(), "devices", "Workspace", true);
}

// Another network starts with an empty list, so no row stands under the wrong one.
function pickNetwork(network) {
  nearbyNet = network;
  nearbyRows = [];
  nearbyMost = 30;
  nearbyList.replaceChildren();
  nearbyMore.hidden = true;
  nearbyStatus.textContent = "";
  nearbyIntro.textContent = nearbyIntros[network];
  [...nearbyTabs.children].forEach((tab, i) => tab.setAttribute("aria-pressed", String(i === network)));
  // Plans and customers belong to the customer network only.
  if (network) nearbyPick.owner = "";
  for (const [button, {key}] of nearbyChoices) if (key === "owner") button.parentElement.hidden = network > 0;
  nearbyPeriod.parentElement.hidden = nearbyOrder.parentElement.hidden = nearbyAge.hidden = nearbyMeaning.hidden = network > 0;
  nearbyHelp.hidden = network > 0;
  nearbyOther.hidden = !network;
  nearbyOther.textContent = (network === 1 ? "Every device on your own network, by Wi-Fi or cable. " : "Every device on the guest Wi-Fi that was set up on the Network page. ") +
    "They need no plan and are never billed or counted here. Online means that the router reached the device within about the last minute. " +
    "A phone that sleeps can show as seen recently. Names come from the devices and can be wrong. " +
    "Devices behind another router do not appear, and devices on a separate access point count as cable.";
}

// Pages of 24 rows, continued after the last MAC.
async function readNearby(network = 0) {
  const rows = [];
  for (let after = "000000000000", page = 0; page < 24; page++) {
    const {frame} = await (network ? post("nearby-other", {frame:"0" + network + after}) : post("nearby", {frame:after}));
    if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid devices");
    const count = parseInt(frame.slice(2, 4), 16);
    if (frame.slice(0, 2) !== "01") return null;
    if (count > 24) throw new Error("Invalid devices");
    for (let i = 0; i < count; i++) {
      const row = frame.slice(4 + 134 * i, 138 + 134 * i), mac = row.slice(0, 12), state = parseInt(row.slice(12, 14), 16);
      const bytes = row.slice(14, 22).match(/../g).map(v => parseInt(v, 16));
      const text = part => new TextDecoder().decode(Uint8Array.from(part.match(/../g).map(v => parseInt(v, 16)).filter(Boolean)));
      const via = parseInt(row.slice(102, 104), 16);
      if (mac <= after || state < 1 || state > 3 || via > 2) throw new Error("Invalid devices");
      rows.push({mac:mac.toUpperCase().match(/../g).join(":"), state, address:bytes.some(Boolean) ? bytes.join(".") : "",
        owner:BigInt("0x" + row.slice(22, 38)).toString(), name:text(row.slice(38, 102)), via, port:text(row.slice(104)),
        changing:Boolean(parseInt(mac.slice(0, 2), 16) & 2)});
      after = mac;
    }
    if (count < 24) break;
  }
  return rows.sort((a, b) => a.state - b.state || (a.mac < b.mac ? -1 : 1));
}

// Who is on the network, shared by the pages that only need a recent picture.
let presence = null, presenceAt = 0;
async function readPresence(now) {
  if (!now && presence && performance.now() - presenceAt < 60000) return presence;
  const session = generation, rows = await readNearby();
  if (session === generation) {
    presence = rows;
    presenceAt = performance.now();
  }
  return rows;
}

// Registered devices in pages of 48, with the time since the router last
// reached each one and the last day with counted data.
async function readSeen() {
  const rows = new Map();
  for (let after = "000000000000", page = 0; page < 200; page++) {
    const {frame} = await post("seen", {frame:after});
    if (typeof frame !== "string" || !/^[0-9a-f]{2116}$/.test(frame)) throw new Error("Invalid devices");
    const count = parseInt(frame.slice(2, 4), 16);
    if (count > 48) throw new Error("Invalid devices");
    for (let i = 0; i < count; i++) {
      const row = frame.slice(4 + 44 * i, 48 + 44 * i), mac = row.slice(0, 12), age = parseInt(row.slice(28, 36), 16);
      if (mac <= after) throw new Error("Invalid devices");
      after = mac;
      rows.set(mac.toUpperCase().match(/../g).join(":"), {owner:BigInt("0x" + row.slice(12, 28)).toString(),
        age:age === 0xffffffff ? null : age, day:parseInt(row.slice(36), 16)});
    }
    if (count < 48) break;
  }
  return rows;
}

// Names of the customers with a device, as many as fit in each answer.
async function readNames() {
  const names = new Map(), decoder = new TextDecoder("utf-8", {fatal:true});
  for (let after = "0".repeat(16), rest = true, page = 0; rest && page < 200; page++) {
    const {frame} = await post("names", {frame:after});
    if (typeof frame !== "string" || !/^0[01][0-9a-f]{3218}$/.test(frame)) throw new Error("Invalid names");
    const bytes = Uint8Array.from(frame.match(/../g), v => parseInt(v, 16)), start = after;
    for (let at = 1; at + 9 <= bytes.length;) {
      const id = frame.slice(2 * at, 2 * at + 16), end = at + 9 + bytes[at + 8];
      if (/^0+$/.test(id)) break;
      if (id <= after || end > bytes.length) throw new Error("Invalid names");
      names.set(BigInt("0x" + id).toString(), decoder.decode(bytes.subarray(at + 9, end)));
      after = id;
      at = end;
    }
    rest = bytes[0] === 1;
    if (rest && after === start) throw new Error("Invalid names");
  }
  return names;
}

// The customer first, because that is the name the owner gave.
function deviceTitle(row) {
  return row.owner === "0" ? row.name || "Unnamed device" : nearbyNames.get(row.owner) || row.name || customerId(row.owner);
}

function seenText({age, day}) {
  const step = age === null ? null : age < 120 ? "just now" : age < 7200 ? Math.floor(age / 60) + " minutes ago" :
    age < 172800 ? Math.floor(age / 3600) + " hours ago" : Math.floor(age / 86400) + " days ago";
  return (step ? "Last seen " + step : "Not seen since the last restart") + (day ? " · Data last counted on " + recordDate(day) : "");
}

function showCustomer(owner) {
  showView(byId("directory"));
  find.value = customerId(owner);
  accountState.value = "";
  sheetWanted = owner;
  changeFilters();
  if (!scan.hidden) scan.click();
  if (!sheetOwner) find.focus();
}

// Part of the device name, the customer's name or number, the IP or the MAC.
function nearbyMatch() {
  const text = plain(nearbyFind.value).trim().normalize().toLowerCase();
  if (!text) return () => true;
  const compact = text.replace(/[:.\s-]/g, ""), mac = /^[0-9a-f]{2,12}$/.test(compact) ? compact : "";
  const number = /^kh-0*(\d+)$/.exec(text)?.[1];
  return row => [row.name, row.address, row.owner === "0" ? "" : customerId(row.owner), nearbyNames.get(row.owner) || ""]
    .some(part => plain(part).normalize().toLowerCase().includes(text)) || row.owner === number ||
    (mac && row.mac.replaceAll(":", "").toLowerCase().includes(mac));
}

// The same review and confirmation as Add device on a customer card.
function approveDevice(row) {
  const fresh = iconButton("plus", "New customer", () => {
    closeEditor();
    showView(directory);
    editCustomer("0", {address:row.mac});
  });
  pickCustomer("Approve device", {note:(row.name || "Unnamed device") + " · " + row.mac +
    (row.changing ? ". This is a private address and may change." : ""), extra:fresh,
    chosen:customer => editCustomer(customer.id, {device:{id:"0", mac:""}, address:row.mac})});
}

// The owner's own name for a device, an access point for example.
function nameDevice(row) {
  const modal = journalDialog("Name of the device"), input = document.createElement("input"), info = node("p", "");
  Object.assign(input, {maxLength:32, autocomplete:"off", value:row.name});
  input.setAttribute("aria-label", "Name of the device");
  info.setAttribute("role", "status");
  const save = overviewButton("Save", async () => {
    const text = new TextEncoder().encode(input.value.trim());
    if (text.length > 32) { info.textContent = "This is too long. Bengali letters count three times."; return; }
    save.disabled = true;
    try {
      await sendText(Uint8Array.from([3, ...hexArray(row.mac.replaceAll(":", "")), ...text]));
      modal.close();
      loadNearby();
    } catch (error) { if (csrf) info.textContent = refused(error) ? error.message : "Not saved. Try again."; }
    finally { save.disabled = false; }
  });
  save.className = "primary";
  modal.append(node("p", row.mac + ". Leave it empty to show the name that the device gives itself."), input, info, block("actions", save, overviewButton("Close", () => modal.close())));
  modal.showModal();
}

// A device on the own network or the guest Wi-Fi: no plan, no approval. The
// bridge forgets a device after five minutes, an address stays known longer.
function otherCard(row) {
  const name = row.name || "Unnamed device", card = document.createElement("article"), info = block("device-info"), act = block("device-act");
  const quiet = row.state === 2 && !row.via && nearbyRows.some(one => one.via);
  card.append(cardTop(row.via === 2 ? "wifi" : row.via ? "port" : "devices", quiet ? "plain" : ["", "good", "warn", "plain"][row.state],
    node("h2", name), null, node("code", row.mac)), info);
  info.append(node("p", (quiet ? "Not seen for some minutes" : ["", "Online", "Seen recently", "Address reserved, not seen now"][row.state]) +
    (row.address ? " · " + row.address : "")));
  if (row.via) info.append(node("p", (row.via === 2 ? "Wi-Fi" : "Cable") + " · " + row.port));
  if (row.changing) info.append(node("p", "Private address, may change"));
  if (row.owner !== "0") {
    info.append(node("p", "Registered for " + (nearbyNames.get(row.owner) || customerId(row.owner))));
    const open = overviewButton(customerId(row.owner), () => showCustomer(row.owner));
    open.setAttribute("aria-label", "Show customer " + customerId(row.owner));
    open.prepend(icon("users"));
    act.append(open);
  }
  // Guests are kept apart, also from the own network, so only this one has a link.
  if (nearbyNet === 1 && row.address && row.state < 3) act.append(devicePage(row, row.name || row.mac));
  card.append(block("live-none"), act);
  return card;
}

// Its own page, for routers. Phones have none. The panel sends nothing along.
function devicePage(row, label) {
  const page = document.createElement("a");
  page.href = "http://" + row.address + "/";
  page.target = "_blank";
  page.rel = "noopener noreferrer";
  page.className = "button";
  page.textContent = "Open router page";
  page.setAttribute("aria-label", "Open router page of " + label);
  return page;
}

function renderNearby() {
  const match = nearbyMatch(), fits = value => value ? nearbyKinds[value][1] : () => true;
  const rows = nearbyRows.filter(row => Object.values(nearbyPick).every(value => fits(value)(row)) && match(row));
  // Each button says how many devices it would show together with the other rows.
  for (const [button, {key, value, text}] of nearbyChoices) {
    const others = Object.entries(nearbyPick).filter(([other]) => other !== key).map(([, chosen]) => fits(chosen));
    button.replaceChildren(text + " ", node("small", String(nearbyRows.filter(row => fits(value)(row) && others.every(fit => fit(row))).length)));
    button.setAttribute("aria-pressed", String(nearbyPick[key] === value));
  }
  if (nearbyOrder.value && !nearbyNet) rows.sort((a, b) => { const x = deviceBytes(a), y = deviceBytes(b); return x === y ? 0 : x > y ? -1 : 1; });
  nearbyMore.hidden = rows.length <= nearbyMost;
  nearbyList.replaceChildren(...rows.slice(0, nearbyMost).map(row => {
    if (nearbyNet) return otherCard(row);
    const title = deviceTitle(row), label = row.owner === "0" ? row.name || row.mac : title + ", " + row.mac;
    const card = document.createElement("article"), info = block("device-info"), act = block("device-act"), state = ["", "Online", "Seen recently", "Address reserved, not seen now", "Not here now"];
    card.append(cardTop(row.via === 2 ? "wifi" : row.via ? "port" : "devices", ["", "good", "warn", "plain", "plain"][row.state],
        node("h2", title),
        row.owner === "0" ? chip("Unassigned", "warn") : null, node("code", row.mac)), info);
    info.append(node("p", state[row.state] + (row.address ? " · " + row.address : "")));
    card.append(row.owner !== "0" ? liveStrip("mac", row.mac, title) : block("live-none"), deviceData(row), act);
    if (row.name && title !== row.name) info.append(node("p", "Device name · " + row.name));
    if (row.via) info.append(node("p", (row.via === 2 ? "Wi-Fi" : "Cable") + " · " + row.port));
    if (row.seen && row.state > 1) info.append(node("p", seenText(row.seen)));
    if (row.owner !== "0") {
      const open = overviewButton(customerId(row.owner), () => showCustomer(row.owner));
      open.setAttribute("aria-label", "Show customer " + customerId(row.owner));
      open.prepend(icon("users"));
      const data = iconButton("chart", "Data", () => openDeviceUsage(row));
      data.setAttribute("aria-label", "Data usage of " + label);
      act.append(open, data);
    } else {
      if (row.changing) info.append(node("p", "This is a private address and may change. Turn off the private or random " +
        "MAC address for this Wi-Fi on the device first."));
      const approve = iconButton("check", "Approve", () => approveDevice(row));
      approve.setAttribute("aria-label", "Approve " + (row.name || row.mac));
      approve.className = "primary";
      act.append(approve);
    }
    if (row.address && row.state < 3) act.append(" ", devicePage(row, label));
    if (typeof sendText === "function" && row.state !== 4) {
      const name = overviewButton("Name", () => nameDevice(row));
      name.setAttribute("aria-label", "Name " + label);
      name.prepend(icon("edit"));
      act.append(" ", name);
    }
    if (row.state !== 4) {
      const check = overviewButton("Check connection", () => openCheck(row.mac, title));
      check.setAttribute("aria-label", "Check connection of " + label);
      check.prepend(icon("pulse"));
      act.append(" ", check);
    }
    return card;
  }));
  if (!nearbyList.childElementCount && nearbyRows.length) nearbyList.append(node("p", "No matching devices."));
}

async function loadNearby() {
  if (nearbyBusy || !csrf) return;
  const session = generation, network = nearbyNet;
  nearbyBusy = nearbyRefresh.ariaDisabled = true;
  nearbyStatus.textContent = "Checking…";
  if (!network) loadDeviceData(true);
  try {
    if (network) return await loadOther(network, session);
    // Without the names the list still helps. It then shows the customer numbers.
    const [rows, known, names] = await Promise.all([readPresence(true), readSeen(), readNames().catch(() => nearbyNames)]);
    if (session !== generation || network !== nearbyNet) return;
    loadForeign();
    nearbyNames = names;
    nearbyRows = rows || [];
    const here = nearbyRows.length, strangers = nearbyRows.filter(row => row.owner === "0").length;
    for (const row of nearbyRows) {
      row.seen = known.get(row.mac);
      known.delete(row.mac);
    }
    const away = [...known].map(([mac, seen]) => ({mac, state:4, address:"", owner:seen.owner, name:"", seen}));
    away.sort((a, b) => (a.seen.age ?? Infinity) - (b.seen.age ?? Infinity) || b.seen.day - a.seen.day || (a.mac < b.mac ? -1 : 1));
    nearbyRows.push(...away);
    nearbyStatus.textContent = !rows ? "The customer network is not configured or not available." :
      here + (here === 1 ? " device" : " devices") + ", " + strangers + " not registered." +
        (away.length ? " " + away.length + " registered but not here now." : "");
    renderNearby();
  } catch {
    if (session === generation && network === nearbyNet) nearbyStatus.textContent = "Could not read the devices." +
      (nearbyRows.length ? " The list below is from the last check." : "");
  } finally {
    if (session === generation) {
      nearbyBusy = nearbyRefresh.ariaDisabled = false;
      // Another network was chosen meanwhile.
      if (network !== nearbyNet) loadNearby();
    }
  }
}

async function loadOther(network, session) {
  const [rows, names] = await Promise.all([readNearby(network), readNames().catch(() => nearbyNames)]);
  if (session !== generation || network !== nearbyNet) return;
  nearbyNames = names;
  nearbyRows = rows || [];
  const count = nearbyRows.length, here = nearbyRows.filter(row => row.state === 1).length;
  nearbyStatus.textContent = rows ? count + (count === 1 ? " device, " : " devices, ") + here + " online now." :
    network === 1 ? "Your own network is not available." : "The guest Wi-Fi is not set up or is off. It is on the Network page.";
  renderNearby();
}

function closeNearby() {
  presence = null;
  pickNetwork(0);
  nearbyNames = new Map();
  nearbyBusy = nearbyRefresh.ariaDisabled = false;
  byId("check")?.close();
  nearbyFind.value = nearbyPick.state = nearbyPick.owner = nearbyPick.via = nearbyOrder.value = "";
  nearbyPeriod.value = "2";
  deviceUsed = deviceTotal = null;
  nearbyAge.textContent = "";
}

// The filters of the page for one of the counts elsewhere.
function pickDevices(which) {
  nearbyPick.state = which === "here" ? "here" : which === "away" ? "gone" : "";
  nearbyPick.owner = which === "new" ? "new" : which === "known" || which === "away" ? "known" : "";
  nearbyPick.via = nearbyFind.value = "";
}

// ---- Data of each device ----

// Counted data in the chosen period, and in everything that is kept. null is
// not read yet, false could not be read. A MAC with no days has no record.
let deviceUsed = null, deviceTotal = null, deviceTurn = 0;
async function readDeviceTotals(period, back = 0) {
  const rows = new Map(), hex = (n, size) => n.toString(16).padStart(size, "0"), date = (frame, at) => parseInt(frame.slice(at, at + 8), 16);
  let span;
  for (let after = "000000000000", page = 0; page < 40; page++) {
    const {frame} = await post("device-totals", {frame:hex(period, 2) + hex(back, 4) + after});
    if (typeof frame !== "string" || !/^[0-9a-f]{2}0[01][0-9a-f]{3216}$/.test(frame)) throw new Error("Invalid device totals");
    const count = parseInt(frame.slice(0, 2), 16);
    if (count > 60) throw new Error("Invalid device totals");
    span = {first:date(frame, 4), last:date(frame, 12), oldest:date(frame, 20)};
    for (let i = 0; i < count; i++) {
      const row = frame.slice(28 + 52 * i, 80 + 52 * i), mac = row.slice(0, 12);
      if (mac <= after) throw new Error("Invalid device totals");
      after = mac;
      rows.set(mac.toUpperCase().match(/../g).join(":"), {days:parseInt(row.slice(12, 20), 16), up:BigInt("0x" + row.slice(20, 36)), down:BigInt("0x" + row.slice(36))});
    }
    if (frame[3] === "0") return {rows, ...span};
  }
  throw new Error("Too many devices");
}

async function loadDeviceData(all) {
  if (!csrf || nearbyNet) return;
  const attempt = ++deviceTurn, session = generation, period = Number(nearbyPeriod.value), live = () => attempt === deviceTurn && session === generation;
  nearbyAge.textContent = "Reading the data of each device…";
  const [used, kept] = await Promise.all([readDeviceTotals(period).catch(() => false), all || !deviceTotal ? readDeviceTotals(4).catch(() => false) : deviceTotal]);
  if (!live()) return;
  deviceUsed = used;
  deviceTotal = kept;
  nearbyAge.textContent = (used ? "Data: " + nearbyPeriod.selectedOptions[0].text.toLowerCase() + ", " + totalsDate(used) + ", read at " + clockNow() + ". " : "The data of the devices could not be read. ") +
    (kept && kept.oldest ? "Kept total: every day that is still stored, from " + recordDate(kept.oldest) + " on. " : "");
  renderNearby();
}

const deviceBytes = row => { const used = deviceUsed && deviceUsed.rows.get(row.mac); return used && used.days ? used.up + used.down : -1n; };
function deviceData(row) {
  const box = block("device-data"), used = deviceUsed && deviceUsed.rows.get(row.mac), kept = deviceTotal && deviceTotal.rows.get(row.mac), period = nearbyPeriod.selectedOptions[0].text;
  if (row.owner === "0") return box;
  box.append(node("small", period), node("b", deviceUsed === null ? "…" : !used ? "Unavailable" : used.days ? usageGB(used.up + used.down) : "No record"));
  if (used?.days) box.append(node("small", "↓ " + usageGB(used.down) + " ↑ " + usageGB(used.up)));
  box.append(node("small", "Kept total " + (deviceTotal === null ? "…" : !kept ? "unavailable" : kept.days ? usageGB(kept.up + kept.down) + " · " + kept.days + (kept.days === 1 ? " day" : " days") : "none")));
  return box;
}

// The usage of this one device, in the sheet of its customer.
async function openDeviceUsage(row) {
  const session = generation, {entry} = await deviceEntry(row.owner, row.mac).catch(() => ({}));
  if (session !== generation) return;
  if (!entry) { message.textContent = "The device list changed. Press Refresh."; return; }
  sheetReady = owner => {
    if (owner !== row.owner) return;
    const article = records.find(item => item.row.id === owner).el;
    article.querySelector(".usage").show(entry.id);
    article.showTab("Usage");
  };
  showCustomer(row.owner);
}

// Lets the owner pick an unregistered device instead of typing its address.
async function nearbyPicker(input) {
  // The place is taken at once, so nothing moves under the finger when the list comes.
  const label = node("label", "Unregistered devices on the network"), pick = document.createElement("select");
  const say = text => { pick.replaceChildren(new Option(text, "")); pick.disabled = true; };
  say("Reading the devices…");
  label.append(pick);
  input.parentElement.before(label);
  const rows = await readNearby().then(all => (all || []).filter(row => row.owner === "0"), () => null);
  if (!label.isConnected) return;
  if (!rows?.length) return say(rows ? "None now. Type the address below." : "Could not be read. Type the address below.");
  pick.replaceChildren(new Option("Choose or type below", ""));
  for (const row of rows)
    pick.append(new Option((row.name || "Unnamed device") + " · " + row.mac + (row.changing ? " · private address" : ""), row.mac));
  pick.disabled = false;
  pick.onchange = () => { if (pick.value) input.value = pick.value; };
  pick.value = rows.some(row => row.mac === input.value) ? input.value : "";
}
