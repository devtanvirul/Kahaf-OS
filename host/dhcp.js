// Packaged billing only. Third part of the Network page: which addresses the
// router hands out to customer devices. The same way back as in wifi.js.
const dhcpList = document.createElement("div"), dhcpStatus = node("p", "");
let dhcpBusy = false, dhcpWaits = false;

{
  dhcpList.className = "nearby-list";
  dhcpList.id = "dhcpList";
  dhcpStatus.id = "dhcpStatus";
  dhcpStatus.setAttribute("role", "status");
  wifi.append(node("h2", "Address assignment (DHCP)"), dhcpStatus, dhcpList);
}

function dhcpFrame(action, index = 0, change) {
  const hex = (n, size) => n.toString(16).padStart(size, "0");
  if (!change) return (hex(action, 2) + hex(index, 2)).padEnd(34, "0");
  return hex(action, 2) + hex(index, 2) + change.revision + (change.enabled ? "01" : "00") +
    hex(change.start, 4) + hex(change.limit, 4) + hex(change.minutes, 4);
}

async function askDhcp(frame) {
  const {frame: reply} = await post("dhcp", {frame});
  if (typeof reply !== "string" || !/^[0-9a-f]{48}$/.test(reply)) throw new Error("Invalid DHCP reply");
  const n = (at, size = 1) => parseInt(reply.slice(at * 2, (at + size) * 2), 16);
  const row = {result:n(0), count:n(1), index:n(2), left:n(3), revision:reply.slice(8, 24), enabled:n(12) === 1,
    start:n(13, 2), limit:n(15, 2), minutes:n(17, 2), address:n(19, 4), prefix:n(23)};
  if (row.result > 7 || row.count > 8 || (row.index < row.count && (row.prefix < 16 || row.prefix > 29)))
    throw new Error("Invalid DHCP reply");
  return row;
}

function dhcpAddress(row, offset) {
  const size = 2 ** (32 - row.prefix), first = row.address - row.address % size + offset;
  return [24, 16, 8, 0].map(shift => Math.floor(first / 2 ** shift) % 256).join(".");
}

function dhcpLease(minutes) {
  return !minutes ? "special lease time" : minutes % 1440 === 0 ? minutes / 1440 + " d" :
    minutes % 60 === 0 ? minutes / 60 + " h" : minutes + " min";
}

function renderDhcp(rows) {
  dhcpList.replaceChildren(...rows.map(row => {
    const card = document.createElement("article"), button = overviewButton("Edit", () => editDhcp(row));
    const name = "Router " + dhcpAddress(row, row.address % 2 ** (32 - row.prefix)) + "/" + row.prefix;
    button.setAttribute("aria-label", "Edit addresses, " + name);
    button.disabled = row.left > 0;
    card.append(cardTop("port", row.enabled ? "good" : "plain", node("h2", name)),
      node("p", dhcpAddress(row, row.start) + " to " + dhcpAddress(row, row.start + row.limit - 1) + " · " + row.limit + " addresses"),
      node("p", (row.enabled ? "On" : "Off, new devices get no address") + " · lease " + dhcpLease(row.minutes)), button);
    return card;
  }));
}

async function loadDhcp(message = "") {
  if (dhcpBusy || !csrf) return;
  const session = generation;
  dhcpBusy = true;
  dhcpStatus.textContent = "Checking…";
  try {
    const first = await askDhcp(dhcpFrame(7)), rows = [];
    if (session !== generation) return;
    for (let row = first; row.index < row.count; ) {
      rows.push(row);
      if (row.index + 1 >= first.count) break;
      row = await askDhcp(dhcpFrame(7, row.index + 1));
      if (session !== generation) return;
      if (row.revision !== first.revision || row.count !== first.count) throw new Error("Changed while reading");
    }
    renderDhcp(rows);
    if (first.left || dhcpWaits) wifiCountdown(first.left);
    dhcpWaits = first.left > 0;
    dhcpStatus.textContent = message || wifiResults[first.result] ||
      (rows.length ? "" : "The customer interface has no address pool that can be edited here.");
  } catch {
    if (session !== generation) return;
    dhcpList.replaceChildren();
    dhcpStatus.textContent = "Could not read the address settings.";
  } finally {
    if (session === generation) dhcpBusy = false;
  }
}

async function answerDhcp(action) {
  if (dhcpBusy || !csrf) return;
  const session = generation;
  let message = "The answer was lost. The settings below were read again.";
  dhcpBusy = wifiKeep.disabled = wifiUndo.disabled = true;
  try {
    const {result} = await askDhcp(dhcpFrame(action));
    message = wifiResults[result] || (action === 9 ? "The new settings are kept." : "The earlier settings are back.");
  } catch { /* The next read shows what really happened. */ }
  if (session !== generation) return;
  dhcpBusy = wifiKeep.disabled = wifiUndo.disabled = false;
  loadDhcp(message);
}

function editDhcp(row) {
  if (dhcpBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), form = document.createElement("form");
  const last = 2 ** (32 - row.prefix) - 2, info = node("p", ""), range = node("p", "");
  const lease = document.createElement("select"), on = document.createElement("input");
  const apply = node("button", "Apply"), cancel = overviewButton("Cancel", () => box.close());
  const field = (text, input) => {
    const label = node("label", text);
    label.append(input);
    return label;
  };
  const amount = value => {
    const input = document.createElement("input");
    input.inputMode = "numeric";
    input.value = value;
    input.required = true;
    input.maxLength = 5;
    return input;
  };
  const start = amount(row.start), limit = amount(row.limit), onLabel = document.createElement("label");
  box.className = "customer-editor";
  box.id = "dhcpEditor";
  box.setAttribute("aria-label", "Edit customer addresses");
  info.setAttribute("role", "status");
  on.type = "checkbox";
  on.checked = row.enabled;
  onLabel.append(on, "Hand out addresses");
  const known = [30, 60, 120, 360, 720, 1440, 10080];
  if (!row.minutes) lease.append(new Option("Keep the current lease time", 0));
  else if (!known.includes(row.minutes)) known.push(row.minutes);
  for (const minutes of known.sort((a, b) => a - b)) lease.append(new Option(dhcpLease(minutes), minutes));
  lease.value = row.minutes;
  const check = () => {
    const [a, b] = [start, limit].map(one => /^[0-9]{1,5}$/.test(one.value) ? Number(one.value) : 0);
    const good = a > 0 && b > 0 && a + b <= last;
    range.textContent = good ? "Devices get " + dhcpAddress(row, a) + " to " + dhcpAddress(row, a + b - 1) + "." :
      "Use positive numbers. Start plus count can be at most " + last + " in this network.";
    return good && {start:a, limit:b};
  };
  start.oninput = limit.oninput = check;
  check();
  form.append(node("h2", "Edit customer addresses"), field("Start at number", start), field("Number of addresses", limit), range,
    field("Lease time", lease), onLabel,
    node("p", "Connected devices keep their address until they renew it. Without address assignment new devices cannot go online. " +
      "The address service restarts for a moment on every network. You then have two minutes to confirm, otherwise the earlier " +
      "settings return."), info, apply, " ", cancel);
  box.append(form);
  box.onclose = () => box.remove();
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  form.onsubmit = async event => {
    event.preventDefault();
    const wanted = check();
    if (busy || !wanted) return;
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the addresses…";
    let message = "The answer was lost. The settings below were read again.";
    try {
      const {result} = await askDhcp(dhcpFrame(8, row.index, {...wanted, revision:row.revision, enabled:on.checked,
        minutes:Number(lease.value)}));
      message = wifiResults[result];
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    loadDhcp(message);
  };
  document.body.append(box);
  box.showModal();
}

function closeDhcp() {
  dhcpBusy = dhcpWaits = false;
  dhcpStatus.textContent = "";
  dhcpList.replaceChildren();
  byId("dhcpEditor")?.close();
}
