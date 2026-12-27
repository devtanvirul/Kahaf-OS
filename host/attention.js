// Packaged billing only. The customers in grace and the expired ones on the
// Overview, each with the actions that are needed most.
const attention = document.createElement("section"), attentionList = block("nearby-list"), attentionAll = linkButton("View all", () => showState("Needs attention"));
attention.className = "attention";
attention.hidden = true;
attention.append(block("panel-head", node("h2", "Needs attention"), attentionAll), attentionList);
overview.querySelector(".overview-columns:last-child").before(attention);

function dueCard(row) {
  const el = document.createElement("div"), name = row.name || "Unnamed customer", date = recordDate(row.end);
  const pay = iconButton("wallet", "Pay bill", () => withCustomer(row.id, payCustomer));
  el.className = "panel due";
  pay.className = "pay-soft";
  for (const [button, text] of [[pay, "Pay bill of "]]) button.setAttribute("aria-label", text + name);
  const open = iconButton("users", "Open", () => showCustomer(row.id)), page = iconButton("phone", "Portal", () => openPreview(row));
  open.setAttribute("aria-label", "Open customer " + name);
  page.setAttribute("aria-label", "Portal of " + name);
  el.append(cardTop([...name][0].toUpperCase(), stateColors[row.state] || "plain", node("h3", name), chip(row.state, stateColors[row.state] || "plain"),
    node("small", [customerId(row.id), row.phone].filter(Boolean).join(" · "))));
  if (Number(row.devices)) el.append(liveStrip("owner", row.id, name));
  const amount = node("b", taka(row.fee) + " / month");
  billToday(row.id).then(bill => { amount.textContent = taka(bill.amount) + " due"; }, () => {});
  el.append(block("due-line", amount, node("span", (row.state === "Grace" ? "Bill was due " : "Ended ") + date)), block("due-actions", open, page, pay));
  return el;
}

async function loadAttention(session) {
  try {
    const {ids, rest} = await findIds("", findStates["Needs attention"]), rows = [];
    for (const id of ids.slice(0, 6)) {
      const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
      if (row?.id === id) rows.push(row);
    }
    if (session !== generation) return;
    attentionList.replaceChildren(...rows.map(dueCard));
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
