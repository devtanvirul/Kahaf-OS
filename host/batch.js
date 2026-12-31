// One staged set of plan changes, committed in a single SQLite transaction.
function batchPlan(old, fields) {
  const p={...old};
  if (fields.end) p.end=laterPlain(fields.end);
  if (fields.fee) p.fee=String(Number(fields.fee));
  if (fields.days) p.graceCode=String(Number(fields.days)+1);
  if (fields.last) {
    const days=(Date.parse(fields.last)-Date.parse(laterDashed(p.end)))/86400000;
    if (!Number.isInteger(days) || days<0 || days>9999) throw new Error("Check the last day of grace.");
    p.graceCode=String(days+1);
  }
  if (fields.rule && Number(fields.rule)!==(p.rule&3)) p.rule=Number(fields.rule);
  if (fields.block) p.blocked=fields.block;
  if (fields.forced) p.forced=fields.forced;
  if (p.fee==="0" && p.graceCode!=="6") throw new Error("Choose paying customers for a grace change.");
  return p;
}
function batchFrame(p,index,token) {
  return recordHex(index,2)+token+[p.owner,p.version,p.revision].map(v=>recordHex(v,16)).join("")+
    [p.fee,p.end,p.graceCode].map(v=>recordHex(v,8)).join("")+recordHex(p.blocked,2)+recordHex(p.forced,2)+p.seq+recordHex(p.rule,4);
}
function batchLabel(p) {
  const days=Number(p.graceCode)-1;
  const rule=["Default","Extra on","Extra off"][p.rule&3];
  return [rule+(p.rule>2?" · Anchor "+((p.rule>>2)&31)+" / grace "+(p.rule>>7):""),taka(p.fee),recordDate(p.end),days<0?"Unlimited grace":"Grace through "+recordDate(laterNext(p.end,days)),
    p.blocked==="1"?"Blocked":"Unblocked",p.forced==="1"?"Forced expiry":"Normal expiry"].join(" · ");
}
async function undoPlans() {
  const session=generation;
  try {
    const {frame}=await post("last-batch",{frame:"01"});
    if (!/^[0-9a-f]{3220}$/.test(frame)) throw new Error();
    const n=(at,size)=>BigInt("0x"+frame.slice(at*2,(at+size)*2)).toString();
    const count=Number(n(0,1)), rows=[], names=await readNames();
    if (!count || count>50 || session!==generation) return;
    for (let i=0,at=9;i<count;i++,at+=32) {
      const id=n(at,8);
      rows.push({id,name:names.get(id)||"",seq:frame.slice(2,18),revision:n(at+8,8),previous:{rule:Number(n(at+30,2)),fee:n(at+16,4),end:n(at+20,4),
        graceCode:n(at+24,4),blocked:n(at+28,1),forced:n(at+29,1)}});
    }
    editPlans(rows);
  } catch { if (session===generation) message.textContent="No reversible batch found. A later account change can prevent undo."; }
}
function editPlans(previous=null) {
  const rows=previous||records.filter(r=>r.box.checked).map(r=>r.row);
  if (!rows.length || rows.length>50 || confirming) return;
  const session=generation, modal=document.createElement("dialog"), controls=block("batch-controls"), list=block("batch-list"), info=node("p","");
  modal.className="customer-editor";
  const fields={};
  function input(key,label,type,options) {
    const el=document.createElement(options?"select":"input"), wrap=node("label",label);
    if (options) for (const [value,text] of options) el.add(new Option(text,value));
    else { el.type=type; if(type==="date") {el.min="2000-01-01"; el.max="2199-12-31";} }
    fields[key]=el;
    el.oninput=reset;
    wrap.append(el);
    controls.append(wrap);
  }
  input("end","Paid through","date");
  input("last","Grace last day","date");
  input("days","Grace days (-1 for unlimited)","text");
  input("fee","Monthly fee (1–999999)","text");
  input("rule","Extra overdue charges","",[["","Keep current setting"],["0","Use default"],["1","On"],["2","Off"]]);
  input("block","Access","",[["","Keep access"],["1","Block"],["0","Unblock"]]);
  input("forced","Expiry","",[["","Keep expiry status"],["1","Force expiry"],["0","Normal expiry"]]);
  controls.hidden=Boolean(previous);
  let token="", count=0, busy=false;
  const review=overviewButton("Review changes",preview), save=overviewButton("Confirm changes",commit), cancel=overviewButton("Cancel",()=>modal.close());
  function reset() {
    token=""; count=0; save.hidden=true; list.replaceChildren(); info.textContent="";
  }
  function lock(on) {
    busy=on;
    for (const field of [...Object.values(fields),review,save,cancel]) field.disabled=on;
  }
  async function preview() {
    reset();
    const data=Object.fromEntries(Object.entries(fields).map(([k,v])=>[k,v.value.trim()]));
    if (Object.values(fields).some(f=>!f.reportValidity())) return;
    if ((data.last && data.days) || (data.days && !/^(?:-1|[0-9]{1,4})$/.test(data.days)) ||
        (data.fee && !/^[1-9][0-9]{0,5}$/.test(data.fee))) {
      info.textContent="Check the fee and use either grace days or a grace date.";
      return;
    }
    lock(true);
    token="0".repeat(32);
    try {
      const {rows:promises}=await readLater();
      for (const row of rows) {
        if (session!==generation || !modal.open) return;
        const name=customerId(row.id)+" · "+row.name;
        if (promises.has(row.id)) throw new Error(name+" has a payment promise. Exclude it first.");
        const old=await post("plan",{owner:row.id});
        const rule=await tariffRead(row.id);
        old.seq=rule.seq;
        old.rule=rule.choice|(rule.dayValue<<2)|(rule.graceValue<<7);
        if (previous && (row.revision!==old.revision || row.seq!==rule.seq)) throw new Error("Account changed. Reopen the batch.");
        const next=previous ? {...old,...row.previous} : batchPlan(old,data);
        if (session!==generation || !modal.open) return;
        if (JSON.stringify(old)===JSON.stringify(next)) {list.append(node("p",name+" · No change"));continue;}
        const result=await post("plan-batch",{frame:batchFrame(next,count,token)});
        if (!/^[0-9a-f]{32}$/.test(result.frame)) throw new Error();
        token=result.frame;
        count++;
        list.append(block("",node("strong",name),node("p",batchLabel(old)),node("p","→ "+batchLabel(next))));
      }
      info.textContent=count ? count+" plans will change. Check each row before confirming." : "No changes.";
      save.hidden=!count;
    } catch (e) {
      token="";
      info.textContent="Nothing saved. "+(e.message||"Check the selected accounts and try again.");
    } finally {lock(false);}
  }
  async function commit() {
    if (!count || !token || session!==generation || busy) return;
    lock(true);
    try {
      const r=await post("plan-batch",{frame:recordHex(count,2)+token});
      if (r.frame!=="0".repeat(32)) throw new Error();
      if (session===generation) location.reload();
    } catch {
      reset();
      info.textContent="Could not confirm the batch. Reload the accounts before trying again.";
      lock(false);
    }
  }
  reset();
  modal.oncancel=e=>{if(busy)e.preventDefault();};
  modal.onclose=()=>modal.remove();
  modal.append(node("h2",(previous?"Undo changes to ":"Edit ")+rows.length+" plans"),node("p",previous?"This records a new batch restoring the previous plan values.":"Leave a field empty to keep its value. Changing the paid-through date keeps the number of grace days unless you set a last day. Payment promises must be edited separately."),
    controls,list,info,block("actions",review,save,cancel));
  document.body.append(modal);
  modal.showModal();
}
{
  const edit=overviewButton("Edit selected plans",()=>editPlans());
  edit.className="edit-plans";
  deleteChosen.before(edit);
  laterPanel.before(overviewButton("Undo last plan batch",undoPlans));
  showChosen();
}
