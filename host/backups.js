// Packaged billing only. Copies stay on the router next to the live records
// until the owner downloads one as a passphrase-protected file.
const backupHeader = 40, backupPart = 4096, backupTag = 16, backupLimit = 16*1024*1024;
const frameNumber = n => n.toString(16).padStart(8,"0");
const frameBytes = hex => Uint8Array.from(hex.match(/../g) || [], h => parseInt(h,16));
// When each copy was saved, 0 for an empty place. Places 6 and 7 are the copies
// that the router makes by itself once a day.
const backupNames = ["Backup 1","Backup 2","Backup 3","Before last restore","Imported file","Automatic, newer","Automatic, older"];
function backupRows(data) {
  if (typeof data !== "string" || !/^[0-9a-f]{224}$/.test(data)) throw new Error("Invalid backup reply");
  const rows = backupNames.map((label,i) => ({slot:i+1,label,key:"0"+(i+1)+data.slice(32*i,32*i+16),
    saved:parseInt(data.slice(32*i,32*i+16),16),bytes:parseInt(data.slice(32*i+16,32*i+32),16)}));
  const [a,b] = rows.slice(5);
  if (b.saved>a.saved) [a.label,b.label] = [b.label,a.label];
  return rows;
}
const backupTime = saved => new Date(saved*1000).toLocaleString("en-GB",{timeZone:"Asia/Dhaka",dateStyle:"medium",timeStyle:"short"});
// The time of the newest copy, "" without one.
async function newestBackup() {
  const saved = Math.max(...backupRows((await post("ledger-list", {frame:"01"})).frame).map(row => row.saved));
  return saved ? backupTime(saved) : "";
}
// The day of the last download, remembered by this browser only.
const backupSaved = {
  read() { try { return Number(localStorage.getItem("kahafBackupSaved")) || 0; } catch { return 0; } },
  write(now) { try { localStorage.setItem("kahafBackupSaved",String(now)); } catch {} },
};
// Copies of the whole router in the owner's Google Drive, which the LuCI page
// sets up. late: none has arrived for a day and a half.
async function driveCopies() {
  const {frame} = await post("drive-state", {frame:"01"});
  if (typeof frame !== "string" || !/^(0[01]){3}[0-9a-f]{48}$/.test(frame)) throw new Error("Invalid copies");
  const at = place => parseInt(frame.slice(place, place + 16), 16), on = frame[1] === "1", last = at(22);
  const late = on && (last ? Date.now() / 1000 - last > 36 * 3600 : frame[5] === "1");
  return {on, busy:frame[3] === "1", failed:frame[5] === "1", last, late,
    text:!on ? "" : last ? "Last copy " + backupTime(last) : "No copy yet"};
}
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
  const list = node("div",""), summary = node("section",""), automatic = node("p",""), drive = node("p",""), info = node("p","");
  // What there is stands first, then the copies, then going back to one of them.
  const latest = node("strong","Checking…"), fetched = node("p",""), choices = node("div","");
  const create = node("button","Create backup"), close = node("button","Close");
  info.setAttribute("role","status");
  let busy = false, stop = null, imported = "";
  // Forms open below the list, so bring each result into view.
  function say(text) {
    info.textContent = text;
    if (text) info.scrollIntoView({block:"nearest"});
  }
  function lock(value) {
    busy = value;
    for (const item of modal.querySelectorAll("button,input")) item.disabled = value;
    if (stop) stop.disabled = false;
  }
  // Size 0 accepts any whole number of bytes. The caller checks the length.
  async function frame(action,data,size,group = "ledger-") {
    const reply = await post(group + action,{frame:data});
    if (current !== editing || typeof reply.frame !== "string" || (size ? reply.frame.length !== size*2 : reply.frame.length%2) ||
        !/^[0-9a-f]+$/.test(reply.frame)) throw new Error("Invalid backup reply");
    return reply.frame;
  }
  async function load() {
    const rows = backupRows(await frame("list","01",112));
    list.replaceChildren();
    imported = "";
    const stored = [];
    choices.replaceChildren();
    const newest = Math.max(rows[0].saved,rows[1].saved,rows[2].saved,rows[5].saved,rows[6].saved), taken = backupSaved.read();
    latest.textContent = newest ? backupTime(newest) : "None yet";
    fetched.textContent = taken ? "Last download with this browser: " + backupTime(taken/1000) + "." : "No download with this browser yet.";
    fetched.className = !taken || Date.now()-taken > 14*86400000 ? "overview-warning" : "";
    const daily = Math.max(rows[5].saved,rows[6].saved), late = daily && Date.now()/1000-daily>2*86400;
    automatic.textContent = daily ? (late ? "The automatic backup has not worked since " : "Last automatic backup: ")+backupTime(daily)+
      (late ? ". Free storage may be too low." : ".") : "No automatic backup yet. The router makes the first one by itself soon.";
    automatic.className = late ? "overview-warning" : "";
    driveCopies().then(copies => {
      if (current !== editing) return;
      drive.textContent = !copies.on ? "Google Drive: off. LuCI, Services, Kahaf OS sets up copies of the whole router, twice a day." :
        "Google Drive, the whole router: " + (copies.last ? "last copy " + backupTime(copies.last) : "no copy yet") + (copies.busy ? ", a new one is on its way." :
          copies.failed ? ". The last try did not work. LuCI, Services, Kahaf OS says why." : ".");
      drive.className = copies.late ? "overview-warning" : "";
    }).catch(() => { drive.textContent = ""; });
    for (const {slot,label,key,saved,bytes} of rows) {
      if (!saved) continue;
      const when = backupTime(saved);
      const row = node("div",""), open = node("button",label + " · " + when);
      const download = node("button","Download"), remove = node("button","Delete");
      stored.push(key);
      if (slot===5) imported = when;
      open.setAttribute("aria-label","Review " + label.toLowerCase());
      open.onclick = () => task(() => review(slot,label));
      download.setAttribute("aria-label","Download " + label.toLowerCase());
      download.onclick = () => exportForm(slot,label);
      remove.setAttribute("aria-label","Delete " + label.toLowerCase());
      remove.onclick = () => deleteForm("Delete " + label.toLowerCase(),"The copy from " + when + " is deleted for good.",[key]);
      row.append(node("strong",label),node("div",when + " · " + Math.ceil(bytes/1024) + " KB"),download,remove);
      list.append(row);
      choices.append(open);
    }
    if (stored.length>1) {
      const all = node("button","Delete all copies");
      all.onclick = () => deleteForm("Delete all copies","All " + stored.length + " copies on this router are deleted for good.",stored);
      const last = node("div","");
      last.append(all);
      list.append(last);
    }
    if (!list.childElementCount) list.append(node("p","No backups yet."));
    if (!choices.childElementCount) choices.append(node("p","There is no copy to go back to."));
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
        leave(error.status === 403 ? "Nothing was restored." : "Restore unconfirmed. Sign in and check the records.");
        return;
      }
      clearSession("Records restored. Sign in again.");
    },"Records changed. Review the copy again.");
    cancel.onclick = () => task(async () => { await frame("cancel",token,1); });
    summary.append(node("h3",label),node("p","Restoring replaces the live records with this copy:"),
      ...ledgerImpact(data,extra),
      node("p","Goes back to the time of this copy: customers, devices, plans, speed limits, payments, balances, notes, billing rules, and the name, phone and messages of the portal. Everything recorded after it is taken back. " +
        "Stays as it is now: traffic data, the other portal texts, the Bangla QR, Wi-Fi and network settings, and the password. You will be signed out, and access follows the restored plans."),
      node("p","The current records are kept as \"Before last restore\"."),restore,cancel);
    summary.scrollIntoView({block:"start"});
  }
  // Slot and saving time name the copy, so a newer one in its place stays.
  function deleteForm(title,text,keys) {
    const ui = form(title,text + " Your live records do not change. Without a copy, a later mistake cannot be undone. " +
      "Files that you downloaded are not affected.",title);
    if (!ui) return;
    ui.start.className = "danger";
    ui.start.onclick = () => task(async () => {
      try { for (const key of keys) await frame("delete",key,1); }
      finally { await load(); }
      if (typeof loadDatabase === "function" && !database.hidden) loadDatabase();
      return keys.length>1 ? "Copies deleted." : "Copy deleted.";
    },"Not everything was deleted. The list shows what is left.");
    summary.append(ui.start,ui.cancel);
    summary.scrollIntoView({block:"nearest"});
  }
  function field(label,type) {
    const wrapper = node("label",label), input = document.createElement("input");
    input.type = type;
    if (type === "password") {
      input.autocomplete = "off";
      input.maxLength = 128;
    }
    wrapper.append(input);
    summary.append(wrapper);
    return input;
  }
  // Same text gives the same key on every device.
  function secret(input) {
    const text = input.value.normalize("NFC");
    const bytes = new TextEncoder().encode(text);
    return [...text].length>=12 && bytes.length<=256 ? hexBytes(bytes) : "";
  }
  function form(title,note,action) {
    if (busy) return null;
    info.textContent = "";
    summary.replaceChildren(node("h3",title),node("p",note));
    const start = node("button",action), cancel = node("button","Cancel");
    cancel.onclick = () => summary.replaceChildren();
    return {start,cancel};
  }
  /* Run a part-by-part transfer with a stop button. The router ends an
   * abandoned transfer by itself after one minute. */
  async function transfer(verb,failure,begin,step) {
    let handle = "", stopped = false;
    const bar = document.createElement("progress");
    bar.setAttribute("aria-label",verb);
    stop = node("button","Stop");
    stop.onclick = () => { stopped = true; };
    summary.append(bar,stop);
    summary.scrollIntoView({block:"nearest"});
    info.textContent = verb + "…";
    try {
      const {token,count} = await begin();
      handle = token;
      bar.max = count;
      for (let part=0; part<count && !stopped; part++) {
        await step(handle,part,count);
        bar.value = part + 1;
      }
      if (stopped) await frame("cancel",handle,1,"backup-");
      return !stopped;
    } catch (error) {
      if (!csrf || current !== editing) throw error;
      if (handle)
        await frame("cancel",handle,1,"backup-").catch(() => {});
      throw Object.assign(new Error(failure(error,handle)),{shown:true});
    } finally {
      stop = null;
      summary.replaceChildren();
    }
  }
  function exportForm(slot,label) {
    const ui = form("Download " + label.toLowerCase(),
      "The file is encrypted with a passphrase of your choice. Keep both in a safe place away from the router. Kahaf OS does not store the passphrase and cannot recover it.",
      "Download encrypted file");
    if (!ui) return;
    const first = field("File passphrase · at least 12 characters","password"), again = field("Repeat passphrase","password");
    ui.start.onclick = () => {
      const pass = secret(first);
      if (!pass || first.value !== again.value) {
        (pass ? again : first).focus();
        say(pass ? "The passphrases do not match." : "Use at least 12 characters.");
        return;
      }
      first.value = again.value = "";
      task(async () => {
        const parts = [];
        let size = 0, date = "";
        const done = await transfer("Preparing file",() =>
          "Download failed. The copy on the router is unchanged. It may be damaged if this repeats.",async () => {
          const reply = await frame("export","0" + slot + pass,56,"backup-");
          const header = reply.slice(32);
          size = parseInt(header.slice(16,32),16);
          if (!header.startsWith("4b41484146424b01") || !size || size>backupLimit) throw new Error();
          date = new Date(parseInt(header.slice(32,48),16)*1000).toLocaleDateString("en-CA",{timeZone:"Asia/Dhaka"});
          parts.push(frameBytes(header));
          return {token:reply.slice(0,32),count:Math.ceil(size/backupPart)};
        },async (handle,part) => {
          const sealed = await frame("read",handle + frameNumber(part),Math.min(backupPart,size-part*backupPart)+backupTag,"backup-");
          parts.push(frameBytes(sealed));
        });
        if (!done) return "Download stopped.";
        const link = document.createElement("a");
        link.href = URL.createObjectURL(new Blob(parts,{type:"application/octet-stream"}));
        link.download = "kahaf-billing-" + date + ".kahaf";
        link.click();
        setTimeout(() => URL.revokeObjectURL(link.href),60000);
        backupSaved.write(Date.now());
        return "File ready: " + link.download + ". Check that your browser saved it.";
      });
    };
    summary.append(ui.start,ui.cancel);
    first.focus();
  }
  function importForm() {
    const ui = form("Import a backup file",
      "The file is checked and stored as a separate copy. Your live records do not change. You can review and restore the copy afterwards.",
      "Check and import");
    if (!ui) return;
    const chosen = field("Backup file","file"), pass = field("File passphrase","password");
    chosen.accept = ".kahaf";
    const replace = imported ? field("Replace the imported copy from " + imported,"checkbox") : null;
    ui.start.onclick = () => {
      const file = chosen.files[0], key = secret(pass);
      const problem = !file ? "Choose a backup file." : file.size<backupHeader ||
        file.size>backupHeader+backupLimit/backupPart*(backupPart+backupTag) ? "This is not a Kahaf OS billing backup file." :
        !key ? "Enter the passphrase used for this file." :
        replace && !replace.checked ? "Confirm that the earlier imported copy can be replaced." : "";
      if (problem) {
        say(problem);
        return;
      }
      const allow = replace ? "01" : "00";
      pass.value = "";
      task(async () => {
        const read = async (from,to) => new Uint8Array(await file.slice(from,to).arrayBuffer());
        let size = 0, result = "00";
        const done = await transfer("Importing file",(error,handle) => (error.status === 507 ? "Free storage may be too low." :
          handle ? "Wrong passphrase, or the file is damaged or incomplete." :
          "This file cannot be imported.") + " Live records and existing copies are unchanged.",async () => {
          const header = await read(0,backupHeader), view = new DataView(header.buffer);
          size = Number(view.getBigUint64(8));
          const count = Math.ceil(size/backupPart);
          if (!hexBytes(header).startsWith("4b41484146424b01") || !size || size>backupLimit ||
              file.size !== backupHeader+size+count*backupTag) throw new Error();
          return {token:await frame("import",hexBytes(header) + allow + key,16,"backup-"),count};
        },async (handle,part,count) => {
          const from = backupHeader + part*(backupPart+backupTag);
          result = await frame("write",handle + frameNumber(part) +
            hexBytes(await read(from,Math.min(from+backupPart+backupTag,file.size))),1,"backup-");
          if (part<count-1 && result !== "00") throw new Error();
        });
        if (!done) return "Import stopped. Nothing was changed.";
        await load();
        return result === "01" ? "File imported. Review it before restoring." :
          "The passphrase is right, but this version cannot use the file, or free storage is too low. Nothing was changed.";
      });
    };
    summary.append(ui.start,ui.cancel);
    chosen.focus();
  }
  async function task(action,failure = "Could not complete this step. Reopen backups and check the list.") {
    if (busy || !csrf || current !== editing) return;
    lock(true);
    info.textContent = "Checking…";
    summary.replaceChildren();
    try {
      const text = await action();
      if (current === editing) say(text || "");
    } catch (error) {
      if (current === editing) say(error.shown ? error.message : failure);
    } finally { if (current === editing) lock(false); }
  }
  create.onclick = () => task(async () => {
    await frame("copy","01",1);
    await load();
    return "Backup saved.";
  },"Backup failed. Free storage may be too low. Earlier backups are kept.");
  const choose = node("button","Import file");
  choose.onclick = importForm;
  close.onclick = () => { if (!busy) closeEditor(); };
  modal.oncancel = event => {
    // Closing the file picker without a file sends this event too. Ignore that.
    if (event.target !== modal) return;
    event.preventDefault();
    close.click();
  };
  const part = (title,...rest) => { const box = node("section",""); box.className = "backup-part"; box.append(...(title ? [node("h3",title)] : []),...rest); return box; };
  const facts = part("",node("small","Last successful backup"),latest,automatic,drive,fetched,
    node("p","Where: on this router. A lost or damaged router loses every copy on it too, so download one regularly."),
    node("p","What: customers, devices, plans, speed limits, payments, balances, notes, billing rules, and the network name, phone and messages of the portal."),
    node("p","Traffic data is not included. Neither are the other portal texts, the Bangla QR, the panel password and the network settings. They stay on the router through a firmware update, but are lost with the router."),block("actions",create));
  facts.classList.add("backup-facts");
  let restore;
  modal.append(node("h2","Billing backups"),facts,
    part("Copies on this router",node("p","The 3 newest copies and 2 automatic ones, one made each day."),list),info,
    restore = part("Restore",node("p","Going back to a copy replaces the live records. Choose a copy to see first what would change. Nothing is restored until you confirm."),choices,
      node("p","A file that you downloaded before is added to the copies first."),choose),summary,close);
  document.body.append(modal);
  restore.classList.add("backup-restore");
  modal.showModal();
  task(load);
};
