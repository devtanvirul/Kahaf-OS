// Packaged billing only. How long usage history stays on the router. The
// default keeps everything. A shorter time deletes records, so it is reviewed.
const keepBlock = document.createElement("div"), keepChoice = document.createElement("select"), keepStatus = node("p", "");
const keepSave = overviewButton("Change", () => reviewKeep());
let keepBusy = false, keepSeen = 0;

function keepName(months) {
  return !months ? "Everything" : months % 12 ? months + " months" : months === 12 ? "1 year" : months / 12 + " years";
}

{
  const label = node("label", "Keep");
  keepBlock.id = "keep";
  keepBlock.hidden = true;
  keepStatus.setAttribute("role", "status");
  keepChoice.setAttribute("aria-label", "Keep");
  label.append(keepChoice);
  keepBlock.append(node("h2", "Data usage history"), label, keepStatus, keepSave);
  system.append(keepBlock);
}

async function askKeep(action, months = 0) {
  if (keepBusy || !csrf) return;
  const session = generation, hex = n => n.toString(16).padStart(2, "0");
  keepBusy = keepSave.disabled = true;
  keepStatus.textContent = action === 14 ? "Checking…" : "Saving…";
  try {
    const {frame} = await post("usage-keep", {frame:hex(action) + hex(months) + hex(keepSeen)});
    if (typeof frame !== "string" || !/^[0-9a-f]{4}$/.test(frame)) throw new Error("Invalid history reply");
    const result = parseInt(frame.slice(0, 2), 16);
    keepSeen = parseInt(frame.slice(2), 16);
    if (result > 6 || keepSeen > 120) throw new Error("Invalid history reply");
    keepChoice.replaceChildren(...[...new Set([0, 3, 6, 12, 24, 36, 60, keepSeen])].sort((a, b) => a - b)
      .map(n => new Option(keepName(n), n)));
    keepChoice.value = keepSeen;
    keepBlock.hidden = result === 6;
    keepStatus.textContent = switchResults[result] || (action === 15 ? "Saved." : "");
  } catch {
    if (session === generation) keepStatus.textContent = "The history setting could not be read or saved.";
  } finally {
    if (session === generation) keepBusy = keepSave.disabled = false;
  }
}

function reviewKeep() {
  const months = Number(keepChoice.value);
  if (keepBusy || !csrf || document.querySelector("dialog")) return;
  if (months === keepSeen) {
    keepStatus.textContent = "Nothing changed.";
    return;
  }
  const box = document.createElement("dialog"), shorter = months && (!keepSeen || months < keepSeen);
  box.className = "customer-editor";
  box.id = "keepReview";
  box.setAttribute("aria-label", "Keep data usage history");
  box.append(node("h2", "Keep: " + keepName(months)), node("p", shorter ?
    "Usage records older than " + months + " full months are deleted for good while collection runs. " +
      "Billing backups do not contain them. Payments and customers are not affected." :
    "Records that are already deleted do not return."),
    overviewButton(shorter ? "Delete older records" : "Save", () => {
      box.close();
      askKeep(15, months);
    }), " ", overviewButton("Cancel", () => box.close()));
  if (shorter) box.querySelector("button").classList.add("danger");
  box.onclose = () => box.remove();
  document.body.append(box);
  box.showModal();
}

function closeKeep() {
  keepBusy = keepSave.disabled = false;
  keepBlock.hidden = true;
  keepStatus.textContent = "";
  byId("keepReview")?.close();
}
