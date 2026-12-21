// Appended only by isolated report builds. Share the directory's
// post(), session lifetime and cleanup. Keep only one report open.
const directoryCard = card;
card = function reportCard(customer) {
  const article = directoryCard(customer, (entry, address) => {
    const link = node("button", "");
    link.className = "device-link";
    link.append(address, node("span", "View usage →"));
    link.onclick = () => display(entry.id);
    return link;
  });
  const open = node("button", "Data usage");
  const panel = document.createElement("section");
  panel.className = "usage";
  open.setAttribute("aria-expanded", "false");
  open.onclick = () => display("0");
  function display(initial) {
    const closing = initial === "0" && panel.hasChildNodes();
    for (const other of cards.querySelectorAll(".usage")) {
      other.previousElementSibling.setAttribute("aria-expanded", "false");
      other.replaceChildren();
    }
    if (closing) return;
    open.setAttribute("aria-expanded", "true");
    const controls = document.createElement("div");
    const output = document.createElement("div");
    output.setAttribute("aria-live", "polite");
    function select(label, choices) {
      const field = document.createElement("select");
      field.setAttribute("aria-label", label);
      choices.forEach(text => field.add(new Option(text)));
      controls.append(field);
      return field;
    }
    const period = select("Period", ["Daily", "Weekly", "Monthly", "Yearly"]);
    const when = select("Range", ["Previous", "Current"]);
    const view = select("Breakdown", ["Devices", "Timeline"]);
    const back = node("button", "← All devices");
    let device = initial;
    view.hidden = initial !== "0";
    back.hidden = !view.hidden;
    // The directory endpoint is an ordered successor query. Never assign
    // the next active MAC to a historical ID, even above 2^53.
    async function binding(id) {
      const entry = await post("devices", {owner:customer.id, after:String(BigInt(id) - 1n)});
      return entry?.id === id ? "Current MAC · " + entry.mac.match(/../g).join(":")
                              : "History · no current MAC";
    }
    back.onclick = () => {
      device = "0";
      view.hidden = false;
      back.hidden = true;
      view.selectedIndex = 0;
      loadPage().then(() => view.focus());
    };
    const next = node("button", "Next page");
    next.hidden = true;
    panel.append(controls, back, output, next);
    const date = n => String(n).replace(/(....)(..)(..)/, "$3/$2/$1");
    const dates = b => b.first === b.last ? date(b.first) : date(b.first) + " – " + date(b.last);
    function show(label, b) {
      const box = document.createElement("div");
      const status = ["No records", "In progress", "Pending", "Overdue", "Incomplete"]
        .filter((_, i) => b.flags & (1 << i));
      box.append(node("b", label));
      if (b.recorded) {
        box.append(node("div", b.total + " bytes"),
                   node("div", "↓ " + b.down + " · ↑ " + b.up));
      } else box.append(node("div", b.elapsed ? "No recorded data" : "Not elapsed"));
      if (status.length) box.append(node("span", status.join(" · ")));
      output.append(box);
      return box;
    }
    async function loadPage(token = "") {
      const scoped = device !== "0";
      const data = {kind:(scoped || view.selectedIndex) ? "chart" : "devices", owner:customer.id,
        device, period:period.selectedIndex, offset:when.selectedIndex - 1, next:token};
      for (const field of controls.children) field.disabled = true;
      back.disabled = true;
      next.hidden = true;
      next.onclick = null;
      output.textContent = "Loading…";
      try {
        const result = await post("usage", data);
        if (!output.isConnected) return;
        const ids = scoped ? [device] : data.kind === "devices" ? result.rows.map(r => r.id) : [];
        const labels = new Map();
        for (const id of ids) {
          labels.set(id, await binding(id));
          if (!output.isConnected) return;
        }
        output.replaceChildren();
        const title = scoped ? "Device #" + device : "Account";
        const summary = show(title + " · " + dates(result.summary), result.summary);
        if (scoped) summary.append(node("small", labels.get(device)));
        for (const row of result.rows) {
          if (data.kind === "chart") {
            show(dates(row.usage), row.usage);
            continue;
          }
          const box = show("Device #" + row.id, row.usage);
          const details = node("button", "View timeline →");
          details.setAttribute("aria-label", "View timeline for device #" + row.id);
          details.onclick = () => {
            // Keep the exact decimal string even above Number.MAX_SAFE_INTEGER.
            device = row.id;
            view.hidden = true;
            back.hidden = false;
            loadPage().then(() => back.focus());
          };
          box.append(node("small", labels.get(row.id)), details);
        }
        if (!result.rows.length && data.kind === "devices")
          output.append(node("p", "No device history for this account."));
        if (result.next) {
          next.onclick = () => loadPage(result.next);
          next.hidden = false;
        }
      } catch (error) {
        output.textContent = scoped && error.status === 404 && !token
          ? "No usage history available for device #" + device + "."
          : "Report unavailable. Reopen to refresh.";
      } finally {
        back.disabled = false;
        for (const field of controls.children) field.disabled = false;
      }
    }
    controls.onchange = () => loadPage();
    loadPage().then(() => {
      if (initial !== "0" && output.isConnected) back.focus();
    });
  }
  article.append(open, panel);
  return article;
};
