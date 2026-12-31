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

function foreignText({kind, via, mac, address, age, port}) {
  const what = kind === 1 ? "Router " + address + " gives out addresses of its own" :
    kind === 2 ? "A device announces itself as an IPv6 router" : "A device uses this router's address " + address;
  return what + " · " + (via === 2 ? "Wi-Fi " : via === 1 ? "cable " : "") + port + " · MAC " + mac + " · " +
    (age < 120 ? "now" : age < 7200 ? Math.floor(age / 60) + " minutes ago" : Math.floor(age / 3600) + " hours ago");
}

function renderForeign({mode, rows}) {
  for (const note of foreignNotes) {
    note.hidden = !rows.length && mode !== 3;
    if (note.hidden) { note.replaceChildren(); continue; }
    const list = document.createElement("ul"), server = rows.some(row => row.kind === 1);
    for (const row of rows) {
      const known = (presence || []).find(device => device.mac === row.mac);
      const name = known ? deviceTitle(known) : "";
      const item = node("li", (name ? name + " · " : "") + foreignText(row));
      if (known && known.owner !== "0") item.append(" ", overviewButton("Open "+customerId(known.owner),()=>showCustomer(known.owner)));
      list.append(item);
    }
    note.replaceChildren(node("strong", rows.length ? "Another router disturbs the customer network" : "Protection against other routers is not working"));
    if (rows.length) note.append(list, node("small","These are last detections. An older event does not prove a conflict is still active."), overviewButton("Check conflicts again",loadForeign));
    note.append(node("p", mode === 1 ? "This router blocks it. Devices on its own Wi-Fi and on other sockets are safe. " +
        "A device that still has a wrong address gets the right one when its Wi-Fi is turned off and on." :
      mode === 2 ? "It is not blocked, because this router does not give out the addresses here itself, or the network shares its sockets with another one." :
      "The rules could not be installed. The router tries again by itself. If this stays, restart the router."));
    if (server) note.append(node("p", "Devices that are connected to that other router itself can get a wrong address and no internet while it does this. " +
      "Some access points, for example of TP-Link, do it only while they hear no answer from this router, and stop by themselves. " +
      "If it keeps coming back, turn off the DHCP server of that router. A router that needs its own DHCP server belongs with its WAN socket on this cable."));
  }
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
