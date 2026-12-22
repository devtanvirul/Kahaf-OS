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
  older.onclick = () => recordDialog("Delete receipts by date",{done, build:field => {
    const until = field("Up to and including","date"), owner = field("Customer ID · empty for all","text");
    until.min = "2000-01-01";
    until.max = new Date().toLocaleDateString("en-CA",{timeZone:"Asia/Dhaka"});
    owner.maxLength = 22;
    return () => {
      const day = until.value.replaceAll("-",""), id = owner.value.trim().replace(/^(KH-|#)/i,"");
      if (!/^\d{8}$/.test(day) || until.value > until.max) throw Object.assign(new Error("Choose a date up to today."),{shown:true});
      if (owner.value.trim() && (!/^\d{1,19}$/.test(id) || BigInt(id) < 1n || BigInt(id) >= 2n**63n))
        throw Object.assign(new Error("Enter a valid customer ID."),{shown:true});
      return ["until",recordHex(id || 0,16) + recordHex(day,8)];
    };
  }});
  tools.append(info,remove,clear,older);
  return tools;
}

const recordField = (frame, at, bytes) => BigInt("0x" + frame.slice(2*at,2*(at+bytes)));
const recordTaka = n => "৳" + n.toLocaleString("en-GB");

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
    "Total " + recordTaka(recordField(frame,44,8)) + (reversed ? ". " + recordCount(reversed,"reversed or replaced receipt") + " not counted in it." : ""),
    added ? "Includes " + recordCount(added,"earlier version") + " replaced by a selected correction." : "",
    stay,
    month ? "\"Collected this month\" falls by " + recordTaka(month) + "." : "",
    "Removed: amount, months, payment method and reference.",
    "Stays: balance, paid-through date, access, and a \"Receipt deleted\" entry with its number and date in the billing history.",
    ...copyNote(frame,60)]};
}

function customerImpact(customer) {
  return frame => {
    const [devices,count,end] = [16,20,24].map(at => Number(recordField(frame,at,4)));
    return {action:"Delete customer", lines:[
      customerId(customer.id) + " · " + customer.name,
      "Removed: name, phone and " + recordCount(devices,"registered device") + ". The account closes for good.",
      "Given up: credit " + recordTaka(recordField(frame,28,8)) + " and the plan paid through " + recordDate(end) + ". No refund is recorded.",
      "Stays under the number " + customerId(customer.id) + ": " + recordCount(count,"receipt") + " with a total of " +
        recordTaka(recordField(frame,36,8)) + ", the change log with earlier device addresses, and data usage records. You can delete the receipts separately.",
      ...copyNote(frame,44)]};
  };
}

const receiptRule = "Deleting a receipt only removes the record. It does not take money back: the balance, dates and access stay the same. " +
  "If a payment was entered by mistake, use Correction or Reverse payment in the customer's billing history. That changes the balance and stays in the history.";

function recordDialog(title, {done, build, ask, rule = receiptRule, impact = receiptImpact, size = 69}) {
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
    try { request = read(); }
    catch (error) { info.textContent = error.message; return; }
    lock(true);
    info.textContent = "Checking…";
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
      else if (!csrf && !message.textContent) message.textContent = error.message;
    } finally { if (current === editing) lock(false); }
  };
  async function confirmDelete(token) {
    if (busy || current !== editing) return;
    clearTimeout(expiry);
    const session = generation;
    confirming = true;
    lock(true);
    info.textContent = "Saving a backup and deleting…";
    try {
      const reply = await frame("delete",token,5);
      closeEditor();
      message.textContent = (reply.startsWith("02") ? "Customer deleted." :
        recordCount(parseInt(reply.slice(2),16),"receipt") + " deleted.") + " Backup 1 holds the earlier records.";
      done();
    } catch (error) {
      const text = {400:"Nothing was deleted. The records or backups changed. Review again.", 409:error.message,
        507:"Nothing was deleted. The backup or the change could not be saved. Free storage may be too low."}[error.status];
      if (session === generation && text) {
        lock(false);
        reset(text);
      } else if (session === generation || !csrf)
        clearSession("Outcome uncertain. Sign in again and check the records before deleting more.");
    } finally { if (session === generation) confirming = false; }
  }
  close.onclick = () => { if (!busy) closeEditor(); };
  modal.oncancel = event => { event.preventDefault(); close.click(); };
  modal.append(info,summary,start,close);
  document.body.append(modal);
  modal.showModal();
  if (!build) start.click();
}

const editableCard = card;
card = function recordCard(customer) {
  const article = editableCard(customer), remove = node("button","Delete customer");
  remove.onclick = async () => {
    if (confirming) return;
    remove.disabled = true;
    try {
      const {version} = await post("profile",{owner:customer.id});
      recordDialog("Delete customer",{size:53, impact:customerImpact(customer),
        rule:"This closes the account and removes the personal details. It is not a refund or a block. To stop access only, use Plan and access.",
        ask:() => ["customer",recordHex(customer.id,16) + recordHex(version,16)],
        done:() => {
          const index = records.findIndex(item => item.row.id === customer.id);
          if (index >= 0) records.splice(index,1)[0].el.remove();
          closeCollection();
          filterCards();
          overviewAt = 0;
        }});
    } catch { if (csrf) message.textContent = "Profile unavailable."; }
    finally { remove.disabled = false; }
  };
  article.append(remove);
  return article;
};
