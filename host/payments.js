// Only the separate payments lab loads this entry point. Never expose a
// writable route through a directory-only or read-only report listener.
if (typeof panelBody === "function") {
  const standardBody = panelBody;
  panelBody = function paymentBody(route, data) {
    if (["ledger-copy", "ledger-review", "ledger-stage", "ledger-extra", "ledger-cancel", "portal-read", "portal-review", "portal-confirm"].includes(route)) return data.frame;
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
      const replace = node("button", "MAC বদলান");
      const detach = node("button", "ডিভাইস সরান");
      replace.onclick = () => editCustomer(customer.id, {device:entry});
      detach.onclick = () => editCustomer(customer.id, {device:entry,detach:true});
      row.append(address, replace, detach);
      return row;
    });
  const attach = node("button", "ডিভাইস যোগ করুন");
  attach.onclick = () => editCustomer(customer.id, {device:{id:"0",mac:""}});
  article.append(attach);
  const edit = node("button", "প্রোফাইল সম্পাদনা");
  edit.onclick = () => editCustomer(customer.id);
  const terms = node("button", "প্ল্যান ও অ্যাক্সেস");
  terms.onclick = () => editCustomer(customer.id, {terms:true});
  const speed = node("button", "গতিসীমা");
  speed.onclick = () => editCustomer(customer.id, {speed:true});
  article.append(edit, terms, speed);
  article.append(billingHistory(customer.id));
  return article;
};

function paymentActions(owner, entry) {
  const box = document.createElement("div");
  box.className = "quote";
  const op = document.createElement("select");
  op.setAttribute("aria-label", "লেনদেন");
  op.add(new Option("পেমেন্ট", "pay"));
  if (entry.op === "1" || entry.op === "2") {
    op.add(new Option("সংশোধন", "correct"));
    op.add(new Option("পেমেন্ট বাতিল", "undo"));
  }
  const money = document.createElement("input");
  money.setAttribute("aria-label", "টাকার পরিমাণ");
  money.inputMode = "numeric";
  money.placeholder = "পূর্ণ টাকায় লিখুন";
  money.maxLength = 19;
  const basis = document.createElement("select");
  basis.setAttribute("aria-label", "মেয়াদ গণনা");
  basis.add(new Option("স্বয়ংক্রিয়", "auto"));
  basis.add(new Option("আগের মেয়াদ থেকে", "paid"));
  const presets = document.createElement("div");
  presets.className = "month-options";
  for (const months of [1, 3, 6, 12]) {
    const quick = node("button", months + " মাস");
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
        details.textContent = months + " মাস · ৳" + quote.amount;
      } catch {
        if (serial === current) details.textContent = "সর্বশেষ হিসাব আবার দেখুন।";
      } finally {
        if (serial === current) review.disabled = false;
      }
    };
    presets.append(quick);
  }
  const method = document.createElement("select");
  method.setAttribute("aria-label", "পেমেন্টের মাধ্যম");
  for (const label of ["Cash", "bKash", "Nagad", "Bank", "Other"]) method.add(new Option(label));
  const reference = document.createElement("input");
  reference.setAttribute("aria-label", "রেফারেন্স");
  reference.placeholder = "রেফারেন্স (ঐচ্ছিক)";
  reference.maxLength = 64;
  reference.autocomplete = "off";
  const review = node("button", "হিসাব যাচাই করুন");
  const details = document.createElement("div");
  details.setAttribute("role", "status");
  let serial = 0, expiry;
  function reset() {
    clearTimeout(expiry);
    serial++;
    details.replaceChildren();
    review.disabled = false;
    presets.hidden = op.value !== "pay";
    money.hidden = basis.hidden = method.hidden = reference.hidden = op.value === "undo";
    if (activePayment === reset) activePayment = null;
  }
  box.oninput = reset;
  review.onclick = async () => {
    if (confirming) return;
    discardPayment();
    reset();
    const amount = money.hidden ? "0" : money.value;
    if (!money.hidden && !/^[1-9][0-9]{0,18}$/.test(amount)) {
      details.textContent = "সঠিক পরিমাণ লিখুন।";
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
          node("p", action + " · ৳" + value + " · " + (op.value === "pay" ? "নতুন এন্ট্রি" :
              "আগের এন্ট্রি #" + entry.revision + " · ৳" + entry.amount)),
          node("p", "নতুন মেয়াদ " + date + " · জমা ৳" + result.credit));
      if (request.method) details.append(node("p", request.method + (request.reference ? " · " + request.reference : "")));
      const confirm = node("button", "নিশ্চিত করুন");
      const cancel = node("button", "ফিরে যান");
      cancel.onclick = () => { reset(); review.focus(); };
      confirm.onclick = async () => {
        if (current !== serial || !box.isConnected || confirm.disabled || confirming) return;
        clearTimeout(expiry);
        confirming = true;
        for (const field of [confirm, cancel, op, money, basis, method, reference]) field.disabled = true;
        const session = generation;
        try {
          closeCollection();
          const receipt = await post("confirm", {owner, approval:result.approval});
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
          message.textContent = "হিসাব সংরক্ষিত · #" + owner + " · রসিদ #" + receipt.revision;
          if (!fresh.hidden) fresh.querySelector(".billing button").click();
        } catch {
          if (session === generation || !csrf)
            clearSession("ফলাফল নিশ্চিত নয়। আবার লগইন করে হিসাব দেখুন। যাচাই ছাড়া পেমেন্ট আবার দেবেন না।");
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
          details.textContent = "যাচাইয়ের সময় শেষ। আবার হিসাব যাচাই করুন।";
        }
      }, 60000);
      cancel.focus();
    } catch {
      if (current === serial) {
        reset();
        details.textContent = "হিসাব যাচাই করা যায়নি। সর্বশেষ তথ্য দেখুন।";
      }
    }
  };
  box.append(op, money, basis, presets, method, reference, review, details);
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
  receipts.append(summary, ...inputs, list, next);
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
      summary.append(node("strong", "All accounts · " + date(page.today)),
                     node("div", "Collected this month ৳" + page.collected),
                     node("div", "Due accounts " + page.due + " · Free plans " + page.free),
                     node("div", "Credit balance ৳" + page.credit));
      list.replaceChildren();
      for (const row of page.rows) {
        const item = document.createElement("section");
        item.className = "receipt";
        const label = names.get(row.owner);
        item.append(node("strong", (label ? label + " · " : "") + customerId(row.owner) +
                           " · #" + row.revision),
                    node("small", (row.reversed ? "Reversed" : "Recorded") +
                         (row.op === 2 ? " · Correction" : "") + " · " + date(row.day)),
                    node("div", "Amount paid ৳" + row.amount + " · Months " + row.months),
                    node("div", "New end " + date(row.end) + " · Credit ৳" + row.credit));
        if (row.note.method) item.append(node("div", row.note.method +
          (row.note.reference ? " · " + row.note.reference : "")));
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

const addCustomer = node("button", "গ্রাহক যোগ করুন");
byId("directory").prepend(addCustomer);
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
    custom.maxLength = 4;
    custom.value = select.value==="custom" ? current : "";
    controls.push(custom);
    modal.append(custom);
    select.onchange = () => { custom.hidden = select.value!=="custom"; };
    select.onchange();
    return () => select.value==="custom" ? (/^[1-9][0-9]{0,3}$/.test(custom.value) ? custom.value : "") : select.value;
  }
  const down = limit("ডাউনলোড",rates.down), up = limit("আপলোড",rates.up);
  const priority = choice("অগ্রাধিকার",[["0","Normal"],["1","High"],["2","Low"]],rates.priority);
  return () => ({...rates,down:down(),up:up(),priority:priority.value});
}

async function editCustomer(owner, {device,detach,terms,speed} = {}) {
  if (confirming) return;
  discardPayment();
  const current = editing, creating = owner === "0";
  let profile, plan;
  try {
    profile = await post("profile", {owner});
    if (terms || speed) {
      plan = await post(speed ? "rates" : "plan", {owner});
      if (plan.version !== profile.version) throw new Error("Profile changed");
    }
  } catch {
    message.textContent = "প্রোফাইল পাওয়া যায়নি।";
    return;
  }
  if (current !== editing || !csrf) return;
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor";
  modal.setAttribute("aria-label", "গ্রাহকের তথ্য");
  const action = device && (detach ? "ডিভাইস সরান" : device.mac ? "MAC বদলান" : "ডিভাইস যোগ করুন");
  modal.append(node("h2", speed ? "গতিসীমা · " + customerId(owner) : terms ? "প্ল্যান · " + customerId(owner) : device ? action + " · " + customerId(owner) : creating ? "গ্রাহক যোগ করুন" : "প্রোফাইল · " + customerId(owner)));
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
  let mac, name, phone, cap, blocked, forced, readRates;
  if (speed) {
    modal.append(node("p", profile.name),node("p","শুধু ল্যাবের সেটিংস। রাউটারে প্রয়োগ হবে না।"));
    readRates = rateControls(modal, controls, plan);
  } else if (terms) {
    modal.append(node("p", profile.name + " · জমা ৳" + plan.credit));
  } else if (device) {
    modal.append(node("p", profile.name + (device.mac ? " · " + device.mac.match(/../g).join(":") : "")));
    if (detach) modal.append(node("p", "আগের ব্যবহারের ইতিহাস সংরক্ষিত থাকবে।"));
    else mac = field("নতুন MAC ঠিকানা", "", "text", 17);
  } else {
    name = field("পুরো নাম", profile.name, "text", 50);
    phone = field("ফোন (ঐচ্ছিক)", profile.phone, "tel", 24);
    cap = field("ডিভাইস সীমা · ০ হলে সীমাহীন", profile.cap, "text", 3);
  }
  if (cap) cap.inputMode = "numeric";
  let fee, end, grace;
  if (creating || terms) {
    fee = field("মাসিক বিল · ০ হলে ফ্রি", terms ? plan.fee : "500", "text", 6);
    fee.inputMode = "numeric";
    const date = new Date(profile.today.replace(/(....)(..)(..)/, "$1-$2-$3T00:00:00Z"));
    const d = date.getUTCDate();
    date.setUTCDate(1);
    date.setUTCMonth(date.getUTCMonth()+2,0);
    date.setUTCDate(Math.min(d,date.getUTCDate())-1);
    end = field("বিল পরিশোধের শেষ তারিখ", date.toISOString().slice(0,10), "date");
    end.min = "2000-01-01";
    end.max = "2199-12-31";
    grace = field("গ্রেস পিরিয়ড · ৫, ৭ বা অন্য দিন, -১ সীমাহীন", "5", "text", 4);
    if (terms) {
      end.value = plan.end.replace(/(....)(..)(..)/, "$1-$2-$3");
      grace.value = String(Number(plan.graceCode)-1);
      blocked = field("গ্রাহক ব্লক করুন", "", "checkbox");
      forced = field("মেয়াদ শেষ হিসেবে চিহ্নিত করুন", "", "checkbox");
      blocked.checked = plan.blocked === "1";
      forced.checked = plan.forced === "1";
      modal.append(node("p", "পরিবর্তনের পর আগের পেমেন্ট সরাসরি সংশোধন বা বাতিল করা যাবে না। জমা অপরিবর্তিত থাকবে।"));
    }
    fee.oninput = () => { grace.disabled = fee.value === "0"; };
    fee.oninput();
  } else if (!device && !speed) modal.append(node("p", "বিল, জমা ও মেয়াদ অপরিবর্তিত থাকবে।"));
  const info = node("p", "");
  info.setAttribute("role", "status");
  const save = node("button", "তথ্য যাচাই করুন");
  const back = node("button", "ফিরে যান");
  const cancel = node("button", "বন্ধ করুন");
  let review = null, serial = 0, busy = false;
  function invalidate() {
    serial++;
    review = null;
    info.textContent = "";
    back.hidden = true;
    save.disabled = false;
    save.textContent = "তথ্য যাচাই করুন";
  }
  invalidate();
  modal.oninput = invalidate;
  cancel.onclick = closeEditor;
  modal.oncancel = event => { event.preventDefault(); if (!busy) closeEditor(); };
  back.onclick = () => { invalidate(); (controls[0] || save).focus(); };
  save.onclick = async () => {
    if (busy || current !== editing) return;
    const generationAtStart = generation;
    const address = mac ? mac.value.trim().toUpperCase() : "";
    if (mac && !/^(?:[0-9A-F]{12}|[0-9A-F]{2}([:-])[0-9A-F]{2}(?:\1[0-9A-F]{2}){4})$/.test(address)) {
      info.textContent = "MAC ঠিকানা যাচাই করুন।";
      return;
    }
    if (terms && fee.value!=="0" && !/^(?:-1|0|[1-9][0-9]{0,3})$/.test(grace.value)) {
      info.textContent = "গ্রেস পিরিয়ড যাচাই করুন।";
      return;
    }
    const data = speed ? readRates() : terms ? {owner, version:plan.version, revision:plan.revision, fee:fee.value,
      end:end.value.replaceAll("-", ""), graceCode:fee.value==="0" ? "6" : String(Number(grace.value)+1),
      blocked:blocked.checked ? "1" : "0", forced:forced.checked ? "1" : "0"} : device ? {owner, version:profile.version, device:device.id, previous:device.mac,
      next:address.replace(/[:-]/g, "")} : {owner, version:profile.version, name:name.value.trim(), phone:phone.value.trim(),
      cap:cap.value, fee:creating ? fee.value : "0", end:creating ? end.value.replaceAll("-", "") : "0",
      grace:creating ? (fee.value==="0" ? "5" : grace.value) : "0"};
    if (speed && (!data.down || !data.up)) {
      info.textContent = "১ থেকে ৯৯৯৯ Mbps দিন অথবা Unlimited বাছুন।";
      return;
    }
    if (!speed && !terms && !device && (!data.name || new TextEncoder().encode(data.name).length>128 || data.phone.includes(","))) {
      info.textContent = "নাম (সর্বোচ্চ ১২৮ বাইট) ও ফোন যাচাই করুন।";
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
        info.textContent = speed ? "ডাউনলোড " + rate(data.down) + " · আপলোড " + rate(data.up) +
          " · " + ["Normal","High","Low"][data.priority] : terms ? "বিল ৳" + plan.fee + " → ৳" + data.fee +
          " · মেয়াদ " + end.value + " · গ্রেস " + (Number(data.graceCode)-1) +
          (blocked.checked ? " · ব্লক" : " · ব্লক নেই") +
          (forced.checked ? " · মেয়াদ শেষ চিহ্নিত" : " · স্বাভাবিক মেয়াদ") :
          device ? action + " · " + (device.mac || "নতুন") + " → " +
          (data.next || "বিচ্ছিন্ন") : customerId(result.owner) + " · " + data.name + " · " +
          (data.phone || "ফোন নেই") + " · ডিভাইস " + (data.cap==="0" ? "সীমাহীন" : data.cap) +
          (creating ? " · ৳" + data.fee + " · " + end.value + " · গ্রেস " + data.grace : "");
        save.textContent = "নিশ্চিত করুন";
        back.hidden = false;
      } catch {
        if (attempt===serial) info.textContent = speed ?
          "গতিসীমা বদলান অথবা সর্বশেষ তথ্য আবার খুলুন।" : terms ?
          "পরিবর্তন, বিল ও তারিখ যাচাই করুন। পুরোনো তথ্য হলে আবার খুলুন।" : device ?
          "MAC, ডিভাইস সীমা ও বর্তমান সংযোগ যাচাই করুন।" : "নাম, ফোন, সীমা ও তারিখ যাচাই করুন। পুরোনো তথ্য হলে আবার খুলুন।";
      } finally {
        if (attempt===serial) save.disabled = false;
      }
      return;
    }
    busy = confirming = true;
    for (const el of [...controls,back,cancel]) el.disabled = true;
    try {
      const result = await post("customer-confirm", review);
      if (result.owner !== review.owner) throw new Error("Customer mismatch");
      closeCollection();
      const row = await post("customers", {after:String(BigInt(result.owner)-1n)});
      if (!row || row.id !== result.owner) throw new Error("Customer changed");
      closeEditor();
      if (creating && !more.hidden) {
        message.textContent = customerId(row.id) + " · সংরক্ষিত। আইডি দিয়ে খুঁজুন।";
        return;
      }
      if (creating) {
        cards.append(card(row));
        cursor = row.id;
      } else {
        const index = records.findIndex(item => item.row.id === row.id);
        const old = records[index].el;
        const fresh = card(row);
        records[index] = records.pop();
        old.replaceWith(fresh);
      }
      filterCards();
      message.textContent = customerId(row.id) + " · সংরক্ষিত";
    } catch {
      if (generationAtStart===generation || !csrf)
        clearSession("ফলাফল নিশ্চিত নয়। আবার লগইন করে গ্রাহকের তথ্য দেখুন।");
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
const portalButton = node("button", "বিল পোর্টাল");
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
  if (values.length!==8 || !["0","1"].includes(values[7])) throw new Error("Invalid fields");
  return {revision,values};
}
async function reviewPortal(current,revision,payload) {
  const bytes = new TextEncoder().encode(payload);
  if (bytes.length>5150) throw new Error("Too long");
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
    if (current===editing) message.textContent = "সেটিংস পড়া যায়নি। আবার খুলুন।";
    return;
  }
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor portal-editor";
  modal.setAttribute("aria-label","বিল পোর্টাল");
  modal.append(node("h2","বিল পোর্টাল"),node("p","শুধু ল্যাবের জন্য। বার্তায় {name}, {bill} ও {date} ব্যবহার করতে পারেন।"));
  const labels = ["নেটওয়ার্কের নাম","সহায়তার ফোন (ঐচ্ছিক)","বিল পরিশোধের তথ্য (ঐচ্ছিক)",
    "স্মরণিকার শিরোনাম","স্মরণিকার বার্তা","মেয়াদ শেষের শিরোনাম","মেয়াদ শেষের বার্তা","গ্রাহকের ফোন দেখান"];
  const limits = [30,24,180,90,650,90,650];
  const fields = labels.map((label,i) => {
    const wrapper = node("label",label);
    const input = document.createElement([2,4,6].includes(i) ? "textarea" : "input");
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
    modal.append(wrapper);
    return input;
  });
  const info = node("p",""), preview = node("section","");
  info.setAttribute("role","status");
  const review = node("button","প্রিভিউ ও যাচাই"), save = node("button","সেভ নিশ্চিত করুন");
  const cancel = node("button","বন্ধ করুন");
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
      info.textContent = "লেখায় অবৈধ অক্ষর আছে।";
      return;
    }
    lock(true);
    try {
      const raw = data.join("\x1f");
      approval = await reviewPortal(current,settings.revision,raw);
      snapshot = raw;
      preview.append(node("h3",data[0]),node("p","টেমপ্লেট প্রিভিউ · গ্রাহকের তথ্য পরে বসবে"));
      for (const i of [3,5]) preview.append(node("h4",data[i]),node("p",data[i+1]));
      preview.append(node("p",data[2] || "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।"),
        node("p",data[1] || "সহায়তার ফোন নেই"),node("p",data[7]==="1" ? "গ্রাহকের ফোন দৃশ্যমান" : "গ্রাহকের ফোন গোপন"));
      save.hidden = false;
      preview.scrollIntoView({block:"start"});
    } catch {
      info.textContent = "যাচাই হয়নি। লেখা ও ফোন দেখুন। অন্য কেউ সেভ করলে আবার খুলুন।";
    } finally { lock(false); }
  };
  save.onclick = async () => {
    if (!approval || snapshot!==values().join("\x1f")) return invalidate();
    lock(true);
    try {
      await portalFrame("confirm",approval,8,current);
      closeEditor();
      message.textContent = "বিল পোর্টাল সেভ হয়েছে।";
    } catch {
      invalidate();
      info.textContent = "সেভ নিশ্চিত হয়নি। আবার খুলে সেটিংস দেখুন।";
    } finally { lock(false); }
  };
  invalidate();
  modal.append(info,review,preview,save,cancel);
  document.body.append(modal);
  modal.showModal();
};

// These controls exist only in the authenticated, isolated payment lab.
const ledgerButton = node("button","ব্যাকআপ");
portalButton.after(ledgerButton);
ledgerButton.onclick = () => {
  if (confirming) return;
  discardPayment();
  const current = editing;
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor ledger-editor";
  modal.setAttribute("aria-label","বিলের ব্যাকআপ");
  const copy = node("button","ব্যাকআপ রাখুন");
  const review = node("button","পরিবর্তন দেখুন");
  const stage = node("button","আলাদা কপি প্রস্তুত করুন");
  const cancel = node("button","বন্ধ করুন");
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
    const values=(frame.slice(32,368)+extra+frame.slice(368)).match(/.{16}/g).map(value =>
      BigInt("0x"+value).toLocaleString("bn-BD"));
    summary.append(node("p","কার্যকর রসিদের মোট টাকা এখন ৳"+values[27]+"। কপিতে ৳"+values[28]+"।"));
    const names=["গ্রাহক","ডিভাইস","হিসাবের এন্ট্রি","কার্যকর রসিদ","পেমেন্টের তথ্য","গতিসীমা","পরিবর্তনের ইতিহাস","পোর্টাল সেটিংস","নোটিশ দেখার রেকর্ড"];
    names.forEach((name,i) => {
      const line=node("p","");
      line.append(node("strong",name),node("br",""),node("span",
        "যোগ "+values[3*i]+" · বাদ "+values[3*i+1]+" · বদল "+values[3*i+2]));
      summary.append(line);
    });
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
    info.textContent="যাচাই চলছে…";
    try {
      const {frame}=await post("ledger-"+action,{frame:data});
      if (current!==editing) return;
      if (action==="review") {
        if (typeof frame!=="string" || !/^[0-9a-f]{400}$/.test(frame)) throw new Error();
        const {frame:extra}=await post("ledger-extra",{frame:frame.slice(0,32)});
        if (current!==editing) return;
        if (typeof extra!=="string" || !/^[0-9a-f]{96}$/.test(extra)) throw new Error();
        show(frame,extra);
        info.textContent="ব্যাকআপ ব্যবহার করলে এই হিসাবগুলো বদলাবে। পরবর্তী ধাপে শুধু আলাদা কপি তৈরি হবে।";
      } else {
        if (frame!=="01") throw new Error();
        info.textContent=action==="copy" ? "ব্যাকআপ সংরক্ষিত হয়েছে। এখন পরিবর্তন দেখুন।" :
          "আলাদা কপি প্রস্তুত। চালু হিসাব অপরিবর্তিত আছে।";
      }
    } catch {
      if (current!==editing) return;
      info.textContent=action==="stage" ? "কপি প্রস্তুত হয়নি। আবার পরিবর্তন দেখুন।" :
        action==="copy" ? "নতুন ব্যাকআপ রাখা যায়নি। আগের কপি থাকলে পরিবর্তন দেখুন।" :
        "যাচাই করা যায়নি। আগে ব্যাকআপ রাখুন।";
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
        if (current===editing) message.textContent="রিভিউ বাতিল নিশ্চিত হয়নি। সেশন বন্ধ করুন।";
      }
    }
    if (current===editing) closeEditor();
  };
  modal.oncancel=e=>{ e.preventDefault(); if (!busy) cancel.click(); };
  modal.append(node("h2","বিলের ব্যাকআপ"),
    node("p","ল্যাবে একটি ব্যাকআপ ও একটি আলাদা কপি রাখা যায়। চালু হিসাব বা আগের কপি বদলাবে না। আলাদা ট্রাফিক ডেটাবেস এই কপিতে নেই।"),
    copy,review,info,summary,stage,cancel);
  document.body.append(modal);
  modal.showModal();
};
