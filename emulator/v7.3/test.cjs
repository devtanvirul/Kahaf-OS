// Run after build.cjs. Tests the exact HTML generated locally, in a fresh VM.
const fs = require('node:fs');
const assert = require('node:assert/strict');
const vm = require('node:vm');
const src = fs.readFileSync(__dirname + '/Kahaf-OS-v7.3.html','utf8');
const script = src.split('<script>')[1].split('</script>')[0];
assert(!/<(?:link|script|iframe|img)\b[^>]*\b(?:src|href)=/i.test(src));
assert(src.includes("default-src 'none'"));
const storage = new Map();
const old = 'kahaf.os.emulator.v1';
const key = 'kahaf.os.emulator.v7';
function simulatedBrowser(blocked = false) {
  const nodes = {};
  const media = {matches:false, addEventListener(_,cb) { this.change=cb; }};
  const document = {
    documentElement:{dataset:{}},
    addEventListener(){}, body:{classList:{toggle(){}}},
    querySelector(){return {};},querySelectorAll(){return [];},
    getElementById(id) {
      return nodes[id] ||= {
        innerHTML:'',textContent:'',addEventListener(){}, showModal(){this.open=true;},close(){this.open=false;}
      };
    }
  };
  const localStorage = {
    getItem(k){if(blocked) throw Error('storage unavailable'); return storage.get(k)??null;},
    setItem(k,v){if(blocked) throw Error('storage unavailable'); storage.set(k,v);},
    removeItem(k){storage.delete(k);}
  };
  const ctx = vm.createContext({assert,console,document,localStorage,TextEncoder,media,
    Blob,window:{matchMedia:()=>media,addEventListener(){},scrollTo(){}},
    setInterval(){return 1;},clearInterval(){},setTimeout(){},clearTimeout(){},
    confirm(){return true;},alert(x){throw Error(x);}
  });
  const run=code=>vm.runInContext(code,ctx,{timeout:5000});
  run(script);
  return run;
}
let run=simulatedBrowser();
run(`
  assert.equal(document.documentElement.dataset.theme,'light');
  media.matches=true;media.change();
  assert.equal(document.documentElement.dataset.theme,'dark');
  appearance.choose('Light');media.change();
  assert.equal(document.documentElement.dataset.theme,'light');
  appearance.choose('Dark');
  assert.equal(document.documentElement.dataset.theme,'dark');
  s=base();s.ready=true;s.date='2026-12-20';seed(60);
  assert.equal(s.users.length,60);assert.equal(online().length,54);
  assert.equal(customerIndex().length,60);
  assert.equal(state(user(1)),'Active');
  assert.equal(state(user(2)),'Grace');
  assert.equal(state(user(3)),'Expired');
  assert.equal(state(user(5)),'Blocked');
  assert.equal(state(user(6)),'Free');
  assert.equal(wifiName(s,'Home',0),'Home_2.4G');
  assert.equal(wifiName(s,'Home',1),'Home_5G');
  assert.equal(route(s.dev[2]),'Notice');
  assert.equal(route(s.dev[1]),'Allowed');
  assert.equal(route(findMac(mac(210))),'Denied');
  assert.equal(route(findMac(mac(231))),'Allowed');
  s.mode='OpenWrt';assert.equal(route(findMac(mac(210))),'Allowed');s.mode='Kahaf OS';
  assert.equal(month('2024-01-31',1,31),'2024-02-29');
  assert.equal(month('2025-01-31',1,31),'2025-02-28');
  const q=calc(user(3),{basis:'auto',amount:2150});
  assert.equal(q.n,3);assert.equal(q.credit,50);
  s.dev[0].extra.push({day:s.date,down:3,up:1},{day:'2027-01-01',down:10,up:10});
  function reference(d,a,b){
    let down=0,up=0;
    const last=Date.parse([b,s.date,s.start].sort()[0])/864e5;
    if(d.seed)for(let k=Date.parse(d.first>a?d.first:a)/864e5;k<=last;k++){
      const x=(d.seed*73+k*31)%113;
      down+=x*(1+d.seed%4)/35;up+=(x%17)/15;
    }
    for(const z of d.extra)if(z.day>=a&&z.day<=b&&z.day<=s.date){down+=z.down;up+=z.up;}
    return {down,up};
  }
  let compared=0;
  for(const date of ['2026-12-20','2026-02-28','2027-01-20']){
    s.date=date;
    for(const kind of [0,1,2,3])for(const off of [-1,0]){
      const range=span(kind,off);
      for (const d of trafficRecords()) {
        const ref=reference(d,...range),got=usage(d,...range);
        assert.ok(Math.abs(ref.down-got.down)<1e-8);
        assert.ok(Math.abs(ref.up-got.up)<1e-8);
        compared++;
      }
    }
  }
  console.log('Usage comparisons passed:',compared);
  s.date='2026-12-20';
  const snapshotBefore=JSON.stringify(s);
  runCases();
  assert.ok($('box').innerHTML.includes('12 / 12'));
  assert.equal(JSON.stringify(s),snapshotBefore);
  console.log('12 isolated access checks passed');
`);
storage.set(old,run('JSON.stringify(s)'));
run=simulatedBrowser();
run(`
  assert.equal(document.documentElement.dataset.theme,'dark');
  assert.equal(s.users.length,60);
  assert.equal(version(),'7.3.0');
  assert.equal(routes.length,11);
  assert($('root').innerHTML.includes('Router health'));
  const realNow=Date.now;
  Date.now=()=>Date.parse('2026-12-20T03:29:00Z');
  const device=s.dev[0];
  assert.equal(linkLabel(device),'Online now');
  s.link=false;
  assert.equal(linkUp(device),true);
  s.link=true;
  updateLinks(()=>s.CustomerBand='Off');
  assert.equal(linkLabel(device),'20/12/2026 · 9:29 AM');
  updateLinks(()=>s.CustomerBand='Dual band');
  assert.equal(device.connectedAt,'2026-12-20T09:29');
  Date.now=()=>Date.parse('2026-12-20T06:07:00Z');
  updateLinks(()=>device.online=false);
  assert.equal(linkLabel(device),'20/12/2026 · 12:07 PM');
  assert.equal(linkLabel({online:false,seen:'2026-12-19'}),'19/12/2026 · Time unknown');
  assert.equal(linkLabel({online:false,seen:''}),'Never connected');
  assert.equal(stampText('2026-12-20T00:02'),'20/12/2026 · 12:02 AM');
  assert.equal(stampText('2026-12-20T23:59'),'20/12/2026 · 11:59 PM');
  const earlier={online:false,seen:'2026-12-20',seenTime:'10:22'};
  assert.ok(linkRow([device,earlier]).includes('12:07 PM'));
  assert.ok(linkRow([earlier,device]).includes('12:07 PM'));
  assert.ok(linkRow([earlier,s.dev[1]]).includes('Online since'));
  Date.now=realNow;
  s.users.length=5;save();
`);
assert.equal(JSON.parse(storage.get(old)).users.length,60);
assert.equal(JSON.parse(storage.get(key)).users.length,5);
simulatedBrowser()("assert.equal(s.users.length,5);assert.equal(linkLabel(s.dev[0]),'20/12/2026 · 12:07 PM')");
console.log('Last online, Dhaka clock, multi-device, legacy dates and persistence passed.');
simulatedBrowser(true)(`
  appearance.choose('Dark');
  assert.equal(document.documentElement.dataset.theme,'dark');
  assert.equal(mem,true);
  assert($('root').innerHTML.includes('Try demo'));
`);
console.log('Theme switching, offline start, V6 isolation and V7 persistence passed.');

// Exercise the shipped card renderers and actions with a fresh demo state.
// This mock checks markup, transitions and identities, not pixel layout.
run=simulatedBrowser();
run(`
  s=base(); s.ready=true; s.date='2026-12-20'; seed(60);
  const listHtml=()=>$('list').innerHTML;
  const countCards=()=>listHtml().split('<article ').length-1;
  const has=(what)=>assert.ok(listHtml().includes(what),'Missing '+what);
  const absent=(what)=>assert.ok(!listHtml().includes(what),'Unexpected '+what);
  const cardChecks=()=>{absent('<table');assert.equal(countCards(),listHtml().split('</article>').length-1)};
  go(1);
  assert.equal(countCards(),60);
  cardChecks();
  go(2);
  cardChecks();
  assert.equal(countCards(),54);
  for(const word of ['Online since','Online now','Manage','Approve','Replace MAC','Details','Disconnect','Portal','Data usage','Customer_2.4G','Allowed','Denied','Notice','5 GHz','Wired DHCP','Ethernet']) has(word);
  go(2,'All',1);
  assert.equal(countCards(),67);
  has('Last online');
  const originalGB=todayFor([s.dev[0]]).t;
  s.dev[1].id=1;
  user(1).limit=1;
  for (const wan of [true,false]) for (const lan of ['Off','Customer','Personal + Recovery']) {
    s.link=wan; s.lan1=lan;
    const index=accessIndex();
    for(const d of s.dev) assert.equal(route(d,index),route(d));
  }
  s.link=true;s.lan1='Customer';
  search='027a34c01002';refreshList(); has('Limit reached');
  user(1).limit=0;
  dailyReport(0,0,0,0);
  assert.ok($('box').innerHTML.includes(mac(1)));
  assert.ok(!$('box').innerHTML.includes(mac(2)));
  assert.ok($('box').innerHTML.includes(gb(originalGB)));
  dailyReport(1);
  assert.ok($('box').innerHTML.includes(mac(1)) && $('box').innerHTML.includes(mac(2)));
  for (const i of [0,1,2,3]) {
    dailyReport(0,i,-1,0);
    assert.ok($('box').innerHTML.includes(fmt(span(i,-1)[0])));
    assert.ok($('box').innerHTML.includes(gb(usage(s.dev[0],...span(i,-1)).t)));
  }
  s.dev[1].id=2; closeBox();
  search='027A34C01002'; refreshList();
  assert.equal(countCards(),1);
  has('openSwap(2,1)'); has('join(1)'); has('toggle(1)'); has('portal(2)');
  picking=true; refreshList();
  has('value="1"'); has('Delete all shown');
  go(2,'All',2);
  assert.equal(countCards(),5);
  has('Approve'); absent('Replace MAC');
  go(2,'All',1);
  apFilter='LAN3';refreshList();assert.equal(countCards(),1);
  has('Home PC'); absent('Manage');
  go(3);
  assert.equal(countCards(),50);
  cardChecks();
  for(const word of ['Active','Expired','Grace','Blocked','Pay / advance','Monthly bill','Credit','Paid through','Grace until','23/12/2026','Portal','Edit','Delete customer','KH-003']) has(word);
  absent('KH-006');
  filter='Needs attention'; refreshList();
  assert.equal(countCards(),20);
  search='KH-003';refreshList();
  assert.equal(countCards(),1);
  has('pay(3)');has('filterGo(&quot;Expired&quot;)');
  const before=JSON.stringify(user(3));
  record({id:3,amount:2150,basis:'auto',method:'Cash',ref:'<b>Ref</b>'});
  assert.equal(countCards(),0);has('Clear filters');
  assert.equal(user(3).credit,50);
  assert.equal(state(user(3)),'Active');
  go(3,'All',1);
  has('reverse(0,true)'); has('reverse(0,false)'); has('&lt;b&gt;Ref&lt;/b&gt;');absent('<b>Ref</b>');
  has('৳2,150');has('Cash');has('KH-003');
  reverse(0,false);
  assert.equal(JSON.stringify(user(3)),before);
  has('Reversed');absent('reverse(0,');
  record({id:3,amount:450,basis:'auto',method:'Nagad',ref:'first'});
  record({id:3,amount:250,basis:'auto',method:'Bank',ref:'second'});
  assert.equal(countCards(),3);assert.equal(user(3).credit,0);
  has('reverse(0,true)');absent('reverse(1,true)');
  search='first'; refreshList();
  assert.equal(countCards(),1); absent('reverse(');has('Nagad');
  picking=true;refreshList();has('value="1"');has('data-kind="pay"');
  go(3,'Recorded',1);assert.equal(countCards(),2);has('৳700 recorded');
  go(3,'Reversed',1);assert.equal(countCards(),1);has('৳0 recorded');
  const paidEnd=user(3).end;
  requestErase('pay',[2]);eraseConfirmed({});
  assert.equal(s.pay.length,2);assert.equal(user(3).end,paidEnd);
  go(3,'All',1);reverse(0,false);
  assert.equal(user(3).credit,450);
  record({id:3,amount:950,basis:'auto',method:'Cash',ref:'corrected'});
  assert.equal(s.pay[0].n,2);assert.equal(user(3).credit,0);
  assert.equal(s.pay[0].amount,950); has('corrected');
  user(2).phone='01711000000';
  go(3);search='01711000000';refreshList(); assert.equal(countCards(),1);has('KH-002');
  filter='Blocked';search='';refreshList();assert.equal(countCards(),10);
  s.dev[0].name='<img src=x>';user(1).name='A <script> & B';
  go(2);has('&lt;img src=x&gt;');has('A &lt;script&gt; &amp; B');absent('<img src=x>');
  go(3);has('A &lt;script&gt; &amp; B');absent('<script>');
  go(2);picking=true;refreshList();has('Select all (54)');
  go(3);picking=true;refreshList();has('Select all (50)');
  go(1);assert.equal(picking,false);
  assert.equal(s.dev.length,67);
  // Rendering all cards is the fallback when IntersectionObserver is absent.
  // Mock it here to test incremental rendering and recycling, including selection.
  let observed=0, nextBatch, tail, gridText;
  document.createElement=()=>tail={isConnected:true,remove(){this.isConnected=false;}};
  $('list').querySelector=()=>({after(){},insertAdjacentHTML(_,html){gridText+=html;}});
  window.scrollY=0;
  window.IntersectionObserver=globalThis.IntersectionObserver=class {
    constructor(cb){nextBatch=()=>cb([{isIntersecting:true}]);}
    observe(){observed=1;} unobserve(){observed=0;} disconnect(){observed=0;}
  };
  for (const [page,tab,expected] of [[1,0,60],[2,1,67],[3,0,50],[3,1,3]]) {
    gridText='';
    go(page,'All',tab);
    assert.equal(countCards(),Math.min(12,expected));
    let guard=0;
    while(observed && ++guard<20) nextBatch();
    assert.equal(countCards()+gridText.split('<article ').length-1,expected);
    assert.equal(observed,0);
    picking=true;refreshList();
    assert.equal(countCards(),expected);
    assert.equal(listHtml().split('class="check mark"').length-1,expected);
  }
  const template=s.pay[0];
  s.pay=Array.from({length:300},(_,i)=>({...template,id:1+i%60,ref:'R-'+i,void:i%5===4}));
  go(3,'All',1);
  assert.equal(countCards(),12);
  gridText='';
  while(observed && gridText.length<2000000) nextBatch();
  assert.equal(countCards()+gridText.split('<article ').length-1,300);
  assert.equal((listHtml()+gridText).split('reverse(').length-1,96);
  search='R-178';refreshList();assert.equal(countCards(),1);absent('reverse(');
  picking=true;refreshList();has('value="178"');
  go(3,'Reversed',1);picking=true;refreshList();
  assert.equal(countCards(),60);has('Select all (60)');
  s=base();s.ready=true;
  go(3);has('No monthly plans');
  go(3,'All',1);has('No payments yet');
  go(2);has('No devices online');
  go(1);assert.equal(countCards(),0);
  console.log('Customer, device, collection and receipt cards, access, search, payment changes, selection, lazy loading and empty lists passed.');
`);
