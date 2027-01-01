"use strict";
const byId = id => document.getElementById(id);
const login = byId("login"), cards = byId("cards"), more = byId("more");
const exit = byId("exit"), message = byId("message");
const find = byId("find"), accountState = byId("accountState"), scan = byId("scan");
const records = [];
let filterVersion = 0, scanning = false;
// Set by host/find.js: the filter that the router has answered, and its matches.
let found = -1;
const hits = new Set();
let csrf = "", timer, cursor = "0", generation = 0;

function clearSession(text = "") {
  if (typeof closeOverview === "function") closeOverview();
  if (typeof closePairReport === "function") closePairReport();
  if (typeof closeCollection === "function") closeCollection();
  if (typeof discardPayment === "function") discardPayment();
  generation++;
  clearTimeout(timer);
  csrf = "";
  cursor = "0";
  filterVersion++;
  records.length = 0;
  hits.clear();
  find.value = accountState.value = byId("matches").textContent = "";
  scan.hidden = true;
  for (const option of accountState.options) option.textContent = option.value || "All states";
  scanning = more.disabled = scan.disabled = false;
  cards.replaceChildren();
  login.reset();
  login.hidden = false;
  exit.hidden = byId("directory").hidden = true;
  message.textContent = text;
}

// Every way out gives its reason. When the router ended the session first, add
// to that reason instead of replacing it.
function leave(text) {
  if (csrf) clearSession(text);
  else if (!message.textContent.includes(text)) message.textContent = (message.textContent + " " + text).trim();
}

async function post(route, data) {
  const native = typeof panelBody === "function";
  const headers = {"Content-Type":native ? "application/octet-stream" : "application/json"};
  if (csrf) headers["X-Kahaf-CSRF"] = csrf;
  const current = generation;
  const body = native ? panelBody(route, data) : JSON.stringify(data);
  let res, result;
  try {
    res = await fetch("/api/" + route, {method:"POST", headers, body, redirect:"error", cache:"no-store"});
    result = await res.json();
  } catch {
    if (current === generation) throw new Error("No answer from the router. Check the connection and try again.");
  }
  // The session ended while this request was out. Callers show the text of an
  // error, so hand them what the page says already.
  if (current !== generation) throw new Error(message.textContent);
  if (res.status === 503)
    clearSession((csrf ? "You were signed out. " : "") + "Admin service unavailable. Please sign in when it returns.");
  if (res.status === 403 && csrf)
    clearSession("You were signed out. The session ended, or another device or tab signed in. Please sign in again.");
  if (!res.ok) throw Object.assign(new Error(res.status === 429 ? "Too many wrong passwords. Wait a minute and try again. The wait grows up to 16 minutes." :
    res.status === 409 ? "Nothing was saved. The router clock is not reliable yet." :
    res.status === 507 ? "Nothing was saved. The storage of the router is full. Delete old data on the Database page first." :
    current !== generation ? message.textContent :
    res.status === 403 ? route === "login" ? "Password not accepted." : "Please sign in again." :
    "Could not load data."), {status:res.status});
  return result;
}

// Whole taka with separators, for display only.
const taka = value => "৳" + BigInt(value).toLocaleString("en-GB");
function node(tag, text) {
  const el = document.createElement(tag);
  el.textContent = text;
  // The ways out of a dialog never look like its main step.
  if (tag === "button" && /^(Close|Cancel|Back)$/.test(text)) el.className = "quiet";
  return el;
}

// Bengali digits and non-breaking spaces count as the usual ones.
function plain(text) {
  return text.replace(/[০-৯]/g, digit => digit.charCodeAt(0) - 0x9e6).replace(/[\u00a0\u202f]/g, " ");
}

// A whole number as people type it: spaces around it and 1,000 or 1,00,000.
function whole(text) {
  const number = plain(text).trim();
  return /^\d{1,3}(,\d{2,3})*,\d{3}$/.test(number) ? number.replaceAll(",", "") : number;
}

function customerId(id) {
  return "KH-" + String(id).padStart(3, "0");
}

function filterCards() {
  const text = plain(find.value).trim().normalize().toLowerCase(), state = accountState.value;
  const compact = text.replace(/[:-]/g, "");
  const mac = /^[0-9a-f]{12}$/.test(compact) ||
    (/[:-]/.test(text) && /^[0-9a-f]{2,11}$/.test(compact)) ? compact : "";
  // A phone number matches with and without spaces, dashes and 880. As in policy/find.c.
  const digits = /^[\d +().-]+$/.test(text) ? text.replace(/\D/g, "") : "";
  const called = phone => digits && (phone.includes(digits) || (digits.startsWith("8801") && phone.includes(digits.slice(2))));
  const number = /^kh-0*(\d+)$/.exec(text)?.[1]; // KH-1 is KH-001.
  const counts = new Map();
  let shown = 0, pending;
  for (const item of records) {
    const {row, el, devices} = item;
    const attention = row.state === "Expired" || row.state === "Grace";
    counts.set(row.state, (counts.get(row.state) || 0) + 1);
    if (attention) counts.set("Needs attention", (counts.get("Needs attention") || 0) + 1);
    const eligible = !state || row.state === state || (state === "Needs attention" && attention);
    const match = !text || item.index.includes(text) || hits.has(row.id) || row.id === number || called(item.phone) ||
      (mac && devices.some(d => d.mac.toLowerCase().includes(mac)));
    el.hidden = !(eligible && match);
    if (!el.hidden) shown++;
    if (eligible && !match && mac && !item.complete && !pending) pending = item;
  }
  for (const option of accountState.options) {
    const key = option.value;
    // Without all cards the numbers would be too low.
    option.textContent = (key || "All states") + (more.hidden ? " (" + (key ? counts.get(key) || 0 : records.length) + ")" : "");
  }
  const active = Boolean(text || state);
  const complete = active && found === filterVersion;
  const partial = !complete && (!more.hidden || Boolean(pending));
  byId("resetFilters").disabled = !active;
  byId("matches").textContent = scanning ? "Searching… " + shown + " found" :
    !shown && active && !partial ? "No matching customers." :
    complete && !more.hidden ? shown + (shown === 1 ? " customer found" : " customers found") :
    shown + " of " + records.length + (partial ? " loaded · More to check" : " customers");
  scan.hidden = !active || !partial;
  scan.disabled = more.disabled;
  return pending;
}

function changeFilters() {
  filterVersion++;
  hits.clear();
  filterCards();
  if (typeof findLater === "function") findLater();
}
find.oninput = accountState.onchange = changeFilters;
byId("resetFilters").onclick = () => {
  find.value = accountState.value = "";
  changeFilters();
  find.focus();
};

// A card and a search can request the same next record. Share that read.
async function readDevice(item) {
  if (item.complete) return;
  if (!item.loading) {
    const after = item.devices.at(-1)?.id || "0";
    item.loading = post("devices", {owner:item.row.id, after}).then(device => {
      if (device) item.devices.push(device);
      item.complete = !device || item.devices.length >= Number(item.row.devices);
    }).finally(() => { item.loading = null; });
  }
  await item.loading;
}

function card(row, renderDevice) {
  const el = document.createElement("article");
  const date = row.end.replace(/(....)(..)(..)/, "$3/$2/$1");
  el.append(node("small", "#" + row.id + " · " + row.state),
    node("h2", row.name || "Unnamed customer"));
  if (row.phone) el.append(node("p", row.phone));
  el.append(node("p", row.fee === "0" ? "Free" : taka(row.fee) + " / month · Paid through " + date));
  const button = node("button", ""), label = node("span", "Devices · " + row.devices + " / " + row.cap);
  button.append(label);
  const list = document.createElement("div");
  button.disabled = !Number(row.devices);
  const item = {row, el, devices:[], complete:!Number(row.devices), phone:plain(row.phone).replace(/\D/g, ""),
    index:plain([row.name, "#" + row.id, customerId(row.id), row.phone].join(" ")).normalize().toLowerCase()};
  records.push(item);
  let visible = 0;
  button.onclick = async () => {
    button.disabled = true;
    try {
      for (let n = 0; n < 10; n++) {
        if (visible === item.devices.length) await readDevice(item);
        const device = item.devices[visible];
        if (!device) break;
        const address = node("code", device.mac.match(/../g).join(":"));
        list.append(renderDevice ? renderDevice(device, address) : address);
        visible++;
      }
      button.hidden = item.complete && visible === item.devices.length;
      label.textContent = "More devices";
      filterCards();
    } catch (e) { message.textContent = e.message; }
    finally { button.disabled = false; }
  };
  el.append(list, button);
  return el;
}

// Cards stay in the order of their customer number.
function placeCard(row) {
  const id = BigInt(row.id), fresh = card(row);
  let next = null;
  for (const item of records) {
    const other = BigInt(item.row.id);
    if (other > id && (!next || other < BigInt(next.row.id))) next = item;
  }
  cards.insertBefore(fresh, next ? next.el : null);
}

// The next customer after this one, or null. The packaged panel reads several at once.
let readNext = after => post("customers", {after});

async function loadCustomers(search) {
  if (more.disabled || !csrf) return;
  const session = generation, version = filterVersion;
  scanning = search;
  more.disabled = scan.disabled = true;
  if (search) filterCards();
  try {
    // Keep each explicit search bounded on small routers. Continue from
    // the last successful cursor and never put a search term in a URL.
    for (let n = 0; n < (search ? 36 : 9); n++) {
      if (search && filterVersion !== version) break;
      const pending = search && filterCards();
      if (pending) {
        await readDevice(pending);
        continue;
      }
      if (more.hidden) break;
      const row = await readNext(cursor);
      if (!row) {
        more.hidden = true;
        if (!cards.childElementCount) message.textContent = "No customers yet.";
        if (search) continue;
        break;
      }
      cursor = row.id;
      // A search can have shown a later customer already.
      if (records.some(item => item.row.id === row.id)) { n--; continue; }
      placeCard(row);
      if (find.value || accountState.value) filterCards();
    }
  } catch (e) { message.textContent = e.message; }
  finally {
    if (session === generation) {
      more.disabled = scanning = false;
      filterCards();
    }
  }
}

more.onclick = () => loadCustomers(false);
scan.onclick = () => loadCustomers(true);
find.onkeydown = e => {
  if (e.key === "Enter" && !e.isComposing && !scan.hidden) scan.click();
};

async function enter(token) {
  message.textContent = "";
  csrf = token;
  timer = setTimeout(() => clearSession("Session expired."), 900000);
  login.hidden = true;
  exit.hidden = more.hidden = byId("directory").hidden = false;
  if (typeof openOverview === "function") openOverview();
  await more.onclick();
}

login.onsubmit = async e => {
  e.preventDefault();
  const submit = login.querySelector("button");
  submit.disabled = true;
  try {
    const result = await post("login", {password:byId("password").value});
    await enter(result.csrf);
  } catch (e) { message.textContent = e.message; }
  finally { login.reset(); submit.disabled = false; }
};
// Until here the page could only have ignored a password.
message.textContent = "";
login.querySelector("button").disabled = false;

exit.onclick = async () => {
  try { await post("logout", {}); clearSession(); }
  catch { if (csrf) clearSession("Could not confirm server logout. Close this browser session."); }
};
function leavePage() {
  clearSession(csrf ? "You were signed out because you left this page." : "");
}
window.addEventListener("pagehide", () => leavePage());
