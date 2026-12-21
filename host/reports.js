// Decimal GB for display only. Preserve the full byte strings below the chart.
function usageGB(bytes) {
  const n = BigInt(bytes);
  const hundredths = (n + 5000000n) / 10000000n;
  if (n && !hundredths) return "<0.01 GB";
  return hundredths / 100n + "." + String(hundredths % 100n).padStart(2, "0") + " GB";
}

// Never present a partial or inconsistent walk as a complete chart.
function appendIntervals(series, result, period) {
  const summary = result.summary;
  const count = [1, 7, summary.last % 100, 12][period];
  if (!result.rows.length || count < 1 || count > 31) throw new Error("Invalid chart size");
  for (const row of result.rows) {
    const b = row.usage;
    if (row.id !== String(series.length + 1) || series.length >= count ||
        (series.length ? series.at(-1).last >= b.first : b.first !== summary.first) ||
        b.last > summary.last) throw new Error("Unexpected interval");
    series.push(b);
  }
  if (!!result.next !== (series.length < count)) throw new Error("Unexpected continuation");
  if (!result.next) {
    if (series.at(-1).last !== summary.last) throw new Error("Incomplete chart");
    for (const field of ["down", "up", "recorded", "elapsed"]) {
      const sum = series.reduce((n, b) => n + BigInt(b[field]), 0n);
      if (sum !== BigInt(summary[field])) throw new Error("Inconsistent chart");
    }
  }
}

function trafficChart(rows, period, partial, dates) {
  const figure = document.createElement("figure");
  function svg(tag, props, parent) {
    const element = document.createElementNS("http://www.w3.org/2000/svg", tag);
    for (const [key, value] of Object.entries(props)) element.setAttribute(key, value);
    parent.append(element);
    return element;
  }
  const label = partial ? "Download and upload · first " + rows.length + " intervals"
                        : "Download and upload · full period";
  const chart = svg("svg", {viewBox:"0 0 300 110", role:"img", "aria-label":label}, figure);
  const peak = rows.reduce((max, b) => b.recorded && BigInt(b.total) > max ? BigInt(b.total) : max, 1n);
  const height = n => Number(BigInt(n) * 80000n / peak) / 1000;
  const dx = 300 / rows.length;
  for (const y of [5, 25, 45, 65, 85])
    svg("line", {x1:0, x2:300, y1:y, y2:y, stroke:"var(--line)", "stroke-dasharray":"3 4"}, chart);
  rows.forEach((b, i) => {
    const x = dx * (i + .5);
    const g = svg("g", {}, chart);
    const value = b.recorded ? "↓ " + b.down + " · ↑ " + b.up + " bytes"
                             : b.elapsed ? "No recorded data" : "Not elapsed";
    svg("title", {}, g).textContent = dates(b) + " · " + value;
    if (b.recorded && b.total !== "0") {
      const width = Math.min(36, dx * .6);
      for (const [n, fill] of [[b.total,"var(--upload)"],[b.down,"var(--red)"]]) {
        const h = height(n);
        svg("rect", {x:x-width/2, width, y:85-h, height:h, rx:2, fill}, g);
      }
    } else {
      svg("text", {x,y:79}, g).textContent = b.recorded ? "0" : b.elapsed ? "?" : "–";
    }
    if (period !== 2 || i % 5 === 0)
      svg("text", {x,y:103}, g).textContent = period === 3 ? "JFMAMJJASOND"[i]
        : period === 1 ? ["Mon","Tue","Wed","Thu","Fri","Sat","Sun"][i] : b.first % 100;
  });
  figure.append(node("figcaption", label + " · ? missing · – future"));
  return figure;
}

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
    const earlier = node("button", "← Previous period");
    const later = node("button", "Next period →");
    controls.append(earlier, later);
    let offset = -1, canGoBack = false, series = [];
    function shift(delta) {
      offset += delta;
      if (when.options.length > 2) when.remove(2);
      if (offset < -1) when.add(new Option(-offset + " periods ago"));
      when.selectedIndex = offset < -1 ? 2 : offset + 1;
      loadPage();
    }
    earlier.onclick = () => shift(-1);
    later.onclick = () => shift(1);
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
        device, period:period.selectedIndex, offset, next:token};
      if (!token) series = [];
      canGoBack = false;
      for (const field of controls.children) field.disabled = true;
      back.disabled = true;
      next.hidden = true;
      next.onclick = null;
      output.textContent = "Loading…";
      try {
        const result = await post("usage", data);
        if (!output.isConnected) return;
        canGoBack = offset > -30000 && result.summary.first > [20191230,20191230,20200101,20200101][data.period];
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
        const b = result.summary;
        summary.append(node("small", "Days recorded · " + b.recorded + " / " + b.elapsed + " elapsed"));
        if (b.recorded) {
          const legend = document.createElement("div");
          legend.className = "legend";
          legend.append(node("strong", usageGB(b.total)), node("small", "↓ Download " + usageGB(b.down)),
                        node("small", "↑ Upload " + usageGB(b.up)));
          summary.append(legend);
        }
        if (data.kind === "chart") {
          appendIntervals(series, result, data.period);
          summary.append(trafficChart(series, data.period, !!result.next, dates));
          if (!data.period) summary.append(node("small", "Daily total only · hourly data unavailable"));
        }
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
        earlier.disabled = !canGoBack;
        later.disabled = offset === 0;
      }
    }
    controls.onchange = event => {
      if (event.target === period && offset < -1) when.selectedIndex = 0;
      if (when.selectedIndex < 2) {
        if (when.options.length > 2) when.remove(2);
        offset = when.selectedIndex - 1;
      }
      loadPage();
    };
    loadPage().then(() => {
      if (initial !== "0" && output.isConnected) back.focus();
    });
  }
  article.append(open, panel);
  return article;
};
