// Refused with a reason of its own: no reliable clock, or a full storage.
const refused = error => error.status === 409 || error.status === 507;
// Only the separate payments lab loads this entry point. Never expose a
// writable route through a directory-only or read-only report listener.
if (typeof panelBody === "function") {
  const standardBody = panelBody;
  panelBody = function paymentBody(route, data) {
    if (["usage-status", "access-status", "nearby", "nearby-other", "check", "seen", "find", "names", "usage-totals", "device-totals", "drive-state", "usage-hours", "services", "service-set", "wifi", "dhcp", "restart", "preview", "usage-keep", "mode", "uplink", "radio", "guest", "reach", "foreign", "line", "live", "monitor", "guest-codes", "guest-code", "stay", "resume", "watch", "payqr", "payqr-save", "words", "words-save", "words-page", "claims", "claim-refuse", "sessions", "statement", "journal", "last-batch", "plan-batch", "dues", "dues-pages", "cards", "text-save", "conflicts", "book", "tariff", "postpone", "postponed", "bot", "bot-save", "bot-code", "bot-drop", "ledger-copy", "ledger-list", "ledger-restore", "ledger-review", "ledger-stage", "ledger-extra", "ledger-cancel", "ledger-delete", "portal-read", "portal-review", "portal-confirm"].includes(route)) return data.frame;
    if (route === "customer-rows") return data.rows;
    if (route === "device-review")
      return [data.owner,data.version,data.device,data.previous,data.next].join(",");
    if (route === "rates-review")
      return [data.owner,data.version,data.revision,data.down,data.up,data.priority].join(",");
    if (route === "rates") return data.owner;
    if (route === "plan-review")
      return [data.owner,data.version,data.revision,data.fee,data.end,data.graceCode,data.blocked,data.forced].join(",");
    if (route === "plan" || route === "profile") return data.owner;
    if (route === "customer-confirm") return data.owner + "," + data.approval;
    if (route === "customer-review")
      return [data.owner,data.version,data.cap,data.fee,data.end,data.grace,data.phone,data.name].join(",");
    if (route === "note") return data.owner + "," + data.revision;
    if (route === "collection")
      return [data.owner, data.filter, data.next, data.query || ""].join(",");
    if (route === "review")
      return [data.owner, data.revision, data.amount, data.op, data.basis].join(",") +
        (data.method ? "," + data.method + "," + data.reference : "");
    if (route === "confirm") return data.owner + "," + data.approval;
    return standardBody(route, data);
  };
}

// What the customer page asks for today: a month from today, the days used since
// the plan ended, less the credit.

// Exactly these customers, in one question for each twelve of them. One that is
// gone is missing in the answer.
async function customerRows(ids) {
  const parts = [];
  for (let i = 0; i < ids.length; i += 12) parts.push(ids.slice(i, i + 12));
  const answers = await Promise.all(parts.map(part => post("customer-rows", {rows:"=" + part.join(",")})));
  return new Map(answers.flatMap(({rows}) => rows).filter(Boolean).map(row => [row.id, row]));
}

// The next customer for the list. The router sends twelve at a time. What came
// earlier than a few seconds ago is asked for again.
if (typeof packagedBilling !== "undefined") {
  let queue = [], after = "", at = 0, session = -1, ended = false;
  readNext = async cursor => {
    if (session !== generation || after !== cursor || performance.now() - at > 10000 || (!queue.length && !ended)) {
      const now = generation, answer = await post("customer-rows", {rows:cursor});
      if (!Array.isArray(answer.rows) || answer.rows.some(row => !row)) throw new Error("Could not load data.");
      [queue, ended, at, session] = [answer.rows, answer.end, performance.now(), now];
    }
    const row = queue.shift() || null;
    after = row ? row.id : cursor;
    return row;
  };
}
const billToday = owner => post("quote", {owner, value:"1", unit:"months", basis:"daily"});
// What a payment took for overdue days: all money that became neither months nor credit.
const overduePart = (credit, paid) => BigInt(credit) + BigInt(paid.amount) - BigInt(paid.months) * BigInt(paid.fee) - BigInt(paid.credit);
// The same for a saved or reviewed entry. Its base is the balance before it.
async function overdueOf(owner, entry) {
  const base = await post("billing", {owner, before:String(BigInt(entry.base) + 1n)});
  if (base.revision !== entry.base) throw new Error("Changed ledger");
  return overduePart(base.credit, entry);
}
const packaged = typeof packagedBilling !== "undefined";
if (packaged) {
  login.querySelector("p").textContent = "Manage customers, payments, plans and registered devices.";
}
let activePayment = null;
let confirming = false;
function discardPayment() {
  if (activePayment) activePayment();
  closeEditor();
  confirming = false;
}
card = function paymentCard(customer) {
  const article = directoryCard(String(customer.cap) === "2147483647" ? {...customer,cap:"Unlimited"} : customer,
    (entry, address) => {
      const row = node("div", "");
      const replace = node("button", "Replace MAC");
      const detach = node("button", "Detach device");
      replace.onclick = () => editCustomer(customer.id, {device:entry});
      detach.onclick = () => editCustomer(customer.id, {device:entry,detach:true});
      row.append(address, replace, detach);
      return row;
    });
  const attach = node("button", "Add device");
  attach.onclick = () => editCustomer(customer.id, {device:{id:"0",mac:""}});
  article.append(attach);
  const edit = node("button", "Edit profile");
  edit.onclick = () => editCustomer(customer.id);
  const terms = node("button", "Plan and access");
  terms.onclick = () => editCustomer(customer.id, {terms:true});
  const speed = node("button", "Speed limits");
  speed.onclick = () => editCustomer(customer.id, {speed:true});
  article.append(edit, terms, speed);
  const history = billingHistory(customer.id);
  if (packaged && customer.state !== "Free") {
    const pay = node("button", "Pay");
    pay.className = "pay";
    pay.onclick = () => {
      if (confirming) return;
      discardPayment();
      history.pay();
    };
    article.append(pay);
  }
  article.append(history);
  return article;
};

function paymentActions(owner, entry) {
  const box = document.createElement("div");
  box.className = "quote";
  const op = document.createElement("select");
  op.setAttribute("aria-label", "Transactions");
  op.add(new Option("Payment", "pay"));
  if (entry.op === "1" || entry.op === "2") {
    op.add(new Option("Correction", "correct"));
    op.add(new Option("Reverse payment", "undo"));
  }
  const money = document.createElement("input");
  money.setAttribute("aria-label", "Amount");
  money.inputMode = "numeric";
  money.placeholder = "Enter whole taka";
  money.maxLength = 27;
  const basis = document.createElement("select");
  basis.setAttribute("aria-label", "Calculate expiry");
  basis.add(new Option("Automatic", "daily"));
  basis.add(new Option("From previous expiry", "paid"));
  basis.add(new Option("Without overdue days", "auto"));
  const due = node("p", "");
  let overdue = 0n, later = null, monthly = false, quoted = null;
  function paintDue() {
    if (!quoted || later || (quoted.day <= entry.end && !overdue)) return;
    const charge = basis.value === "daily" ? overdue : 0n;
    const months = monthly ? BigInt(quoted.months) : 1n;
    const total = months * BigInt(entry.fee) + charge - BigInt(entry.credit);
    due.replaceChildren("Due today ",node("strong",taka(total > 0n ? total : 0n)),
      " · Monthly fee " + taka(entry.fee) + (months > 1n ? " × " + months : "") +
      (charge ? " + overdue days " + taka(charge) : " · No extra charge") +
      (entry.credit === "0" ? "" : " − credit " + taka(entry.credit)));
    due.hidden = false;
  }
  if (typeof tariffRead === "function") tariffRead(owner).then(rule => {
    if (!box.isConnected || !rule.monthly) return;
    monthly = true;
    basis.value = "daily";
    basis.parentElement.hidden = true;
    paintDue();
  }, () => {});
  due.hidden = true;
  billToday(owner).then(bill => {
    if (bill.revision !== entry.revision) return;
    overdue = overduePart(entry.credit, bill);
    quoted = bill;
    paintDue();
  }, () => {});
  const presets = document.createElement("div");
  presets.className = "month-options";
  function preset(months) {
    const quick = node("button", months + (months === 1 ? " month" : " months"));
    quick.onclick = async () => {
      if (confirming) return;
      reset();
      // The oldest of several unpaid months.
      if (later && months < later.months) {
        money.value = String(BigInt(months) * later.fee - BigInt(entry.credit));
        details.textContent = months + (months === 1 ? " month · " : " months · ") + taka(money.value);
        return;
      }
      const current = serial;
      money.value = "";
      review.disabled = true;
      try {
        const quote = await post("quote", {owner, value:String(later ? months - later.months + 1 : months), unit:"months", basis:monthly && !later ? "paid" : basis.value});
        if (serial !== current || !box.isConnected) return;
        if (quote.revision !== entry.revision) throw new Error("Changed revision");
        money.value = quote.amount;
        previewPayment();
        details.textContent = months + (months === 1 ? " month · " : " months · ") + taka(quote.amount);
      } catch (error) {
        if (serial === current) details.textContent = refused(error) ? error.message :
          "Review the latest balance again.";
      } finally {
        if (serial === current) review.disabled = false;
      }
    };
    return quick;
  }
  presets.append(...[1, 2, 3, 6, 12].map(preset));
  const other = document.createElement("input");
  other.inputMode = "numeric";
  other.maxLength = 3;
  other.placeholder = "Other months";
  other.setAttribute("aria-label", "Other number of months");
  other.className = "other-months";
  other.oninput = event => event.stopPropagation();
  other.onchange = () => {
    const months = Number(whole(other.value));
    if (Number.isInteger(months) && months > 0 && months < 121) preset(months).click();
    else if (other.value) details.textContent = "Other months: enter 1 to 120.";
  };
  presets.append(other);
  // A customer who pays next month: whole months, the oldest first, and no overdue days.
  if (typeof readLaterOne === "function") readLaterOne(owner).then(({row}) => {
    if (!row || !box.isConnected) return;
    later = row;
    due.replaceChildren(laterWords(row) + " ", node("strong", taka(row.due)), " · " + (row.on ? "Turns off after " : "Turned off after ") + recordDate(row.last));
    due.hidden = false;
    presets.replaceChildren(...[...new Set([1, row.months, row.months + 2, row.months + 5])].map(preset), other);
    // The other ways to count are for the days of the usual grace period.
    basis.value = "daily";
    basis.parentElement.hidden = true;
    if (!money.value && op.value === "pay") {
      money.value = String(row.due);
      if (document.activeElement === money) money.select();
    }
  }, () => {});
  const method = document.createElement("select");
  method.setAttribute("aria-label", "Payment method");
  for (const label of ["Cash", "bKash", "Nagad", "Bank", "Other"]) method.add(new Option(label));
  const reference = document.createElement("input");
  reference.setAttribute("aria-label", "Reference");
  reference.placeholder = "Reference (optional)";
  reference.maxLength = 64;
  reference.autocomplete = "off";
  const review = node("button", "Review payment");
  review.className = "primary";
  const details = document.createElement("div");
  details.setAttribute("role", "status");
  let serial = 0, expiry;
  function reset() {
    clearTimeout(expiry);
    serial++;
    details.replaceChildren();
    review.disabled = false;
    presets.hidden = op.value !== "pay";
    for (const field of [money, basis, method, reference]) {
      field.hidden = op.value === "undo";
      if (field.parentElement !== box) field.parentElement.hidden = field.hidden || (field === basis && (Boolean(later) || monthly));
    }
    if (activePayment === reset) activePayment = null;
  }
  let quoteTimer;
  function previewPayment() {
    clearTimeout(quoteTimer);
    const value = whole(money.value), current = serial;
    if (op.value !== "pay" || !/^[1-9][0-9]{0,17}$/.test(value)) return;
    quoteTimer = setTimeout(async () => {
      if (!box.isConnected || current !== serial) return;
      try {
        const q = await post("quote",{owner,value,unit:"amount",basis:basis.value});
        if (!box.isConnected || current !== serial || q.revision !== entry.revision) return;
        let text = "Preview · " + taka(value) + " · Paid through " + q.end.replace(/(....)(..)(..)/,"$3/$2/$1") + " · Credit " + taka(q.credit);
        if (quoted && quoted.day === q.day) {
          const balance = BigInt(quoted.amount) - (basis.value === "daily" ? 0n : overdue) - BigInt(value);
          text += " · Remaining on this bill " + taka(balance > 0n ? balance : 0n);
        }
        details.textContent = text;
      } catch { if (current === serial) details.textContent = "Preview unavailable. Review the payment before saving."; }
    },300);
  }
  box.oninput = () => { reset(); paintDue(); previewPayment(); };
  review.onclick = async () => {
    if (confirming) return;
    discardPayment();
    reset();
    const amount = money.hidden ? "0" : whole(money.value);
    if (!money.hidden && !/^[1-9][0-9]{0,18}$/.test(amount)) {
      details.textContent = "Amount: enter whole taka, such as 500 or 1,000.";
      return;
    }
    // The router adds at most 120 months at once. The credit counts too.
    const fee = BigInt(entry.fee), credit = op.value === "pay" ? BigInt(entry.credit) - (basis.value === "daily" ? overdue : 0n) : 0n;
    if (!money.hidden && (BigInt(amount) + credit) / fee > 120n) {
      details.textContent = "Amount: this is more than 120 months, the most for one payment" +
        (credit < fee ? ". 120 months are " + taka(120n * fee - credit) + "." : ".");
      return;
    }
    activePayment = reset;
    const current = serial;
    review.disabled = true;
    const request = {owner, revision:entry.revision, amount, op:op.value,
                     basis:basis.hidden ? "auto" : basis.value};
    try {
      if (!method.hidden) Object.assign(request, {method:method.value, reference:reference.value});
      const result = await post("review", request);
      if (current !== serial || !box.isConnected) return;
      if (result.owner !== owner || result.revision !== String(BigInt(entry.revision)+1n)
          || result.amount !== amount || result.op !== String(op.selectedIndex+1))
        throw new Error("Review mismatch");
      const date = result.end.replace(/(....)(..)(..)/, "$3/$2/$1");
      const action = op.selectedOptions[0].textContent;
      const value = op.value === "undo" ? entry.amount : result.amount;
      const extra = op.value === "undo" ? 0n : await overdueOf(owner, result);
      if (current !== serial || !box.isConnected) return;
      const customer = box.closest("article").querySelector("h2").textContent;
      details.append(node("strong", customer + " · #" + owner),
          node("p", action + " · " + taka(value) + " · " + (op.value === "pay" ? "New entry" :
              "Previous entry #" + entry.revision + " · " + taka(entry.amount))),
          ...(later && op.value === "pay" ? [] : [node("p", "New expiry " + date + " · Credit " + taka(result.credit))]));
      if (later && op.value === "pay") {
        // What stays unpaid keeps the day that the owner chose.
        const left = later.due > BigInt(amount) ? later.due - BigInt(amount) : 0n, list = document.createElement("dl"), months = Number(result.months);
        list.className = "sums";
        list.append(...laterLine("Months cleared", !months ? "None" : !left ? String(months) : months === 1 ? "1, the oldest" : months + ", the oldest"), ...laterLine("Still due", taka(left)));
        if (result.credit !== "0") list.append(...laterLine("Credit", taka(result.credit)));
        list.append(...laterLine(!left ? "New expiry" : later.on ? "Turns off after" : "Turned off after", left ? recordDate(later.last) : date));
        details.append(list);
        if (left) details.append(node("p", later.on ? "The day you chose stays. You can change it." : "The internet stays off until all is paid or you choose a later day."));
      }
      if (extra) details.append(node("p", "Overdue days " + taka(extra) + " · Months added " + result.months));
      if (op.value !== "undo" && result.months === "0" && !later) {
        const short = op.value === "pay" ? BigInt(entry.fee) - credit - BigInt(amount) : 0n;
        details.append(node("p", "Not enough for a month, so the expiry stays and the money waits as credit." +
          (short > 0n ? " " + taka(short) + " more is needed today." : "") +
          (overdue ? " To renew without charging the overdue days, choose Without overdue days under Calculate expiry." : "")));
      }
      if (request.method) details.append(node("p", request.method + (request.reference ? " · " + request.reference : "")));
      if (request.reference && op.value === "pay" && typeof referenceUsed === "function") {
        const twice = node("p", "");
        twice.className = "repeated";
        twice.hidden = true;
        details.append(twice);
        referenceUsed(request.reference).then(text => { twice.textContent = text; twice.hidden = !text; }, () => {});
      }
      const confirm = node("button", "Confirm");
      confirm.className = "primary";
      const cancel = node("button", "Back");
      cancel.onclick = () => { reset(); review.focus(); };
      confirm.onclick = async () => {
        if (current !== serial || !box.isConnected || confirm.disabled || confirming) return;
        clearTimeout(expiry);
        confirming = true;
        for (const field of [confirm, cancel, op, money, basis, method, reference]) field.disabled = true;
        const session = generation;
        let saved = false;
        try {
          closeCollection();
          const receipt = await post("confirm", {owner, approval:result.approval});
          saved = true;
          if (typeof staleOverview === "function") staleOverview();
          if (["owner","revision","day","op","amount","months","credit","fee","end","base"]
              .some(key => receipt[key] !== result[key])) throw new Error("Receipt mismatch");
          if (session !== generation) return;
          if (request.method) {
            const saved = await post("note", {owner, revision:receipt.revision});
            if (saved.method !== request.method || saved.reference !== request.reference)
              throw new Error("Receipt details mismatch");
          }
          const row = await post("customers", {after:String(BigInt(owner)-1n)});
          if (row?.id !== owner) throw new Error("Directory changed");
          const index = records.findIndex(item => item.row.id === owner);
          if (index < 0) throw new Error("Directory changed");
          const old = records[index].el;
          const fresh = card(row);
          records[index] = records.pop();
          old.replaceWith(fresh);
          filterCards();
          message.textContent = "Payment saved · Customer #" + owner + " · Receipt #" + receipt.revision;
          if (!fresh.hidden) fresh.querySelector(".billing button").click();
          if (op.value === "pay" && result.months === "0" && !later && typeof partialOffer === "function")
            partialOffer(fresh, row, BigInt(amount), fee);
        } catch (error) {
          // The router refused before it wrote anything, or took it back as a whole.
          if (session === generation && !saved && [400,404,409,507].includes(error.status)) {
            for (const field of [op, money, basis, method, reference]) field.disabled = false;
            reset();
            details.textContent = "The payment was not saved. " + (refused(error) ? error.message :
              "The account changed or the review is too old. Close the billing history and open it again.");
          } else if (session === generation || !csrf)
            leave(error.status === 403 && !saved ? "The payment was not saved." :
              "Outcome uncertain. Sign in again and check the ledger before retrying payment.");
        } finally {
          if (session === generation) confirming = false;
          if (activePayment === reset) activePayment = null;
        }
      };
      details.append(confirm, cancel);
      // The service is authoritative. Remove a stale button even on an idle tab.
      expiry = setTimeout(() => {
        if (current === serial && box.isConnected && !confirm.disabled) {
          reset();
          details.textContent = "Review expired. Review the payment again.";
        }
      }, 60000);
      cancel.focus();
    } catch (error) {
      if (current === serial) {
        reset();
        details.textContent = refused(error) ? error.message :
          "Could not verify the payment. The account may have changed. Close the billing history and open it again.";
      }
    }
  };
  // The visible name of each field equals the name a screen reader gets.
  function named(field) {
    const label = document.createElement("label");
    label.append(node("span", field.getAttribute("aria-label")), field);
    return label;
  }
  const kind = named(op);
  kind.hidden = op.options.length < 2;
  box.append(node("h3", "New entry"), due, kind, presets, named(money), named(basis), named(method), named(reference), review, details);
  return box;
}

const receipts = document.createElement("section");
receipts.className = "receipts";
const showReceipts = node("button", "Payment history");
showReceipts.setAttribute("aria-expanded", "false");
byId("directory").prepend(showReceipts, receipts);

function closeCollection() {
  showReceipts.setAttribute("aria-expanded", "false");
  receipts.replaceChildren();
}

showReceipts.onclick = () => {
  if (receipts.hasChildNodes()) return closeCollection();
  if (confirming) return;
  showReceipts.setAttribute("aria-expanded", "true");
  const filter = document.createElement("select");
  filter.setAttribute("aria-label", "Receipt status");
  ["All records", "Recorded", "Reversed"].forEach((name, i) => filter.add(new Option(name, String(i))));
  const owner = document.createElement("input");
  owner.setAttribute("aria-label", "Receipt customer ID");
  owner.inputMode = "numeric";
  owner.maxLength = 22;
  owner.placeholder = "Customer ID · KH-001";
  const query = document.createElement("input");
  query.placeholder = "Customer, method or reference";
  query.maxLength = 64;
  query.autocomplete = "off";
  query.setAttribute("aria-label", "Receipt search");
  const search = node("button", "Find receipts");
  const summary = document.createElement("div");
  summary.className = "collection-stats";
  const list = document.createElement("div");
  list.setAttribute("aria-live", "polite");
  const next = node("button", "Older receipts");
  const date = n => String(n).replace(/(....)(..)(..)/, "$3/$2/$1");
  const inputs = [owner, query, filter, search];
  const fields = node("div", "");
  fields.className = "receipt-find";
  list.className = "receipt-list";
  fields.append(...inputs);
  receipts.append(summary, fields, list, next);
  if (typeof receiptTools === "function") receipts.append(receiptTools(() => load()));
  async function load(token = "") {
    next.hidden = true;
    next.onclick = null;
    list.textContent = "Loading…";
    summary.replaceChildren();
    const raw = owner.value.trim().replace(/^(KH-|#)/i, "");
    if (owner.value && (!/^[0-9]+$/.test(raw) || BigInt(raw) < 1n || BigInt(raw) >= 2n**63n)) {
      list.textContent = "Enter a valid customer ID.";
      return;
    }
    const id = raw ? String(BigInt(raw)) : "0";
    for (const control of inputs) control.disabled = true;
    try {
      const page = await post("collection", {owner:id, filter:filter.value, next:token, query:query.value.trim()});
      if (!list.isConnected) return;
      const owners = [...new Set(page.rows.map(row => row.owner))], [known, ...notes] = await Promise.all([packaged ? customerRows(owners) :
        Promise.all(owners.map(id => post("customers", {after:String(BigInt(id) - 1n)}))).then(rows => new Map(rows.filter(Boolean).map(row => [row.id, row]))),
        ...page.rows.map(row => post("note", {owner:row.owner, revision:row.revision}))]);
      if (!list.isConnected) return;
      const names = new Map(owners.map(id => [id, known.get(id)?.name || ""]));
      page.rows.forEach((row, i) => { row.note = notes[i]; });
      const sum = (text, value) => {
        const cell = node("div", text + " ");
        cell.append(node("b", value));
        return cell;
      };
      summary.append(node("strong", "All accounts · " + date(page.today)), sum("Collected this month", taka(page.collected)),
                     sum("Due accounts", page.due), sum("Free plans", page.free), sum("Credit balance", taka(page.credit)));
      list.replaceChildren();
      for (const row of page.rows) {
        const item = document.createElement("section");
        item.className = row.reversed ? "receipt reversed" : "receipt";
        const label = names.get(row.owner);
        const paid = sum("Amount paid", taka(row.amount));
        paid.append(" · Months " + row.months);
        item.append(node("strong", (label ? label + " · " : "") + customerId(row.owner) +
                           " · #" + row.revision),
                    node("small", (row.reversed ? "Reversed" : "Recorded") +
                         (row.op === 2 ? " · Correction" : "") + " · " + date(row.day)),
                    paid,
                    node("div", "New end " + date(row.end) + " · Credit " + taka(row.credit)));
        if (row.note.method) item.append(node("div", row.note.method +
          (row.note.reference ? " · " + row.note.reference : "")));
        if (typeof pickReceipt === "function") pickReceipt(item, row);
        list.append(item);
      }
      if (!page.rows.length) list.append(node("p", "No matching receipts."));
      if (page.next) {
        next.onclick = () => load(page.next);
        next.hidden = false;
      }
    } catch {
      list.textContent = "Receipts unavailable or changed. Search again.";
    } finally {
      for (const control of inputs) control.disabled = false;
    }
  }
  owner.oninput = query.oninput = () => {
    list.replaceChildren();
    next.hidden = true;
    next.onclick = null;
  };
  owner.onkeydown = query.onkeydown = e => { if (e.key === "Enter") load(); };
  filter.onchange = search.onclick = () => load();
  load();
};

const addCustomer = node("button", "Add customer");
byId("directory").prepend(addCustomer);
if (packaged) {
  // native/panel/access.js replaces this text with the real state.
  const scope = node("div", "Internet access enforcement has not been checked.");
  scope.id = "scope";
  byId("filters").before(scope);
}
addCustomer.onclick = () => editCustomer("0");
let editor = null, editing = 0;
function closeEditor() {
  editing++;
  if (editor) {
    editor.close();
    editor.remove();
    editor = null;
  }
}
function rateControls(modal, controls, rates) {
  function choice(label, options, current) {
    const wrapper = node("label",label);
    const select = document.createElement("select");
    select.setAttribute("aria-label",label);
    for (const [value,text] of options) select.add(new Option(text,value));
    select.value = current;
    controls.push(select);
    wrapper.append(select);
    modal.append(wrapper);
    return select;
  }
  function limit(label, current) {
    const presets = ["10","20","25","50","100"];
    const select = choice(label, [["0","Unlimited"],...presets.map(v => [v,v+" Mbps"]),["custom","Custom"]],
      current==="0" || presets.includes(current) ? current : "custom");
    const custom = document.createElement("input");
    custom.setAttribute("aria-label",label+" · Custom Mbps");
    custom.inputMode = "numeric";
    custom.maxLength = 8;
    custom.value = select.value==="custom" ? current : "";
    controls.push(custom);
    modal.append(custom);
    select.onchange = () => { custom.hidden = select.value!=="custom"; };
    select.onchange();
    return () => select.value==="custom" ? (/^[1-9][0-9]{0,3}$/.test(whole(custom.value)) ? whole(custom.value) : "") : select.value;
  }
  const down = limit("Download",rates.down), up = limit("Upload",rates.up);
  const priority = choice("Priority",[["0","Normal"],["1","High"],["2","Low"]],rates.priority);
  return () => ({...rates,down:down(),up:up(),priority:priority.value});
}

// Colons while typing or pasting. The cursor stays behind the same digit. Text
// that cannot be an address stays as it is, so that the check can say so.
function macField(input) {
  input.addEventListener("input", event => {
    if (event.isComposing || !/^[0-9a-f:. -]*$/i.test(input.value)) return;
    const digits = text => text.replace(/[^0-9a-f]/gi, "");
    const all = digits(input.value).toUpperCase(), before = digits(input.value.slice(0, input.selectionStart)).length;
    if (all.length > 12) return;
    input.value = (all.match(/..?/g) || []).join(":");
    const at = before + Math.floor(Math.max(0, before - 1) / 2);
    input.setSelectionRange(at, at);
  });
}

function shiftDate(date, days) {
  return new Date(Date.parse(date) + days * 86400000).toISOString().slice(0, 10);
}

// address fills in a new device. With owner 0 it is offered after the customer is saved.
// faster opens the speed limits after the device is saved.
async function editCustomer(owner, {device,detach,terms,speed,address:known = "",faster = false} = {}) {
  if (confirming) return;
  discardPayment();
  const current = editing, creating = owner === "0";
  let profile, plan, codes;
  try {
    profile = await post("profile", {owner});
    if (terms || speed) {
      plan = await post(speed ? "rates" : "plan", {owner});
      if (plan.version !== profile.version) throw new Error("The details changed just now. Try again.");
    }
    // Without the present codes the plan can be changed all the same.
    if (terms && packaged && typeof readGuestCodes === "function") codes = await readGuestCodes().catch(() => null);
  } catch (error) {
    if (csrf && current === editing) message.textContent = !error.status ? error.message : error.status === 404 ?
      "This customer no longer exists. Sign in again to see the present list." : "Could not open these details. Try again.";
    return;
  }
  if (current !== editing || !csrf) return;
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor";
  modal.setAttribute("aria-label", "Customer details");
  const action = device && (detach ? "Detach device" : device.mac ? "Replace MAC" : "Add device");
  modal.append(node("h2", speed ? "Speed limits · " + customerId(owner) : terms ? "Plan · " + customerId(owner) : device ? action + " · " + customerId(owner) : creating ? "Add customer" : "Profile · " + customerId(owner)));
  const controls = [];
  function field(label, text, type, max) {
    const wrapper = node("label", label);
    const input = document.createElement("input");
    input.type = type;
    input.value = text;
    if (max) input.maxLength = max;
    wrapper.append(input);
    controls.push(input);
    modal.append(wrapper);
    return input;
  }
  let mac, first, name, phone, cap, blocked, forced, limits, code, readRates;
  if (speed) {
    modal.append(node("p", profile.name),node("p",packaged ?
      "Shared by all devices of the customer. Limits take effect while access enforcement is on, as shown above the customer list. Priority counts while customers share the line speed, see the System page." :
      "Lab settings only. No changes will be applied to the router."));
    readRates = rateControls(modal, controls, plan);
  } else if (terms) {
    modal.append(node("p", profile.name + " · Credit " + taka(plan.credit)));
  } else if (device) {
    modal.append(node("p", profile.name + (device.mac ? " · " + device.mac.match(/../g).join(":") : "")));
    if (detach) modal.append(node("p", "Previous usage history will be retained."));
    else {
      mac = field("New MAC address", known, "text", 17);
      mac.autocomplete = "off";
      mac.spellcheck = false;
      macField(mac);
      // A failed list never gets in the way of typing the address.
      if (typeof nearbyPicker === "function") nearbyPicker(mac).catch(() => {});
    }
  } else {
    if (creating && known) modal.append(node("p", "First the customer, then the device " + known + "."));
    // Room for more than is allowed, so that the check can say what is wrong.
    name = field("Full name", profile.name, "text", 200);
    phone = field("Phone (optional)", profile.phone, "tel", 40);
    cap = field("Device limit · 0 for unlimited", profile.cap, "text", 8);
    if (creating && !known) {
      first = field("Device MAC address (optional)", "", "text", 17);
      first.autocomplete = "off";
      first.spellcheck = false;
      macField(first);
      if (typeof nearbyPicker === "function") nearbyPicker(first).catch(() => {});
    }
  }
  if (cap) cap.inputMode = "numeric";
  let fee, end, grace, until;
  const graceEnd = () => /^[0-9]{1,4}$/.test(whole(grace.value)) && end.value ? shiftDate(end.value, Number(whole(grace.value))) : "";
  if (creating || terms) {
    fee = field("Monthly fee · 0 for free", terms ? plan.fee : "500", "text", 12);
    fee.inputMode = "numeric";
    const date = new Date(profile.today.replace(/(....)(..)(..)/, "$1-$2-$3T00:00:00Z"));
    const d = date.getUTCDate();
    date.setUTCDate(1);
    date.setUTCMonth(date.getUTCMonth()+2,0);
    date.setUTCDate(Math.min(d,date.getUTCDate())-1);
    end = field("Paid through", date.toISOString().slice(0,10), "date");
    end.min = "2000-01-01";
    end.max = "2199-12-31";
    grace = field("Grace days · 5, 7 or custom, -1 for unlimited", "5", "text", 8);
    // The router keeps days, so they also hold for the months after this one.
    until = field("Or pick the last day of grace", "", "date");
    if (terms) {
      end.value = plan.end.replace(/(....)(..)(..)/, "$1-$2-$3");
      grace.value = String(Number(plan.graceCode)-1);
      blocked = field("Block customer", "", "checkbox");
      forced = field("Mark as expired", "", "checkbox");
      blocked.checked = plan.blocked === "1";
      forced.checked = plan.forced === "1";
      modal.append(node("p", "After this change you cannot directly correct or reverse the previous payment. Credit stays unchanged."));
    }
    if (creating && packaged && typeof guestCodeFields === "function") code = guestCodeFields(modal, controls);
    if (codes) code = guestCodeFields(modal, controls, codes.get(owner), plan.fee !== "0");
    else if (codes === null) modal.append(node("p", "The guest codes could not be read. Close and open this again to set one."));
    if (creating && packaged) limits = field("Set speed limits and priority next", "", "checkbox");
    fee.oninput = () => {
      grace.disabled = until.disabled = whole(fee.value) === "0";
      code?.show(whole(fee.value) === "0");
    };
    grace.oninput = end.oninput = () => {
      until.value = graceEnd();
      until.min = end.value;
    };
    until.oninput = () => {
      const days = (Date.parse(until.value) - Date.parse(end.value)) / 86400000;
      grace.value = days >= 0 && days <= 9999 ? String(days) : "";
    };
    fee.oninput();
    grace.oninput();
  } else if (!device && !speed) modal.append(node("p", "Fee, credit and expiry stay unchanged."));
  const info = node("p", "");
  info.setAttribute("role", "status");
  const save = node("button", "Review details");
  const back = node("button", "Back");
  const cancel = node("button", "Close");
  let review = null, serial = 0, busy = false, expiry;
  function invalidate() {
    clearTimeout(expiry);
    serial++;
    review = null;
    info.textContent = "";
    back.hidden = true;
    save.disabled = false;
    save.textContent = "Review details";
  }
  invalidate();
  modal.oninput = invalidate;
  cancel.onclick = closeEditor;
  modal.oncancel = event => { event.preventDefault(); if (!busy) closeEditor(); };
  back.onclick = () => { invalidate(); (controls[0] || save).focus(); };
  const graceUntil = () => whole(fee.value) !== "0" && graceEnd() ? (Number(whole(grace.value)) === 1 ? " day" : " days") + ", until " + graceEnd() : "";
  // The first field that the router would refuse, by its name.
  function wrongField() {
    const number = (input, most) => /^(?:0|[1-9][0-9]{0,5})$/.test(whole(input.value)) && Number(whole(input.value)) <= most;
    if (name) {
      const text = name.value.trim(), over = Math.max(text.length - 50, Math.ceil((new TextEncoder().encode(text).length - 128) / 3));
      if (!text) return "Full name: enter a name.";
      if (over > 0) return "Full name: this is too long. Remove " + over + (over === 1 ? " letter" : " letters") + " or more.";
      const called = plain(phone.value).trim();
      if (called.length > 24) return "Phone: this is too long. The most is 24 characters.";
      if (!/^[+0-9 ().-]*$/.test(called)) return "Phone: use only numbers, spaces and + - ( ) .";
      if (!number(cap, 999)) return "Device limit: enter a whole number from 0 to 999. 0 means unlimited.";
    }
    if (!fee) return "";
    if (!number(fee, 999999)) return "Monthly fee: enter whole taka from 0 to 999999. 0 means free.";
    if (!end.value || end.value < end.min || end.value > end.max) return "Paid through: choose a date from 2000 to 2199.";
    if (whole(fee.value) !== "0" && until.value && until.value < end.value) return "Last day of grace: choose the paid through date or a later one.";
    if (whole(fee.value) !== "0" && whole(grace.value) !== "-1" && !number(grace, 9999))
      return "Grace days: enter a whole number from 0 to 9999, or -1 for unlimited.";
    return code?.problem() || "";
  }
  save.onclick = async () => {
    if (busy || current !== editing) return;
    const generationAtStart = generation;
    const address = (mac || first)?.value.trim().toUpperCase() || "";
    if ((mac || address) && !/^(?:[0-9A-F]{12}|[0-9A-F]{2}([:-])[0-9A-F]{2}(?:\1[0-9A-F]{2}){4})$/.test(address)) {
      info.textContent = "Check the MAC address.";
      return;
    }
    const wrong = wrongField();
    if (wrong) {
      info.textContent = wrong;
      return;
    }
    const price = fee ? whole(fee.value) : "0", free = price === "0";
    const data = speed ? readRates() : terms ? {owner, version:plan.version, revision:plan.revision, fee:price,
      end:end.value.replaceAll("-", ""), graceCode:free ? "6" : String(Number(whole(grace.value))+1),
      blocked:blocked.checked ? "1" : "0", forced:forced.checked ? "1" : "0"} : device ? {owner, version:profile.version, device:device.id, previous:device.mac,
      next:address.replace(/[:-]/g, "")} : {owner, version:profile.version, name:name.value.trim(), phone:plain(phone.value).trim(),
      cap:whole(cap.value), fee:price, end:creating ? end.value.replaceAll("-", "") : "0",
      grace:creating ? (free ? "5" : whole(grace.value)) : "0"};
    if (speed && (!data.down || !data.up)) {
      info.textContent = (data.down ? "Upload" : "Download") + ": enter 1 to 9999 Mbps or choose Unlimited.";
      return;
    }
    save.disabled = true;
    const attempt = serial;
    // Only the code is new. The router refuses a plan without a change.
    if (terms && code?.changed() && data.fee === plan.fee && data.end === plan.end && data.graceCode === plan.graceCode &&
        data.blocked === plan.blocked && data.forced === plan.forced) {
      const problem = await saveGuestCode(owner, code.value());
      if (attempt !== serial || current !== editing) return;
      save.disabled = false;
      if (problem) info.textContent = problem;
      else {
        closeEditor();
        message.textContent = customerId(owner) + " · Guest code " + (code.value() ? code.value() + " saved" : "removed");
      }
      return;
    }
    if (!review) {
      try {
        const result = await post(speed ? "rates-review" : terms ? "plan-review" : device ? "device-review" : "customer-review", data);
        if (attempt!==serial || current!==editing) return;
        review = result;
        const rate = v => v==="0" ? "Unlimited" : v+" Mbps";
        info.textContent = speed ? "Download " + rate(data.down) + " · Upload " + rate(data.up) +
          " · " + ["Normal","High","Low"][data.priority] : terms ? "Fee " + taka(plan.fee) + " → " + taka(data.fee) +
          " · Expiry " + end.value + " · Grace " + (Number(data.graceCode)-1) + graceUntil() +
          (blocked.checked ? " · Blocked" : " · Unblocked") +
          (forced.checked ? " · Forced expiry" : " · Normal expiry") +
          (!code?.changed() ? "" : code.value() ? " · Guest code " + code.value() : " · Guest code removed") :
          device ? action + " · " + (device.mac || "New") + " → " +
          (data.next || "Detached") : customerId(result.owner) + " · " + data.name + " · " +
          (data.phone || "No phone") + " · Devices " + (data.cap==="0" ? "Unlimited" : data.cap) +
          (creating ? " · " + taka(data.fee) + " · " + end.value + " · Grace " + data.grace + graceUntil() + (code?.value() ? " · Guest code " + code.value() : "") + (first && address ? " · then device " + address : "") : "");
        save.textContent = "Confirm";
        back.hidden = false;
        // The router forgets a review after a minute. Take the button away before that.
        expiry = setTimeout(() => {
          if (attempt!==serial || current!==editing || busy) return;
          invalidate();
          info.textContent = "Review expired. Review again.";
        }, 55000);
      } catch (error) {
        if (attempt===serial) info.textContent = refused(error) ? error.message : speed ?
          "Change the speed limits or reopen the latest details." : terms ?
          "The router did not accept this. Change at least one value. If you did, the plan changed meanwhile: close and open it again." : device ?
          "Check the MAC address, device limit and current binding." : creating ? "The router did not accept this. Check the name for unusual signs." :
          "The router did not accept this. The device limit cannot be below the registered devices. If it is not, the details changed meanwhile: close and open them again.";
      } finally {
        if (attempt===serial) save.disabled = false;
      }
      return;
    }
    clearTimeout(expiry);
    busy = confirming = true;
    let saved = false;
    for (const el of [...controls,back,cancel]) el.disabled = true;
    try {
      const result = await post("customer-confirm", review);
      saved = true;
      if (typeof staleOverview === "function") staleOverview();
      if (result.owner !== review.owner) throw new Error("Customer mismatch");
      closeCollection();
      const row = await post("customers", {after:String(BigInt(result.owner)-1n)});
      if (!row || row.id !== result.owner) throw new Error("Customer changed");
      // The customer is saved. A code that is refused can be given again on the card.
      const unsaved = code?.changed() ? await saveGuestCode(row.id, code.value()) : "";
      closeEditor();
      // A filter could hide the new customer.
      if (creating && (find.value || accountState.value)) {
        find.value = accountState.value = "";
        changeFilters();
      }
      const index = records.findIndex(item => item.row.id === row.id);
      if (index < 0) {
        placeCard(row);
        if (more.hidden) cursor = row.id;
      } else {
        const old = records[index].el;
        const fresh = card(row);
        records[index] = records.pop();
        old.replaceWith(fresh);
      }
      filterCards();
      message.textContent = customerId(row.id) + " · Saved" + (unsaved ? ". Guest code not saved: " + unsaved : "");
      if (creating) records.find(item => item.row.id === row.id).el.scrollIntoView({block:"center"});
      if (device && typeof nearby !== "undefined" && !nearby.hidden) loadNearby();
      const next = known || (first ? address : "");
      if (creating && next) {
        confirming = false;
        editCustomer(row.id, {device:{id:"0",mac:""}, address:next, faster:limits?.checked});
      } else if (limits?.checked || faster) {
        confirming = false;
        editCustomer(row.id, {speed:true});
      }
    } catch (error) {
      if (generationAtStart===generation && !saved && [400,404,409,507].includes(error.status)) {
        // Refused before anything was written. Keep what was typed.
        busy = false;
        for (const el of [...controls,back,cancel]) el.disabled = false;
        if (fee) fee.oninput();
        invalidate();
        info.textContent = refused(error) ? error.message :
          "Nothing was saved. The details changed meanwhile. Review again. If that fails, close and open them again.";
      } else if (generationAtStart===generation || !csrf)
        leave(error.status===403 && !saved ? "Nothing was saved." : "Outcome uncertain. Sign in again and check customer details.");
    } finally {
      if (generationAtStart===generation) confirming = false;
    }
  };
  modal.append(info, save, back, cancel);
  document.body.append(modal);
  modal.showModal();
  (controls[0] || save).focus();
}

// Keep revisions opaque. A 64-bit database revision may exceed Number.MAX_SAFE_INTEGER.
const portalButton = node("button", "Billing portal");
addCustomer.after(portalButton);
function hexBytes(bytes) {
  return Array.from(bytes, b => b.toString(16).padStart(2,"0")).join("");
}
async function portalFrame(action, data, size, current) {
  if (!csrf || current !== editing) throw new Error("Editor closed");
  const {frame} = await post("portal-" + action, {frame:data});
  if (current !== editing || typeof frame !== "string" || frame.length !== size*2 ||
      !/^[0-9a-f]+$/.test(frame)) throw new Error("Invalid portal reply");
  return frame;
}
// The standard texts of policy/portal_settings.c: grace period, expired and new device.
const portalStandard = {3:"বিল পরিশোধের সময় হয়েছে",
  4:"প্রিয় {name}, আপনার বিল পরিশোধের তারিখ ছিল {due}। {days} দিন পার হয়ে গেছে। সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।",
  5:"ইন্টারনেটের মেয়াদ শেষ",
  6:"আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।",
  8:"আপনার ইন্টারনেট এখনও সচল হয়নি", 9:"আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।", 10:"10"};
// Stored in place of the standard message of the grace period. Earlier packages know no other.
const portalFirst = "আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।";
const portalOffset = n => n.toString(16).padStart(4,"0");
async function readPortal(current) {
  let revision = "0".repeat(16), bytes;
  for (let i=0; !bytes || i<bytes.length; i+=200) {
    const frame = await portalFrame("read",revision + portalOffset(i),210,current);
    const rev = frame.slice(0,16), total = parseInt(frame.slice(16,20),16);
    if (!total || total>5150 || /^0+$/.test(rev) ||
        (i && (revision!==rev || bytes.length!==total))) throw new Error("Settings changed");
    if (!i) bytes = new Uint8Array(total);
    revision = rev;
    const end = 20 + 2*Math.min(total-i,200);
    if (/[^0]/.test(frame.slice(end))) throw new Error("Invalid padding");
    bytes.set(frame.slice(20,end).match(/../g).map(h => parseInt(h,16)),i);
  }
  const values = new TextDecoder("utf-8",{fatal:true,ignoreBOM:true}).decode(bytes).split("\x1f");
  if (values.length===8) values.push(portalStandard[8],portalStandard[9]);
  if (values.length===10) values.push(portalStandard[10]);
  if (values.length!==11 || !["0","1"].includes(values[7]) || !/^([5-9]|[1-5]\d|60)$/.test(values[10])) throw new Error("Invalid fields");
  if (values[4]===portalFirst) values[4] = portalStandard[4];
  return {revision,values};
}
// Standard texts and times of the last fields are left out, so earlier packages can read the row.
function portalPayload(values) {
  const parts = [...values];
  if (parts[4]===portalStandard[4]) parts[4] = portalFirst;
  if (parts[10]===portalStandard[10]) parts.pop();
  if (parts.length===10 && [8,9].every(i => parts[i]===portalStandard[i])) parts.length = 8;
  return parts.join("\x1f");
}
const bengaliDigits = n => String(n).replace(/\d/g,d => "০১২৩৪৫৬৭৮৯"[d]);
// The words of policy/portal_page.c. left is -1 without a last day.
function portalFill(text, sample) {
  const own = {name:sample.name, bill:"৳" + sample.bill, date:sample.date, due:sample.due,
    days:bengaliDigits(sample.days), left:sample.left<0 ? "সীমাহীন" : bengaliDigits(sample.left)};
  return text.replace(/(আগামী )?\{left\} দিনের মধ্যে|\{days\} দিন পার হ(?:\u09df|\u09af\u09bc)ে গেছে|\{(name|bill|date|due|days|left)\}/g, (all,next,key) => {
    if (key) return own[key];
    if (all.includes("{left}") ? sample.left<=0 : !sample.days)
      return !all.includes("{left}") ? "আজই শেষ তারিখ" : sample.left ? "যত দ্রুত সম্ভব" : "আজকের মধ্যে";
    return all.replace("{left}",own.left).replace("{days}",own.days);
  });
}
// The reason why these values cannot be used, or nothing.
function portalProblem(data) {
  for (const text of data.slice(3,7)) {
    const unknown=text.match(/\{(?!name\}|bill\}|date\}|due\}|days\}|left\})[^{}]*\}/);
    if (unknown) return "Unknown placeholder "+unknown[0]+". Use the insert buttons.";
  }
  if (data.some(s=>s.includes("\x1f"))) return "Text contains invalid characters.";
  if (/\{(name|bill|date|due|days|left)\}/.test(data[8]+data[9]))
    return "New device texts cannot include placeholders such as {name}. The router does not know this customer yet.";
  if (/\{left\}/.test(data[5]+data[6])) return "Expiry texts cannot include {left}. No days are left then.";
  if (!/^([5-9]|[1-5]\d|60)$/.test(data[10])) return "Close after must be a whole number from 5 to 60.";
  if (new TextEncoder().encode(portalPayload(data)).length>5150)
    return "All texts together are too long. Shorten one of the messages.";
  return "";
}
async function reviewPortal(current,revision,payload) {
  const bytes = new TextEncoder().encode(payload);
  let token = "0".repeat(32);
  for (let i=0; i<bytes.length; i+=100) {
    const chunk = bytes.subarray(i,i+100);
    token = await portalFrame("review",revision + portalOffset(i) +
      (i+chunk.length===bytes.length ? "01" : "00") + token + hexBytes(chunk),16,current);
  }
  return token;
}

portalButton.onclick = async () => {
  if (confirming) return;
  discardPayment();
  const current = editing;
  let settings;
  try {
    settings = await readPortal(current);
  }
  catch {
    if (current===editing) message.textContent = "Settings unavailable. Reopen to retry.";
    return;
  }
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor portal-editor";
  modal.setAttribute("aria-label","Billing portal");
  modal.append(node("h2","Billing portal"),node("p",packaged ?
    "What customers see on the Wi-Fi portal while the portal service is turned on." : "Lab only."));
  const labels = ["Network name","Support phone (optional)","Payment instructions (optional)",
    "Reminder title","Reminder message","Expiry title","Expiry message","Show customer phone",
    "New device title","New device message","Close after (5 to 60 seconds)"];
  const limits = [30,24,180,90,650,90,650,0,90,650,2];
  const fields = labels.map((label,i) => {
    const wrapper = node("label",label);
    const input = document.createElement([2,4,6,9].includes(i) ? "textarea" : "input");
    if (i>=2 && i!==7 && i!==10) input.lang = "bn";
    if (i===7) {
      input.type = "checkbox";
      input.checked = settings.values[i]==="1";
    } else {
      input.maxLength = limits[i];
      input.value = settings.values[i];
      if (i===1) input.type = "tel";
      if (i===10) Object.assign(input,{type:"number",min:5,max:60,step:1,inputMode:"numeric"});
      if (input.tagName==="TEXTAREA") input.rows = i===2 ? 3 : 5;
    }
    wrapper.append(input);
    return input;
  });
  const info = node("p",""), preview = node("div",""), ask = node("div","");
  info.setAttribute("role","status");
  preview.className = "portal-phones";
  // Buttons that write a placeholder where the cursor is, or was last, in the title or the message.
  function inserts(name,pair,tokens) {
    const row = node("div","");
    let target = pair[1];
    row.className = "inserts";
    row.setAttribute("role","group");
    row.setAttribute("aria-label","Insert into " + name);
    for (const field of pair) field.onfocus = () => { target = field; };
    for (const [label,token] of tokens) {
      const button = node("button",label);
      button.type = "button";
      button.title = token;
      button.onclick = () => {
        const from = target.selectionStart, to = target.selectionEnd;
        if (target.value.length-(to-from)+token.length > target.maxLength) {
          info.textContent = "This text is full. Shorten it first.";
          return;
        }
        target.setRangeText(token,from,to,"end");
        target.focus();
        invalidate();
      };
      row.append(button);
    }
    return row;
  }
  const common = [["Name","{name}"],["Bill","{bill}"],["Due date","{due}"],["Days passed","{days}"]];
  const group = (title,text,...parts) => {
    const box = node("section","");
    box.append(node("h3",title),node("p",text),...parts);
    return box;
  };
  const at = i => fields[i].parentNode;
  // The wording that the owner chose on 2026-12-31. Save is still needed.
  const short = node("button","Use the short message");
  short.type = "button";
  short.onclick = () => {
    fields[4].value = "আপনার ইন্টারনেট বিল বকেয়া রয়েছে। সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।";
    fields[4].dispatchEvent(new Event("input",{bubbles:true}));
  };
  modal.append(at(0),at(1),at(2),at(7),
    group("Grace period","Shown each time the customer joins the Wi-Fi, until the bill is paid. The internet keeps working. Needs Access by plan.",
      inserts("reminder text",[fields[3],fields[4]],[...common,["Days left","{left}"],["Last day","{date}"]]),at(3),at(4),short,at(10)),
    group("Expired","Shown when the grace period is over and the internet is off.",
      inserts("expiry text",[fields[5],fields[6]],common),at(5),at(6)),
    group("New device","Shown to a device that is not registered yet, with a red icon and the support phone.",at(8),at(9)));
  const show = node("button","Preview"), save = node("button","Save"), reset = node("button","Reset to default");
  const cancel = node("button","Close"), yes = node("button","Reset and save"), no = node("button","Keep my texts");
  let busy=false, drawn=0;
  function invalidate() {
    drawn++;
    preview.replaceChildren();
    ask.hidden = true;
    info.textContent = "";
  }
  function lock(state) {
    busy = state;
    for (const field of modal.querySelectorAll("input,textarea,button")) field.disabled = state;
  }
  const values = () => fields.map((f,i) => i===7 ? (f.checked ? "1" : "0") : i===10 ? String(Number(f.value)) : f.value);
  modal.oninput = invalidate;
  modal.oncancel = e => { e.preventDefault(); if (!busy) closeEditor(); };
  cancel.onclick = closeEditor;
  show.onclick = async () => {
    invalidate();
    const data = values(), attempt = drawn;
    if ((info.textContent = portalProblem(data))) return;
    info.textContent = "Reading…";
    let pages;
    try { pages = await portalPhones(data); } catch { /* shown below */ }
    if (attempt !== drawn || !modal.isConnected) return;
    info.textContent = pages ? "" : "The sample pages could not be read. Try again.";
    if (!pages) return;
    preview.append(...pages);
    preview.scrollIntoView({block:"start"});
  };
  save.onclick = async () => {
    invalidate();
    const data = values();
    if ((info.textContent = portalProblem(data))) return;
    lock(true);
    let approval;
    try {
      approval = await reviewPortal(current,settings.revision,portalPayload(data));
      await portalFrame("confirm",approval,8,current);
      closeEditor();
      message.textContent = "Billing portal saved.";
    } catch (error) {
      info.textContent = approval ? "Save unconfirmed. Reopen and check settings." : refused(error) ? error.message :
        "Check text and phone. Reopen if another user saved changes.";
    } finally { lock(false); }
  };
  reset.onclick = () => {
    invalidate();
    ask.hidden = false;
    yes.focus();
  };
  no.onclick = invalidate;
  yes.onclick = () => {
    for (const [i,text] of Object.entries(portalStandard)) fields[i].value = text;
    save.onclick();
  };
  yes.className = "danger";
  ask.setAttribute("role","group");
  ask.setAttribute("aria-label","Reset to default");
  ask.append(node("p","Replace the texts of all three pages and the closing time by the standard ones? Your own texts are lost. " +
    "Network name, phone and payment instructions stay."),yes,no);
  invalidate();
  modal.append(info,show,save,reset,cancel,ask,preview);
  document.body.append(modal);
  modal.showModal();
};

// Beside the editor: the three pages whose words can be changed.
async function portalPhones(data) {
  const words = wordOf(await readWords()), figures = [];
  for (const [title,page] of [["Grace period · sample customer","Grace"],["Expired · sample customer","Expired"],["New device","New device"]]) {
    const box = node("figure","");
    box.append(node("figcaption",title),sampleCopy(await readSample(portalPages[page],true),data,words));
    figures.push(box);
  }
  return figures;
}

// Show what replacing the live records with a copy would change.
function ledgerImpact(frame, extra) {
  const values=(frame.slice(32,368)+extra+frame.slice(368)).match(/.{16}/g).map(value =>
    BigInt("0x"+value).toLocaleString("en-GB"));
  const rows=[], people=(n,text,rest) => {
    if (n!=="0") rows.push(node("p",text+n+(n==="1" ? " customer who is " : " customers who are ")+rest));
  };
  // A deleted customer counts as absent, see backend/impact.c.
  people(values[0],"Comes back: ","not in your list now, for example deleted. Name, phone and devices return.");
  people(values[1],"Goes away: ","in your list now but not in this copy.");
  rows.push(node("p","Active receipt total now ৳"+values[27]+". In copy ৳"+values[28]+"."));
  const names=["Customers","Devices","Ledger entries","Active receipts","Payment details and notes","Speed limits","Change history","Settings and device names","Notice acknowledgements"];
  names.forEach((name,i) => {
    const line=node("p","");
    line.append(node("strong",name),node("br",""),node("span",
      "Added "+values[3*i]+" · Removed "+values[3*i+1]+" · Changed "+values[3*i+2]));
    rows.push(line);
  });
  return rows;
}

// These controls exist only in the authenticated, isolated payment lab.
const ledgerButton = node("button","Backup");
if (!packaged) portalButton.after(ledgerButton);
ledgerButton.onclick = () => {
  if (confirming) return;
  discardPayment();
  const current = editing;
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor ledger-editor";
  modal.setAttribute("aria-label","Billing backup");
  const copy = node("button","Create backup");
  const review = node("button","Review changes");
  const stage = node("button","Prepare separate copy");
  const cancel = node("button","Close");
  const summary = node("section","");
  const info = node("p","");
  info.setAttribute("role","status");
  stage.hidden = true;
  let token="", busy=false;
  function lock(value) {
    busy=value;
    for (const item of [copy,review,stage,cancel]) item.disabled=value;
  }
  function show(frame,extra) {
    summary.append(...ledgerImpact(frame,extra));
    token=frame.slice(0,32);
    stage.hidden=false;
  }
  async function run(action) {
    if (busy || !csrf || current!==editing || (action==="stage" && !token)) return;
    const data=action==="stage" ? token : "01";
    token="";
    stage.hidden=true;
    summary.replaceChildren();
    lock(true);
    info.textContent="Checking…";
    try {
      const {frame}=await post("ledger-"+action,{frame:data});
      if (current!==editing) return;
      if (action==="review") {
        if (typeof frame!=="string" || !/^[0-9a-f]{400}$/.test(frame)) throw new Error();
        const {frame:extra}=await post("ledger-extra",{frame:frame.slice(0,32)});
        if (current!==editing) return;
        if (typeof extra!=="string" || !/^[0-9a-f]{96}$/.test(extra)) throw new Error();
        show(frame,extra);
        info.textContent="Restoring would change these records. The next step only prepares a separate copy.";
      } else {
        if (frame!=="01") throw new Error();
        info.textContent=action==="copy" ? "Backup saved. Review changes now." :
          "Separate copy ready. Live records unchanged.";
      }
    } catch {
      if (current!==editing) return;
      info.textContent=action==="stage" ? "Copy unavailable. Review changes again." :
        action==="copy" ? "Could not save a new backup. Review changes if a previous copy exists." :
        "Could not verify. Create a backup first.";
    } finally { lock(false); }
  }
  copy.onclick=()=>run("copy");
  review.onclick=()=>run("review");
  stage.onclick=()=>run("stage");
  cancel.onclick=async ()=>{
    if (busy) return;
    if (token) {
      lock(true);
      try {
        const reply=await post("ledger-cancel",{frame:token});
        if (reply.frame!=="01") throw new Error();
      } catch {
        if (current===editing) message.textContent="Cancellation unconfirmed. End the session.";
      }
    }
    if (current===editing) closeEditor();
  };
  modal.oncancel=e=>{ e.preventDefault(); if (!busy) cancel.click(); };
  modal.append(node("h2","Billing backup"),
    node("p","The lab allows one backup and one separate copy. Live records and existing copies stay unchanged. The separate traffic database is excluded."),
    copy,review,info,summary,stage,cancel);
  document.body.append(modal);
  modal.showModal();
};
