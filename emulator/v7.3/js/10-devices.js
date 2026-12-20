const aps = ['Main Wi-Fi', 'East AP', 'West AP', 'LAN1', 'LAN2', 'LAN3', 'LAN4', 'Home Wi-Fi', 'Guest Wi-Fi', 'Unknown AP'],
  owner = d => user(d.id)?.name || (d.id === -1 ? 'Personal' : 'Unassigned'),
  online = () => s.dev.filter(linkUp);
function hardware() {
  const choices = [['All','All locations'], ...aps];
  return div('deviceTabs',tabs(['Online · ' + online().length, 'History · ' + s.dev.length, 'Unassigned'], dt,
    i => 'picking=false;dt=' + i + ';render()')) +
    cardSearch('Device, customer, SSID or MAC','Name, SSID or MAC',
      pick('<span class="sr">Connection point</span>', 'apFilter', apFilter, choices,
      'apFilter=this.value;listDevices()')) + '<div id="list"></div>' +
    div('gap',small('Last online uses the demo date and Dhaka time. Internet access and router connection are shown separately.') +
      small('AP ও ব্যান্ড ডেমো ডেটা। NAT/WISP রাউটারের পেছনের ফোনের বদলে সাধারণত রাউটারের MAC দেখা যায়।'));
}
function deviceCard([d,i,u,name,access]) {
  const wire = d.ap.startsWith('LAN'), router = d.kind !== 'Device';
  const band = bands[d.band] || (d.ap === 'Unknown AP' ? 'Unknown' : 'Ethernet');
  const notice = u && ['Grace','Expired'].includes(state(u));
  const head = cardHead(i,d.name,e(name) + ' · ' + presence(linkUp(d)),
    '<span title="Internet access">' + chip(access, access === 'Allowed' ? 'ok' :
    access === 'Offline' ? '' : access === 'Notice' ? 'warn' : 'bad') + '</span>',
    ic(router ? 'router' : wire ? 'devices' : 'phone'));
  const daily = usageButton(usage(d,s.date,s.date).t,'dailyReport(0,0,0,' + i + ')',d.name);
  const via = div('viaLine',ic(wire ? 'port' : 'wifi') + '<span>' + bold(e(d.ap)) +
    ' · ' + e(band) + small(e([deviceWifi(d),d.kind].filter(Boolean).join(' · '))) + '</span>' +
    (notice && !picking ? btn('Portal' + ic('right'),'portal(' + d.id + ')','text') : ''));
  const macRow = div('macShortcut','<span>'+ic('devices')+'<code>'+e(d.mac)+'</code></span>' +
    (u && !picking ? btn('Replace MAC','openSwap(' + d.id + ',' + i + ')','mini soft') : ''));
  const manage = u ? btn('Manage','edit(' + d.id + ')') : d.id === 0 ? btn('Approve','assign(' + i + ')','mini soft') : '';
  const actions = picking ? '' : div('clientActions',btn('Details','join(' + i + ')') + manage +
    btn(d.online ? 'Disconnect' : 'Connect','toggle(' + i + ')',d.online?'mini':'mini soft') +
    trash('dev',i,'Delete '+d.name));
  return '<article class="client deviceCard">' + head + linkRow([d]) + daily + via + macRow + actions + '</article>';
}
function listDevices() {
  const index = accessIndex();
  const q = search.trim().toLowerCase();
  const list=[];
  let allowed = 0;
  s.dev.forEach((d,i) => {
    if ((dt === 0 && !linkUp(d)) || (dt === 2 && d.id !== 0) || (apFilter !== 'All' && d.ap !== apFilter)) return;
    const u = index.accounts.get(d.id), name = u ? u.name : d.id === -1 ? 'Personal' : 'Unassigned';
    if (q && ![name,d.name,d.mac,deviceWifi(d),d.ap,d.kind,u && khid(u),d.mac.split(':').join('')].join(' ').toLowerCase().includes(q)) return;
    const access = route(d,index);
    if (access === 'Allowed') allowed++;
    list.push([d,i,u,name,access]);
  });
  cardList('dev',list,allowed+' allowed',deviceCard);
}
function assign(i) {
  let d = s.dev[i];
  modal(d.mac, btn('New customer', 'edit(0,s.dev[' + i + '].mac)', 'primary') + div('gap',
      s.users.map(u => line(person(u), btn('Add MAC', 'edit(' + u.id + ',s.dev[' + i + '].mac)'))).join('')));
}
function toggle(i) {
  let d = s.dev[i];
  const before = linkUp(d);
  d.online = !d.online;
  trackLink(d, before);
  done('Device · ' + route(d));
}
function join(i = -1) {
  let d = s.dev[i] || {
    name: 'Android phone',
    ap: aps[0],
    band: 0
  };
  modal(i < 0 ? 'Simulate a device' : 'Device details', (i < 0 ? '' : line(bold(d.mac), row(netChip(d) +
    trash('dev', i, 'Delete device'))) + line('Last online', div('linkStamp', linkDetail(d))) +
    small('Demo date · Dhaka time (UTC+6)')) + form('saveJoin', '<input type=hidden name=i value="' + i + '">' +
    fields(field('Device name', 'name', d.name) + (i < 0 ? field('MAC address', 'mac', '', 'text',
      'required maxlength=17 oninput="formatMac(this)"') : '') + pick('Connected via', 'ap', d.ap, aps,
      'bandSwitch(this)') + pick('Wi-Fi band', 'band', d.band, [[0, bands[0]], [1, bands[1]], [2,
    'Wired / unknown']])) + sub(i < 0 ? 'Connect' : 'Save connection')) + (i >= 0 && route(d) === 'Allowed' ?
    div('gap', bold('Simulate traffic today') + form('addGB', '<input type=hidden name=i value="' + i + '">' +
    fields(['Download', 'Upload'].map(k => field(k + ' · GB', k, 0, 'number',
      'min=0 max=10000 step=0.01 required')).join('')) + sub('Add usage'))) : ''));
  bandSwitch($('box').querySelector('[name=ap]'));
}
function bandSwitch(x) {
  let f = x.form.elements.band,
    lan = x.value.startsWith('LAN'),
    z = wifiZone(x.value);
  bands.forEach((b, i) => {
    f.options[i].textContent = b + (z ? ' · ' + wifiName(s, z, i) + (['Dual band', b].includes(s[z + 'Band']) ?
      '' : ' (Off)') : '');
  });
  f.disabled = lan;
  f.options[2].disabled = !lan && x.value !== 'Unknown AP';
  if (lan) f.value = 2;else if (f.value === '2' && x.value !== 'Unknown AP') f.value = 0;
}
function saveJoin(o) {
  let d = s.dev[o.i];
  if (!d) {
    if (!validMac(o.mac)) return;
    if (findMac(o.mac)) return alert('Already in history. Use Connect.');
    attach({
      ...o,
      kind: 'Device'
    }, 0);
    d = findMac(o.mac);
  }
  const wasUp = linkUp(d);
  Object.assign(d, {
    ap: o.ap,
    band: +(o.band ?? 2),
    name: o.name,
    online: +o.i < 0 ? true : d.online
  });
  trackLink(d, wasUp);
  dt = 1;
  search = '';
  apFilter = 'All';
  done('Device · ' + route(d));
}
function addGB(o) {
  let d = s.dev[o.i];
  d.extra.push({
    day: s.date,
    down: +o.Download,
    up: +o.Upload
  });
  done('Usage recorded');
}
