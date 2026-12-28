// Packaged billing only. The customers in grace and the expired ones on the
// Overview, each with the actions that are needed most.
const attention = document.createElement("section"), attentionList = block("nearby-list"), attentionAll = linkButton("View all", () => showState("Needs attention"));
attention.className = "attention";
attention.hidden = true;
attention.append(block("panel-head", node("h2", "Needs attention"), attentionAll), attentionList);
overview.querySelector(".overview-columns:last-child").before(attention);

function dueCard(row, later) {
  const el = document.createElement("div"), name = row.name || "Unnamed customer", date = recordDate(row.end);
  const pay = iconButton("wallet", "Pay bill", () => withCustomer(row.id, payCustomer));
  el.className = "panel due";
  pay.setAttribute("aria-label", "Pay bill of " + name);
  const open = iconButton("users", "Open", () => showCustomer(row.id)), page = iconButton("phone", "Portal", () => openPreview(row));
  open.setAttribute("aria-label", "Open customer " + name);
  page.setAttribute("aria-label", "Portal of " + name);
  el.append(cardTop([...name][0].toUpperCase(), stateColors[row.state] || "plain", node("h3", name), chip(later ? laterWords(later) : row.state, stateColors[row.state] || "plain"),
    node("small", [customerId(row.id), row.phone].filter(Boolean).join(" · "))));
  if (Number(row.devices)) el.append(liveStrip("owner", row.id, name));
  if (later) {
    // The day that the owner chose, and what is due until then.
    const change = overviewButton("Change date", () => openLater(row.id, name)), stop = overviewButton("Turn off now", () => openLater(row.id, name, true));
    change.setAttribute("aria-label", "Change date of " + name);
    stop.setAttribute("aria-label", "Turn off now: " + name);
    stop.className = "remove";
    stop.disabled = !later.on;
    pay.className = "primary wide";
    el.append(laterSums(later), block("due-line", node("b", later.on ? "Turns off after" : "Turned off after"), node("span", recordDate(later.last))),
      block("due-actions", open, page, change, stop, pay));
    return el;
  }
  const next = overviewButton("Pay next month", () => openLater(row.id, name));
  next.setAttribute("aria-label", "Pay next month: " + name);
  next.className = "pay-soft";
  pay.className = "primary";
  const amount = node("b", taka(row.fee) + " / month");
  billToday(row.id).then(bill => { amount.textContent = taka(bill.amount) + " due"; }, () => {});
  el.append(block("due-line", amount, node("span", (row.state === "Grace" ? "Bill was due " : "Ended ") + date)), block("due-actions", open, page, next, pay));
  return el;
}

async function loadAttention(session) {
  try {
    const {ids, rest} = await findIds("", findStates["Needs attention"]), rows = [];
    for (const id of ids.slice(0, 6)) {
      const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
      if (row?.id === id) rows.push(row);
    }
    // Without this list the cards still show the state and the bill.
    const {rows:later} = ids.length ? await readLater().catch(() => ({rows:new Map()})) : {rows:new Map()};
    if (session !== generation) return;
    attentionList.replaceChildren(...rows.map(row => dueCard(row, later.get(row.id))));
    if (!rows.length) attentionList.append(node("p", "No customer is in grace or expired."));
    attentionAll.firstChild.textContent = "View all · " + ids.length + (rest ? "+" : "");
    attentionAll.hidden = !rows.length;
    attention.hidden = false;
    paintLive();
  } catch { if (session === generation) attention.hidden = true; }
}

{
  const close = closeLive;
  closeLive = () => { close(); attention.hidden = true; attentionList.replaceChildren(); };
}
