
// Read-only reports lab. No path, upload or activation is accepted.
if (typeof panelBody==="function") {
  const reportsBody=panelBody;
  panelBody=(route,data)=>/^(pair|traffic)-/.test(route) ? data.frame : reportsBody(route,data);
}
const pairButton=node("button","Compare backups");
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
  dialog.setAttribute("aria-label","Compare backups");
  const details=node("section","");
  const status=node("p","Comparing…");
  status.setAttribute("role","status");
  const check=node("button","Recheck");
  const cancel=node("button","Close");
  check.hidden=true;
  let token="";
  dialog.append(node("h2","Compare backups"),details,status,check,cancel);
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
      else status.textContent="No changes since comparison.";
    } catch {
      if (!active()) return;
      details.replaceChildren();
      status.textContent="Could not verify. Close and compare again.";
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
      if (!n) return "No records";
      const s=String(n);
      const d=new Date(Date.UTC(+s.slice(0,4),+s.slice(4,6)-1,+s.slice(6)));
      if (s.length!==8 || d.toISOString().slice(0,10).replaceAll("-","")!==s)
        throw new Error();
      return s.slice(6)+"/"+s.slice(4,6)+"/"+s.slice(0,4);
    }
    if (!dates[0]) throw new Error();
    details.append(node("p","Dhaka dates "+day(dates[0])+". Records may have gaps and the final day may be incomplete."));
    for (let i=0;i<2;i++) {
      const first=dates[1+i*2],last=dates[2+i*2];
      if (first>last || last>dates[0] || (!first)!==(!last) || (!first)!==(!values[18+i]))
        throw new Error();
      const box=node("section","");
      box.append(node("strong",i ? "Backup" : "Live records"),
        node("p",first ? day(first)+" – "+day(last) : "No traffic records"),
        node("p","Upload "+values[i*2]+" bytes"),
        node("p","Download "+values[i*2+1]+" bytes"),
        node("p","Active receipts ৳"+values[10+i]));
      details.append(box);
    }
    for (const [title,i] of [["Customers",12],["Devices",15],["Customer days",4],["Device days",7]]) {
      details.append(node("strong",title),node("p","Added "+values[i]+" · Removed "+values[i+1]+" · Changed "+values[i+2]));
    }
    status.textContent="Comparison only. No data changed.";
    check.hidden=false;
  } catch {
    if (!active()) return;
    details.replaceChildren();
    status.textContent="Could not verify backup and live records.";
  }
};

// The 256-character native request allows seven 16-byte identities plus scope.
const trafficSelected=new Map();
const trafficPicked=node("button","");
const trafficAll=node("button","Review traffic for all devices");
const trafficReset=node("button","Clear selection");
let trafficDialog=null;
byId("directory").prepend(trafficPicked,trafficReset,trafficAll);

function syncTraffic() {
  trafficPicked.textContent="Review selected traffic ("+trafficSelected.size+"/7)";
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
  const label=node("label","Include in traffic review");
  const input=document.createElement("input");
  input.type="checkbox";
  input.dataset.traffic=id;
  input.dataset.owner=owner;
  input.setAttribute("aria-label","Select device #"+id);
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
  dialog.setAttribute("aria-label","Traffic cleanup impact");
  const details=node("section","");
  const status=node("p","Calculating…");
  status.setAttribute("role","status");
  const check=node("button","Recheck");
  const cancel=node("button","Close");
  check.hidden=true;
  dialog.append(node("h2","Traffic cleanup impact"),
    node("p",all?"All customers and devices · All dates":"Selected devices · All dates"),
    ...rows.map(([id,owner])=>node("p","Device #"+id+" · Customer #"+owner)),
    node("p","Daily totals only. Today may be incomplete. No data will be deleted."),
    details,status,check,cancel);
  document.body.append(dialog);
  dialog.showModal();
  let token="",expiry;
  function invalidate() {
    token="";
    check.hidden=true;
    details.replaceChildren();
    status.textContent="Start a new review.";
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
        status.textContent="Totals rechecked. No data deleted.";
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
    details.append(node("p","Dhaka dates "+date(today)),
      node("p",first ? "First and last records "+date(first)+" – "+date(last) : "No traffic records"),
      node("p","Device days "+devices),
      node("p","Customer days removed "+removed+" · Updated "+adjusted),
      node("p","Upload to remove "+up+" bytes"),
      node("p","Download to remove "+down+" bytes"),
      node("p","Remaining upload across all customers "+leftUp+" bytes"),
      node("p","Remaining download "+leftDown+" bytes"));
    status.textContent="Review only.";
    check.hidden=false;
    expiry=setTimeout(invalidate,120000);
  } catch { invalidate(); }
}
