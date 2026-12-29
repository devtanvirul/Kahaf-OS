// Packaged billing only. Devices that the router sees on the customer network
// now. A registered device carries the name of its customer. Other names come
// from the devices. All of them are shown as plain text only.
const nearby = document.createElement("section");
nearby.id = "nearby";
nearby.hidden = true;
const nearbyList = document.createElement("div"), nearbyStatus = node("p", "");
const nearbyShow = document.createElement("select");
const nearbyRefresh = iconButton("refresh", "Refresh", () => loadNearby());
const nearbyFind = document.createElement("input");
let nearbyRows = [], nearbyBusy = false, nearbyMost = 60;
let nearbyNames = new Map(); // Customer number to name, "" for a customer without one.
const nearbyMore = overviewButton("Show more devices", () => { nearbyMost += 60; renderNearby(); });

{
  const label = node("label", "Show ");
  nearbyList.className = "nearby-list";
  nearbyStatus.setAttribute("role", "status");
  for (const [value, text] of [["", "All devices"], ["here", "Online now"], ["new", "Unassigned"], ["known", "Registered"], ["wifi", "On Wi-Fi"], ["cable", "On cable"], ["away", "Registered, not here now"]])
    nearbyShow.append(new Option(text, value));
  nearbyMore.hidden = true;
  nearbyShow.onchange = nearbyFind.oninput = () => { nearbyMost = 60; renderNearby(); };
  label.append(nearbyShow);
  nearbyFind.type = "search";
  nearbyFind.maxLength = 60;
  nearbyFind.autocomplete = "off";
  nearbyFind.placeholder = "Name, KH number, MAC or IP";
  nearbyFind.setAttribute("aria-label", "Search devices");
  nearby.append(pageHead(nearby, "Devices", node("p", "Seen by the router on the customer network."), nearbyFind, label, nearbyRefresh), foreignNote(), nearbyStatus, nearbyList, nearbyMore,
    node("p", "Online means that the router reached the device within about the last minute. A registered device shows the name of its customer. Names " +
      "of other devices come from the devices and can be wrong. Devices behind another router do not appear, and devices on a separate access point count as cable. When a device was last seen is kept only until the router or " +
      "the billing service restarts."),
    node("p", "Open router page works for a customer router that allows Remote Management from the address of this router there, usually 10.66.0.1, or for an access point. " +
      "Use your own network, or ZeroTier with \"Customer routers from outside\" on the Network page."));
  overview.after(nearby);
  addView("Devices", nearby, () => loadNearby(), "devices", "Workspace", true);
}

// Pages of 24 rows, continued after the last MAC.
async function readNearby() {
  const rows = [];
  for (let after = "000000000000", page = 0; page < 24; page++) {
    const {frame} = await post("nearby", {frame:after});
    if (typeof frame !== "string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid devices");
    const count = parseInt(frame.slice(2, 4), 16);
    if (frame.slice(0, 2) !== "01") return null;
    if (count > 24) throw new Error("Invalid devices");
    for (let i = 0; i < count; i++) {
      const row = frame.slice(4 + 134 * i, 138 + 134 * i), mac = row.slice(0, 12), state = parseInt(row.slice(12, 14), 16);
      const bytes = row.slice(14, 22).match(/../g).map(v => parseInt(v, 16));
      const text = part => String.fromCharCode(...part.match(/../g).map(v => parseInt(v, 16)).filter(Boolean));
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

function renderNearby() {
  const wanted = nearbyShow.value, match = nearbyMatch();
  const fits = {here:row => row.state === 1, away:row => row.state > 2 && row.owner !== "0", new:row => row.owner === "0", known:row => row.owner !== "0",
    wifi:row => row.via === 2, cable:row => row.via === 1};
  const rows = nearbyRows.filter(fits[wanted] || (() => true)).filter(match);
  nearbyMore.hidden = rows.length <= nearbyMost;
  nearbyList.replaceChildren(...rows.slice(0, nearbyMost).map(row => {
    const title = deviceTitle(row), label = row.owner === "0" ? row.name || row.mac : title + ", " + row.mac;
    const card = document.createElement("article"), info = block("device-info"), act = block("device-act"), state = ["", "Online", "Seen recently", "Address reserved, not seen now", "Not here now"];
    card.append(cardTop(row.via === 2 ? "wifi" : row.via ? "port" : "devices", ["", "good", "warn", "plain", "plain"][row.state],
        node("h2", title),
        row.owner === "0" ? chip("Unassigned", "warn") : null, node("code", row.mac)), info);
    info.append(node("p", state[row.state] + (row.address ? " · " + row.address : "")));
    card.append(row.owner !== "0" ? liveStrip("mac", row.mac, title) : block("live-none"), act);
    if (row.name && title !== row.name) info.append(node("p", "Device name · " + row.name));
    if (row.via) info.append(node("p", (row.via === 2 ? "Wi-Fi" : "Cable") + " · " + row.port));
    if (row.seen && row.state > 1) info.append(node("p", seenText(row.seen)));
    if (row.owner !== "0") {
      const open = overviewButton(customerId(row.owner), () => showCustomer(row.owner));
      open.setAttribute("aria-label", "Show customer " + customerId(row.owner));
      open.prepend(icon("users"));
      act.append(open);
    } else {
      if (row.changing) info.append(node("p", "This is a private address and may change. Turn off the private or random " +
        "MAC address for this Wi-Fi on the device first."));
      const approve = iconButton("check", "Approve", () => approveDevice(row));
      approve.setAttribute("aria-label", "Approve " + (row.name || row.mac));
      approve.className = "primary";
      act.append(approve);
    }
    // Its own page, for routers. Phones have none. The panel sends nothing along.
    if (row.address && row.state < 3) {
      const page = document.createElement("a");
      page.href = "http://" + row.address + "/";
      page.target = "_blank";
      page.rel = "noopener noreferrer";
      page.className = "button";
      page.textContent = "Open router page";
      page.setAttribute("aria-label", "Open router page of " + label);
      act.append(" ", page);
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
  const session = generation;
  nearbyBusy = nearbyRefresh.ariaDisabled = true;
  nearbyStatus.textContent = "Checking…";
  try {
    const rows = await readPresence(true), known = await readSeen();
    // Without the names the list still helps. It then shows the customer numbers.
    const names = known.size ? await readNames().catch(() => nearbyNames) : new Map();
    if (session !== generation) return;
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
    if (session === generation) nearbyStatus.textContent = "Could not read the devices." +
      (nearbyRows.length ? " The list below is from the last check." : "");
  } finally {
    if (session === generation) nearbyBusy = nearbyRefresh.ariaDisabled = false;
  }
}

function closeNearby() {
  presence = null;
  nearbyRows = [];
  nearbyNames = new Map();
  nearbyMost = 60;
  nearbyMore.hidden = true;
  nearbyBusy = nearbyRefresh.ariaDisabled = false;
  byId("check")?.close();
  nearbyFind.value = nearbyShow.value = nearbyStatus.textContent = "";
  nearbyList.replaceChildren();
}

// Lets the owner pick an unregistered device instead of typing its address.
async function nearbyPicker(input) {
  const rows = ((await readNearby()) || []).filter(row => row.owner === "0");
  if (!rows.length || !input.isConnected) return;
  const label = node("label", "Unregistered devices on the network"), pick = document.createElement("select");
  pick.append(new Option("Choose or type below", ""));
  for (const row of rows)
    pick.append(new Option((row.name || "Unnamed device") + " · " + row.mac + (row.changing ? " · private address" : ""), row.mac));
  pick.onchange = () => { if (pick.value) input.value = pick.value; };
  label.append(pick);
  pick.value = rows.some(row => row.mac === input.value) ? input.value : "";
  input.parentElement.before(label);
}
