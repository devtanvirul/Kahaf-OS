// Only appended to the local, offline design preview. No router connection.
(async () => {
  const demo = block(""), select = document.createElement("select"), automatic = riverTime;
  demo.id = "demo";
  select.setAttribute("aria-label","Scene in Dhaka");
  for (const [label, value] of [["Auto · Dhaka",""],["Morning","morning"],["Afternoon","afternoon"],["Night","night"]])
    select.add(new Option(label,value));
  const shortcut=overviewButton("Portal",()=>views.find(v=>v.section===portalView).tabs[0].click());
  demo.append(node("b","Offline demo"),node("span",kahafVersion.split("-")[0]),select,shortcut);
  document.body.prepend(demo);
  riverTime = () => select.value || automatic();
  select.onchange = setRiverTime;
  const local = new Date(Date.now()+21600000), day = (n=0) => new Date(+local+n*86400000).toISOString().slice(0,10).replaceAll("-","");
  const clients = ["রহিম উদ্দিন","Nadia Islam","Arafat Hasan","Tanisha Ray","Sami Ahmed","Faria Noor","Rana Das","Adil Khan"].map((name,i)=>{
    const state = ["Grace","Active","Active","Expired","Active","Free","Active","Blocked"][i];
    return {name,state,id:String(i+1),phone:"",fee:state==="Free"?"0":"500",cap:"3",devices:"1",
      end:day([-4,16,10,-8,24,0,12,5][i]),credit:"0",revision:"1",version:"1",today:day(),blocked:state==="Blocked",forced:false,graceCode:7};
  });
  const phones = clients.map(({id,state},i)=>({id,owner:id,mac:"02:CA:11:00:00:0"+id,address:"10.66.0."+(21+i),
    state:["Blocked","Expired"].includes(state)?2:1,name:["Pixel 8","iPhone 15","Galaxy A35","Redmi Note","Laptop","Pixel 9","Realme","Tab"][i],
    via:1,port:"",changing:true}));
  const row = id => clients.find(c=>c.id===id);
  const next = after=>clients.find(c=>+c.id>+after)||null;
  const others = [[],[["Arman-Laptop",1,"lan4"],["Galaxy S24",2,"phy0-ap1"],["Smart-TV",2,"phy1-ap1"]],[["Visitor phone",2,"phy1-ap2"]]].map((list,n)=>
    list.map(([name,via,port],i)=>({mac:"02:CA:22:00:0"+n+":0"+i,state:i===2?2:1,address:(n===1?"192.168.1.":"10.77.0.")+(120+i),owner:"0",name,via,port,changing:via===2})));
  readNearby = async(network=0)=>network?others[network]:[...phones,{...phones[0],owner:"0",address:"10.66.0.40",name:"New phone",mac:"02:CA:11:00:00:31"}];
  readSeen = async()=>new Map();
  readNames = async()=>new Map(clients.map(c=>[c.id,c.name]));
  readForeign = async()=>({mode:1,rows:[]});
  readClaims = async()=>[];
  readGuestCodes = async()=>new Map([["6","WIFI26"]]);
  readLater = async()=>({rows:new Map(),today:day()});
  let tick = 0;
  readLive = async()=>{
    const serial=++tick, span=2000, rows=phones.filter(p=>p.state===1).map(({mac,owner},i)=>{
      const q = serial*.42+i;
      return {kind:2,mac,owner,down:Math.round(1900000*(2+Math.sin(q)+.6*Math.sin(3.4*q))/(1+i)),
        up:Math.round(390000*(1.5+Math.cos(q*.69))/(1+i))};
    });
    const sum = key => rows.reduce((n,r)=>n+r[key],0);
    return {flags:7,interval:2,history:300,mode:1,settling:false,link:2,wan:{serial,age:0,span,down:sum("down"),up:sum("up")},
      serial,age:0,span,counted:rows.length,rows};
  };
  function status(){
    const clock = Math.floor(Date.now()/1000);
    return {router:{model:"Cudy WR3000S",release:"OpenWrt 25.12.6",uptime:"342155",clock,synced:"1",certificate:clock+8640000,
      memory:268435456,memoryFree:154000000,storage:33554432,storageFree:21350000,load1:13,load5:21,load15:19,heat:317850},
      links:["wan","management","customer"].map((role,i)=>({role,state:"up",name:["eth0","br-lan","br-customers"][i],
        received:String(6600000000+tick*3500000),sent:String(1350000000+tick*440000)})),
      ports:["wan","lan1","lan2","lan3"].map((name,i)=>({name,state:i===3?"empty":"up",speed:1000,half:false})),
      customers:{total:8,grace:1,active:4,free:1,blocked:1,devices:8,expired:1}};
  }
  const factor = [1,7,30,365];
  readShareRows = async(period,offset,skip)=>({rows:skip?[]:clients.map(({id},i)=>({owner:id,
    down:BigInt(8-i)*380000000n*BigInt(factor[period]),up:BigInt(8-i)*50000000n*BigInt(factor[period])})),more:false});
  function usage({period=0,offset=0,owner="0",kind}){
    period=Number(period);offset=Number(offset);
    const y=local.getUTCFullYear(),m=local.getUTCMonth(),d=local.getUTCDate();
    const num = date=>+date.toISOString().slice(0,10).replaceAll("-","");
    const at = (month,date,year=y)=>num(new Date(Date.UTC(year,month,date)));
    const count = [1,7,at(m+offset+1,0)%100,12][period];
    const rows=Array.from({length:count},(_,i)=>{
      const start=d+(period?offset*7-(local.getUTCDay()+6)%7:offset);
      const first=period===3?at(i,1,y+offset):period===2?at(m+offset,i+1):at(m,start+i);
      const last=period===3?at(i+1,0,y+offset):first, elapsed=Number(first<=+day());
      const units=elapsed*(owner==="0"?36:9-Number(owner))*(period===3?30:1);
      const down=units*(380+(i*37)%90)*1000000, up=units*50000000;
      return {id:String(i+1),usage:{first,last,down:String(down),up:String(up),recorded:elapsed,elapsed,total:String(down+up)}};
    });
    const summary={first:rows[0].usage.first,last:rows.at(-1).usage.last};
    for(const key of ["up","down","elapsed","recorded","total"]) summary[key]=rows.reduce((v,r)=>v+Number(r.usage[key]),0);
    return {summary,rows:kind==="devices"?[{id:owner,usage:summary}]:rows,next:""};
  }
  usageHours = async(owner,back,summary)=>{
    const count=back?12:1+Math.floor(local.getUTCHours()/2),scale=count*(count+1)/2;
    const rows=Array.from({length:12},(_,i)=>{
      const f=i<count?(i+1)/scale:0, down=Math.floor(+summary.down*f), up=Math.floor(+summary.up*f);
      return {label:2*i+"h – "+(2*i+2)+"h",short:2*i+"h",up,down,total:up+down,recorded:+!!f,elapsed:+!!f};
    });
    return trafficChart(rows,4,false);
  };
  const values = Array.from({length:11},(_,i)=>portalStandard[i]||"");
  values[0]="নীলাকাশ নেটওয়ার্ক";
  values[2]="বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।";
  values[7]="0";
  readPortal = async()=>({revision:"0000000000000001",values:[...values]});
  let qr={shown:0,open:0,pace:128,modules:[],name:"",hosts:""};
  readPayQr = async()=>payQr=qr;
  writePayQr = async data=>{qr=data;};
  reviewPortal = async(current,revision,payload)=>payload;
  portalFrame = async(action,payload)=>{
    if (action!=="confirm")return offline();
    const fields=payload.split("\x1f");
    for(let i=0;i<values.length;i++)values[i]=fields[i]??portalStandard[i];
    if(values[4]===portalFirst)values[4]=portalStandard[4];
    if(!portalView.hidden)await showPortal();
  };
  // The words and sample pages that the router would send, from preview/pages.c.
  const words=demoPages.words.map(line=>line&&{...line});
  readWords = async()=>words.map(line=>line&&{...line});
  writeWords = async own=>{words.forEach((line,i)=>{if(line)line.own=own.get(i)??null;});};
  readSample = async(page,actual)=>demoPages.samples[page===2&&actual&&!qr.shown?1:page];
  readPreview = async id=>({kind:1,html:id});
  const drawPage=portalCopy,parsePage=portalMain;
  portalMain = html=>/^\d+$/.test(html)?html:parsePage(html);
  portalCopy = main=>{
    if(typeof main!=="string")return drawPage(main);
    const c=row(main), page=sampleCopy(demoPages.samples[({Grace:1,Expired:2,Blocked:19})[c.state]??11],values,wordOf(words));
    for(const s of page.querySelectorAll("dd,p")) if(s.textContent.includes(clients[0].name))
      s.textContent=s.textContent.replace(clients[0].name,c.name);
    return page;
  };
  const zeros=n=>"0".repeat(n);
  const mock={clock:zeros(18),services:"00070700",bot:zeros(218),mode:"0000","usage-keep":"000c",restart:"000000040001",
    line:"000064001401","ledger-list":zeros(224),monitor:"0002012c0700",check:"01010005","access-status":"01","usage-status":"01",
    reach:zeros(24),dhcp:zeros(48),guest:zeros(98),uplink:zeros(192)};
  const offline = () => {throw new Error("Offline demo. Changes and router operations are unavailable.");};
  post = async(route,data={})=>{
    const {owner,after,frame}=data, c=row(owner);
    if(route==="customers") return next(after);
    if(route==="customer-rows"){
      const ids=data.rows;
      return ids[0]==="="?{rows:ids.slice(1).split(",").map(id=>row(id)||null),end:false}:{rows:clients.filter(c=>+c.id>+ids),end:true};
    }
    if(route==="devices"){
      const p=phones.find(p=>p.owner===owner && +p.id>+after);
      return p?{id:p.id,mac:p.mac.replaceAll(":","")}:null;
    }
    if(route==="status")return status();
    if(route==="usage"||route==="usage-chart")return usage(data);
    if(route==="drive-state")return {frame:"00".repeat(27)};
    if(route==="device-totals"){
      const period=parseInt(frame.slice(0,2),16),hex=(n,size)=>Math.floor(n).toString(16).padStart(size,"0");
      const kept=period===4,span=usage({period:kept?3:period}).summary,rows=phones.map(p=>p.mac.replaceAll(":","").toLowerCase()+
        [[usage({period:kept?3:period,owner:p.owner}).summary]].flatMap(([u])=>[hex(u.recorded,8),hex(+u.up,16),hex(+u.down,16)]).join(""));
      return {frame:hex(rows.length,2)+"00"+hex(+span.first,8)+hex(+span.last,8)+hex(+day(-60),8)+rows.join("").padEnd(3192,"0")};
    }
    if(route==="profile"||route==="plan")return c||{name:"",phone:"",today:day(),cap:"3",version:"1",fee:"500",end:day(),credit:"0",revision:"1"};
    if(route==="rates")return {version:"1",down:"20000",up:"5000",revision:"1"};
    if(route==="quote"){
      const extra=data.basis==="daily"?({Grace:67,Expired:117})[c.state]||0:0;
      const months=data.unit==="months"?Number(data.value):Math.floor((Number(data.value)-extra)/500);
      return {...c,amount:String(500*months+extra),months:String(months),credit:"0",revision:"1"};
    }
    if(route==="billing"){
      const initial=data.before==="1";
      return {...c,revision:initial?"0":"1",op:initial?"0":"1",base:"0",day:day(-20),months:"1",amount:c.fee};
    }
    if(route==="collection"){
      const rows = clients.filter(r=>r.state==="Active" && (owner==="0"||r.id===owner) &&
        r.name.toLowerCase().includes(data.query.toLowerCase())).map(r=>({owner:r.id,revision:r.id,day:day(-1),end:r.end,amount:"500",credit:"0",months:1,op:1}));
      return {today:day(),rows,next:"",collected:"2000",due:2,free:1,credit:"0"};
    }
    if(route==="note")return {method:"Cash"};
    if(route==="find"){
      const text=new TextDecoder().decode(Uint8Array.from(frame.slice(18).match(/../g)||[],h=>parseInt(h,16))).toLowerCase();
      const state=parseInt(frame.slice(16,18),16);
      const ids=clients.filter(r=>(!state||findStates[r.state]===state||state===6&&["Expired","Grace"].includes(r.state)) &&
        [r.name,r.id,customerId(r.id),phones[r.id-1].mac].some(v=>v.toLowerCase().includes(text)));
      return {frame:ids.length.toString(16).padStart(2,"0")+"00"+ids.map(r=>Number(r.id).toString(16).padStart(16,"0")).join("").padEnd(400,"0")};
    }
    if(route==="wifi"||route==="radio"){
      const action=parseInt(frame.slice(0,2),16),index=frame.slice(2,4);
      if(!(route==="wifi"?[3,30]:[22]).includes(action))return offline();
      const band=index==="00"?"02":"05",start="0002"+index+"00"+zeros(15)+"1";
      if(route==="radio")return {frame:start+band+(band==="02"?"060614":"950650")+"00004244"};
      const name=action===30?"Home Wi-Fi":"Kahaf Hotspot";
      return {frame:(start+"010105"+band+name.length.toString(16).padStart(2,"0")+wifiBytes(name)).padEnd(98,"0")};
    }
    if(["logout","stay"].includes(route))return {};
    const read={reach:"21",guest:"1a",uplink:"10",dhcp:"07",monitor:"01","usage-keep":"0e",mode:"14",line:"18",restart:"0b"};
    if(read[route]&&!frame.startsWith(read[route]))return offline();
    if(Object.hasOwn(mock,route))return {frame:mock[route]};
    return offline();
  };
  resumeStay = async()=>{};
  botState.textContent="Demo only";
  const drawBot=renderBot;
  renderBot = data=>{
    drawBot(data);
    botState.textContent="Offline demo. Never enter a real Telegram token here.";
    botForm.querySelectorAll("input,button").forEach(el=>el.disabled=true);
  };
  document.dispatchEvent(new Event("preview-ready"));
  login.querySelectorAll("input,label,.stay-hint").forEach(el=>{el.hidden=true;el.disabled=true;});
  login.querySelector("p").textContent="Explore the offline sample. No router or password needed.";
  login.querySelector("button").textContent="Open demo";
  const showDemo=showShell;
  showShell=open=>{showDemo(open);shortcut.hidden=!open;};
  login.onsubmit=e=>{e.preventDefault();start();};
  async function start(){
    for(let i=50;i>=0;i--){
      const sample=await readLive();
      sample.age=sample.wan.age=i*2000;
      takeLive(sample);
    }
    await enter("offline");
    paintLive();
    if(location.hash==="#portal") views.find(v=>v.section===portalView).tabs[0].click();
  }
  await start();
})();
