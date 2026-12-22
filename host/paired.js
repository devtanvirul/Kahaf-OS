
// Read-only reports lab. No path, upload or activation is accepted.
if (typeof panelBody==="function") {
  const reportsBody=panelBody;
  panelBody=(route,data)=>/^(pair|traffic)-/.test(route) ? data.frame : reportsBody(route,data);
}
const pairButton=node("button","ব্যাকআপ তুলনা");
byId("directory").prepend(pairButton);
let pairDialog=null;
function closePairReport() {
  clearTraffic();
  if (trafficDialog) { trafficDialog.remove(); trafficDialog=null; }
  if (!pairDialog) return;
  pairDialog.close();
  pairDialog.remove();
  pairDialog=null;
}
pairButton.onclick=async ()=>{
  if (pairDialog || !csrf) return;
  const dialog=document.createElement("dialog");
  pairDialog=dialog;
  dialog.className="customer-editor pair-report";
  dialog.setAttribute("aria-label","ব্যাকআপ তুলনা");
  const details=node("section","");
  const status=node("p","তুলনা চলছে…");
  status.setAttribute("role","status");
  const check=node("button","আবার যাচাই করুন");
  const cancel=node("button","বন্ধ করুন");
  check.hidden=true;
  let token="";
  dialog.append(node("h2","ব্যাকআপ তুলনা"),details,status,check,cancel);
  document.body.append(dialog);
  dialog.showModal();
  function active() { return pairDialog===dialog && csrf; }
  async function finish(action) {
    if (!active() || check.disabled) return;
    check.disabled=cancel.disabled=true;
    try {
      if (token) {
        const reply=await post("pair-"+action,{frame:token});
        if (reply.frame!=="01") throw new Error();
      }
      if (!active()) return;
      if (action==="cancel") closePairReport();
      else status.textContent="তুলনার পর কোনো পরিবর্তন পাওয়া যায়নি।";
    } catch {
      if (!active()) return;
      details.replaceChildren();
      status.textContent="যাচাই হয়নি। বন্ধ করে আবার তুলনা করুন।";
    } finally {
      token="";
      check.hidden=true;
      check.disabled=cancel.disabled=false;
    }
  }
  check.onclick=()=>finish("check");
  cancel.onclick=()=>finish("cancel");
  dialog.oncancel=e=>{e.preventDefault();cancel.click();};
  try {
    const {frame}=await post("pair-review",{frame:"01"});
    if (!active()) {
      if (csrf && typeof frame==="string" && /^[a-f0-9]{392}$/.test(frame))
        await post("pair-cancel",{frame:frame.slice(0,32)});
      return;
    }
    if (typeof frame!=="string" || !/^[a-f0-9]{392}$/.test(frame)) throw new Error();
    token=frame.slice(0,32);
    const dates=frame.slice(32,72).match(/.{8}/g).map(x=>parseInt(x,16));
    const values=frame.slice(72).match(/.{16}/g).map(x=>BigInt("0x"+x));
    function day(n) {
      if (!n) return "রেকর্ড নেই";
      const s=String(n);
      const d=new Date(Date.UTC(+s.slice(0,4),+s.slice(4,6)-1,+s.slice(6)));
      if (s.length!==8 || d.toISOString().slice(0,10).replaceAll("-","")!==s)
        throw new Error();
      return s.slice(6)+"/"+s.slice(4,6)+"/"+s.slice(0,4);
    }
    if (!dates[0]) throw new Error();
    details.append(node("p","ঢাকার তারিখ "+day(dates[0])+"। প্রথম ও শেষ রেকর্ডের মাঝে তথ্য বাদ থাকতে পারে। শেষ দিনের হিসাবও অসম্পূর্ণ হতে পারে।"));
    for (let i=0;i<2;i++) {
      const first=dates[1+i*2],last=dates[2+i*2];
      if (first>last || last>dates[0] || (!first)!==(!last) || (!first)!==(!values[18+i]))
        throw new Error();
      const box=node("section","");
      box.append(node("strong",i ? "ব্যাকআপ" : "চালু হিসাব"),
        node("p",first ? day(first)+" – "+day(last) : "ট্রাফিক রেকর্ড নেই"),
        node("p","আপলোড "+values[i*2]+" বাইট"),
        node("p","ডাউনলোড "+values[i*2+1]+" বাইট"),
        node("p","কার্যকর রসিদ ৳"+values[10+i]));
      details.append(box);
    }
    for (const [title,i] of [["গ্রাহক",12],["ডিভাইস",15],["গ্রাহকের দৈনিক রেকর্ড",4],["ডিভাইসের দৈনিক রেকর্ড",7]]) {
      details.append(node("strong",title),node("p","যোগ "+values[i]+" · বাদ "+values[i+1]+" · বদল "+values[i+2]));
    }
    status.textContent="শুধু তুলনা করা হয়েছে। কোনো ডেটা বদলায়নি।";
    check.hidden=false;
  } catch {
    if (!active()) return;
    details.replaceChildren();
    status.textContent="ব্যাকআপ ও চালু হিসাব যাচাই করা যায়নি।";
  }
};

// The 256-character native request allows seven 16-byte identities plus scope.
const trafficSelected=new Map();
const trafficPicked=node("button","");
const trafficAll=node("button","সব ডিভাইসের ট্রাফিক পর্যালোচনা");
const trafficReset=node("button","নির্বাচন বাতিল");
let trafficDialog=null;
byId("directory").prepend(trafficPicked,trafficReset,trafficAll);

function syncTraffic() {
  trafficPicked.textContent="নির্বাচিত ট্রাফিক পর্যালোচনা ("+trafficSelected.size+"/7)";
  trafficPicked.disabled=trafficReset.disabled=!trafficSelected.size;
  for (const input of document.querySelectorAll("input[data-traffic]")) {
    input.checked=trafficSelected.get(input.dataset.traffic)===input.dataset.owner;
    input.disabled=!input.checked && trafficSelected.size>=7;
  }
}
function clearTraffic() {
  trafficSelected.clear();
  syncTraffic();
}
function trafficChoice(id,owner) {
  const label=node("label","ট্রাফিক পর্যালোচনায় যোগ করুন");
  const input=document.createElement("input");
  input.type="checkbox";
  input.dataset.traffic=id;
  input.dataset.owner=owner;
  input.setAttribute("aria-label","ডিভাইস #"+id+" নির্বাচন");
  input.checked=trafficSelected.get(id)===owner;
  input.disabled=!input.checked && trafficSelected.size>=7;
  input.onchange=()=>{
    if (!input.checked) trafficSelected.delete(id);
    else if (trafficSelected.size<7) trafficSelected.set(id,owner);
    syncTraffic();
  };
  label.prepend(input);
  return label;
}
trafficReset.onclick=clearTraffic;
trafficPicked.onclick=()=>previewTraffic(false);
trafficAll.onclick=()=>previewTraffic(true);
syncTraffic();

async function previewTraffic(all) {
  if (!csrf || trafficDialog || pairDialog || (!all && !trafficSelected.size)) return;
  const rows=all ? [] : [...trafficSelected].sort(([a],[b])=>BigInt(a)<BigInt(b)?-1:1);
  const frame=all ? "02" : "01"+rows.flat().map(id=>BigInt(id).toString(16).padStart(16,"0")).join("");
  const dialog=document.createElement("dialog");
  trafficDialog=dialog;
  dialog.className="customer-editor pair-report traffic-report";
  dialog.setAttribute("aria-label","ট্রাফিক পরিষ্কারের প্রভাব");
  const details=node("section","");
  const status=node("p","হিসাব চলছে…");
  status.setAttribute("role","status");
  const check=node("button","আবার যাচাই করুন");
  const cancel=node("button","বন্ধ করুন");
  check.hidden=true;
  dialog.append(node("h2","ট্রাফিক পরিষ্কারের প্রভাব"),
    node("p",all?"সব গ্রাহকের সব ডিভাইস · সব তারিখ":"নির্বাচিত ডিভাইস · সব তারিখ"),
    ...rows.map(([id,owner])=>node("p","ডিভাইস #"+id+" · গ্রাহক #"+owner)),
    node("p","শুধু দৈনিক হিসাব। আজকের তথ্য অসম্পূর্ণ হতে পারে। কোনো তথ্য মুছবে না।"),
    details,status,check,cancel);
  document.body.append(dialog);
  dialog.showModal();
  let token="",expiry;
  function invalidate() {
    token="";
    check.hidden=true;
    details.replaceChildren();
    status.textContent="আবার নতুন করে পর্যালোচনা করুন।";
  }
  function close() {
    clearTimeout(expiry);
    dialog.remove();
    trafficDialog=null;
    if (token && csrf) post("traffic-cancel",{frame:token}).catch(()=>{});
  }
  cancel.onclick=close;
  dialog.oncancel=e=>{e.preventDefault();close();};
  check.onclick=async ()=>{
    if (!token || check.disabled) return;
    const handle=token;
    token="";
    check.disabled=true;
    try {
      const reply=await post("traffic-check",{frame:handle});
      if (reply.frame!=="01") throw new Error();
      if (trafficDialog===dialog && !check.hidden) {
        check.hidden=true;
        status.textContent="হিসাব আবার যাচাই হয়েছে। কোনো তথ্য মোছা হয়নি।";
      }
    } catch { invalidate(); }
  };
  try {
    const reply=await post("traffic-preview",{frame});
    if (typeof reply.frame!=="string" || !/^[a-f0-9]{184}$/.test(reply.frame)) throw new Error();
    token=reply.frame.slice(0,32);
    if (trafficDialog!==dialog) {
      if (csrf) await post("traffic-cancel",{frame:token});
      return;
    }
    const [today,first,last]=reply.frame.slice(32,56).match(/.{8}/g).map(x=>parseInt(x,16));
    const [devices,days,removed,adjusted,up,down,leftUp,leftDown]=
      reply.frame.slice(56).match(/.{16}/g).map(x=>BigInt("0x"+x));
    if (!today || first>last || last>today || !first!==!devices || !first!==!last ||
        removed+adjusted!==days || devices<days || (all && (leftUp || leftDown || adjusted))) throw new Error();
    function date(value) {
      const s=String(value);
      const d=new Date(Date.UTC(+s.slice(0,4),+s.slice(4,6)-1,+s.slice(6)));
      if (d.toISOString().slice(0,10).replaceAll("-","")!==s) throw new Error();
      return s.slice(6)+"/"+s.slice(4,6)+"/"+s.slice(0,4);
    }
    details.append(node("p","ঢাকার তারিখ "+date(today)),
      node("p",first ? "প্রথম ও শেষ রেকর্ড "+date(first)+" – "+date(last) : "ট্রাফিক রেকর্ড নেই"),
      node("p","ডিভাইসের দৈনিক রেকর্ড "+devices),
      node("p","গ্রাহকের দৈনিক হিসাবে বাদ "+removed+" · সংশোধন "+adjusted),
      node("p","বাদ যাবে এমন আপলোড "+up+" বাইট"),
      node("p","বাদ যাবে এমন ডাউনলোড "+down+" বাইট"),
      node("p","সব গ্রাহক মিলিয়ে অবশিষ্ট আপলোড "+leftUp+" বাইট"),
      node("p","অবশিষ্ট ডাউনলোড "+leftDown+" বাইট"));
    status.textContent="শুধু পর্যালোচনা হয়েছে।";
    check.hidden=false;
    expiry=setTimeout(invalidate,120000);
  } catch { invalidate(); }
}
