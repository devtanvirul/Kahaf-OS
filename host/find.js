// Packaged billing only. The router searches in all accounts and names the
// matches. Then only their cards are read, not every customer in between.
const findStates = {"":0, Blocked:1, Expired:2, Free:3, Active:4, Grace:5, "Needs attention":6};
const findBytes = 119;
let findTimer, findNext = "0", findVersion = -1;

function findLater() {
  clearTimeout(findTimer);
  findTimer = setTimeout(() => { if (!scan.hidden) findCustomers(); }, 400);
}

async function findCustomers() {
  if (!csrf) return;
  // Another read is running. Wait for it.
  if (more.disabled) return findLater();
  const bytes = new TextEncoder().encode(find.value.trim().normalize().toLowerCase());
  if (bytes.length > findBytes) return loadCustomers(true);
  const session = generation, version = filterVersion;
  if (findVersion !== version) {
    findVersion = version;
    findNext = "0";
    hits.clear();
  }
  scanning = more.disabled = true;
  filterCards();
  try {
    const hex = (value, size) => BigInt(value).toString(16).padStart(size, "0");
    const {frame} = await post("find", {frame:hex(findNext, 16) + hex(findStates[accountState.value], 2) +
      Array.from(bytes, byte => hex(byte, 2)).join("")});
    const count = /^[0-9a-f]{2}0[01][0-9a-f]{400}$/.test(frame) ? parseInt(frame.slice(0, 2), 16) : 99;
    if (count > 25) throw new Error("Invalid search result");
    for (let i = 0; i < count && filterVersion === version; i++) {
      const id = BigInt("0x" + frame.slice(4 + 16 * i, 20 + 16 * i)).toString();
      if (!records.some(item => item.row.id === id)) {
        // The directory answers with the next existing record, so compare the ID.
        const row = await post("customers", {after:(BigInt(id) - 1n).toString()});
        if (row?.id === id && !records.some(item => item.row.id === id)) placeCard(row);
      }
      hits.add(id);
      findNext = id;
      filterCards();
    }
    if (filterVersion === version && frame.slice(2, 4) === "00") found = version;
  } catch (e) { message.textContent = e.message; }
  finally {
    if (session === generation) {
      more.disabled = scanning = false;
      filterCards();
    }
  }
}

scan.onclick = findCustomers;
