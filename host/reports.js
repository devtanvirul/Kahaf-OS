// Appended only by the loopback reports harness. Share the directory's
// post(), session lifetime and cleanup. Keep only one report open.
const directoryCard = card;
card = function reportCard(customer) {
  const article = directoryCard(customer);
  const open = node("button", "Data usage");
  const panel = document.createElement("section");
  panel.className = "usage";
  open.setAttribute("aria-expanded", "false");
  open.onclick = () => {
    const closing = panel.hasChildNodes();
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
    const next = node("button", "Next page");
    next.hidden = true;
    panel.append(controls, output, next);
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
    }
    async function loadPage(token = "") {
      const data = {kind:view.selectedIndex ? "chart" : "devices", owner:customer.id,
        device:"0", period:period.selectedIndex, offset:when.selectedIndex - 1, next:token};
      for (const field of controls.children) field.disabled = true;
      next.hidden = true;
      next.onclick = null;
      output.textContent = "Loading…";
      try {
        const result = await post("usage", data);
        if (!output.isConnected) return;
        output.replaceChildren();
        show("Account · " + dates(result.summary), result.summary);
        for (const row of result.rows)
          show(data.kind === "devices" ? "Device #" + row.id : dates(row.usage), row.usage);
        if (result.next) {
          next.onclick = () => loadPage(result.next);
          next.hidden = false;
        }
      } catch {
        output.textContent = "Report unavailable. Reopen to refresh.";
      } finally {
        for (const field of controls.children) field.disabled = false;
      }
    }
    controls.onchange = () => loadPage();
    loadPage();
  };
  article.append(open, panel);
  return article;
};
