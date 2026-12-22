// Packaged billing only. Copies stay on the router next to the live records.
const backupButton = node("button","Backups");
portalButton.after(backupButton);
backupButton.onclick = () => {
  if (confirming) return;
  discardPayment();
  const current = editing;
  const modal = document.createElement("dialog");
  editor = modal;
  modal.className = "customer-editor ledger-editor";
  modal.setAttribute("aria-label","Billing backups");
  const list = node("div",""), summary = node("section",""), info = node("p","");
  const create = node("button","Create backup"), close = node("button","Close");
  info.setAttribute("role","status");
  let busy = false;
  function lock(value) {
    busy = value;
    for (const button of modal.querySelectorAll("button")) button.disabled = value;
  }
  async function frame(action,data,size) {
    const reply = await post("ledger-" + action,{frame:data});
    if (current !== editing || typeof reply.frame !== "string" || reply.frame.length !== size*2 ||
        !/^[0-9a-f]+$/.test(reply.frame)) throw new Error("Invalid backup reply");
    return reply.frame;
  }
  async function load() {
    const data = await frame("list","01",64);
    list.replaceChildren();
    for (let slot=1; slot<=4; slot++) {
      const saved = parseInt(data.slice((slot-1)*32,(slot-1)*32+16),16);
      const bytes = parseInt(data.slice((slot-1)*32+16,slot*32),16);
      if (!saved) continue;
      const when = new Date(saved*1000).toLocaleString("en-GB",{timeZone:"Asia/Dhaka",dateStyle:"medium",timeStyle:"short"});
      const row = node("div",""), open = node("button","Review");
      const label = slot===4 ? "Before last restore" : "Backup " + slot;
      open.setAttribute("aria-label","Review " + label.toLowerCase());
      open.onclick = () => task(() => review(slot,label));
      row.append(node("strong",label),node("div",when + " · " + Math.ceil(bytes/1024) + " KB"),open);
      list.append(row);
    }
    if (!list.childElementCount) list.append(node("p","No backups yet."));
  }
  async function review(slot,label) {
    const data = await frame("review","0" + slot,200);
    const token = data.slice(0,32);
    const extra = await frame("extra",token,48);
    const restore = node("button","Restore this copy");
    const cancel = node("button","Cancel restore");
    restore.onclick = () => task(async () => {
      try {
        if (await frame("restore",token,1) !== "01") throw new Error();
      } catch (error) {
        if (error.status === 400) throw error;
        if (csrf) clearSession("Restore unconfirmed. Sign in and check the records.");
        return;
      }
      clearSession("Records restored. Sign in again.");
    },"Records changed. Review the copy again.");
    cancel.onclick = () => task(async () => { await frame("cancel",token,1); });
    summary.append(node("h3",label),node("p","Restoring replaces the live records with this copy:"),
      ...ledgerImpact(data,extra),
      node("p","The current records are kept as \"Before last restore\"."),restore,cancel);
    summary.scrollIntoView({block:"start"});
  }
  async function task(action,failure = "Could not complete this step. Reopen backups and check the list.") {
    if (busy || !csrf || current !== editing) return;
    lock(true);
    info.textContent = "Checking…";
    summary.replaceChildren();
    try {
      const text = await action();
      if (current === editing) info.textContent = text || "";
    } catch {
      if (current === editing) info.textContent = failure;
    } finally { if (current === editing) lock(false); }
  }
  create.onclick = () => task(async () => {
    await frame("copy","01",1);
    await load();
    return "Backup saved.";
  },"Backup failed. Free storage may be too low. Earlier backups are kept.");
  close.onclick = () => { if (!busy) closeEditor(); };
  modal.oncancel = event => { event.preventDefault(); close.click(); };
  modal.append(node("h2","Billing backups"),
    node("p","Keeps the 3 newest copies on this router. A lost or damaged router loses them too. Traffic data is not included."),
    create,info,list,summary,close);
  document.body.append(modal);
  modal.showModal();
  task(load);
};
