// Packaged billing only. Third part of the Network page: one Wi-Fi for
// visitors, with internet and nothing else. The question to keep a change is
// the shared one in wifi.js.
const guestBlock = document.createElement("div"), guestStatus = node("p", ""), guestList = document.createElement("div");
let guestBusy = false, guestWaits = false;

{
  guestBlock.id = "guest";
  guestBlock.hidden = true;
  guestStatus.setAttribute("role", "status");
  guestList.className = "nearby-list";
  guestBlock.append(node("h2", "Guest Wi-Fi"), guestStatus, guestList,
    node("p", "Guests reach the internet, but not this panel, your personal network or your customers. " +
      "They are not billed and have no speed limit, so change the password now and then."));
  wifi.append(guestBlock);
}

function guestFrame(action, change) {
  const hex = n => n.toString(16).padStart(2, "0");
  if (!change) return hex(action).padEnd(214, "0");
  const name = wifiBytes(change.name), key = wifiBytes(change.key);
  return hex(action) + change.revision + hex(change.on ? 1 : 0) + hex(name.length / 2) + name.padEnd(64, "0") +
    hex(key.length / 2) + key.padEnd(126, "0");
}

async function askGuest(frame) {
  const {frame: reply} = await post("guest", {frame});
  if (typeof reply !== "string" || !/^[0-9a-f]{98}$/.test(reply)) throw new Error("Invalid guest reply");
  const bytes = Uint8Array.from(reply.match(/../g), v => parseInt(v, 16));
  if (bytes[0] > 7 || bytes[10] > 15 || bytes[11] > 15 || bytes[16] > 32) throw new Error("Invalid guest reply");
  return {result:bytes[0], left:bytes[1], revision:reply.slice(4, 20), on:Boolean(bytes[10] & 1), hasKey:Boolean(bytes[10] & 2),
    foreign:Boolean(bytes[10] & 4), noInternet:Boolean(bytes[10] & 8), radios:bytes[11],
    address:bytes[12] ? Array.from(bytes.slice(12, 16)).join(".") : "",
    name:new TextDecoder().decode(bytes.slice(17, 17 + bytes[16]))};
}

// Why it cannot be set up here, or nothing.
function guestProblem(row) {
  return row.foreign ? "The router has other settings under the names that this page uses. They stay as they are." :
    !row.radios ? "No Wi-Fi radio was found." :
    row.noInternet ? "The firewall of the router has no internet zone with the name wan." : "";
}

function guestBands(radios) {
  const names = [[1, "2.4 GHz"], [2, "5 GHz"]], list = bits => names.filter(([bit]) => bits & bit).map(([, text]) => text).join(" and ");
  return [list(radios), radios >> 2 ? list(radios >> 2) + " (radio switched off)" : ""].filter(Boolean).join(", ");
}

function renderGuest(row) {
  const card = document.createElement("article"), button = overviewButton(row.name ? "Edit" : "Set up", openGuest), problem = guestProblem(row);
  button.setAttribute("aria-label", row.name ? "Edit guest Wi-Fi" : "Set up guest Wi-Fi");
  button.disabled = row.left > 0 || Boolean(problem);
  card.append(cardTop("users", row.name && row.on ? "good" : "plain", node("h2", row.name || "No guest Wi-Fi yet")));
  if (problem) card.append(node("p", problem));
  else card.append(node("p", (row.name ? row.on ? "On" : "Off" : "Possible") + " · " + guestBands(row.radios)));
  if (row.address) card.append(node("p", "Network " + row.address.replace(/\d+$/, "0") + "/24"));
  card.append(button);
  guestList.replaceChildren(card);
}

async function loadGuest(message = "") {
  if (guestBusy || !csrf) return;
  const session = generation;
  guestBusy = true;
  try {
    const row = await askGuest(guestFrame(26));
    if (session !== generation) return;
    // Without the gate the Wi-Fi part says so.
    guestBlock.hidden = row.result === 6;
    renderGuest(row);
    if (row.left || guestWaits) wifiCountdown(row.left);
    guestWaits = row.left > 0;
    guestStatus.textContent = message || wifiResults[row.result];
  } catch {
    if (session !== generation) return;
    guestBlock.hidden = false;
    guestList.replaceChildren();
    guestStatus.textContent = "Could not read the guest settings.";
  } finally {
    if (session === generation) guestBusy = false;
  }
}

async function answerGuest(action) {
  if (guestBusy || !csrf) return;
  const session = generation;
  let message = "The answer was lost. The settings below were read again.";
  guestBusy = wifiKeep.disabled = wifiUndo.disabled = true;
  try {
    const {result} = await askGuest(guestFrame(action));
    message = wifiResults[result] || (action === 28 ? "The new settings are kept." : "The earlier settings are back.");
  } catch { /* The next read shows what really happened. */ }
  if (session !== generation) return;
  // The other parts share files with this one, so their revisions are old now.
  await loadWifi();
  await loadHome();
  await loadRadios();
  await loadDhcp();
  await loadUplink();
  if (session !== generation) return;
  guestBusy = wifiKeep.disabled = wifiUndo.disabled = false;
  await loadGuest(message);
}

// Changes elsewhere on this page touch the same files. Start from what is saved now.
async function openGuest() {
  if (guestBusy || wifiBusy || !csrf || document.querySelector("dialog")) return;
  const session = generation;
  guestBusy = true;
  let row;
  try { row = await askGuest(guestFrame(26)); } catch { /* Shown below. */ }
  if (session !== generation) return;
  guestBusy = false;
  if (!row || row.result || row.left || guestProblem(row)) return loadGuest();
  editGuest(row);
}

function editGuest(row) {
  if (document.querySelector("dialog")) return;
  const session = generation, box = document.createElement("dialog"), form = document.createElement("form");
  const name = document.createElement("input"), key = document.createElement("input"), on = document.createElement("input");
  const info = node("p", ""), apply = node("button", "Apply"), cancel = overviewButton("Cancel", () => box.close());
  const field = (text, input) => {
    const label = node("label", text);
    label.append(input);
    return label;
  };
  box.className = "customer-editor";
  box.id = "guestEditor";
  box.setAttribute("aria-label", "Guest Wi-Fi");
  info.setAttribute("role", "status");
  cancel.type = "button";
  name.value = row.name;
  name.required = true;
  name.maxLength = 32;
  key.type = "password";
  key.autocomplete = "new-password";
  key.maxLength = 63;
  key.placeholder = row.hasKey ? "Leave empty to keep the current one" : "8 to 63 characters";
  on.type = "checkbox";
  on.checked = row.on || !row.name;
  const onLabel = document.createElement("label");
  onLabel.append(on, "Guest Wi-Fi is on");
  form.append(node("h2", "Guest Wi-Fi"), field("Wi-Fi name", name), field("Password", key), onLabel,
    node("p", "Anyone with this password uses the internet without a plan. Do not give it to customers."),
    node("p", "Every Wi-Fi of the router can drop for a few seconds. " +
      "You then have two minutes to confirm, otherwise the earlier settings return."), info, apply, " ", cancel);
  box.append(form);
  box.onclose = () => { key.value = ""; box.remove(); };
  let busy = false;
  box.oncancel = event => { if (busy) event.preventDefault(); };
  form.onsubmit = async event => {
    event.preventDefault();
    if (busy) return;
    const size = new TextEncoder().encode(name.value).length;
    const problem = !name.value.trim() || size > 32 || /['\x00-\x1f\x7f]/.test(name.value) ?
        "Use 1 to 32 bytes for the name, without an apostrophe. Bengali letters take three bytes each." :
      key.value && !/^[ -&(-~]{8,63}$/.test(key.value) ? "Use 8 to 63 plain characters for the password, without an apostrophe." :
      !key.value && !row.hasKey ? "A guest Wi-Fi needs a password." : "";
    info.textContent = problem;
    if (problem) return;
    busy = apply.disabled = cancel.disabled = true;
    info.textContent = "Changing the guest Wi-Fi…";
    let message = "The answer was lost. The settings below were read again.";
    try {
      const {result} = await askGuest(guestFrame(27, {revision:row.revision, on:on.checked, name:name.value, key:key.value}));
      message = wifiResults[result];
    } catch { /* The next read shows what really happened. */ }
    if (session !== generation) return;
    box.close();
    await loadGuest(message);
  };
  document.body.append(box);
  box.showModal();
}

function closeGuest() {
  guestBusy = guestWaits = false;
  guestBlock.hidden = true;
  guestStatus.textContent = "";
  guestList.replaceChildren();
  byId("guestEditor")?.close();
}
