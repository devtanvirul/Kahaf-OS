// Packaged billing only. One page for everything that takes up storage, and
// what can be deleted from it. Each step keeps its own review.
const database = document.createElement("section"), databaseStatus = node("p", ""), databaseBar = document.createElement("meter");
const databaseUse = node("p", ""), databaseCopies = node("p", ""), databaseList = block("nearby-list");
const databaseRefresh = iconButton("refresh", "Refresh", () => loadDatabase());
let databaseBusy = false, databaseParts;
database.id = "database";
database.hidden = true;
databaseStatus.setAttribute("role", "status");
databaseBar.max = 100;
databaseBar.hidden = true;
databaseBar.setAttribute("aria-label", "Storage used");

{
  const cleaning = block("nearby-list"), restoring = block("nearby-list");
  const part = (look, title, text, ...rest) => {
    const card = block("panel");
    card.append(cardTop(look, "plain", node("h3", title)), node("p", text), ...rest);
    (look === "refresh" ? restoring : /^(Storage|Backups)$/.test(title) ? databaseList : cleaning).append(card);
  };
  const open = (look, text, action) => iconButton(look, text, action);
  part("drive", "Storage", "Records, usage history and backups share this space with the settings of the router.", databaseUse, databaseBar);
  part("db", "Backups", "The router keeps the 3 newest copies, 2 automatic ones, one from before a restore and one imported file. Each can be deleted.",
    databaseCopies, open("db", "Manage backups", () => backupButton.click()));
  part("refresh", "Restore a backup", "Puts all billing records back to the time of a copy. Everything recorded after it is taken back. You see the numbers of the copy before you confirm. Traffic data and network settings stay as they are.",
    open("db", "Choose a copy", () => { backupButton.click(); seekPart(() => document.querySelector("dialog[open] .backup-restore")); }));
  part("wallet", "Receipts", "Deletes the details of old payments. Balances and paid-through dates stay. A backup is saved first.",
    open("trash", "Delete receipts by date", () => recordDialog("Delete receipts by date",
      {done:() => loadDatabase(), build:field => recordRange(field, "until")})));
  part("chart", "Data usage", "Daily download and upload totals grow every day. Delete old days once, or let the router do it.",
    open("trash", "Delete usage by date", () => cleanUsage()), " ",
    open("clock", "Limit the history", () => views.find(view => view.section === system).tabs[0].click()));
  part("users", "Customers", "Closes up to " + receiptMost + " accounts in one step. A backup is saved first.",
    open("trash", "Select customers to delete", () => {
      showView(byId("directory"));
      if (!choosing) chooseCustomers.click();
    }));
  database.append(pageHead(database, "Database", node("p", "What is stored on this router, and how to clear it."), databaseRefresh),
    databaseStatus);
  // Only looks at the page here: order.js, which has pageParts, comes later.
  databaseParts = [["Storage and backups", "What is stored now, and the newest copy of the records.", [databaseList]],
    ["Restore", "Only after a mistake or on a new router.", [restoring]],
    ["Delete old records", "Each step first shows what it would delete.", [cleaning]]];
  byId("directory").before(database);
  addView("Database", database, () => loadDatabase(), "db", "Router");
}

async function loadDatabase() {
  if (databaseBusy || !csrf) return;
  const session = generation;
  databaseBusy = databaseRefresh.ariaDisabled = true;
  databaseStatus.textContent = "Checking…";
  try {
    const {router} = await post("status", {}), {frame} = await post("ledger-list", {frame:"01"});
    if (session !== generation) return;
    if (typeof frame !== "string" || !/^[0-9a-f]{224}$/.test(frame)) throw new Error("Invalid list");
    const known = router.storage !== null && router.storageFree !== null, used = Number(router.storage) - Number(router.storageFree);
    databaseBar.hidden = !known;
    databaseBar.value = known ? Math.round(100 * used / Number(router.storage)) : 0;
    databaseUse.textContent = known ? overviewSize(used) + " of " + overviewSize(router.storage) + " used, " +
      overviewSize(router.storageFree) + " free" : "Unavailable";
    const newest = Math.max(...backupRows(frame).map(row => row.saved));
    let count = 0, bytes = 0;
    for (let at = 0; at < 224; at += 32) {
      if (!parseInt(frame.slice(at, at + 16), 16)) continue;
      count++;
      bytes += parseInt(frame.slice(at + 16, at + 32), 16);
    }
    databaseCopies.textContent = count ? count + (count === 1 ? " copy · " : " copies · ") + overviewSize(bytes) + ". The newest is from " + backupTime(newest) + "." : "No backups yet.";
    databaseStatus.textContent = "Read at " + clockNow() + ".";
  } catch {
    if (session === generation) databaseStatus.textContent = "Could not read the storage. Try again.";
  } finally {
    databaseBusy = databaseRefresh.ariaDisabled = false;
  }
}

function closeDatabase() {
  databaseBar.hidden = true;
  databaseStatus.textContent = databaseUse.textContent = databaseCopies.textContent = "";
}
