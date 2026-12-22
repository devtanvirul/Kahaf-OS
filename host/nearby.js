// Packaged billing only. Devices that the router sees on the customer network
// now. Names come from the devices, so they are shown as plain text only.
const nearby = document.createElement("section");
nearby.id = "nearby";
nearby.hidden = true;
nearby.setAttribute("aria-labelledby", "nearbyTitle");
const nearbyList = document.createElement("div"), nearbyStatus = node("p", "");
const nearbyShow = document.createElement("select");
const nearbyRefresh = overviewButton("Refresh", () => loadNearby());
let nearbyRows = [], nearbyBusy = false;

{
  const heading = node("h1", "Devices"), bar = document.createElement("div"), label = node("label", "Show ");
  heading.id = "nearbyTitle";
  bar.className = "overview-bar";
  nearbyList.className = "nearby-list";
  nearbyStatus.setAttribute("role", "status");
  for (const [value, text] of [["", "All devices"], ["new", "Not registered"], ["known", "Registered"]])
    nearbyShow.append(new Option(text, value));
  nearbyShow.onchange = () => renderNearby();
  label.append(nearbyShow);
  bar.append(label, nearbyRefresh);
  nearby.append(node("small", "CUSTOMER NETWORK · NOW"), heading, bar, nearbyStatus, nearbyList,
    node("p", "Online means that the router reached the device within about the last minute. Names come from the devices " +
      "and can be wrong. Devices behind another router do not appear. No history is kept."));
  overview.after(nearby);
  addView("Devices", nearby, () => loadNearby());
}

// Pages of four rows, continued after the last MAC.
async function readNearby() {
  const rows = [];
  for (let after = "000000000000", page = 0; page < 130; page++) {
    const {frame} = await post("nearby", {frame:after});
    if (typeof frame !== "string" || !/^[0-9a-f]{412}$/.test(frame)) throw new Error("Invalid devices");
    const count = parseInt(frame.slice(2, 4), 16);
    if (frame.slice(0, 2) !== "01") return null;
    if (count > 4) throw new Error("Invalid devices");
    for (let i = 0; i < count; i++) {
      const row = frame.slice(4 + 102 * i, 106 + 102 * i), mac = row.slice(0, 12), state = parseInt(row.slice(12, 14), 16);
      const bytes = row.slice(14, 22).match(/../g).map(v => parseInt(v, 16));
      const name = row.slice(38).match(/../g).map(v => parseInt(v, 16)).filter(Boolean);
      if (mac <= after || state < 1 || state > 3) throw new Error("Invalid devices");
      rows.push({mac:mac.toUpperCase().match(/../g).join(":"), state, address:bytes.some(Boolean) ? bytes.join(".") : "",
        owner:BigInt("0x" + row.slice(22, 38)).toString(), name:String.fromCharCode(...name),
        changing:Boolean(parseInt(mac.slice(0, 2), 16) & 2)});
      after = mac;
    }
    if (count < 4) break;
  }
  return rows.sort((a, b) => a.state - b.state || (a.mac < b.mac ? -1 : 1));
}

function renderNearby() {
  const wanted = nearbyShow.value;
  nearbyList.replaceChildren(...nearbyRows.filter(row => !wanted || (row.owner === "0") === (wanted === "new")).map(row => {
    const card = document.createElement("article"), state = ["", "Online", "Seen recently", "Address reserved, not seen now"];
    card.append(node("h2", row.name || "Unnamed device"), node("code", row.mac),
      node("p", state[row.state] + (row.address ? " · " + row.address : "")));
    if (row.owner !== "0") {
      const open = overviewButton(customerId(row.owner), () => {
        showView(byId("directory"));
        find.value = customerId(row.owner);
        changeFilters();
        find.focus();
      });
      open.setAttribute("aria-label", "Show customer " + customerId(row.owner));
      card.append(open);
    } else {
      card.append(node("p", "Not registered. Use Add device on the customer to register it."));
      if (row.changing) card.append(node("p", "This is a private address and may change. Turn off the private or random " +
        "MAC address for this Wi-Fi on the device first."));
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
    const rows = await readNearby();
    if (session !== generation) return;
    nearbyRows = rows || [];
    const strangers = nearbyRows.filter(row => row.owner === "0").length;
    nearbyStatus.textContent = !rows ? "The customer network is not configured or not available." :
      nearbyRows.length + (nearbyRows.length === 1 ? " device" : " devices") + ", " + strangers + " not registered.";
    renderNearby();
  } catch {
    if (session === generation) nearbyStatus.textContent = "Could not read the devices." +
      (nearbyRows.length ? " The list below is from the last check." : "");
  } finally {
    if (session === generation) nearbyBusy = nearbyRefresh.ariaDisabled = false;
  }
}

function closeNearby() {
  nearbyRows = [];
  nearbyBusy = nearbyRefresh.ariaDisabled = false;
  nearbyShow.value = nearbyStatus.textContent = "";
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
  input.parentElement.before(label);
}
