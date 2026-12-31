// Eighteen records per read. Only render a page of the filtered result.
function decodeDues(frame, after) {
  if (!/^[0-9a-f]{7708}$/.test(frame)) throw new Error("Invalid collection page");
  const n = (at,size) => BigInt("0x" + frame.slice(2*at,2*(at+size)));
  const count = Number(n(0,1)), more = n(1,1) === 1n, rows = [];
  if (count > 18 || (more && count !== 18)) throw new Error("Invalid page size");
  for (let i=0, at=14; i<count; i++, at+=212) {
    const id = n(at,8), length = Number(n(at+59,1));
    const state = ["","Blocked","Expired","Free","Active","Grace"][Number(n(at+56,1))];
    if (!state || length > 128 || id <= after) throw new Error("Invalid account");
    const bytes = Uint8Array.from({length},(_,j) => Number(n(at+60+j,1)));
    const name = new TextDecoder("utf-8",{fatal:true}).decode(bytes);
    rows.push({id:String(id), name, state, revision:String(n(at+8,8)), fee:n(at+16,8), credit:n(at+24,8),
      periods:Number(n(at+188,1)),due:n(at+32,8), extra:n(at+40,8), end:String(n(at+48,4)), last:String(n(at+52,4)),
      promised:n(at+57,1)===1n, monthly:n(at+58,1)===1n,
      paid:String(n(at+192,4)), amount:n(at+196,8), month:n(at+204,8)});
    after = id;
  }
  return {after,more,rows,today:String(n(2,4)),stamp:frame.slice(4,28)};
}

// All accounts with what they owe, shared by the pages for a minute. Whoever
// changes something calls staleOverview, and the next reader asks again.
let dues=null, duesAt=0, duesWait=null;
async function readDues(now) {
  if (!now && dues && performance.now()-duesAt<60000) return dues;
  if (duesWait) return duesWait;
  const session=generation, wait=(async()=>{
    const rows=[];
    for (let after=0n, stamp="";;) {
      // Several pages in one answer, each without the empty places at its end.
      const {frames}=await post("dues-pages",{frame:recordHex(after,16)});
      if (!Array.isArray(frames) || !frames.length) throw new Error("Invalid collection page");
      for (const frame of frames) {
        const part=decodeDues(frame.padEnd(7708,"0"),after);
        if (session!==generation || (stamp && stamp!==part.stamp)) throw new Error("Accounts changed");
        rows.push(...part.rows);
        stamp=part.stamp;
        after=part.after;
        if (!part.more) return {rows,today:part.today,by:new Map(rows.map(row=>[row.id,row]))};
      }
    }
  })();
  duesWait=wait;
  try {
    const got=await wait;
    dues=got;
    duesAt=performance.now();
    return got;
  } finally { if (duesWait===wait) duesWait=null; }
}

// A cell never starts a formula in a spreadsheet.
function csvText(lines) {
  const quote = v => {
    const s=String(v);
    return '"' + (/^[\s\uFEFF]*[=+@-]/.test(s) ? "'" : "") + s.replaceAll('"','""') + '"';
  };
  return "\uFEFF" + lines.map(line=>line.map(quote).join(",")).join("\r\n");
}
function saveText(text,name) {
  const a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([text],{type:"text/csv;charset=utf-8"}));
  a.download=name;
  a.click();
  setTimeout(()=>URL.revokeObjectURL(a.href),1000);
}

function billCsv(rows,devices) {
  const data = [["ID","Customer","State","Monthly fee","Paid through","Grace through","Unpaid months","Extra","Credit","Due","Pay next month","Last payment","Last amount","Paid this month","MACs"]];
  const macs = new Map();
  for (const [mac,device] of devices) {
    if (!macs.has(device.owner)) macs.set(device.owner,[]);
    macs.get(device.owner).push(mac);
  }
  for (const r of rows) data.push([customerId(r.id),r.name,r.state,r.fee,recordDate(r.end),r.last==="0" ? "" : recordDate(r.last),
    r.periods,r.extra,r.credit,r.due,r.promised ? "Yes" : "No",r.paid==="0" ? "" : recordDate(r.paid),r.amount,r.month,(macs.get(r.id)||[]).join(" ")]);
  return csvText(data);
}

let openDues, duesAgain;
{
  const desk = document.createElement("section"), list = block("dues-list"), summary = block("collection-stats");
  const note = node("p",""), search = document.createElement("input"), filter = document.createElement("select"), team = document.createElement("select"), sort = document.createElement("select");
  const refresh = overviewButton("Collection list",()=>load()), download = overviewButton("Export CSV",exportRows);
  const more = overviewButton("Show more",()=>{limit+=20; paint();});
  let all = [], groups = new Map(), today = "", limit = 20, serial = 0;
  search.type = "search";
  search.placeholder = "Name or customer number";
  search.setAttribute("aria-label","Search collection list");
  filter.setAttribute("aria-label","Collection filter");
  sort.setAttribute("aria-label","Sort collection");
  team.setAttribute("aria-label","Group");
  team.add(new Option("All groups",""));
  for (const label of ["All customers","Unpaid","Paid","Previous dues","Partially paid","Due today","Grace ends today","Grace ends in 3 days","Pay next month","Advance paid","With credit","Active","Grace","Expired","Free","Blocked"]) filter.add(new Option(label,label));
  for (const label of ["Customer number","Highest due","Earliest grace end","Paid through","Name"]) sort.add(new Option(label,label));
  desk.className = "panel";
  desk.hidden = true;
  desk.setAttribute("aria-label","Collection list");
  note.setAttribute("role","status");
  desk.append(summary,block("actions dues-tools",search,filter,team,sort,download),note,list,more);
  billingTools.append(refresh);
  laterPanel.before(desk);
  function filtered() {
    const term=search.value.trim().toLowerCase(), mode=filter.value;
    const rows=all.filter(r=>{
      if (team.value && (groups.get(r.id)||"-")!==team.value) return false;
      if (!(r.name+" "+customerId(r.id)).toLowerCase().includes(term)) return false;
      if (mode==="Previous dues") return r.periods>1;
      if (mode==="Partially paid") return r.due>0n && r.credit>0n;
      if (mode==="Unpaid") return r.due>0n;
      if (mode==="Paid") return !r.due && r.month>0n;
      if (mode==="Due today") return r.fee>0n && r.end===today;
      // Paid for more than the month that runs now.
      if (mode==="Advance paid") return r.fee>0n && (r.credit>=r.fee || r.end>laterEnd(today,1,Number(today.slice(6))));
      if (mode==="Pay next month") return r.promised;
      if (mode==="With credit") return r.credit>0n;
      if (mode.startsWith("Grace ends")) return r.state==="Grace" && r.last!=="0" && r.last>=today && r.last<=(mode.endsWith("today") ? today : laterNext(today,3));
      return mode==="All customers" || mode===r.state;
    });
    return rows.sort((a,b)=>{
      switch (sort.selectedIndex) {
        case 1: return a.due===b.due ? 0 : a.due>b.due ? -1 : 1;
        case 2: return (Number(a.last)||Infinity)-(Number(b.last)||Infinity);
        case 3: return Number(a.end)-Number(b.end);
        case 4: return a.name.localeCompare(b.name);
        default: return 0;
      }
    });
  }
  function paint() {
    const rows=filtered(), sum=f=>taka(rows.reduce((v,r)=>v+f(r),0n));
    const stat=(title,value)=>block("",node("span",title),node("b",value));
    summary.replaceChildren(node("strong","As of "+recordDate(today)+" · "+rows.length+" customers"),
      stat("Outstanding",sum(r=>r.due)),stat("Of which promised",sum(r=>r.promised?r.due:0n)),
      stat("Monthly fees",sum(r=>r.fee)),stat("Credit",sum(r=>r.credit)));
    list.replaceChildren();
    for (const r of rows.slice(0,limit)) {
      const title=r.name||customerId(r.id);
      const open=overviewButton(title,()=>showCustomer(r.id));
      const terms=customerId(r.id)+" · "+r.state+" · "+taka(r.fee)+"/month";
      const dates=r.fee ? "Paid through "+recordDate(r.end)+(r.state==="Grace" ? " · Grace through "+(r.last==="0"?"Unlimited":recordDate(r.last)) : "") : "Free plan";
      const balance=block("",node("strong",taka(r.due)+" due"+(r.periods>1?" · "+r.periods+" months":"")),node("small","Extra "+taka(r.extra)+" · Credit "+taka(r.credit)+(r.paid==="0" ? "" : " · Last paid "+recordDate(r.paid)+" "+taka(r.amount))));
      const item=block("dues-row",block("",open,node("small",terms)),node("span",dates),balance);
      if (r.fee) item.append(overviewButton("Collect",()=>withCustomer(r.id,payCustomer)));
      list.append(item);
    }
    more.hidden=rows.length<=limit;
    note.textContent=rows.length ? "Promised amounts are included in outstanding. Monthly fees include all selected plans." : "No matches.";
    download.disabled=!rows.length;
  }
  for (const input of [search,filter,team,sort]) input.oninput=()=>{limit=20;if(today)paint();};
  async function exportRows() {
    const current=serial, rows=filtered();
    download.disabled=true;
    try {
      const devices=await readSeen();
      if (current!==serial) return;
      saveText(billCsv(rows,devices),"kahaf-collection-"+today+".csv");
    } catch { if (current===serial) note.textContent="Export failed. Check the connection and try again."; }
    finally { if(current===serial) download.disabled=false; }
  }
  function clearDesk() {
    serial++;
    desk.hidden=more.hidden=download.disabled=true;
    refresh.disabled=false;
    search.value=today="";
    filter.selectedIndex=sort.selectedIndex=0;
    team.length=1;
    groups=new Map();
    all=[];
    list.replaceChildren();
    summary.replaceChildren();
  }
  // The summary above opens the list with one filter chosen.
  openDues=async (kind,group="")=>{
    const wait=load(kind,group);
    desk.scrollIntoView({block:"start"});
    await wait;
  };
  // After a payment made from this list: new numbers, the same filters and place.
  duesAgain=async () => {
    if (desk.hidden || !today) return;
    const current=serial, got=await readDues(true).catch(()=>null);
    if (!got || current!==serial) return;
    today=got.today;
    all=got.rows;
    paint();
  };
  async function load(kind = "", group = "") {
    clearDesk();
    if (kind) filter.value=kind;
    const current=serial;
    desk.hidden=false;
    refresh.disabled=true;
    note.textContent="Reading accounts…";
    try {
      const got=await readDues(true);
      if (current!==serial) return;
      today=got.today;
      all=got.rows;
      // The list works without the groups.
      const cards=await readFolios().catch(()=>new Map());
      if (current!==serial) return;
      groups=new Map([...cards].filter(([,card])=>card.group).map(([id,card])=>[id,card.group]));
      const known=[...new Set(groups.values())].sort();
      for (const name of known) team.add(new Option(name,name));
      if (known.length) team.add(new Option("No group","-"));
      team.hidden=!known.length;
      team.value=group;
      if (team.selectedIndex<0) team.value="";
      limit=20;
      refresh.textContent="Refresh collection";
      paint();
    } catch { if(current===serial) note.textContent="Could not read a consistent list. Refresh collection to try again."; }
    finally { if (current===serial) refresh.disabled=false; }
  }
  const show=showView, close=closeLive;
  showView=function showDesk(section) {
    if (section.id!=="billing") { clearDesk(); refresh.textContent="Collection list"; }
    show(section);
  };
  closeLive=()=>{clearDesk();close();};
}
