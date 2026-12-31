// One revision covers the inherited default and all individual exceptions.
async function tariffRead(owner, seq = "0000000000000000", mode = 255, day=0, grace=0) {
  const payload = BigInt(owner).toString(16).padStart(16,"0") + seq + recordHex(mode,2) + recordHex(day,2) + recordHex(grace,2);
  const {frame} = await post("tariff", {frame:payload});
  if (!/^[0-9a-f]{16}0[012]0[12][0-9a-f]{8}$/.test(frame)) throw new Error("Invalid billing settings");
  const choice = Number(frame[17]), standard = Number(frame[19]);
  const [dayValue,graceValue,defaultDay,defaultGrace]=frame.slice(20).match(/../g).map(v=>parseInt(v,16));
  return {seq:frame.slice(0,16), choice, standard,dayValue,graceValue,defaultDay,defaultGrace, monthly:(choice || standard) === 2};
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
    const field=(label,first,value)=>{
      const el=document.createElement("select");
      el.setAttribute("aria-label",label);
      el.add(new Option(first,"0"));
      for (let i=1;i<=31;i++) el.add(new Option(String(i),String(i)));
      el.value=String(value);
      return el;
    };
    const day=field("Paid-through day","Keep the current anchor",rule.dayValue);
    const grace=field("Grace last day next month","Keep the usual grace days",rule.graceValue);
    const schedule=block("batch-controls",block("",node("p","Paid-through day"),day),block("",node("p","Grace last day next month"),grace));
    const preview=node("p","");
    // What the owner asked for. It only fills the form, Save is still needed.
    const wanted=overviewButton("Use the recommended settings",()=>{
      select.value="2";
      day.value="30";
      grace.value="5";
      select.onchange();
      save.focus();
    });
    const plan=owner==="0"?null:await post("plan",{owner});
    const save = overviewButton("Save billing settings", async () => {
      if (session !== generation || save.disabled) return;
      const mode = Number(select.value);
      select.disabled = day.disabled = grace.disabled = save.disabled = true;
      try {
        const result = await tariffRead(owner,rule.seq,mode,mode===2?Number(day.value):0,mode===2?Number(grace.value):0);
        if (result.choice !== mode) throw new Error();
        if (session === generation) location.reload();
      } catch {
        info.textContent = "Could not confirm the change. Close and reopen to check the saved setting.";
      }
    });
    save.className = "primary";
    info.before(select,schedule,...(owner==="0"?[wanted,node("p","No extra charge, bills run to day 30, and grace ends on day 5 of the next month. Always on: part payments, advance payments, turning off after the grace period, and payments count only after you confirm them.")]:[]),preview);
    close.before(save);
    select.onchange = day.onchange = grace.onchange = () => {
      const mode=Number(select.value), monthly=(mode||rule.standard)===2;
      schedule.hidden=mode!==2;
      const anchor=mode?Number(day.value):rule.defaultDay, last=mode?Number(grace.value):rule.defaultGrace;
      save.disabled = mode===rule.choice && (mode!==2 || (anchor===rule.dayValue && last===rule.graceValue));
      preview.textContent="";
      if (monthly) {
        preview.textContent="Applies on renewal. Short months use the last available day. Payment promises keep their own terms.";
        if (plan && anchor) {
          const next=laterEnd(plan.end,1,anchor);
          preview.textContent+=" One regular month from "+recordDate(plan.end)+" → "+recordDate(next)+
            (last?" · Grace through "+recordDate(laterEnd(next,1,last)):"");
        } else if (mode===0) preview.textContent+=" Default day "+(anchor||"unchanged")+" · Grace day "+(last||"unchanged");
      }
      info.textContent = (owner === "0" ? "Applies to customers using the default. " : "Applies only to this customer. ") +
        ((Number(select.value) || rule.standard) === 2 ? "Unpaid months accumulate from the previous expiry, even when service is off. No daily surcharge. " : "Daily charges apply during regular grace. ") +
        "Past receipts and grace dates stay unchanged. Saving reloads the panel.";
    };
    select.onchange();
  } catch { info.textContent = "Billing settings unavailable. Check the router clock and connection."; }
}
const billingTools = block("actions billing-tools");
laterPanel.before(billingTools);
billingTools.append(overviewButton("Billing settings", () => tariffEditor("0","Billing settings")));
