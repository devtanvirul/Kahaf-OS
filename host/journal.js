// Money received is always recorded with Pay. Adjustments have their own audit trail.
const journalLabels=["","Add credit","Remove credit","Credit refunded","Discount","Waive outstanding","Expense"];
function journalDialog(title) {
  const modal=document.createElement("dialog");
  modal.className="customer-editor";
  modal.append(node("h2",title));
  modal.onclose=()=>modal.remove();
  document.body.append(modal);
  return modal;
}

function adjustBalance(owner,title) {
  const session=generation, modal=journalDialog(title), kind=document.createElement("select");
  const field=(label,cap)=>{
    const input=document.createElement("input");
    input.maxLength=cap;
    input.placeholder=label;
    input.setAttribute("aria-label",label);
    return input;
  };
  const amount=field("Amount in taka",8),memo=field("Reason or expense category",64),info=node("p","");
  const cancel=overviewButton("Close",()=>modal.close()), save=overviewButton("Review adjustment",review);
  kind.setAttribute("aria-label","Type of adjustment");
  for (let i=1;i<=6;i++) if ((owner==="0")===(i===6)) kind.add(new Option(journalLabels[i],String(i)));
  info.setAttribute("role","status");
  amount.inputMode="numeric";
  let token="",busy=false;
  const controls=[kind,amount,memo,save,cancel];
  function reset() {
    token="";
    save.textContent="Review adjustment";
    amount.hidden=kind.value==="5";
    info.textContent="";
  }
  modal.oninput=reset;
  modal.oncancel=e=>{if (busy) e.preventDefault();};
  async function review() {
    if (session!==generation || busy) return;
    const bytes=new TextEncoder().encode(memo.value.trim());
    if (!bytes.length || bytes.length>88) {info.textContent="Enter a reason of up to 88 UTF-8 bytes.";return;}
    const committing=Boolean(token);
    busy=true;
    for (const el of controls) el.disabled=true;
    try {
      if (committing) {
        const result=await post("journal",{frame:token});
        if (!/^0{3220}$/.test(result.frame)) throw new Error();
        if (session===generation) location.reload();
        return;
      }
      const p=owner==="0"?{version:"0",revision:"0"}:await post("plan",{owner});
      const value=amount.hidden ? (await billToday(owner)).amount : whole(amount.value);
      if (!/^[1-9][0-9]{0,7}$/.test(value)) {info.textContent="Enter a positive amount up to 99,999,999 taka.";return;}
      const payload=[owner,p.version,p.revision,value].map(v=>recordHex(v,16)).join("")+recordHex(kind.value,2)+hexBytes(bytes);
      const {frame}=await post("journal",{frame:payload});
      if (!/^[0-9a-f]{3220}$/.test(frame) || session!==generation) throw new Error();
      token=frame.slice(0,32);
      info.textContent=journalLabels[Number(kind.value)]+" · "+taka(value)+" · "+recordDate(recordField(frame,28,4))+
        (owner==="0"?"":" · Credit "+taka(p.credit)+" → "+taka(recordField(frame,16,8))+" · Paid through "+recordDate(p.end)+" → "+recordDate(recordField(frame,24,4)))+
        " · "+memo.value.trim();
      save.textContent="Confirm adjustment";
    } catch {
      reset();
      info.textContent=committing?"Could not verify the result. Check the statement before trying again.":"Review refused. Check the due, unused credit and account status.";
    } finally {busy=false;for (const el of controls) el.disabled=false;}
  }
  modal.append(node("p",owner==="0"?"Record an expense already paid.":"Use Pay for money received. This records a balance change only. A refund records money already returned. Changes are permanent and dated today."),
    kind,amount,memo,info,block("actions",save,cancel));
  modal.showModal();
}

function businessReport(owner,title) {
  const session=generation, modal=journalDialog(title);
  const from=document.createElement("input"),to=document.createElement("input"), output=block(""), rows=block(""), status=node("p","");
  const current=new Date(Date.now()+21600000).toISOString().slice(0,10);
  for (const [input,name] of [[from,"From"],[to,"Through"]]) {
    input.type="date"; input.min="2000-01-01"; input.max="2199-12-31";
    input.setAttribute("aria-label",name);
  }
  let cursor=0n,serial=0;
  const more=overviewButton("Older adjustments",()=>load(true));
  function dates(start,end) {from.value=start;to.value=end;load(false);}
  function clear() {serial++; output.replaceChildren();rows.replaceChildren();more.hidden=true;cursor=0n;status.textContent="";}
  from.oninput=to.oninput=clear;
  async function load(append) {
    if (!append) clear();
    if (!from.value || !to.value || from.value>to.value) { status.textContent="Choose a valid date range.";return; }
    const attempt=++serial;
    more.hidden=true;
    status.textContent="Reading…";
    try {
      const payload=[from.value,to.value].map(v=>recordHex(laterPlain(v),8)).join("")+recordHex(owner,16)+recordHex(cursor,16);
      const {frame}=await post("statement",{frame:payload});
      if (session!==generation || attempt!==serial || !modal.open) return;
      if (!/^[0-9a-f]{3220}$/.test(frame)) throw new Error();
      const n=(at,size)=>recordField(frame,at,size);
      const sums=document.createElement("dl");
      sums.className="sums";
      let cash=0n;
      for (const [i,name] of ["Unspecified","Cash","bKash","Nagad","Bank","Other"].entries()) {
        const received=n(i*12,8),count=n(i*12+8,4);
        cash+=received;
        if (count) sums.append(...laterLine(name+" · "+count,taka(received)));
      }
      sums.append(...laterLine("Collected",taka(cash)));
      for (let k=1;k<=6;k++) {
        const value=n(72+(k-1)*8,8);
        if (value) sums.append(...laterLine(journalLabels[k],taka(value)));
      }
      sums.append(...laterLine("After expenses and refunds",taka(cash-n(112,8)-n(88,8))));
      output.replaceChildren(sums);
      const count=Number(n(120,1));
      if (count>3) throw new Error();
      for (let i=0,at=122;i<count;i++,at+=128) {
        cursor=n(at,8);
        const id=n(at+8,8),rev=n(at+16,8),date=recordDate(n(at+24,4)),kind=Number(n(at+28,1)),size=Number(n(at+37,1));
        if (size>88 || !journalLabels[kind]) throw new Error();
        const text=new TextDecoder().decode(Uint8Array.from({length:size},(_,k)=>Number(n(at+38+k,1))));
        rows.append(node("p",date+" · "+(id?customerId(id)+" #"+rev+" · ":"")+journalLabels[kind]+" · "+taka(n(at+29,8))+" · "+text));
      }
      more.hidden=!n(121,1);
      status.textContent="Recorded receipts only. Reversed and deleted receipts are excluded. Discounts are not cash.";
    } catch { if (attempt===serial) status.textContent="Could not read the report."; }
  }
  modal.append(block("actions",overviewButton("Today",()=>dates(current,current)),overviewButton("This month",()=>dates(current.slice(0,8)+"01",current)),
    overviewButton("This year",()=>dates(current.slice(0,4)+"-01-01",current))),
    block("batch-controls",from,to),overviewButton("Show report",()=>load(false)),output,status,rows,more,overviewButton("Close",()=>modal.close()));
  modal.showModal();
  dates(current.slice(0,8)+"01",current);
}
laterPanel.before(overviewButton("Business report",()=>businessReport("0","Business report")),overviewButton("Record expense",()=>adjustBalance("0","Record expense")));
