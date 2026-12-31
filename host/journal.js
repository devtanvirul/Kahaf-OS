// Money received is always recorded with Pay. Adjustments have their own audit trail.
const bookWays=["Unspecified","Cash","bKash","Nagad","Bank","Other"];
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

// What was received and adjusted between two days, for one customer or all.
async function readStatement(first,last,owner = "0",cursor = 0n) {
  const {frame}=await post("statement",{frame:[first,last].map(v=>recordHex(v,8)).join("")+recordHex(owner,16)+recordHex(cursor,16)});
  if (typeof frame!=="string" || !/^[0-9a-f]{3220}$/.test(frame)) throw new Error("Invalid report");
  const n=(at,size)=>recordField(frame,at,size), count=Number(n(120,1)), sums=[0n], rows=[];
  if (count>3) throw new Error("Invalid report");
  const ways=bookWays.map((name,i)=>({name,amount:n(i*12,8),count:Number(n(i*12+8,4))}));
  for (let k=0;k<6;k++) sums.push(n(72+k*8,8));
  for (let i=0,at=122;i<count;i++,at+=128) {
    const kind=Number(n(at+28,1)), size=Number(n(at+37,1));
    if (size>88 || !journalLabels[kind]) throw new Error("Invalid report");
    cursor=n(at,8);
    rows.push({id:n(at+8,8),revision:n(at+16,8),day:String(n(at+24,4)),kind,amount:n(at+29,8),
      text:new TextDecoder().decode(Uint8Array.from({length:size},(_,k)=>Number(n(at+38+k,1))))});
  }
  const cash=ways.reduce((sum,way)=>sum+way.amount,0n);
  return {ways,sums,cash,rows,cursor,more:n(121,1)===1n,expected:n(506,8),accounts:Number(n(514,4)),net:cash-sums[6]-sums[3]};
}

function businessReport(owner,title) {
  const session=generation, modal=journalDialog(title);
  const from=document.createElement("input"),to=document.createElement("input"), output=block(""), rows=block(""), status=node("p",""), deep=block("report-deep");
  const current=new Date(Date.now()+21600000).toISOString().slice(0,10);
  for (const [input,name] of [[from,"From"],[to,"Through"]]) {
    input.type="date"; input.min="2000-01-01"; input.max="2199-12-31";
    input.setAttribute("aria-label",name);
  }
  modal.classList.add("report");
  status.setAttribute("role","status");
  let cursor=0n,serial=0;
  const more=overviewButton("Older adjustments",()=>load(true)), detail=overviewButton("Payments in detail",details);
  function dates(start,end) {from.value=start;to.value=end;load(false);}
  function clear() {serial++; output.replaceChildren();rows.replaceChildren();deep.replaceChildren();more.hidden=detail.hidden=true;cursor=0n;status.textContent="";}
  from.oninput=to.oninput=clear;
  const alive=attempt=>session===generation && attempt===serial && modal.open;
  async function load(append) {
    if (!append) clear();
    if (!from.value || !to.value || from.value>to.value) { status.textContent="Choose a valid date range.";return; }
    const attempt=++serial;
    more.hidden=true;
    status.textContent="Reading…";
    try {
      const page=await readStatement(laterPlain(from.value),laterPlain(to.value),owner,cursor);
      if (!alive(attempt)) return;
      const sums=document.createElement("dl");
      sums.className="sums";
      for (const {name,amount,count} of page.ways) if (count) sums.append(...laterLine(name+" · "+count,taka(amount)));
      sums.append(...laterLine("Collected",taka(page.cash)));
      for (let k=1;k<=6;k++) if (page.sums[k]) sums.append(...laterLine(journalLabels[k],taka(page.sums[k])));
      sums.append(...laterLine("After expenses and refunds",taka(page.net)));
      output.replaceChildren(sums);
      cursor=page.cursor;
      for (const row of page.rows)
        rows.append(node("p",recordDate(row.day)+" · "+(row.id?customerId(row.id)+" #"+row.revision+" · ":"")+journalLabels[row.kind]+" · "+taka(row.amount)+" · "+row.text));
      more.hidden=!page.more;
      detail.hidden=false;
      status.textContent="Recorded receipts only. Reversed and deleted receipts are excluded. Discounts are not cash.";
    } catch { if (attempt===serial) status.textContent="Could not read the report."; }
  }
  // Every payment of the range, by day or month and by customer. Read on demand.
  async function details() {
    const attempt=++serial, first=laterPlain(from.value), last=laterPlain(to.value);
    detail.disabled=true;
    status.textContent="Reading payments…";
    deep.replaceChildren();
    try {
      const [book,names,changes]=[await readBook({first,last,owner}),await readNames(),owner==="0" ? await readBook({first,last,what:2}) : {rows:[]}];
      if (!alive(attempt)) return;
      const paid=book.rows.filter(row=>!row.reversed), monthly=from.value.slice(0,7)!==to.value.slice(0,7);
      const gather=(key,text)=>{
        const sums=new Map();
        for (const row of paid) { const k=key(row), old=sums.get(k)||[0n,0]; sums.set(k,[old[0]+row.amount,old[1]+1]); }
        const list=document.createElement("dl");
        list.className="sums";
        for (const [k,[amount,count]] of [...sums].sort((a,b)=>text==="By customer" ? (a[1][0]<b[1][0] ? 1 : -1) : a[0]<b[0] ? 1 : -1))
          list.append(...laterLine((/^\d/.test(k) ? k.split("-").reverse().join("/") : k)+" · "+count,taka(amount)));
        return block("",node("h3",text),list);
      };
      const label=id=>(names.get(id)||"")+" "+customerId(id);
      if (paid.length) deep.append(gather(row=>monthly ? row.paid.slice(0,4)+"-"+row.paid.slice(4,6) : laterDashed(row.paid),monthly ? "By month" : "By day"));
      if (paid.length && owner==="0") deep.append(gather(row=>label(row.id),"By customer"));
      if (owner==="0") {
        const all=await readDues();
        if (!alive(attempt)) return;
        const list=document.createElement("dl");
        list.className="sums";
        list.append(...laterLine("New customers",String(changes.rows.filter(row=>row.action===1).length)),...laterLine("Closed customers",String(changes.rows.filter(row=>row.action===6).length)),
          ...laterLine("Free customers now",String(all.rows.filter(row=>!row.fee).length)),...laterLine("Outstanding now",taka(all.rows.reduce((sum,row)=>sum+row.due,0n))));
        deep.append(block("",node("h3","Customers"),list));
      }
      const table=[["Date","Entry date","Customer number","Name","Receipt","Status","Amount","Method","Reference","Months","Paid through","Credit after"],
        ...book.rows.map(row=>[recordDate(row.paid),recordDate(row.day),customerId(row.id),names.get(row.id)||"",row.revision,row.reversed ? "Reversed" : "Recorded",row.amount,
          bookWays[row.method],row.reference,row.months,recordDate(row.end),row.credit])];
      deep.append(block("actions",overviewButton("Export payments (CSV)",()=>saveText(csvText(table),"kahaf-payments-"+from.value+"-"+to.value+".csv")),
        overviewButton("Print",()=>printNow(modal))));
      status.textContent=book.rows.length+(book.rows.length===1 ? " payment" : " payments")+(book.more ? ". Only the newest are shown. Choose a shorter range for all." : ".");
    } catch { if (alive(attempt)) status.textContent="Could not read the payments. Try again."; }
    finally { detail.disabled=false; }
  }
  const year=Number(current.slice(0,4)), month=Number(current.slice(5,7)), before=month===1 ? year-1+"-12" : year+"-"+String(month-1).padStart(2,"0");
  modal.append(block("actions",overviewButton("Today",()=>dates(current,current)),overviewButton("This month",()=>dates(current.slice(0,8)+"01",current)),
    overviewButton("Last month",()=>dates(before+"-01",laterDashed(laterEnd(laterPlain(before+"-01"),0,31)))),
    overviewButton("This year",()=>dates(current.slice(0,4)+"-01-01",current))),
    block("batch-controls",from,to),overviewButton("Show report",()=>load(false)),output,detail,deep,status,rows,more,overviewButton("Close",()=>modal.close()));
  modal.showModal();
  dates(current.slice(0,8)+"01",current);
}
billingTools.append(overviewButton("Business report",()=>businessReport("0","Business report")),overviewButton("Record expense",()=>adjustBalance("0","Record expense")));
