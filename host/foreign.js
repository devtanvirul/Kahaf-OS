// Packaged billing only. Another router on the customer network that gives out
// addresses, or uses the address of this one. Shown on Overview and Devices.
const foreignNotes = [];
let foreignBusy = false;

function foreignNote() {
  const note = block("foreign-warning");
  note.hidden = true;
  foreignNotes.push(note);
  return note;
}
overviewWarning.after(foreignNote());

// Every conflict of the last weeks, also those before a restart.
async function readConflicts(action = "01") {
  const {frame} = await post("conflicts", {frame:action});
  if (typeof frame !== "string" || !/^[0-9a-f]{3330}$/.test(frame)) throw new Error("Invalid conflicts");
  const count = parseInt(frame.slice(0, 2), 16), rows = [];
  if (count > 32) throw new Error("Invalid conflicts");
  for (let i = 0; i < count; i++) {
    const n = (at, size) => parseInt(frame.slice(2 * (1 + 52 * i + at), 2 * (1 + 52 * i + at + size)), 16);
    rows.push({kind:n(0, 1), via:n(1, 1), mac:[2, 3, 4, 5, 6, 7].map(at => n(at, 1).toString(16).padStart(2, "0")).join(":").toUpperCase(), address:[8, 9, 10, 11].map(at => n(at, 1)).join("."),
      first:n(12, 8), last:n(20, 8), times:n(28, 4), port:String.fromCharCode(...Array.from({length:15}, (_, k) => n(32 + k, 1)).filter(Boolean))});
  }
  return rows;
}

async function showConflicts() {
  if (confirming || !csrf) return;
  const session = generation, modal = journalDialog("Network conflicts"), list = block("folio-list"), info = node("p", "Reading…");
  info.setAttribute("role", "status");
  const paint = rows => {
    info.textContent = rows.length ? "" : "No conflict on record.";
    forget.hidden = !rows.length;
    list.replaceChildren(...rows.map(row => {
      const known = (presence || []).find(device => device.mac === row.mac), recent = Date.now() / 1000 - row.last < 600;
      const affected = (presence || []).filter(device => device.state === 1 && device.mac !== row.mac && row.port && device.port === row.port);
      const what = row.kind === 1 ? "Gives out addresses · " + row.address : row.kind === 2 ? "Announces itself as an IPv6 router" : "Uses the address of this router · " + row.address;
      return block("folio-row", block("", node("strong", known?.name || (known && known.owner !== "0" ? deviceTitle(known) : "") || row.mac), node("small", what + " · " + (row.via === 2 ? "Wi-Fi " : row.via === 1 ? "cable " : "") + row.port + " · " + row.mac),
        node("small", "First " + backupTime(row.first) + " · Last " + backupTime(row.last) + " · " + row.times + (row.times === 1 ? " time" : " times")),
        ...(affected.length ? [node("small", "On the same port now: " + affected.map(deviceTitle).slice(0, 6).join(", ") + (affected.length > 6 ? " and " + (affected.length - 6) + " more" : ""))] : [])),
        chip(recent ? "Going on" : "Over", recent ? "bad" : "good"));
    }));
  };
  const forget = overviewButton("Forget all", async () => {
    forget.disabled = true;
    try { paint(await readConflicts("02")); } catch { info.textContent = "Could not forget the list."; }
    forget.disabled = false;
  });
  const again = overviewButton("Check again", async () => { info.textContent = "Checking…"; await loadForeign(); load(); });
  forget.hidden = true;
  async function load() {
    try {
      await readPresence().catch(() => null);
      const rows = await readConflicts();
      if (session === generation && modal.open) paint(rows);
    } catch { if (modal.open) info.textContent = "Could not read the list. Try again."; }
  }
  modal.append(node("p", "Give an access point a name under Devices, Name, so that you recognise it here."), info, list,
    node("p", "To stop it: open the page of that access point and turn off its DHCP server, or put the cable into its LAN socket instead of WAN. Then turn the Wi-Fi of an affected phone off and on."),
    block("actions", again, forget, overviewButton("Close", () => modal.close())));
  modal.showModal();
  load();
}

async function readForeign() {
  const {frame} = await post("foreign", {frame:"01"});
  if (typeof frame !== "string" || !/^0[0-3]0[0-8][0-9a-f]{496}$/.test(frame)) throw new Error("Invalid network state");
  const rows = [];
  for (let i = 0; i < Number(frame[3]); i++) {
    const row = frame.slice(4 + 62 * i, 66 + 62 * i), byte = at => parseInt(row.slice(2 * at, 2 * at + 2), 16);
    if (byte(0) < 1 || byte(0) > 3 || byte(1) > 2) throw new Error("Invalid network state");
    rows.push({kind:byte(0), via:byte(1), mac:row.slice(4, 16).toUpperCase().match(/../g).join(":"), address:[8, 9, 10, 11].map(byte).join("."),
      age:parseInt(row.slice(24, 32), 16), port:String.fromCharCode(...row.slice(32).match(/../g).map(v => parseInt(v, 16)).filter(Boolean))});
  }
  return {mode:Number(frame[1]), rows};
}

const foreignAge = age => age < 120 ? "now" : age < 7200 ? Math.floor(age / 60) + " minutes ago" : Math.floor(age / 3600) + " hours ago";

function foreignText({kind, via, mac, address, age, port}) {
  const what = kind === 1 ? "Router " + address + " gives out addresses of its own" :
    kind === 2 ? "A device announces itself as an IPv6 router" : "A device uses this router's address " + address;
  return what + " · " + (via === 2 ? "Wi-Fi " : via === 1 ? "cable " : "") + port + " · MAC " + mac + " · " + foreignAge(age);
}

function renderForeign({mode, rows}) {
  for (const note of foreignNotes) {
    note.hidden = !rows.length && mode !== 3;
    if (note.hidden) { note.replaceChildren(); continue; }
    const list = document.createElement("ul"), server = rows.some(row => row.kind === 1), names = [], open = note.querySelector("details")?.open;
    for (const row of rows) {
      const known = (presence || []).find(device => device.mac === row.mac);
      const name = known ? deviceTitle(known) : "";
      const item = node("li", (name ? name + " · " : "") + foreignText(row));
      if (known && known.owner !== "0") item.append(" ", overviewButton("Open "+customerId(known.owner),()=>showCustomer(known.owner)));
      names.push(name || row.mac);
      list.append(item);
    }
    // One line that says it all. What to do about it opens on a tap.
    const fold = document.createElement("details"), head = document.createElement("summary"), mark = node("i", ""), more = block("foreign-more");
    mark.append(icon("alert"));
    head.append(mark, block("", node("strong", rows.length ? "Another router on the network" : "Protection against other routers is not working"),
      node("small", rows.length ? (mode === 1 ? "Blocked" : "Not blocked") + " · " + foreignAge(Math.min(...rows.map(row => row.age))) + " · " + [...new Set(names)].join(", ") : "Tap for what to do")), icon("right"));
    if (rows.length) {
      const acts = block("actions", overviewButton("Check conflicts again",loadForeign), overviewButton("History",showConflicts));
      // Two routers that give out addresses are solved beside this router's own addresses.
      if (server && !note.closest("#wifi")) acts.append(overviewButton("Address settings", () => goTo("Network", () => byId("dhcpStatus"))));
      more.append(list, acts, node("p","These are last detections. An older event does not prove a conflict is still active."));
    }
    more.append(node("p", mode === 1 ? "This router blocks it. Devices on its own Wi-Fi and on other sockets are safe. " +
        "A device that still has a wrong address gets the right one when its Wi-Fi is turned off and on." :
      mode === 2 ? "It is not blocked, because this router does not give out the addresses here itself, or the network shares its sockets with another one." :
      "The rules could not be installed. The router tries again by itself. If this stays, restart the router."));
    if (server) more.append(node("p", "Devices that are connected to that other router itself can get a wrong address and no internet while it does this. " +
      "Some access points, for example of TP-Link, do it only while they hear no answer from this router, and stop by themselves. " +
      "If it keeps coming back, turn off the DHCP server of that router. A router that needs its own DHCP server belongs with its WAN socket on this cable."));
    fold.open = Boolean(open);
    fold.append(head, more);
    note.replaceChildren(fold);
  }
}

// From a task of the Overview: to the note, and open.
function showForeign() {
  const note = foreignNotes[0], fold = note.querySelector("details");
  if (fold) fold.open = true;
  note.scrollIntoView({block:"center"});
}

async function loadForeign() {
  if (foreignBusy || !csrf) return;
  const session = generation;
  foreignBusy = true;
  try {
    const state = await readForeign();
    if (session === generation) renderForeign(state);
  } catch { /* The last known state stays. The page itself reports a lost connection. */ }
  finally { if (session === generation) foreignBusy = false; }
}

function closeForeign() {
  foreignBusy = false;
  for (const note of foreignNotes) {
    note.hidden = true;
    note.replaceChildren();
  }
}
