// Packaged billing only. One look for every usage chart: period, unit, legend,
// totals and axes together, with missing, incomplete, coming and zero parts
// told apart, then the same numbers as a table. The report of one customer or
// one device keeps its place while another period is read.

const chartState = b => !b.elapsed ? "future" : !b.recorded ? "missing" : b.flags & 16 ? "incomplete" : b.total === "0" ? "zero" : "";
const chartWords = {future:"Still to come", missing:"No recorded data", incomplete:"Incomplete, some traffic is missing", zero:"Nothing used"};
const chartSigns = {future:"–", missing:"?", incomplete:"!", zero:"0"};

// Round steps for the axis, in the unit that fits the highest bar.
function chartScale(peak) {
  const [size, unit] = peak >= 1e12 ? [1e12, "TB"] : peak >= 1e8 ? [1e9, "GB"] : [1e6, "MB"];
  const top = Math.max(peak / size, .1), rough = top / 4, power = 10 ** Math.floor(Math.log10(rough));
  const step = [1, 2, 2.5, 5, 10].map(n => n * power).find(n => n >= rough * .999), count = Math.ceil(top / step - .001);
  return {unit, size, top:step * count, ticks:Array.from({length:count + 1}, (_, i) => Number((step * i).toPrecision(6)))};
}

// One line of the box that opens over a graph: a sign of the series, its name, its value.
function plotLine(look, name, value) {
  const line = block("tip-line", node("i", ""), node("span", name), node("b", value));
  line.firstChild.className = look;
  return line;
}

const chartSizes = new ResizeObserver(list => { for (const {target} of list) target.drawChart?.(); });

trafficChart = function usageChart(rows, period, partial, dates, mark = 0) {
  const figure = document.createElement("figure"), chart = drawing("svg", {role:"img", tabindex:"0"});
  const reading = node("p", ""), tip = block("tip"), names = {1:["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"], 3:["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]};
  const label = "Download and upload · full period", peak = rows.reduce((most, b) => b.recorded ? Math.max(most, Number(b.total)) : most, 0);
  const {unit, size, top, ticks} = chartScale(peak), states = new Set(rows.map(chartState).filter(Boolean));
  const name = b => b.label || dates(b);
  let chosen = -1, width = 0, spot = () => 0;
  chart.setAttribute("aria-label", label + ", " + rows.length + (rows.length === 1 ? " part" : " parts") + ". Arrow keys read one part.");
  figure.className = "usage-chart";
  tip.hidden = true;
  reading.className = "chart-reading";
  function read(i) {
    chosen = i;
    chart.querySelectorAll("g").forEach((g, at) => g.classList.toggle("here", at === i));
    const b = rows[i], state = b && chartState(b);
    figure.classList.toggle("reading", Boolean(b));
    tip.hidden = !b;
    if (b) {
      tip.replaceChildren(node("small", name(b)), ...(b.recorded ? [plotLine("down", "Download", usageGB(b.down)), plotLine("up", "Upload", usageGB(b.up)), plotLine("", "Total", usageGB(b.total))] : []),
        ...(state && state !== "zero" ? [node("small", chartWords[state])] : []));
      tip.style.left = Math.max(0, Math.min(width - tip.offsetWidth, spot(i) - tip.offsetWidth / 2)) + "px";
    }
    reading.textContent = !b ? "Point at a bar or use the arrow keys to read it." : name(b) + ": " + (b.recorded ? usageGB(b.total) + " · ↓ " + usageGB(b.down) + " · ↑ " + usageGB(b.up) +
      (state === "incomplete" ? " · " + chartWords.incomplete : "") : chartWords[state]);
  }
  chart.onkeydown = event => {
    const step = {ArrowLeft:-1, ArrowRight:1}[event.key];
    if (!step) return;
    event.preventDefault();
    read(chosen < 0 ? step > 0 ? 0 : rows.length - 1 : Math.max(0, Math.min(rows.length - 1, chosen + step)));
  };
  chart.onpointerleave = () => read(-1);
  figure.drawChart = () => {
    const box = Math.round(figure.clientWidth) || 640;
    if (box === width) return;
    width = box;
    const high = box < 480 ? 190 : 230, left = 44, right = box - 6, ground = high - 26, roof = 22, dx = (right - left) / rows.length;
    spot = i => left + dx * (i + .5);
    const y = value => ground - (ground - roof) * value / top, bar = Math.min(22, Math.max(4, dx * .56));
    const parts = [drawing("text", {x:left - 8, y:roof - 10, class:"axis end"})];
    parts[0].append(unit);
    for (const tick of ticks) {
      const text = drawing("text", {x:left - 8, y:y(tick) + 4, class:"axis end"});
      text.append(String(tick));
      parts.push(drawing("path", {class:"grid", d:"M" + left + " " + Math.round(y(tick)) + ".5H" + right}), text);
    }
    // As many names below as fit. The first and every further one at even steps.
    const every = period === 2 ? dx < 22 ? 5 : dx < 30 ? 2 : 1 : 1;
    rows.forEach((b, i) => {
      const x = left + dx * (i + .5), g = drawing("g", {}), title = drawing("title", {}), state = chartState(b);
      title.append(name(b) + " · " + (b.recorded ? "↓ " + b.down + " · ↑ " + b.up + " bytes" : b.elapsed ? "No recorded data" : "Not elapsed"));
      g.append(title, drawing("path", {class:"slot", d:"M" + (left + dx * i) + " " + roof + "H" + (left + dx * (i + 1)) + "V" + ground + "H" + (left + dx * i) + "z"}));
      if (state === "missing") g.append(drawing("path", {class:"gap", d:"M" + (x - bar / 2) + " " + roof + "h" + bar + "V" + ground + "h-" + bar + "z"}));
      if (b.recorded && b.total !== "0") {
        const middle = y(Number(b.down) / size), end = Math.min(y(Number(b.total) / size), ground - 1), round = Math.min(4, bar / 3);
        const block = (from, to, look) => { if (from - to > .4) g.append(drawing("path", {class:look, d:"M" + (x - bar / 2) + " " + from + "V" + (to + Math.min(round, from - to)) + "q0 -" + Math.min(round, from - to) + " " + round + " -" +
          Math.min(round, from - to) + "h" + (bar - 2 * round) + "q" + round + " 0 " + round + " " + Math.min(round, from - to) + "V" + from + "z"})); };
        block(ground, middle, "down");
        block(Number(b.down) ? middle - 2 : ground, end, "up");
      }
      // Only the highest bar carries its number. The others tell it on a touch.
      if (!state && peak && Number(b.total) === peak && rows.length > 1) {
        const most = drawing("text", {class:"most", x:Math.max(left + 24, Math.min(right - 24, x)), y:y(Number(b.total) / size) - 6});
        most.append(usageGB(b.total));
        g.append(most);
      }
      if (state) {
        const sign = drawing("text", {class:"sign " + state, x, y:state === "incomplete" ? Math.max(roof + 2, y(Number(b.total) / size) - 6) : ground - 6});
        sign.append(chartSigns[state]);
        g.append(sign);
      }
      if (i % every === 0) {
        const text = drawing("text", {x, y:high - 8, class:"axis"});
        text.append(period === 3 ? dx < 30 ? names[3][i][0] : names[3][i] : period === 4 ? b.short : period === 1 ? names[1][i] : String(b.first % 100));
        g.append(text);
      }
      if (mark && b.first <= mark && mark <= b.last) g.classList.add("sought");
      g.onpointerenter = g.onpointerdown = () => read(i);
      parts.push(g);
    });
    chart.setAttribute("viewBox", "0 0 " + box + " " + high);
    chart.replaceChildren(...parts);
    if (chosen >= 0) read(chosen);
  };
  const legend = block("chart-legend"), key = (look, text) => { const item = node("span", text); item.prepend(node("i", look in chartSigns ? chartSigns[look] : "")); item.firstChild.className = look; legend.append(item); };
  key("down", "Download");
  key("up", "Upload");
  for (const state of ["zero", "missing", "incomplete", "future"]) if (states.has(state)) key(state, chartWords[state].split(",")[0]);
  const caption = document.createElement("figcaption");
  caption.append(legend, reading);
  figure.append(chart, tip, caption);
  read(-1);
  figure.drawChart();
  chartSizes.observe(figure);
  return figure;
};

// The newest part first, ten to a page. mark is a day to show, like 20261231.
const tableRows = 10;
function usageTable(rows, dates, mark = 0) {
  const past = rows.filter(b => b.elapsed).reverse(), box = document.createElement("section"), later = rows.length - past.length;
  const table = document.createElement("table"), body = document.createElement("tbody"), pages = Math.max(1, Math.ceil(past.length / tableRows)), place = node("span", "");
  const head = document.createElement("tr"), step = by => { page = Math.max(0, Math.min(pages - 1, page + by)); paint(); };
  const newer = overviewButton("Newer", () => step(-1)), older = overviewButton("Older", () => step(1)), at = past.findIndex(b => b.first <= mark && mark <= b.last);
  let page = at < 0 ? 0 : Math.floor(at / tableRows);
  for (const text of ["Date", "Download", "Upload", "Total", "Record"]) { const cell = node("th", text); cell.scope = "col"; head.append(cell); }
  table.append(document.createElement("thead"), body);
  table.tHead.append(head);
  box.className = "usage-table";
  box.append(table);
  function paint() {
    body.replaceChildren(...past.slice(page * tableRows, (page + 1) * tableRows).map(b => {
      const line = document.createElement("tr"), state = chartState(b), first = node("th", b.label || dates(b));
      first.scope = "row";
      // Without a record there is no number. A zero stands only for counted time without traffic.
      line.append(first, ...["down", "up", "total"].map(key => node("td", b.recorded ? usageGB(b[key]) : "—")),
        node("td", b.recorded && !(b.flags & 16) ? b.flags & 2 ? "In progress" : "Complete" : chartWords[state].split(",")[0]));
      if (past.indexOf(b) === at) line.className = "sought";
      return line;
    }));
    place.textContent = "Page " + (page + 1) + " of " + pages + " · " + past.length + (past.length === 1 ? " part" : " parts") + (later ? " · " + later + " still to come" : "");
    newer.disabled = !page;
    older.disabled = page >= pages - 1;
  }
  paint();
  box.append(block("table-foot", place, ...(pages > 1 ? [newer, older] : [])));
  return box;
}

// How many periods back a day lies, 0 for the present one.
function periodOf(day, period) {
  const today = folioToday(), days = text => Math.floor(Date.parse(text) / 86400000), monday = text => Math.floor((days(text) + 3) / 7);
  const parts = text => text.split("-").map(Number), [y, m] = parts(day), [year, month] = parts(today);
  return [days(day) - days(today), monday(day) - monday(today), 12 * (y - year) + m - month, y - year][period];
}

// A field that opens the period with one day in it.
function dayJump(go) {
  const label = node("label", "Go to date"), input = document.createElement("input");
  input.type = "date";
  input.min = "2020-01-01";
  input.onfocus = () => { input.max = folioToday(); };
  input.onchange = () => { if (input.value >= input.min && input.value <= folioToday()) go(input.value); };
  label.className = "day-jump";
  label.append(input);
  return label;
}

function usageState(b) {
  return ["No records", "In progress", "Pending", "Overdue", "Incomplete"].filter((_, i) => b.flags & 1 << i);
}

usageReport = function customerUsage(customer) {
  const open = node("button", "Data usage"), panel = document.createElement("section"), kinds = ["Daily", "Weekly", "Monthly", "Yearly"];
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
    const period = document.createElement("select"), output = document.createElement("div"), when = node("strong", ""), age = node("p", "");
    const earlier = node("button", "← Previous period"), later = node("button", "Next period →"), back = node("button", "← All devices");
    let device = initial, offset = 0, serial = 0, mark = 0, first = 0;
    period.setAttribute("aria-label", "Period");
    kinds.forEach(text => period.add(new Option(text)));
    period.selectedIndex = 2;
    output.setAttribute("aria-live", "polite");
    age.className = "hint";
    const move = by => { if (offset + by > 0) return; offset += by; mark = 0; load(); };
    earlier.onclick = () => move(-1);
    later.onclick = () => move(1);
    period.onchange = () => { offset = mark = 0; load(); };
    back.onclick = () => { device = "0"; load().then(() => period.focus({preventScroll:true})); };
    const jump = dayJump(day => { offset = periodOf(day, period.selectedIndex); mark = Number(laterPlain(day)); load(); });
    panel.append(back, block("usage-tools", period, earlier, when, later, jump), output, age);

    // The directory endpoint is an ordered successor query. Never assign
    // the next active MAC to a historical ID, even above 2^53.
    async function binding(id) {
      const entry = await post("devices", {owner:customer.id, after:String(BigInt(id) - 1n)});
      return entry?.id === id ? "Current MAC · " + entry.mac.match(/../g).join(":") : "History · no current MAC";
    }
    const amounts = b => b.recorded ? [node("strong", usageGB(b.total)), node("small", "↓ Download " + usageGB(b.down)), node("small", "↑ Upload " + usageGB(b.up))] :
      [node("strong", b.elapsed ? "No recorded data" : "Not elapsed")];
    function deviceRow(row, about, total) {
      const box = block("folio-row"), details = overviewButton("View timeline →", () => { device = row.id; load().then(() => back.focus({preventScroll:true})); }), bar = document.createElement("meter"), states = usageState(row.usage);
      details.setAttribute("aria-label", "View timeline for device #" + row.id);
      Object.assign(bar, {min:0, max:100, value:total ? Number(BigInt(row.usage.total) * 1000n / total) / 10 : 0});
      bar.setAttribute("aria-hidden", "true");
      box.append(block("", node("strong", "Device #" + row.id), node("small", about), ...(states.length ? [node("small", states.join(" · "))] : []), bar), block("device-used", ...amounts(row.usage)),
        block("folio-act", details, ...(typeof trafficChoice === "function" ? [trafficChoice(row.id, customer.id)] : [])));
      return box;
    }
    async function deviceRows(query, next, total) {
      const page = await post("usage", {...query, kind:"devices", device:"0", next}), about = await Promise.all(page.rows.map(row => binding(row.id)));
      return {rows:page.rows.map((row, i) => deviceRow(row, about[i], total)), next:page.next};
    }
    async function load() {
      const attempt = ++serial, scoped = device !== "0", kind = period.selectedIndex, query = {owner:customer.id, period:kind, offset}, live = () => attempt === serial && output.isConnected;
      // The old numbers stay, marked as such, so nothing jumps while the new ones are read.
      output.style.minHeight = output.offsetHeight + "px";
      output.setAttribute("aria-busy", "true");
      age.textContent = "Reading…";
      earlier.disabled = later.disabled = true;
      back.hidden = !scoped;
      try {
        const [{series, summary:b}, name] = await Promise.all([readTotals(kind, offset, customer.id, device), scoped ? binding(device) : ""]);
        // The router keeps one usage walk at a time, so the devices wait for the chart.
        const list = scoped ? null : await deviceRows(query, "", BigInt(b.total));
        const hourly = !kind && !scoped ? await usageHours(customer.id, -offset, b) : null;
        if (!live()) return;
        first = b.first;
        when.textContent = totalsDate(b);
        const states = usageState(b), about = block("usage-sum", ...amounts(b)), total = BigInt(b.total);
        const parts = [node("h3", scoped ? "Device #" + device : "Account"), about];
        if (scoped) parts.push(node("small", name));
        if (b.recorded) parts.push(node("small", b.total + " bytes · ↓ " + b.down + " · ↑ " + b.up));
        parts.push(node("small", "Days recorded · " + b.recorded + " / " + b.elapsed + " elapsed" + (states.length ? " · " + states.join(" · ") : "")),
          hourly || trafficChart(series, kind, false, totalsDate, mark));
        if (!kind && !hourly) parts.push(node("small", "Daily total only · hourly data unavailable"));
        if (kind) parts.push(usageTable(series, totalsDate, mark));
        if (list) {
          const rows = block("device-rows"), more = node("button", "More devices");
          const add = page => {
            rows.append(...page.rows);
            more.hidden = !page.next;
            more.onclick = async () => { more.disabled = true; try { const following = await deviceRows(query, page.next, total); if (live()) add(following); } catch { more.textContent = "Could not read more devices. Try again"; } finally { more.disabled = false; } };
          };
          parts.push(node("h3", "Devices in this period"), rows, more);
          add(list);
          if (!list.rows.length) rows.append(node("p", "No device history for this account."));
        }
        output.replaceChildren(...parts);
        age.textContent = "Read at " + clockNow() + ". Numbers are saved every few minutes, so the newest traffic can be missing. Totals leave out the router itself and devices that are not registered.";
      } catch (error) {
        if (!live()) return;
        output.textContent = scoped && error.status === 404 ? "No usage history available for device #" + device + "." : "Report unavailable. Reopen to refresh.";
        when.textContent = age.textContent = "";
      } finally {
        if (live()) {
          output.style.minHeight = "";
          output.removeAttribute("aria-busy");
          earlier.disabled = offset <= -30000 || !first || first <= [20191231, 20191231, 20200101, 20200101][kind];
          later.disabled = !offset;
        }
      }
    }
    load().then(() => { if (initial === "0" || !output.isConnected) return; back.focus({preventScroll:true}); panel.scrollIntoView({block:"start"}); });
  }
  panel.show = display;
  return {open, panel, display};
};
