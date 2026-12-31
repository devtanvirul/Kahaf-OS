// Packaged billing only. Deletes receipt records or closes a customer. The
// writer reviews, saves a backup and rechecks. Nothing here changes a balance.
const recordBody = panelBody;
panelBody = (route, data) => route.startsWith("record-") ? data.frame : recordBody(route, data);
const recordHex = (n, digits) => BigInt(n).toString(16).padStart(digits,"0");
const recordDate = n => String(n).replace(/(....)(..)(..)/, "$3/$2/$1");
const recordCount = (n, name) => n + " " + name + (n === 1 ? "" : "s");
const receiptMost = 50, receiptLimit = 500;
const pickedReceipts = new Set();
let showPicked = () => {};

// Called by the payment history for each listed receipt.
function pickReceipt(item, row) {
  const key = recordHex(row.owner,16) + recordHex(row.revision,16);
  const wrapper = node("label","Select to delete"), box = document.createElement("input");
  box.type = "checkbox";
  box.checked = pickedReceipts.has(key);
  box.setAttribute("aria-label","Select receipt " + customerId(row.owner) + " #" + row.revision);
  box.onchange = () => {
    if (!box.checked) pickedReceipts.delete(key);
    else if (pickedReceipts.size < receiptMost) pickedReceipts.add(key);
    else box.checked = false;
    showPicked();
  };
  wrapper.prepend(box);
  item.append(wrapper);
}

// A last date, at least so many days ago, and one customer or all.
function recordRange(field, action, back = 0) {
  const until = field("Up to and including","date"), owner = field("Customer ID · empty for all","text");
  until.min = "2000-01-01";
  until.max = new Date(Date.now() - back * 86400000).toLocaleDateString("en-CA",{timeZone:"Asia/Dhaka"});
  owner.maxLength = 22;
  return () => {
    const day = until.value.replaceAll("-",""), id = owner.value.trim().replace(/^(KH-|#)/i,"");
    if (!/^\d{8}$/.test(day) || until.value > until.max)
      throw Object.assign(new Error("Choose a date up to " + (back ? recordDate(until.max.replaceAll("-","")) : "today") + "."),{shown:true});
    if (owner.value.trim() && (!/^\d{1,19}$/.test(id) || BigInt(id) < 1n || BigInt(id) >= 2n**63n))
      throw Object.assign(new Error("Enter a valid customer ID."),{shown:true});
    return [action,recordHex(id || 0,16) + recordHex(day,8)];
  };
}

function receiptTools(reload) {
  const tools = node("div",""), info = node("p","");
  const remove = node("button","Delete selected"), clear = node("button","Clear selection");
  const older = node("button","Delete by date");
  tools.className = "receipt-tools";
  info.setAttribute("role","status");
  pickedReceipts.clear();
  showPicked = () => {
    const count = pickedReceipts.size;
    info.textContent = !count ? "Select receipts to delete, at most " + receiptMost + " at a time." :
      recordCount(count,"receipt") + " selected" + (count === receiptMost ? ". This is the most for one step." : "");
    remove.disabled = clear.disabled = !count;
  };
  showPicked();
  const done = () => {
    pickedReceipts.clear();
    showPicked();
    if (tools.isConnected) reload();
  };
  clear.onclick = done;
  remove.onclick = () => recordDialog("Delete selected receipts",{done,
    ask:() => ["pick",[...pickedReceipts].join("")]});
  older.onclick = () => recordDialog("Delete receipts by date",{done, build:field => recordRange(field,"until")});
  const stop = node("button","Stop selecting");
  stop.onclick = () => { receipts.classList.remove("picking"); pickedReceipts.clear(); showPicked(); for (const box of receipts.querySelectorAll(".receipt input")) box.checked = false; };
  tools.append(info,remove,clear,older,stop);
  return tools;
}

const recordField = (frame, at, bytes) => BigInt("0x" + frame.slice(2*at,2*(at+bytes)));

function copyNote(frame, at) {
  const plan = Number(recordField(frame,at,1)), saved = Number(recordField(frame,at+1,8));
  if (plan > 2) throw new Error("Invalid review");
  const when = saved ? new Date(saved*1000).toLocaleString("en-GB",
    {timeZone:"Asia/Dhaka",dateStyle:"medium",timeStyle:"short"}) : "an unknown date";
  return [plan === 0 ? "Backup 1 already holds the current records." : "A new backup is saved first." +
      (plan === 2 ? " This removes the oldest one, Backup 3 from " + when + ". To keep it, go back and download it." : ""),
    "To undo, restore Backup 1. That also takes back everything recorded after it. Backups and downloaded files still contain the deleted details."];
}

function receiptImpact(frame) {
  const [count,reversed,kept,added,customers,first,last] = Array.from({length:7},(_, i) => Number(recordField(frame,16+4*i,4)));
  const stay = kept ? recordCount(kept,"receipt") + (kept === 1 ? " stays, because it" : " stay, because they") +
    " can still be corrected or reversed." : "";
  if (count > receiptLimit) return {lines:[count + " or more receipts match. The limit is " + receiptLimit + " at a time. Choose an earlier date or one customer.",stay]};
  if (!count) return {lines:["There is nothing to delete.",stay]};
  const month = recordField(frame,52,8);
  return {action:"Delete " + recordCount(count,"receipt"), lines:[
    recordCount(count,"receipt") + " from " + recordCount(customers,"customer") + " · " +
      (first === last ? recordDate(first) : recordDate(first) + " – " + recordDate(last)),
    "Total " + taka(recordField(frame,44,8)) + (reversed ? ". " + recordCount(reversed,"reversed or replaced receipt") + " not counted in it." : ""),
    added ? "Includes " + recordCount(added,"earlier version") + " replaced by a selected correction." : "",
    stay,
    month ? "\"Collected this month\" falls by " + taka(month) + "." : "",
    "Removed: amount, months, payment method and reference.",
    "Stays: balance, paid-through date, access, and a \"Receipt deleted\" entry with its number and date in the billing history.",
    ...copyNote(frame,60)]};
}

// One or more list items. The count and every name are shown before approval.
function customerImpact(chosen) {
  return frame => {
    const several = chosen.length > 1;
    const [devices,count,end] = [16,20,24].map(at => Number(recordField(frame,at,4)));
    return {action:several ? "Delete " + recordCount(chosen.length,"customer") : "Delete customer", lines:[
      ...chosen.map(({row}) => customerId(row.id) + " · " + (row.name || "Unnamed customer") + " · " + row.state),
      "Removed: name, phone and " + recordCount(devices,"registered device") +
        (several ? ". These accounts close for good." : ". The account closes for good."),
      "Given up: credit " + taka(recordField(frame,28,8)) + (several ? " in total. The latest plan is paid through " : " and the plan paid through ") + recordDate(end) + ". No refund is recorded.",
      "Stays under " + (several ? "these numbers" : "the number " + customerId(chosen[0].row.id)) + ": " + recordCount(count,"receipt") + " with a total of " +
        taka(recordField(frame,36,8)) + ", the change log with earlier device addresses, and data usage records. You can delete the receipts separately.",
      ...copyNote(frame,44)]};
  };
}

const receiptRule = "Deleting a receipt only removes the record. It does not take money back: the balance, dates and access stay the same. " +
  "If a payment was entered by mistake, use Correction or Reverse payment in the customer's billing history. That changes the balance and stays in the history.";

function recordDialog(title, {done, build, ask, rule = receiptRule, impact = receiptImpact, size = 69, usage = false}) {
  if (confirming || !csrf) return;
  discardPayment();
  const current = editing, modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor record-editor";
  modal.setAttribute("aria-label",title);
  modal.append(node("h2",title),node("p",rule));
  const read = build ? build((label,type) => {
    const wrapper = node("label",label), input = document.createElement("input");
    input.type = type;
    wrapper.append(input);
    modal.append(wrapper);
    return input;
  }) : ask;
  const info = node("p",""), summary = node("section","");
  const start = node("button","Review"), close = node("button","Close");
  info.setAttribute("role","status");
  let busy = false, serial = 0, expiry;
  function reset(text = "") {
    clearTimeout(expiry);
    serial++;
    summary.replaceChildren();
    info.textContent = text;
    start.hidden = false;
  }
  function lock(value) {
    busy = value;
    for (const item of modal.querySelectorAll("button,input")) item.disabled = value;
  }
  async function frame(action,data,bytes) {
    const reply = await post("record-" + action,{frame:data});
    if (current !== editing || typeof reply.frame !== "string" || reply.frame.length !== 2*bytes ||
        !/^[0-9a-f]+$/.test(reply.frame)) throw new Error("Invalid reply");
    return reply.frame;
  }
  modal.oninput = () => reset();
  start.onclick = async () => {
    if (busy) return;
    reset();
    let request;
    lock(true);
    info.textContent = "Checking…";
    try { request = await read(); }
    catch (error) {
      if (current === editing) {
        lock(false);
        info.textContent = error.shown ? error.message : "Could not read the customers. They may have changed. Reopen and try again.";
      }
      return;
    }
    if (current !== editing) return;
    try {
      const data = await frame(...request,size);
      const result = impact(data), attempt = serial;
      info.textContent = "";
      summary.append(...result.lines.filter(Boolean).map(text => node("p",text)));
      if (result.action) {
        const remove = node("button",result.action), back = node("button","Back");
        remove.className = "danger";
        remove.onclick = () => confirmDelete(data.slice(0,32));
        back.onclick = () => { reset(); start.focus(); };
        summary.append(remove,back);
        start.hidden = true;
        expiry = setTimeout(() => { if (attempt === serial && !busy) reset("Review expired. Review again."); },55000);
      }
      summary.scrollIntoView({block:"nearest"});
    } catch (error) {
      if (current === editing) reset(error.status === 409 ? error.message : "Could not review this. The records may have changed. Reopen and try again.");
    } finally { if (current === editing) lock(false); }
  };
  async function confirmDelete(token) {
    if (busy || current !== editing) return;
    clearTimeout(expiry);
    const session = generation;
    confirming = true;
    lock(true);
    info.textContent = usage ? "Deleting…" : "Saving a backup and deleting…";
    try {
      const reply = await frame(usage ? "usage-delete" : "delete",token,5);
      closeEditor();
      message.textContent = usage ? "Data usage of " + recordCount(parseInt(reply.slice(2),16),"day") + " deleted." :
        (reply === "0200000001" ? "Customer deleted." :
        recordCount(parseInt(reply.slice(2),16),reply.startsWith("02") ? "customer" : "receipt") + " deleted.") + " Backup 1 holds the earlier records.";
      if (!usage) {
        const open = node("button","Open backups");
        open.onclick = () => backupButton.click();
        message.append(" ",open);
      }
      done();
    } catch (error) {
      const text = {400:"Nothing was deleted. The records or backups changed. Review again.", 409:error.message,
        507:usage ? "Nothing was deleted. The usage store is busy or free storage is too low. Review again." :
          "Nothing was deleted. The backup or the change could not be saved. Free storage may be too low."}[error.status];
      if (session === generation && text) {
        lock(false);
        reset(text);
      } else if (session === generation || !csrf)
        leave(error.status === 403 ? "Nothing was deleted." :
          "Outcome uncertain. Sign in again and check the records before deleting more.");
    } finally { if (session === generation) confirming = false; }
  }
  close.onclick = () => { if (!busy) closeEditor(); };
  modal.oncancel = event => { event.preventDefault(); close.click(); };
  modal.append(info,summary,start,close);
  document.body.append(modal);
  modal.showModal();
  if (!build) start.click();
}

function deleteCustomers(chosen) {
  const several = chosen.length > 1;
  recordDialog(several ? "Delete " + chosen.length + " customers" : "Delete customer",{size:53, impact:customerImpact(chosen),
    rule:(several ? "This closes the accounts and removes the personal details." : "This closes the account and removes the personal details.") +
      " It is not a refund or a block. To stop access only, use Plan and access.",
    // Read the versions one by one. A small router handles few connections.
    ask:async () => {
      let keys = "";
      for (const {row} of chosen) {
        const {version} = await post("profile",{owner:row.id});
        keys += recordHex(row.id,16) + recordHex(version,16);
      }
      return ["customer",keys];
    },
    done:() => {
      for (const item of chosen) {
        const index = records.indexOf(item);
        if (index >= 0) records.splice(index,1);
        item.el.remove();
      }
      closeCollection();
      filterCards();
      staleOverview();
    }});
}

// Selection lives in the list items, so it disappears with them on sign-out.
const customerTools = node("div",""), chosenInfo = node("p","");
const chooseCustomers = node("button","Select customers"), chooseShown = node("button","Select all shown");
const deleteChosen = node("button","Delete selected");
let choosing = false;

function showChosen() {
  const count = records.filter(item => item.box.checked).length, hidden = records.filter(item => item.box.checked && item.el.hidden).length;
  chooseCustomers.textContent = choosing ? "Stop selecting" : "Select customers";
  chooseShown.hidden = deleteChosen.hidden = chosenInfo.hidden = !choosing;
  for (const item of records) item.box.parentElement.hidden = !choosing;
  chosenInfo.textContent = !count ? "Select up to " + receiptMost + " customers to edit or delete." :
    recordCount(count,"customer") + " selected" + (hidden ? ", " + hidden + " hidden by the filter" : "") +
      (count === receiptMost ? ". This is the most for one step." : "");
  deleteChosen.disabled = !count;
  const batch = customerTools.querySelector(".edit-plans");
  if (batch) { batch.hidden = !choosing; batch.disabled = !count || Boolean(hidden); }
}

function mark(item, value) {
  item.box.checked = value;
  if (records.filter(other => other.box.checked).length > receiptMost) item.box.checked = false;
}

customerTools.className = "receipt-tools";
chosenInfo.setAttribute("role","status");
chooseCustomers.onclick = () => {
  choosing = !choosing;
  for (const item of records) item.box.checked = false;
  showChosen();
};
chooseShown.onclick = () => {
  for (const item of records) if (!item.el.hidden) mark(item,true);
  showChosen();
};
deleteChosen.onclick = () => deleteCustomers(records.filter(item => item.box.checked));
customerTools.append(chooseCustomers,chooseShown,deleteChosen,chosenInfo);
cards.before(customerTools);

const plainFilter = filterCards;
filterCards = () => {
  const pending = plainFilter();
  showChosen();
  return pending;
};

const editableCard = card;
card = function recordCard(customer) {
  const article = editableCard(customer), item = records.find(entry => entry.el === article);
  const remove = node("button","Delete customer"), wrapper = node("label","Select"), box = document.createElement("input");
  box.type = "checkbox";
  box.setAttribute("aria-label","Select " + customerId(customer.id));
  box.onchange = () => { mark(item,box.checked); showChosen(); };
  item.box = box;
  wrapper.className = "choose";
  wrapper.prepend(box);
  article.prepend(wrapper);
  remove.onclick = () => deleteCustomers([item]);
  article.append(remove);
  showChosen();
  return article;
};
showChosen();
