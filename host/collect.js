// Packaged billing only. "Collect bill" for unpaid months: the owner types what
// the customer paid. The router clears the oldest months with it, the rest stays
// due, and the last day with internet is filled in. See docs/PAY-NEXT-MONTH.md.
const reviewHex = (value, size) => BigInt(value).toString(16).padStart(2 * size, "0");

// What "Pay next month" until this day would mean. Nothing is saved by asking.
// skip leaves out the days that the customer was without internet.
async function laterReview(id, revision, until, skip = false) {
  const {frame} = await post("postpone", {frame:reviewHex(id, 8) + reviewHex(revision, 8) + reviewHex(BigInt(until) + (skip ? 2147483648n : 0n), 4)});
  if (typeof frame !== "string" || !/^[0-9a-f]{92}$/.test(frame)) throw new Error("Invalid review");
  const n = (at, size) => BigInt("0x" + frame.slice(2 * at, 2 * (at + size)));
  return {approval:frame.slice(0, 32), sums:frame.slice(32), end:String(n(16, 4)), last:String(n(20, 4)), months:Number(n(24, 1)), due:n(25, 8),
    from:String(n(33, 4)), then:n(37, 8), anchor:Number(n(45, 1))};
}

// The day that the form proposes: the one agreed on, else the next day 5 of a
// month, or the day for the grace period in the billing settings.
function collectDay(bill) {
  if (bill.had?.on) return bill.had.last;
  const first = bill.today.slice(0, 6) + "01", day = laterEnd(first, 0, bill.limit);
  return day >= bill.today ? day : laterEnd(first, 1, bill.limit);
}

// What the customer owes as whole months, or null if the usual form fits better:
// nothing due yet, blocked, or one month with the price of overdue days.
async function unpaidMonths(row) {
  if (row.state !== "Grace" && row.state !== "Expired") return null;
  const [plan, {row:had, today}, rule] = await Promise.all([post("plan", {owner:row.id}), readLaterOne(row.id), tariffRead(row.id)]);
  const common = {plan, today, had, limit:(rule.choice ? rule.graceValue : rule.defaultGrace) || 5, skip:false};
  if (had) {
    // Off since the last day: what the customer page shows stays the bill. Days
    // off are left out only if they would add a month to it.
    if (!had.on && (await laterReview(row.id, plan.revision, today)).due !== had.due) {
      if ((await laterReview(row.id, plan.revision, today, true)).due !== had.due) return null;
      common.skip = true;
    }
    return had.due ? {...common, end:had.end, months:had.months, due:had.due, fee:had.fee, anchor:had.anchor, basis:"daily"} : null;
  }
  const now = await laterReview(row.id, plan.revision, today);
  if (!now.due || (now.months < 2 && !rule.monthly)) return null;
  return {...common, end:now.end, months:now.months, due:now.due, fee:BigInt(plan.fee), anchor:now.anchor, basis:"paid"};
}

// Opens the form, or returns false when the usual one has to be used.
async function openCollect(row, usualForm) {
  const session = generation, current = editing;
  let bill;
  try { bill = await unpaidMonths(row); } catch { return false; }
  if (session !== generation || current !== editing || confirming || !csrf) return true;
  if (!bill) return false;
  const {today, had, fee} = bill, credit = laterCredit(bill);
  // Months that older, still unspent credit pays. They are not in the bill any more.
  const spent = had ? (BigInt(bill.plan.credit) - credit) / fee : 0n;
  const modal = document.createElement("dialog"), name = row.name || customerId(row.id);
  editor = modal;
  modal.className = "customer-editor later collect";
  modal.setAttribute("aria-label", "Collect bill");
  const field = (text, input) => { const label = node("label", text); label.append(input); return label; };
  const amount = document.createElement("input"), day = document.createElement("input"), method = document.createElement("select"), reference = document.createElement("input");
  const quick = block("day-options"), result = document.createElement("dl"), info = node("p", ""), dayField = field("Internet stays on until", day);
  Object.assign(amount, {inputMode:"numeric", maxLength:12, autocomplete:"off", placeholder:"Whole taka"});
  amount.setAttribute("aria-label", "Amount received");
  Object.assign(day, {type:"date", min:laterDashed(today), max:shiftDate(laterDashed(today), laterMost)});
  for (const label of ["Cash", "bKash", "Nagad", "Bank", "Other"]) method.add(new Option(label));
  Object.assign(reference, {maxLength:64, autocomplete:"off", placeholder:"Optional"});
  result.className = "sums";
  result.setAttribute("aria-label", "After this payment");
  info.setAttribute("role", "status");
  const sum = months => fee * BigInt(months) - credit;
  for (const months of [...new Set([1, 2, 3, bill.months])].filter(n => n <= bill.months).sort((a, b) => a - b)) {
    const pick = overviewButton("", () => { amount.value = String(sum(months)); look(); });
    pick.append(node("span", months === bill.months && months > 1 ? "All " + laterMonths(months) : laterMonths(months)), node("b", taka(sum(months))));
    pick.dataset.amount = sum(months);
    quick.append(pick);
  }
  const yes = overviewButton("Collect", save), no = overviewButton("Cancel", closeEditor);
  const more = overviewButton("Other ways to record a payment", () => { closeEditor(); usualForm(); });
  yes.className = "primary";
  more.className = "link";
  let serial = 0, wait, ready = null, touched = false, busy = false;

  function look() {
    const attempt = ++serial, value = whole(amount.value);
    clearTimeout(wait);
    ready = null;
    yes.disabled = true;
    yes.textContent = "Collect";
    info.textContent = "";
    for (const pick of quick.children) pick.setAttribute("aria-pressed", String(pick.dataset.amount === value));
    if (!/^[1-9][0-9]{0,8}$/.test(value)) {
      result.replaceChildren();
      dayField.hidden = true;
      if (value) info.textContent = "Enter whole taka, such as 350.";
      return;
    }
    // A part needs no question. What a whole payment buys, the router says.
    if (BigInt(value) < bill.due) { paint(BigInt(value)); return; }
    wait = setTimeout(async () => {
      try {
        const quote = await post("quote", {owner:row.id, value, unit:"amount", basis:bill.basis});
        if (attempt !== serial || editor !== modal) return;
        if (quote.revision !== String(bill.plan.revision)) throw new Error("Changed");
        paint(BigInt(value), quote);
      } catch {
        if (attempt === serial && editor === modal) info.textContent = "Could not calculate this. Check the amount. If that fails, close and open this again.";
      }
    }, 250);
  }

  // Waiting credit helps to clear a month, so the cleared months are counted
  // from what stays due.
  function paint(value, quote) {
    const left = bill.due > value ? bill.due - value : 0n, open = Number((left + fee - 1n) / fee), cleared = bill.months - open;
    const list = [];
    const paid = left ? paidUpTo(bill, cleared, fee * BigInt(open) - left) : null;
    const worth = [cleared ? laterMonths(cleared) : "", paid?.days ? paid.days + (paid.days === 1 ? " day" : " days") : ""].filter(Boolean).join(" ");
    list.push(...laterLine("Paid up to" + (worth ? " · " + worth : ""), recordDate(left ? paid.day : quote.end)));
    const rest = laterLine(left ? "Still due · " + laterMonths(open) : "Still due", taka(left));
    for (const el of rest) el.className = "sum";
    list.push(...rest);
    if (!left && quote.credit !== "0") list.push(...laterLine("Credit", taka(quote.credit)));
    result.replaceChildren(...list);
    dayField.hidden = !left;
    if (!touched) day.value = laterDashed(collectDay(bill));
    ready = {value:String(value), quote, left, cleared, day:paid?.day};
    yes.textContent = "Collect " + taka(value);
    check();
  }
  function check() {
    const good = !ready?.left || (day.value && day.value >= day.min && day.value <= day.max);
    yes.disabled = !ready || !good;
    if (ready) info.textContent = good ? "" : "Choose a day from today to " + recordDate(laterPlain(day.max)) + ".";
  }
  amount.oninput = look;
  day.oninput = () => { touched = true; check(); };

  async function save() {
    if (busy || !ready || confirming || yes.disabled) return;
    const {value, quote, left, cleared, day:paid} = ready, until = laterPlain(day.value), owner = row.id;
    busy = confirming = true;
    for (const el of modal.querySelectorAll("button,input,select")) el.disabled = true;
    info.textContent = "Saving…";
    const changed = () => Object.assign(new Error("Changed"), {status:400});
    let revision = String(bill.plan.revision), asked = false, saved = false, dated = false;
    try {
      // The day first, so that the payment stays the newest entry and can be reversed.
      if (left && !(had?.on && had.last === until)) {
        const next = await laterReview(owner, revision, until, bill.skip);
        if (next.due !== bill.due || next.last !== until) throw changed();
        asked = true;
        await post("customer-confirm", {owner, approval:next.approval});
        asked = false;
        dated = true;
        revision = String(BigInt(revision) + 1n);
      }
      const review = await post("review", {owner, revision, amount:value, op:"pay", basis:left ? "daily" : bill.basis, method:method.value, reference:reference.value});
      if (session !== generation) return;
      const right = left ? BigInt(review.months) === BigInt(cleared) + (dated ? 0n : spent) : ["end", "credit", "months"].every(key => review[key] === quote[key]);
      if (review.owner !== owner || review.amount !== value || !right) throw changed();
      asked = true;
      const receipt = await post("confirm", {owner, approval:review.approval});
      saved = true;
      if (["owner", "revision", "amount", "months", "credit", "end"].some(key => receipt[key] !== review[key])) throw new Error("Receipt mismatch");
      if (session !== generation) return;
    } catch (error) {
      if (session !== generation && csrf) return;
      busy = confirming = false;
      if (saved || (asked && ![400, 404, 409, 507].includes(error.status))) {
        leave(error.status === 403 && !saved ? "The payment was not saved." : "Outcome uncertain. Sign in again and check the ledger before retrying payment.");
        return;
      }
      for (const el of modal.querySelectorAll("button,input,select")) el.disabled = false;
      ready = null;
      yes.disabled = true;
      info.textContent = "The payment was not saved. " + (dated ? "Only the last day with internet was. " : "") +
        (refused(error) ? error.message : "Close this, check the customer and open it again.");
      if (dated) { staleOverview(); renewCard(owner, session); }
      return;
    }
    staleOverview();
    closeCollection();
    closeEditor();
    confirming = false;
    await renewCard(row.id, session);
    if (session !== generation) return;
    message.textContent = customerId(row.id) + " · " + taka(value) + " collected · Paid up to " + recordDate(left ? paid : quote.end) + " · " +
      (left ? taka(left) + " still due" + " · Internet until " + recordDate(until) + "." : "Nothing is due.");
    loadLater();
    if (!overview.hidden) overviewRefresh.click();
  }

  modal.oncancel = event => { event.preventDefault(); if (!busy) closeEditor(); };
  const total = node("p", laterMonths(bill.months) + " due · ");
  total.className = "collect-total";
  total.append(node("strong", taka(bill.due)));
  modal.append(node("h2", "Collect bill"), node("p", name + " · " + taka(fee) + " / month"), total, laterSums(bill), quick, field("Amount received", amount), result, dayField,
    field("Payment method", method), field("Reference", reference), info, block("actions", yes, no), more);
  dayField.hidden = yes.disabled = true;
  document.body.append(modal);
  modal.showModal();
  amount.focus();
  return true;
}

// Every "Pay" and "Collect" ends at the button of the card.
{
  const made = card;
  card = function collectCard(...given) {
    const article = made(...given), {row} = records.find(item => item.el === article), pay = article.querySelector(".pay");
    if (!pay || (row.state !== "Grace" && row.state !== "Expired")) return article;
    const usual = pay.onclick;
    pay.onclick = async () => {
      if (confirming || pay.disabled) return;
      discardPayment();
      pay.disabled = true;
      const opened = await openCollect(row, usual);
      pay.disabled = false;
      if (!opened) usual();
    };
    return article;
  };
  // The strips and lists of agreements follow every saved change.
  const stale = staleOverview;
  staleOverview = function staleLater() {
    stale();
    if (laterRows) setTimeout(() => { if (csrf) loadLater(); });
  };
}
