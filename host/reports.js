// Decimal GB or TB for display only. Preserve the full byte strings below the chart.
function usageGB(bytes) {
  const n = BigInt(bytes);
  const part = n < 999995000000n ? 10000000n : 10000000000n, hundredths = (n + part / 2n) / part;
  if (n && !hundredths) return "<0.01 GB";
  return hundredths / 100n + "." + String(hundredths % 100n).padStart(2, "0") + (part === 10000000n ? " GB" : " TB");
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
    svg("title", {}, g).textContent = (b.label || dates(b)) + " · " + value;
    if (b.recorded && b.total !== "0") {
      const width = Math.min(36, dx * .6);
      for (const [n, fill] of [[b.total,"var(--upload)"],[b.down,"var(--accent)"]]) {
        const h = height(n);
        svg("rect", {x:x-width/2, width, y:85-h, height:h, rx:2, fill}, g);
      }
    } else {
      svg("text", {x,y:79}, g).textContent = b.recorded ? "0" : b.elapsed ? "?" : "–";
    }
    if (period !== 2 || i % 5 === 0)
      svg("text", {x,y:103}, g).textContent = period === 3 ? "JFMAMJJASOND"[i]
        : period === 4 ? b.short : period === 1 ? ["Mon","Tue","Wed","Thu","Fri","Sat","Sun"][i] : b.first % 100;
  });
  figure.append(node("figcaption", label + " · ? missing · – future"));
  return figure;
}

// Appended only by isolated report builds. Share the directory's
// post(), session lifetime and cleanup. Keep only one report open.
const directoryCard = card;
card = function reportCard(customer) {
  const {open, panel, display} = usageReport(customer);
  const article = directoryCard(customer, (entry, address) => {
    const link = node("button", "");
    link.className = "device-link";
    link.append(address, node("span", "View usage →"));
    link.onclick = () => display(entry.id);
    return link;
  });
  article.append(open, panel, billingHistory(customer.id));
  return article;
};

function usageReport(customer) {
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
        const amounts = document.createElement("div");
        amounts.className = "legend";
        amounts.append(node("strong", usageGB(b.total)), node("small", "↓ Download " + usageGB(b.down)),
                       node("small", "↑ Upload " + usageGB(b.up)));
        box.append(amounts, node("small", b.total + " bytes · ↓ " + b.down + " · ↑ " + b.up));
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
        if (data.kind === "chart") {
          appendIntervals(series, result, data.period);
          const hourly = !data.period && !scoped && typeof usageHours === "function" ? await usageHours(customer.id, -offset, b) : null;
          if (!output.isConnected) return;
          summary.append(hourly || trafficChart(series, data.period, !!result.next, dates));
          if (!data.period && !hourly) summary.append(node("small", "Daily total only · hourly data unavailable"));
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
          if (typeof trafficChoice==="function") box.append(trafficChoice(row.id,customer.id));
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
  return {open, panel, display};
}

// Each click fetches just one immutable ledger revision. Never sum the
// original and its correction, or treat a reversal as another payment.
function billingHistory(owner) {
  const area = document.createElement("section");
  area.className = "billing";
  const toggle = node("button", "Billing history");
  const output = document.createElement("div");
  output.setAttribute("aria-live", "polite");
  toggle.setAttribute("aria-expanded", "false");
  const date = n => n.replace(/(....)(..)(..)/, "$3/$2/$1");
  let version = 0, paying = false;
  async function read(before) {
    const current = ++version;
    output.textContent = "Loading…";
    try {
      const entry = await post("billing", {owner, before});
      if (!area.isConnected || current !== version) return;
      const types = ["Opening plan", "Payment", "Correction", "Reversal", "Access policy / plan", "Receipt deleted"];
      const rev = entry.revision;
      const heading = node("strong", types[entry.op] + " · #" + rev);
      heading.tabIndex = -1;
      output.replaceChildren(heading);
      if (entry.day !== "0") output.append(node("div", date(entry.day)));
      if (entry.op === "2" || entry.op === "3") {
        output.append(node("div", (entry.op === "2" ? "Replaces" : "Reverses") +
          " #" + (BigInt(rev)-1n)));
      }
      if (entry.op === "1" || entry.op === "2")
        output.append(node("div", taka(entry.amount) + " · Months added " + entry.months));
      const extra = node("div", "");
      extra.hidden = true;
      output.append(extra);
      if ((entry.op === "1" || entry.op === "2") && typeof overdueOf === "function") overdueOf(owner, entry).then(part => {
        if (!part) return;
        extra.textContent = "Overdue days " + taka(part);
        extra.hidden = false;
      }, () => {});
      if (entry.op === "5") output.append(node("div", "The payment details were deleted. The balance and dates did not change."));
      output.append(node("div", "Credit " + taka(entry.credit) + " · Monthly fee " + taka(entry.fee)),
                    node("div", "Paid through " + date(entry.end)));
      if (rev !== "0") {
        const older = node("button", "Older entry");
        older.onclick = () => read(rev);
        output.append(older);
      }
      if (before !== "0") {
        const latest = node("button", "Latest entry");
        latest.onclick = () => read("0");
        output.append(latest);
      }
      // The packaged panel reviews each payment before it is saved.
      if (before === "0" && entry.fee !== "0" && (typeof packaged === "undefined" || !packaged)) output.append(paymentPreview(owner, rev));
      if (before === "0" && entry.fee !== "0" && typeof paymentActions === "function")
        output.append(paymentActions(owner, entry));
      const amount = paying && output.querySelector(".quote [aria-label=Amount]");
      if (amount) {
        amount.focus({preventScroll:true});
        amount.closest(".quote").scrollIntoView({block:"center"});
      } else {
        if (paying) output.append(node("p", "This plan is free, so there is nothing to collect."));
        heading.focus();
      }
      paying = false;
    } catch {
      if (current === version) output.textContent = "Billing history unavailable. Reopen to retry.";
    }
  }
  toggle.onclick = () => {
    const closing = toggle.getAttribute("aria-expanded") === "true";
    toggle.setAttribute("aria-expanded", String(!closing));
    version++;
    paying = false;
    output.replaceChildren();
    if (!closing) read("0");
  };
  // Straight to the payment form below the latest entry.
  area.pay = () => {
    toggle.setAttribute("aria-expanded", "true");
    paying = true;
    read("0");
  };
  area.append(toggle, output);
  return area;
}

function paymentPreview(owner, revision) {
  const box = document.createElement("div");
  box.className = "quote";
  const value = document.createElement("input");
  value.inputMode = "numeric";
  value.maxLength = 19;
  value.setAttribute("aria-label", "Value to preview");
  value.placeholder = "Enter a positive whole number";
  const unit = document.createElement("select");
  unit.setAttribute("aria-label", "Calculate from");
  unit.add(new Option("Amount (৳)", "amount"));
  unit.add(new Option("Months", "months"));
  const basis = document.createElement("select");
  basis.setAttribute("aria-label", "Renewal basis");
  basis.add(new Option("Automatic", "auto"));
  basis.add(new Option("From paid end", "paid"));
  const calculate = node("button", "Preview payment");
  const message = document.createElement("output");
  let version = 0;
  box.oninput = () => {
    version++;
    message.textContent = "";
    calculate.disabled = false;
  };
  calculate.onclick = async () => {
    if (!/^[1-9][0-9]{0,18}$/.test(value.value)) {
      message.textContent = "Enter a positive whole number.";
      return;
    }
    const current = ++version;
    calculate.disabled = true;
    message.textContent = "Calculating…";
    try {
      const q = await post("quote", {owner, value:value.value, unit:unit.value, basis:basis.value});
      if (current !== version || !box.isConnected) return;
      if (revision !== q.revision) {
        message.textContent = "Billing changed. Reopen history for the latest balance.";
        return;
      }
      const end = q.end.replace(/(....)(..)(..)/, "$3/$2/$1");
      message.textContent = "Preview only · Revision #" + q.revision + " · " + taka(q.amount) +
        " · Months added " + q.months + " · Credit " + taka(q.credit) + " · Paid through " + end;
    } catch (error) {
      if (current === version) message.textContent = error.status === 400
        ? "Check the amount or enter 1–120 months." : "Preview unavailable.";
    } finally {
      if (current === version) calculate.disabled = false;
    }
  };
  box.append(unit, basis, value, calculate, message);
  return box;
}
