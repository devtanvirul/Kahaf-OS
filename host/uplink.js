// Packaged billing only. Fourth part of the Network page: how the router gets
// its internet connection. The same way back as in wifi.js. A saved password
// is never sent to the browser.
const uplinkBlock = document.createElement("div"), uplinkStatus = node("p", ""), uplinkList = document.createElement("div");
const uplinkTypes = ["Another connection type", "Automatic (DHCP)", "PPPoE", "Fixed address"];
const uplinkText = 48;
let uplinkBusy = false, uplinkWaits = false, uplinkTimer;

{
  uplinkBlock.id = "uplink";
  uplinkBlock.hidden = true;
  uplinkStatus.id = "uplinkStatus";
  uplinkStatus.setAttribute("role", "status");
  uplinkList.className = "nearby-list";
  uplinkBlock.append(node("h2", "Internet connection"), uplinkStatus, uplinkList);
  wifi.append(uplinkBlock);
}

function addressNumber(text) {
  const parts = text.trim().split(".");
  if (parts.length !== 4 || parts.some(one => !/^(0|[1-9][0-9]{0,2})$/.test(one) || Number(one) > 255)) return -1;
  return parts.reduce((all, one) => all * 256 + Number(one), 0);
}

function addressText(n) {
  return [24, 16, 8, 0].map(shift => Math.floor(n / 2 ** shift) % 256).join(".");
}

const macText = hex => hex.match(/../g).join(":");

/* Twelve digits, or empty for a form that cannot be the address of one device. */
function macDigits(text) {
  const hex = text.trim().toLowerCase().replace(/[:.-]/g, "");
  return /^[0-9a-f][02468ace][0-9a-f]{10}$/.test(hex) && /[^0]/.test(hex) ? hex : "";
}

function uplinkFrame(action, change) {
  const hex = (n, size) => n.toString(16).padStart(size, "0");
  if (!change) return hex(action, 2).padEnd(266, "0");
  const user = wifiBytes(change.user), secret = wifiBytes(change.secret);
  return hex(action, 2) + change.revision + hex(change.type, 2) + hex(change.address, 8) + hex(change.prefix, 2) +
    hex(change.gateway, 8) + hex(change.dns[0], 8) + hex(change.dns[1], 8) + hex(user.length / 2, 2) +
    user.padEnd(2 * uplinkText, "0") + hex(secret.length / 2, 2) + secret.padEnd(2 * uplinkText, "0") + change.mac + hex(change.vlan, 4);
}

async function askUplink(frame) {
  const {frame: reply} = await post("uplink", {frame});
  if (typeof reply !== "string" || !/^[0-9a-f]{192}$/.test(reply)) throw new Error("Invalid internet reply");
  const n = (at, size = 1) => parseInt(reply.slice(at * 2, (at + size) * 2), 16), flags = n(28), length = n(33);
  const row = {result:n(0), type:n(1), left:n(2), revision:reply.slice(6, 22), address:n(11, 4), prefix:n(15),
    gateway:n(16, 4), dns:[n(20, 4), n(24, 4)], hasSecret:Boolean(flags & 1), otherDns:Boolean(flags & 2),
    longUser:Boolean(flags & 4), known:Boolean(flags & 8), up:Boolean(flags & 16), present:n(29, 4)};
  if (row.result > 7 || row.type > 3 || row.prefix > 32 || n(94, 2) > 4094 || length > uplinkText) throw new Error("Invalid internet reply");
  row.mac = reply.slice(164, 176);
  row.used = reply.slice(176, 188);
  row.vlan = n(94, 2);
  row.user = new TextDecoder().decode(Uint8Array.from({length}, (_, i) => n(34 + i)));
  return row;
}

function renderUplink(row) {
  const button = overviewButton("Edit", () => editUplink(row)), servers = row.dns.filter(Boolean).map(addressText).join(", ");
  button.setAttribute("aria-label", "Edit internet connection");
  button.disabled = row.left > 0 || !row.type;
  const card = document.createElement("article");
  card.append(cardTop("globe", !row.known ? "plain" : row.up ? "good" : "warn", node("h2", uplinkTypes[row.type])),
    node("p", !row.known ? "Connection state unknown" : row.up ? "Has an address: " + addressText(row.present) : "No address yet"));
  if (row.type === 2) card.append(node("p", "User name: " + (row.user || (row.longUser ? "too long to show" : "missing"))));
  if (row.type === 3) card.append(node("p", row.address ?
    addressText(row.address) + "/" + row.prefix + " · gateway " + (row.gateway ? addressText(row.gateway) : "missing") :
    "The saved address has a form that is not shown here."));
  card.append(node("p", "DNS: " + (row.otherDns ? (servers ? servers + " and " : "") + "others that are not shown here" :
    servers || "from the provider")));
  if (/[^0]/.test(row.used)) card.append(node("p", "MAC address: " + macText(row.used) + (/[^0]/.test(row.mac) ? " · set here" : "")));
  if (row.vlan) card.append(node("p", "VLAN: " + row.vlan));
  card.append(button);
  uplinkList.replaceChildren(card);
}

async function loadUplink(message = "") {
  if (uplinkBusy || !csrf) return;
  const session = generation;
  clearTimeout(uplinkTimer);
  uplinkBusy = true;
  try {
    const row = await askUplink(uplinkFrame(16));
    if (session !== generation) return;
    uplinkBlock.hidden = row.result === 6;
    if (row.result !== 6) renderUplink(row);
    if (row.left || uplinkWaits) wifiCountdown(row.left);
    uplinkWaits = row.left > 0;
    wifiCheck.textContent = uplinkWaits ? "Check that the internet connection has an address and that a website opens. " +
      "Without an answer the router goes back to the earlier settings." : wifiQuestion;
    uplinkStatus.textContent = message || wifiResults[row.result];
    // The provider can need a while. Show the address as soon as it is there.
    if (uplinkWaits && !row.up) uplinkTimer = setTimeout(() => {
      if (session === generation && !wifi.hidden) loadUplink(message);
    }, 4000);
  } catch {
    if (session !== generation) return;
    uplinkBlock.hidden = false;
    uplinkList.replaceChildren();
    uplinkStatus.textContent = "Could not read the internet settings.";
  } finally {
    if (session === generation) uplinkBusy = false;
  }
}

async function answerUplink(action) {
  if (uplinkBusy || !csrf) return;
  const session = generation;
  let message = "The answer was lost. The settings below were read again.";
  uplinkBusy = wifiKeep.disabled = wifiUndo.disabled = true;
  try {
    const {result} = await askUplink(uplinkFrame(action));
    message = wifiResults[result] || (action === 18 ? "The new settings are kept." : "The earlier settings are back.");
  } catch { /* The next read shows what really happened. */ }
  if (session !== generation) return;
  uplinkBusy = wifiKeep.disabled = wifiUndo.disabled = false;
  loadUplink(message);
}

function editUplink(row) {
  if (uplinkBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), form = document.createElement("form");
  const type = document.createElement("select"), info = node("p", "");
  const apply = node("button", "Apply"), cancel = overviewButton("Cancel", () => box.close());
  const field = (text, value = "", size = 15) => {
    const label = node("label", text), input = document.createElement("input");
    input.value = value;
    input.maxLength = size;
    input.autocomplete = "off";
    input.spellcheck = false;
    label.append(input);
    return {label, input};
  };
  const shown = n => n ? addressText(n) : "";
  const user = field("User name", row.user, uplinkText), secret = field("Password", "", uplinkText);
  const address = field("Address", shown(row.address)), prefix = field("Prefix length", row.prefix || 24, 2);
  const gateway = field("Gateway", shown(row.gateway));
  const dns = [field("First DNS server", shown(row.dns[0])), field("Second DNS server", shown(row.dns[1]))];
  const mac = field("MAC address for the provider", /[^0]/.test(row.mac) ? macText(row.mac) : "", 17);
  const macNote = node("p", "Leave the MAC address empty for the router's own. Fill it in when the provider only accepts a device it knows. " +
    "That device must then not be on the provider's line at the same time.");
  const vlan = field("VLAN number", row.vlan || "", 4);
  const vlanNote = node("p", "Leave the VLAN number empty unless the provider gave you one.");
  vlan.input.inputMode = "numeric";
  mac.input.placeholder = "Router's own";
  const typeLabel = node("label", "Connection type"), dnsNote = node("p", "");
  box.className = "customer-editor";
  box.id = "uplinkEditor";
  box.setAttribute("aria-label", "Edit internet connection");
  info.setAttribute("role", "status");
  secret.input.type = "password";
  secret.input.autocomplete = "new-password";
  secret.input.placeholder = row.hasSecret ? "Leave empty to keep the current one" : "";
  for (const one of [1, 2, 3]) type.append(new Option(uplinkTypes[one], one));
  type.value = row.type;
  typeLabel.append(type);
  type.onchange = () => {
    const kind = Number(type.value);
    user.label.hidden = secret.label.hidden = kind !== 2;
    address.label.hidden = prefix.label.hidden = gateway.label.hidden = kind !== 3;
    dnsNote.textContent = (kind === 3 ? "At least one DNS server is needed." : "Leave both DNS fields empty to use the provider's servers.") +
      (row.otherDns ? " The present servers that are not shown here are replaced." : "");
  };
  type.onchange();
  const read = () => {
    const kind = Number(type.value), servers = dns.map(one => one.input.value.trim() ? addressNumber(one.input.value) : 0);
    const change = {type:kind, address:0, prefix:0, gateway:0, dns:servers, user:"", secret:"", revision:row.revision,
      mac:mac.input.value.trim() ? macDigits(mac.input.value) : "0".repeat(12)};
    const usable = n => n >= 2 ** 24 && Math.floor(n / 2 ** 24) !== 127 && n < 224 * 2 ** 24;
    const number = vlan.input.value.trim();
    change.vlan = /^[1-9][0-9]{0,3}$/.test(number) ? Number(number) : 0;
    if (change.vlan > 4094 || (number && !change.vlan)) return "The VLAN number is between 1 and 4094.";
    if (!change.mac) return "Enter the MAC address as six pairs, for example 02:11:22:33:44:55. The second digit must be even.";
    if (servers.some(n => n && !usable(n))) return "A DNS server address is not valid.";
    if (!servers[0] && servers[1]) servers.reverse();
    if (kind === 2) {
      change.user = user.input.value.trim();
      change.secret = secret.input.value;
      if (!/^[ -&(-~]{1,48}$/.test(change.user)) return "Use 1 to 48 plain characters for the user name, without an apostrophe.";
      if (!/^[ -&(-~]{0,48}$/.test(change.secret)) return "Use up to 48 plain characters for the password, without an apostrophe.";
      if (!change.secret && !row.hasSecret) return "Enter the PPPoE password from the provider.";
    }
    if (kind === 3) {
      change.address = addressNumber(address.input.value);
      change.gateway = addressNumber(gateway.input.value);
      change.prefix = /^[0-9]{1,2}$/.test(prefix.input.value) ? Number(prefix.input.value) : 0;
      const size = 2 ** (32 - change.prefix), own = change.address % size, far = change.gateway % size;
      if (!usable(change.address) || !usable(change.gateway) || change.prefix < 8 || change.prefix > 30)
        return "Enter the address, the prefix length (8 to 30) and the gateway from the provider.";
      if (change.address - own !== change.gateway - far || own === far || !own || !far || own === size - 1 || far === size - 1)
        return "The address and the gateway must be two different addresses in the same network.";
      if (!servers[0]) return "Enter at least one DNS server.";
    }
    return change;
  };
  form.append(node("h2", "Edit internet connection"), typeLabel, user.label, secret.label, address.label, prefix.label, gateway.label,
    dns[0].label, dns[1].label, dnsNote, vlan.label, vlanNote, mac.label, macNote,
    node("p", "The internet connection of everyone on this router stops for a moment. This page stays reachable on the management " +
      "network. You then have two minutes to confirm, otherwise the earlier settings return."), info, apply, " ", cancel);
  box.append(form);
  box.onclose = () => { secret.input.value = ""; box.remove(); };
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  form.onsubmit = async event => {
    event.preventDefault();
    if (busy) return;
    const change = read();
    info.textContent = typeof change === "string" ? change : "";
    if (typeof change === "string") return;
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the connection…";
    let message = "The answer was lost. The settings below were read again.";
    try {
      const {result} = await askUplink(uplinkFrame(17, change));
      message = result === 1 ? "The settings were refused. The address may overlap another network of this router." : wifiResults[result];
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    loadUplink(message);
  };
  document.body.append(box);
  box.showModal();
}

function closeUplink() {
  clearTimeout(uplinkTimer);
  uplinkBusy = uplinkWaits = false;
  uplinkBlock.hidden = true;
  uplinkStatus.textContent = "";
  uplinkList.replaceChildren();
  byId("uplinkEditor")?.close();
}
