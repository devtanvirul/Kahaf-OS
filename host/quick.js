// Packaged billing only. Quick find: one field for pages, customers and
// devices, with Ctrl+K or Cmd+K. The router searches in all customers.
const finderButton = iconButton("search", "Quick find", () => openFinder());
finderButton.className = "finder";
finderButton.append(node("kbd", /Mac|iP/.test(navigator.platform) ? "⌘ K" : "Ctrl K"));
finderButton.setAttribute("aria-label", "Quick find");
finderButton.hidden = true;
exit.before(finderButton);
document.addEventListener("DOMContentLoaded", () => { byId("theme")?.before(finderButton); });
{
  const shell = showShell;
  showShell = open => { shell(open); finderButton.hidden = !open; };
}

function finderPages() {
  const pages = views.map(({name, tabs}) => ({name, about:"Page", look:"right", run:() => tabs[0].click()}));
  const more = [["Add customer", "Action", "plus", () => { showView(directory); addCustomer.click(); }], ["Collect bill", "Action", "wallet", () => pickCustomer("Collect bill", {due:true, chosen:payCustomer})],
    ["Backups", "Backup and restore", "db", () => backupButton.click()], ["Edit portal text", "Billing portal", "phone", () => portalButton.click()],
    ["Monitoring settings", "System", "pulse", () => openMonitor()], ["Unassigned devices", "Devices", "devices", () => openDevices("new")],
    ["Expired customers", "Customers", "users", () => showState("Expired")], ["Customers in grace", "Customers", "users", () => showState("Grace")]];
  return [...pages, ...more.map(([name, about, look, run]) => ({name, about, look, run}))];
}

function openFinder() {
  if (!csrf || document.querySelector("dialog") || confirming) return;
  openMenu(false);
  const session = generation, box = document.createElement("dialog"), input = document.createElement("input"), list = block("finder-list"), status = node("p", "");
  const back = document.activeElement;
  let serial = 0, wait, rows = null;
  box.className = "customer-editor finder-box";
  box.id = "finder";
  box.setAttribute("aria-label", "Quick find");
  Object.assign(input, {type:"search", autocomplete:"off", maxLength:60, spellcheck:false, placeholder:"Page, customer, phone or MAC"});
  input.setAttribute("aria-label", "Quick find");
  status.setAttribute("role", "status");
  const hit = ({name, about, look, run}) => {
    const el = overviewButton("", () => { box.close(); run(); }), text = node("span", name);
    el.className = "hit";
    text.append(node("small", about));
    el.append(icon(look), text, icon("right"));
    return el;
  };
  const group = (title, hits) => hits.length ? [node("h3", title), ...hits.map(hit)] : [];
  const look = async () => {
    const attempt = ++serial, text = plain(input.value).trim().normalize().toLowerCase(), compact = text.replace(/[:.\s-]/g, "");
    const live = () => attempt === serial && session === generation && box.isConnected;
    const pages = finderPages().filter(one => (one.name + " " + one.about).toLowerCase().includes(text)).slice(0, text ? 6 : 20);
    if (!text) {
      list.replaceChildren(...group("Pages and actions", pages));
      status.textContent = "";
      return;
    }
    list.replaceChildren(...group("Pages and actions", pages));
    status.textContent = "Searching…";
    try {
      const {ids, rest} = new TextEncoder().encode(text).length > findBytes ? {ids:[], rest:false} : await findIds(text, 0), people = [];
      for (const id of ids.slice(0, 8)) {
        if (!live()) return;
        const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
        if (row?.id === id) people.push({name:row.name || "Unnamed customer", about:[customerId(id), row.phone, row.state].filter(Boolean).join(" · "), look:"users", run:() => showCustomer(id)});
      }
      if (!live()) return;
      rows ||= await readPresence().catch(() => null) || [];
      if (!nearbyNames.size && liveNames.size) nearbyNames = liveNames;
      if (!live()) return;
      const mac = /^[0-9a-f]{2,12}$/.test(compact) ? compact : "";
      const devices = rows.filter(row => row.name.toLowerCase().includes(text) || (row.address && row.address.includes(text)) ||
        (mac && row.mac.replaceAll(":", "").toLowerCase().includes(mac))).slice(0, 8).map(row => ({name:row.name || row.mac,
        about:[row.name ? row.mac : "", row.address, row.owner === "0" ? "Unassigned" : deviceTitle(row)].filter(Boolean).join(" · "), look:row.via === 2 ? "wifi" : "devices",
        run:() => { openDevices(""); nearbyFind.value = row.mac; }}));
      list.replaceChildren(...group("Customers", people), ...group("Devices", devices), ...group("Pages and actions", pages));
      const count = people.length + devices.length + pages.length;
      status.textContent = !count ? "Nothing found. Try a shorter text." : ids.length > 8 || rest ? "Only the first customers are shown. Type more to narrow it down." : "";
    } catch { if (live()) status.textContent = "Could not search now."; }
  };
  input.oninput = () => { clearTimeout(wait); serial++; wait = setTimeout(look, input.value.trim() ? 220 : 0); };
  box.onkeydown = event => {
    const hits = [...list.querySelectorAll(".hit")], at = hits.indexOf(document.activeElement);
    if (event.key === "Enter" && at < 0 && !event.isComposing) {
      event.preventDefault();
      hits[0]?.click();
    } else if (event.key === "Escape") {
      // A search field would first only empty itself.
      event.preventDefault();
      box.close();
    } else if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      event.preventDefault();
      (hits[at + (event.key === "ArrowDown" ? 1 : -1)] || (event.key === "ArrowDown" ? hits[at] : input) || input).focus();
    }
  };
  box.onclose = () => { clearTimeout(wait); serial++; box.remove(); back?.isConnected && back.focus?.(); };
  box.onclick = event => { if (event.target === box) box.close(); };
  const close = iconButton("close", "", () => box.close());
  close.setAttribute("aria-label", "Close");
  box.append(block("finder-field", input, close), status, list);
  document.body.append(box);
  box.showModal();
  input.focus();
  look();
}

document.addEventListener("keydown", event => {
  if ((event.ctrlKey || event.metaKey) && !event.altKey && !event.shiftKey && event.key.toLowerCase() === "k" && csrf) {
    event.preventDefault();
    if (byId("finder")) byId("finder").close();
    else openFinder();
  }
});
{
  const close = closeLive;
  closeLive = () => { close(); byId("finder")?.close(); };
}
