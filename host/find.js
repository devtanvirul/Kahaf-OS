// Packaged billing only. The router searches in all accounts and names the
// matches. Then only their cards are read, not every customer in between.
const findStates = {"":0, Blocked:1, Expired:2, Free:3, Active:4, Grace:5, "Needs attention":6};
const findBytes = 119;
let findTimer, findNext = "0", findVersion = -1;

function findLater() {
  clearTimeout(findTimer);
  findTimer = setTimeout(() => { if (!scan.hidden) findCustomers(); }, 400);
}

async function findCustomers() {
  if (!csrf) return;
  // Another read is running. Wait for it.
  if (more.disabled) return findLater();
  const bytes = new TextEncoder().encode(find.value.trim().normalize().toLowerCase());
  if (bytes.length > findBytes) return loadCustomers(true);
  const session = generation, version = filterVersion;
  if (findVersion !== version) {
    findVersion = version;
    findNext = "0";
    hits.clear();
  }
  scanning = more.disabled = true;
  filterCards();
  try {
    const hex = (value, size) => BigInt(value).toString(16).padStart(size, "0");
    const {frame} = await post("find", {frame:hex(findNext, 16) + hex(findStates[accountState.value], 2) +
      Array.from(bytes, byte => hex(byte, 2)).join("")});
    const count = /^[0-9a-f]{2}0[01][0-9a-f]{400}$/.test(frame) ? parseInt(frame.slice(0, 2), 16) : 99;
    if (count > 25) throw new Error("Invalid search result");
    for (let i = 0; i < count && filterVersion === version; i++) {
      const id = BigInt("0x" + frame.slice(4 + 16 * i, 20 + 16 * i)).toString();
      if (!records.some(item => item.row.id === id)) {
        // The directory answers with the next existing record, so compare the ID.
        const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
        if (row?.id === id && !records.some(item => item.row.id === id)) placeCard(row);
      }
      hits.add(id);
      findNext = id;
      filterCards();
    }
    if (filterVersion === version && frame.slice(2, 4) === "00") found = version;
  } catch (e) { message.textContent = e.message; }
  finally {
    if (session === generation) {
      more.disabled = scanning = false;
      filterCards();
    }
  }
}

scan.onclick = findCustomers;

// One question of the router: up to 25 matching customer numbers after the given one.
async function findIds(text, state) {
  const hex = (value, size) => BigInt(value).toString(16).padStart(size, "0");
  const {frame} = await post("find", {frame:hex(0, 16) + hex(state, 2) +
    Array.from(new TextEncoder().encode(text), byte => hex(byte, 2)).join("")});
  const count = /^[0-9a-f]{2}0[01][0-9a-f]{400}$/.test(frame) ? parseInt(frame.slice(0, 2), 16) : 99;
  if (count > 25) throw new Error("Invalid search result");
  return {ids:Array.from({length:count}, (_, i) => BigInt("0x" + frame.slice(4 + 16 * i, 20 + 16 * i)).toString()),
    rest:frame.slice(2, 4) !== "00"};
}

// Choose one customer in a dialog. Nothing is saved here. due lists the
// customers in grace and expired ones until something is typed.
function pickCustomer(title, {note = "", due = false, chosen, extra} = {}) {
  if (confirming || !csrf) return;
  discardPayment();
  const current = editing, modal = document.createElement("dialog"), shown = 8;
  editor = modal;
  modal.className = "customer-editor customer-picker";
  modal.setAttribute("aria-label", title);
  const label = node("label", "Customer"), input = document.createElement("input");
  input.type = "search";
  input.maxLength = 60;
  input.autocomplete = "off";
  input.placeholder = "Name, KH number, phone or MAC";
  label.append(input);
  const status = node("p", ""), list = block("picker-list"), close = node("button", "Close");
  status.setAttribute("role", "status");
  let serial = 0, wait;
  async function look() {
    const attempt = ++serial, text = input.value.trim().normalize().toLowerCase();
    const live = () => attempt === serial && current === editing;
    if (new TextEncoder().encode(text).length > findBytes) {
      list.replaceChildren();
      status.textContent = "This is too long. Type a part of it.";
      return;
    }
    status.textContent = "Searching…";
    try {
      const {ids, rest} = await findIds(text, due && !text ? findStates["Needs attention"] : 0), rows = [];
      for (const id of ids.slice(0, shown)) {
        if (!live()) return;
        const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
        if (row?.id === id) rows.push(row);
      }
      if (!live()) return;
      list.replaceChildren(...rows.map(row => {
        const pick = node("button", "");
        pick.type = "button";
        pick.append(node("strong", row.name || "Unnamed customer"), chip(row.state, stateColors[row.state] || "plain"),
          node("small", [customerId(row.id), row.phone, row.fee === "0" ? "Free" : taka(row.fee) + " / month"].filter(Boolean).join(" · ")));
        pick.onclick = () => {
          if (current !== editing) return;
          closeEditor();
          chosen(row);
        };
        return pick;
      }));
      status.textContent = !rows.length ? (due && !text ? "No bill is due. Type to find a customer." : "No matching customers.") :
        (due && !text ? "Due now. Type to find another customer." : rows.length + (rows.length === 1 ? " customer" : " customers")) +
        (rest || ids.length > shown ? " Only the first " + rows.length + " are shown." : "");
    } catch (error) {
      if (!live()) return;
      list.replaceChildren();
      status.textContent = "Could not search. " + error.message;
    }
  }
  input.oninput = () => {
    serial++;
    clearTimeout(wait);
    wait = setTimeout(() => { if (current === editing) look(); }, 300);
  };
  close.onclick = closeEditor;
  modal.oncancel = event => { event.preventDefault(); closeEditor(); };
  modal.append(node("h2", title));
  if (note) modal.append(node("p", note));
  modal.append(label, status, list);
  if (extra) modal.append(extra);
  modal.append(close);
  document.body.append(modal);
  modal.showModal();
  input.focus();
  look();
}

function payCustomer(row) {
  if (!records.some(item => item.row.id === row.id)) placeCard(row);
  showCustomer(row.id);
  records.find(item => item.row.id === row.id).el.querySelector(".pay, .billing button").click();
}
