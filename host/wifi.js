// Packaged billing only. Network page, Wi-Fi of the customer interface, and the
// dialog that home.js uses for the owner's own Wi-Fi. The root
// helper keeps the old settings and brings them back unless they are confirmed.
const wifi = document.createElement("section");
wifi.id = "wifi";
wifi.hidden = true;
const wifiList = document.createElement("div"), wifiStatus = node("p", ""), wifiPending = document.createElement("div");
const wifiRefresh = iconButton("refresh", "Refresh", () => loadNetwork());
const wifiLeft = node("p", ""), wifiKeep = overviewButton("Keep new settings", () => answerNetwork(true));
const wifiUndo = overviewButton("Go back now", () => answerNetwork(false));
let wifiBusy = false, wifiTimer, wifiWaits = false;
const wifiQuestion = "Check that a customer device can connect. Without an answer the router goes back to the earlier settings.";
const wifiCheck = node("p", wifiQuestion);
const wifiSecurity = {0: "Open, no password", 1: "WPA2 / WPA3", 2: "WPA3", 255: "Other"};
const wifiResults = ["", "The settings were refused.", "The settings had already changed. Check them and try again.",
  "Another change to these settings is waiting on the router. Finish it first. For unsaved changes in LuCI, save or discard them there, or sign out of LuCI.", "This security needs a password.",
  "The change failed. Check the settings below and the system log.",
  "This page is not switched on. In LuCI open Services → Kahaf OS, tick \"System page\" and \"Network page\" under \"What runs\", then press Save & Apply. If both are ticked already, restart the router.",
  "Nothing was waiting. The time may have run out and the earlier settings are back."];

{
  wifiList.className = "nearby-list";
  wifiList.id = "wifiList";
  wifiStatus.id = "wifiStatus";
  wifiStatus.setAttribute("role", "status");
  wifiPending.className = "wifi-pending";
  wifiPending.hidden = true;
  wifiPending.append(node("h2", "Keep the new settings?"),
    wifiCheck, wifiLeft, wifiKeep, " ", wifiUndo);
  wifi.append(pageHead(wifi, "Network", node("p", "Wi-Fi of your customers, of guests and your own, addresses and internet."), wifiRefresh), wifiPending, node("h2", "Customer Wi-Fi"), wifiStatus, wifiList);
  byId("directory").before(wifi);
  addView("Network", wifi, () => loadNetwork(), "router", "Router");
}

function wifiBytes(text) {
  return Array.from(new TextEncoder().encode(text), b => b.toString(16).padStart(2, "0")).join("");
}

function wifiFrame(action, index = 0, change) {
  const start = action.toString(16).padStart(2, "0") + index.toString(16).padStart(2, "0");
  if (!change) return start.padEnd(218, "0");
  const name = wifiBytes(change.name), key = wifiBytes(change.key);
  const hex = n => n.toString(16).padStart(2, "0");
  return start + change.revision + hex((change.enabled ? 1 : 0) | (change.isolated ? 2 : 0)) + hex(change.security) + hex(name.length / 2) +
    name.padEnd(64, "0") + hex(key.length / 2) + key.padEnd(126, "0");
}

async function askWifi(frame) {
  // The adapter has already checked and removed the leading zero.
  const {frame: reply} = await post("wifi", {frame});
  if (typeof reply !== "string" || !/^[0-9a-f]{98}$/.test(reply)) throw new Error("Invalid Wi-Fi reply");
  const bytes = Uint8Array.from(reply.match(/../g), v => parseInt(v, 16));
  const row = {result:bytes[0], count:bytes[1], index:bytes[2], left:bytes[3], revision:reply.slice(8, 24),
    enabled:bytes[12] === 1, security:bytes[13], hasKey:Boolean(bytes[14] & 1), radioOff:Boolean(bytes[14] & 2),
    isolated:Boolean(bytes[14] & 4), free:[2, 5].filter((one, i) => bytes[14] & 8 << i),
    band:bytes[15], name:new TextDecoder().decode(bytes.slice(17, 17 + bytes[16]))};
  if (row.result > 7 || row.count > 8 || bytes[16] > 32 || !(row.security in wifiSecurity)) throw new Error("Invalid Wi-Fi reply");
  return row;
}

// All parts of the page share the question. The router allows one at a time.
async function loadNetwork() {
  await loadWifi();
  await loadHome();
  await loadRadios();
  await loadGuest();
  await loadReach();
  await loadDhcp();
  await loadUplink();
}

function answerNetwork(keep) {
  return wifiWaits ? answerWifi(keep ? 5 : 6) : guestWaits ? answerGuest(keep ? 28 : 29) : uplinkWaits ? answerUplink(keep ? 18 : 19) : answerDhcp(keep ? 9 : 10);
}

function wifiCountdown(left) {
  clearInterval(wifiTimer);
  wifiPending.hidden = !left;
  if (!left) return;
  const end = Date.now() + left * 1000, session = generation;
  const show = () => {
    const now = Math.max(0, Math.ceil((end - Date.now()) / 1000));
    wifiLeft.textContent = now ? now + " seconds left" : "Going back to the earlier settings…";
    if (now) return;
    clearInterval(wifiTimer);
    // The router needs a moment to go back.
    setTimeout(() => { if (session === generation && !wifi.hidden) loadNetwork(); }, 3000);
  };
  show();
  wifiTimer = setInterval(show, 1000);
}

function wifiCard(row, home = false) {
  const card = document.createElement("article"), button = overviewButton("Edit", () => editWifi(row, home));
  button.setAttribute("aria-label", "Edit " + row.name);
  button.disabled = row.left > 0;
  card.append(cardTop("wifi", row.enabled && !row.radioOff ? "good" : "plain", node("h2", row.name)),
    node("p", (row.band ? (row.band === 2 ? "2.4" : row.band) + " GHz · " : "") + wifiSecurity[row.security]),
    node("p", !row.enabled ? "Off" : row.radioOff ? "On, but this radio is switched off" : "On"),
    node("p", row.isolated ? "Devices on this Wi-Fi are kept apart" : "Devices on this Wi-Fi can reach each other"), button);
  return card;
}

// All networks of one kind, read one by one while nothing changes. Nothing
// when the session has ended.
async function wifiRows(action, session) {
  const rows = [], first = await askWifi(wifiFrame(action));
  if (session !== generation) return null;
  for (let row = first; row.index < row.count; ) {
    rows.push(row);
    if (row.index + 1 >= first.count) break;
    row = await askWifi(wifiFrame(action, row.index + 1));
    if (session !== generation) return null;
    if (row.revision !== first.revision || row.count !== first.count) throw new Error("Changed while reading");
  }
  return {first, rows};
}

async function loadWifi(message = "") {
  if (wifiBusy || !csrf) return;
  const session = generation;
  wifiBusy = wifiRefresh.ariaDisabled = true;
  wifiStatus.textContent = "Checking…";
  try {
    const found = await wifiRows(3, session);
    if (!found) return;
    const {first, rows} = found;
    wifiList.replaceChildren(...rows.map(row => wifiCard(row)));
    if (first.left || wifiWaits) wifiCountdown(first.left);
    wifiWaits = first.left > 0;
    wifiStatus.textContent = message || wifiResults[first.result] ||
      (rows.length ? "" : "No Wi-Fi network belongs to the customer interface alone.");
  } catch {
    if (session !== generation) return;
    wifiList.replaceChildren();
    wifiStatus.textContent = "Could not read the Wi-Fi settings.";
  } finally {
    if (session === generation) wifiBusy = wifiRefresh.ariaDisabled = false;
  }
}

async function answerWifi(action) {
  if (wifiBusy || !csrf) return;
  const session = generation;
  let message = "The answer was lost. The settings below were read again.";
  wifiBusy = wifiKeep.disabled = wifiUndo.disabled = true;
  try {
    const {result} = await askWifi(wifiFrame(action));
    message = wifiResults[result] || (action === 5 ? "The new settings are kept." : "The earlier settings are back.");
  } catch { /* The next read shows what really happened. */ }
  if (session !== generation) return;
  wifiBusy = wifiKeep.disabled = wifiUndo.disabled = false;
  await loadWifi(message);
  await loadHome();
  loadRadios();
}

// Personal networks lead to this panel, so none of them can be open. A new one
// has no index but the bands that are still free.
function editWifi(row, home = false) {
  if (wifiBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), form = document.createElement("form");
  const name = document.createElement("input"), key = document.createElement("input"), on = document.createElement("input");
  const apart = document.createElement("input"), apartLabel = document.createElement("label");
  const security = document.createElement("select"), info = node("p", ""), apply = node("button", "Apply");
  const cancel = overviewButton("Cancel", () => box.close());
  const field = (text, input) => {
    const label = node("label", text);
    label.append(input);
    return label;
  };
  box.className = "customer-editor";
  box.id = "wifiEditor";
  const title = row.bands ? "New personal Wi-Fi" : "Edit " + row.name, band = document.createElement("select"), bandLabel = field("Band", band);
  bandLabel.hidden = !row.bands;
  for (const value of row.bands || []) band.append(new Option(homeBands[value], value));
  box.setAttribute("aria-label", title);
  info.setAttribute("role", "status");
  cancel.type = "button";
  name.value = row.name;
  name.required = true;
  name.maxLength = 32;
  key.type = "password";
  key.autocomplete = "new-password";
  key.maxLength = 63;
  on.type = "checkbox";
  on.checked = row.enabled;
  for (const value of home ? [1, 2] : [1, 2, 0]) security.append(new Option(wifiSecurity[value], value));
  if (row.security === 255) security.prepend(new Option("Keep current security", 255));
  security.value = home && !row.security ? 1 : row.security;
  const keyLabel = field("Password", key), onLabel = document.createElement("label");
  onLabel.append(on, "Network is on");
  apart.type = "checkbox";
  apart.checked = row.isolated;
  apartLabel.append(apart, "Keep devices on this Wi-Fi apart");
  const changed = () => {
    keyLabel.hidden = security.value === "0";
    key.placeholder = row.hasKey ? "Leave empty to keep the current one" : "8 to 63 characters";
  };
  security.onchange = changed;
  changed();
  form.append(node("h2", title), bandLabel, field("Wi-Fi name", name), field("Security", security), keyLabel, onLabel, apartLabel,
    ...(home ? [node("p", "Devices here use the internet without a plan and can open the sign-in page of this panel, so never give this password to customers. " +
      "To see which band a phone uses, give 5 GHz a name of its own.")] : []),
    node("p", "Devices that are kept apart still reach the internet. This covers this Wi-Fi only, not other Wi-Fi names or cables."),
    node("p", "Devices on this Wi-Fi disconnect. Other networks on the same radio can drop for a few seconds. " +
      "You then have two minutes to confirm, otherwise the earlier settings return."), info, apply, " ", cancel);
  box.append(form);
  box.onclose = () => { key.value = ""; box.remove(); };
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  form.onsubmit = async event => {
    event.preventDefault();
    if (busy) return;
    const size = new TextEncoder().encode(name.value).length, secret = security.value === "0" ? "" : key.value;
    const problem = !name.value.trim() || size > 32 || /['\x00-\x1f\x7f]/.test(name.value) ?
        "Use 1 to 32 bytes for the name, without an apostrophe. Bengali letters take three bytes each." :
      secret && !/^[ -&(-~]{8,63}$/.test(secret) ? "Use 8 to 63 plain characters for the password, without an apostrophe." :
      security.value !== "0" && !secret && !row.hasKey && (home || row.security !== 255) ? wifiResults[4] : "";
    info.textContent = problem;
    if (problem) return;
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the Wi-Fi…";
    let message = "The answer was lost. The settings below were read again.";
    try {
      const {result} = await askWifi(wifiFrame(row.bands ? 32 : home ? 31 : 4, row.bands ? Number(band.value) : row.index, {revision:row.revision, enabled:on.checked, isolated:apart.checked,
        security:Number(security.value), name:name.value, key:secret}));
      message = wifiResults[result];
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    await loadWifi(home ? "" : message);
    await loadHome(home ? message : "");
    loadRadios();
  };
  document.body.append(box);
  box.showModal();
}

function closeWifi() {
  clearInterval(wifiTimer);
  closeHome();
  closeRadio();
  closeGuest();
  closeReach();
  closeDhcp();
  closeUplink();
  wifiWaits = wifiBusy = wifiRefresh.ariaDisabled = wifiKeep.disabled = wifiUndo.disabled = false;
  wifiPending.hidden = true;
  wifiStatus.textContent = "";
  wifiList.replaceChildren();
  byId("wifiEditor")?.close();
}
