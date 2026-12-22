
// Read-only reports lab. No path, upload or activation is accepted.
if (typeof panelBody==="function") {
  const reportsBody=panelBody;
  panelBody=(route,data)=>route.startsWith("pair-") ? data.frame : reportsBody(route,data);
}
const pairButton=node("button","ব্যাকআপ তুলনা");
byId("directory").prepend(pairButton);
let pairDialog=null;
function closePairReport() {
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
