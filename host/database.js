// Packaged billing only. One page for everything that takes up storage, and
// what can be deleted from it. Each step keeps its own review.
const database = document.createElement("section"), databaseStatus = node("p", ""), databaseBar = document.createElement("meter");
const databaseUse = node("p", ""), databaseCopies = node("p", ""), databaseList = block("nearby-list");
const databaseRefresh = iconButton("refresh", "Refresh", () => loadDatabase());
let databaseBusy = false;
database.id = "database";
database.hidden = true;
databaseStatus.setAttribute("role", "status");
databaseBar.max = 100;
databaseBar.hidden = true;
databaseBar.setAttribute("aria-label", "Storage used");

{
  const part = (look, title, text, ...rest) => {
    const card = block("panel");
    card.append(cardTop(look, "plain", node("h2", title)), node("p", text), ...rest);
    databaseList.append(card);
  };
  const open = (look, text, action) => iconButton(look, text, action);
  part("drive", "Storage", "Records, usage history and backups share this space with the settings of the router.", databaseUse, databaseBar);
  part("db", "Backups", "The router keeps the 3 newest copies, 2 automatic ones, one from before a restore and one imported file. Each can be deleted.",
    databaseCopies, open("db", "Manage backups", () => backupButton.click()));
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
    databaseStatus, databaseList);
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
    let count = 0, bytes = 0;
    for (let at = 0; at < 224; at += 32) {
      if (!parseInt(frame.slice(at, at + 16), 16)) continue;
      count++;
      bytes += parseInt(frame.slice(at + 16, at + 32), 16);
    }
    databaseCopies.textContent = count ? count + (count === 1 ? " copy · " : " copies · ") + overviewSize(bytes) : "No backups yet.";
    databaseStatus.textContent = "";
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
