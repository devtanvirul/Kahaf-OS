// One revision covers the inherited default and all individual exceptions.
async function tariffRead(owner, seq = "0000000000000000", mode = 255) {
  const payload = BigInt(owner).toString(16).padStart(16,"0") + seq + mode.toString(16).padStart(2,"0");
  const {frame} = await post("tariff", {frame:payload});
  if (!/^[0-9a-f]{16}0[012]0[12]$/.test(frame)) throw new Error("Invalid billing settings");
  const choice = Number(frame[17]), standard = Number(frame[19]);
  return {seq:frame.slice(0,16), choice, standard, monthly:(choice || standard) === 2};
}

async function tariffEditor(owner, title) {
  const dialog = document.createElement("dialog"), info = node("p","Reading settings…");
  const close = overviewButton("Close", () => dialog.close());
  const session = generation;
  dialog.className = "customer-editor";
  dialog.onclose = () => dialog.remove();
  dialog.append(node("h2",title), node("p","Charge extra for overdue days"), info, close);
  document.body.append(dialog);
  dialog.showModal();
  try {
    const rule = await tariffRead(owner);
    if (!dialog.open || generation !== session) return;
    const select = document.createElement("select");
    select.setAttribute("aria-label","Charge extra for overdue days");
    if (owner !== "0") select.add(new Option("Use default (" + (rule.standard === 2 ? "Off" : "On") + ")", "0"));
    select.add(new Option("On · Add the price of overdue days","1"));
    select.add(new Option("Off · Monthly bills only","2"));
    select.value = String(rule.choice);
    const save = overviewButton("Save billing settings", async () => {
      if (session !== generation || save.disabled) return;
      const mode = Number(select.value);
      select.disabled = save.disabled = true;
      try {
        const result = await tariffRead(owner,rule.seq,mode);
        if (result.choice !== mode) throw new Error();
        if (session === generation) location.reload();
      } catch {
        info.textContent = "Could not confirm the change. Close and reopen to check the saved setting.";
      }
    });
    save.className = "primary";
    info.before(select);
    close.before(save);
    select.onchange = () => {
      save.disabled = Number(select.value) === rule.choice;
      info.textContent = (owner === "0" ? "Applies to customers using the default. " : "Applies only to this customer. ") +
        ((Number(select.value) || rule.standard) === 2 ? "Unpaid months accumulate from the previous expiry, even when service is off. No daily surcharge. " : "Daily charges apply during regular grace. ") +
        "Past receipts and grace dates stay unchanged. Saving reloads the panel.";
    };
    select.onchange();
  } catch { info.textContent = "Billing settings unavailable. Check the router clock and connection."; }
}
laterPanel.before(overviewButton("Billing settings", () => tariffEditor("0","Billing settings")));
