// Refused with a reason of its own: no reliable clock, or a full storage.
const refused = error => error.status === 409 || error.status === 507;
// Only the separate payments lab loads this entry point. Never expose a
// writable route through a directory-only or read-only report listener.
if (typeof panelBody === "function") {
  const standardBody = panelBody;
  panelBody = function paymentBody(route, data) {
    if (["usage-status", "access-status", "nearby", "check", "seen", "find", "usage-totals", "usage-hours", "services", "service-set", "wifi", "dhcp", "restart", "preview", "usage-keep", "mode", "uplink", "radio", "guest", "line", "ledger-copy", "ledger-list", "ledger-restore", "ledger-review", "ledger-stage", "ledger-extra", "ledger-cancel", "ledger-delete", "portal-read", "portal-review", "portal-confirm"].includes(route)) return data.frame;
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
  basis.add(new Option("Automatic", "auto"));
  basis.add(new Option("From previous expiry", "paid"));
  const presets = document.createElement("div");
  presets.className = "month-options";
  for (const months of [1, 3, 6, 12]) {
    const quick = node("button", months + (months === 1 ? " month" : " months"));
    quick.onclick = async () => {
      if (confirming) return;
      reset();
      const current = serial;
      money.value = "";
      review.disabled = true;
      try {
        const quote = await post("quote", {owner, value:String(months), unit:"months", basis:basis.value});
        if (serial !== current || !box.isConnected) return;
        if (quote.revision !== entry.revision) throw new Error("Changed revision");
        money.value = quote.amount;
        details.textContent = months + (months === 1 ? " month · " : " months · ") + taka(quote.amount);
      } catch (error) {
        if (serial === current) details.textContent = refused(error) ? error.message :
          "Review the latest balance again.";
      } finally {
        if (serial === current) review.disabled = false;
      }
    };
    presets.append(quick);
  }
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
      if (field.parentElement !== box) field.parentElement.hidden = field.hidden;
    }
    if (activePayment === reset) activePayment = null;
  }
  box.oninput = reset;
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
    const fee = BigInt(entry.fee), credit = op.value === "pay" ? BigInt(entry.credit) : 0n;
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
      const customer = box.closest("article").querySelector("h2").textContent;
      details.append(node("strong", customer + " · #" + owner),
          node("p", action + " · " + taka(value) + " · " + (op.value === "pay" ? "New entry" :
              "Previous entry #" + entry.revision + " · " + taka(entry.amount))),
          node("p", "New expiry " + date + " · Credit " + taka(result.credit)));
      if (request.method) details.append(node("p", request.method + (request.reference ? " · " + request.reference : "")));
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
  box.append(node("h3", "New entry"), kind, presets, named(money), named(basis), named(method), named(reference), review, details);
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
      const names = new Map();
      for (const row of page.rows) {
        row.note = await post("note", {owner:row.owner, revision:row.revision});
        if (!list.isConnected) return;
        if (names.has(row.owner)) continue;
        const customer = await post("customers", {after:String(BigInt(row.owner)-1n)});
        if (!list.isConnected) return;
        names.set(row.owner, customer?.id === row.owner ? customer.name : "");
      }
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

// address fills in a new device. With owner 0 it is offered after the customer is saved.
// faster opens the speed limits after the device is saved.
async function editCustomer(owner, {device,detach,terms,speed,address:known = "",faster = false} = {}) {
  if (confirming) return;
  discardPayment();
  const current = editing, creating = owner === "0";
  let profile, plan;
  try {
    profile = await post("profile", {owner});
    if (terms || speed) {
      plan = await post(speed ? "rates" : "plan", {owner});
      if (plan.version !== profile.version) throw new Error("The details changed just now. Try again.");
    }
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
  let mac, first, name, phone, cap, blocked, forced, limits, readRates;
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
  let fee, end, grace;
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
    if (terms) {
      end.value = plan.end.replace(/(....)(..)(..)/, "$1-$2-$3");
      grace.value = String(Number(plan.graceCode)-1);
      blocked = field("Block customer", "", "checkbox");
      forced = field("Mark as expired", "", "checkbox");
      blocked.checked = plan.blocked === "1";
      forced.checked = plan.forced === "1";
      modal.append(node("p", "After this change you cannot directly correct or reverse the previous payment. Credit stays unchanged."));
    }
    if (creating && packaged) limits = field("Set speed limits and priority next", "", "checkbox");
    fee.oninput = () => { grace.disabled = whole(fee.value) === "0"; };
    fee.oninput();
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
    if (whole(fee.value) !== "0" && whole(grace.value) !== "-1" && !number(grace, 9999))
      return "Grace days: enter a whole number from 0 to 9999, or -1 for unlimited.";
    return "";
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
    if (!review) {
      try {
        const result = await post(speed ? "rates-review" : terms ? "plan-review" : device ? "device-review" : "customer-review", data);
        if (attempt!==serial || current!==editing) return;
        review = result;
        const rate = v => v==="0" ? "Unlimited" : v+" Mbps";
        info.textContent = speed ? "Download " + rate(data.down) + " · Upload " + rate(data.up) +
          " · " + ["Normal","High","Low"][data.priority] : terms ? "Fee " + taka(plan.fee) + " → " + taka(data.fee) +
          " · Expiry " + end.value + " · Grace " + (Number(data.graceCode)-1) +
          (blocked.checked ? " · Blocked" : " · Unblocked") +
          (forced.checked ? " · Forced expiry" : " · Normal expiry") :
          device ? action + " · " + (device.mac || "New") + " → " +
          (data.next || "Detached") : customerId(result.owner) + " · " + data.name + " · " +
          (data.phone || "No phone") + " · Devices " + (data.cap==="0" ? "Unlimited" : data.cap) +
          (creating ? " · " + taka(data.fee) + " · " + end.value + " · Grace " + data.grace + (first && address ? " · then device " + address : "") : "");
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
      message.textContent = customerId(row.id) + " · Saved";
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
// The standard texts of policy/portal_settings.c. They are not stored, so earlier packages can read the row.
const portalStart = ["আপনার ইন্টারনেট এখনও সচল হয়নি", "আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।"];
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
  if (values.length===8) values.push(...portalStart);
  if (values.length!==10 || !["0","1"].includes(values[7])) throw new Error("Invalid fields");
  return {revision,values};
}
function portalPayload(values) {
  return values.slice(0,portalStart.every((text,i) => text===values[8+i]) ? 8 : 10).join("\x1f");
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
  try { settings = await readPortal(current); }
  catch {
    if (current===editing) message.textContent = "Settings unavailable. Reopen to retry.";
    return;
  }
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor portal-editor";
  modal.setAttribute("aria-label","Billing portal");
  modal.append(node("h2","Billing portal"),node("p",(packaged ?
    "Saved for the customer portal. Customers see it while the portal service is turned on." : "Lab only.") +
    " Reminder and expiry texts can include {name}, {bill} and {date}. A device that is not registered yet sees the new device texts with a red icon and the support phone."));
  const labels = ["Network name","Support phone (optional)","Payment instructions (optional)",
    "Reminder title","Reminder message","Expiry title","Expiry message","Show customer phone",
    "New device title","New device message"];
  const limits = [30,24,180,90,650,90,650,0,90,650];
  const fields = labels.map((label,i) => {
    const wrapper = node("label",label);
    const input = document.createElement([2,4,6,9].includes(i) ? "textarea" : "input");
    if (i>=2 && i!==7) input.lang = "bn";
    if (i===7) {
      input.type = "checkbox";
      input.checked = settings.values[i]==="1";
    } else {
      input.maxLength = limits[i];
      input.value = settings.values[i];
      if (i===1) input.type = "tel";
      if (input.tagName==="TEXTAREA") input.rows = 4;
    }
    wrapper.append(input);
    return input;
  });
  for (const i of [0,1,8,9,2,3,4,5,6,7]) modal.append(fields[i].parentNode);
  const info = node("p",""), preview = node("section","");
  info.setAttribute("role","status");
  const review = node("button","Preview and review"), save = node("button","Confirm save");
  const cancel = node("button","Close");
  let approval, snapshot, busy=false;
  function invalidate() {
    approval = snapshot = null;
    preview.replaceChildren();
    save.hidden = true;
    info.textContent = "";
  }
  function lock(state) {
    busy = state;
    for (const field of [...fields,review,save,cancel]) field.disabled = state;
  }
  const values = () => fields.map((f,i) => i===7 ? (f.checked ? "1" : "0") : f.value);
  modal.oninput = invalidate;
  modal.oncancel = e => { e.preventDefault(); if (!busy) closeEditor(); };
  cancel.onclick = closeEditor;
  review.onclick = async () => {
    invalidate();
    const data = values();
    if (data.some(s=>s.includes("\x1f"))) {
      info.textContent = "Text contains invalid characters.";
      return;
    }
    if (/\{(name|bill|date)\}/.test(data[8]+data[9])) {
      info.textContent = "New device texts cannot include {name}, {bill} or {date}. The router does not know this customer yet.";
      return;
    }
    const raw = portalPayload(data);
    if (new TextEncoder().encode(raw).length>5150) {
      info.textContent = "All texts together are too long. Shorten one of the messages.";
      return;
    }
    lock(true);
    try {
      approval = await reviewPortal(current,settings.revision,raw);
      snapshot = raw;
      preview.append(node("h3",data[0]),node("p","Template preview · Customer details are inserted later"));
      for (const i of [8,3,5]) preview.append(node("h4",data[i]),node("p",data[i+1]));
      preview.append(node("p",data[2] || "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।"),
        node("p",data[1] || "No support phone"),node("p",data[7]==="1" ? "Customer phone visible" : "Customer phone hidden"));
      save.hidden = false;
      preview.scrollIntoView({block:"start"});
    } catch (error) {
      info.textContent = refused(error) ? error.message :
        "Check text and phone. Reopen if another user saved changes.";
    } finally { lock(false); }
  };
  save.onclick = async () => {
    if (!approval || snapshot!==portalPayload(values())) return invalidate();
    lock(true);
    try {
      await portalFrame("confirm",approval,8,current);
      closeEditor();
      message.textContent = "Billing portal saved.";
    } catch {
      invalidate();
      info.textContent = "Save unconfirmed. Reopen and check settings.";
    } finally { lock(false); }
  };
  invalidate();
  modal.append(info,review,preview,save,cancel);
  document.body.append(modal);
  modal.showModal();
};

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
  const names=["Customers","Devices","Ledger entries","Active receipts","Payment details","Speed limits","Change history","Portal settings","Notice acknowledgements"];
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
