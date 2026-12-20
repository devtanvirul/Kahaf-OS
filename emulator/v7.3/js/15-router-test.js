let lab = {
  mac: '',
  path: 'Wired DHCP',
  fault: 'None',
  client: 'Android',
  notice: true,
  run: 0,
  drop: false,
  paid: false
};
function labSet(k, v) {
  lab[k] = v;
  lab.run = 0;
  lab.paid = false;
  render();
}
function labStart() {
  lab = {
    ...lab,
    mac: '',
    path: 'Wired DHCP',
    fault: 'None',
    notice: true,
    run: 0,
    drop: false,
    paid: false
  };
  render();
}
function labReconnect() {
  lab.run++;
  lab.drop = false;
  render();
}
function testPhone() {
  let d = findMac(lab.mac),
    u = d && user(d.id),
    z = d && available(d),
    account = d ? route(d) : 'No record';
  let wan = s.link,
    macOk = !!d && d.online && !!z,
    allow = account === 'Allowed',
    due = account === 'Notice',
    issue = lab.fault,
    dns = wan && macOk && issue !== 'DNS failure',
    slow = issue === 'Slow link' || issue === 'MTU problem',
    connected = allow && dns && issue !== 'DHCP conflict' && !lab.drop;
  let status = lab.drop ? 'Disconnected' : !macOk ? 'Device offline' : !wan ? 'WAN down' :
    issue === 'DHCP conflict' ? 'Address conflict' : !dns ? 'DNS unavailable' : due ? 'Payment required' : !allow ?
    account : slow ? 'Slow internet' : 'Internet available';
  let detail = lab.drop ? 'Reconnect the simulated phone to run its connectivity check.' : !macOk ?
    'Connect this MAC in Devices and check its Wi-Fi band or LAN role.' : !wan ?
    'The upstream link is down. Check the ISP connection first.' : issue === 'DHCP conflict' ?
    'Check for a second DHCP server on the same bridge. In routed mode use distinct LAN and WAN subnets.' : !dns ?
    'DNS checks are failing in this scenario. Test name resolution from both routers.' : due ? lab.notice ?
    'The phone detected the payment page. Normal internet remains blocked.' :
    'No automatic pop-up. The customer can open the local bill page manually.' : !allow ?
    'Check the approved MAC, account block and device limit.' : issue === 'Slow link' ?
    'Compare a wired connection with Wi-Fi, then check radio signal, load and speed limits.' :
    issue === 'MTU problem' ? 'Some sites may stall. Compare the ISP MTU settings and second-router path.' :
    z !== 'Customer' ? 'This connection bypasses customer billing.' : isOW() ?
    'OpenWrt mode bypasses customer restrictions.' : state(u) === 'Grace' ?
    'Internet stays on in grace. No login or automatic redirect.' : 'Internet works without portal login.';
  let canSee = due && dns && !lab.drop && issue !== 'DHCP conflict';
  let download = Math.min(u && z === 'Customer' && !isOW() && u.down || 100, slow ? 3 : lab.path === 'WISP' ? 38 : 78);
  let upload = Math.min(u && z === 'Customer' && !isOW() && u.up || 100, slow ? 1 : lab.path === 'WISP' ? 13 : 27);
  let result = div('probe', between('<span>' + ic('phone') + ' ' + lab.client + '</span>', chip('Simulation')) +
    '<h2>' + status + '</h2><p>' + detail + '</p>' + (connected ? div('speedPair', '<div>' + small('Download') +
    bold(download + ' Mbps') + '</div><div>' + small('Upload') + bold(upload + ' Mbps') + '</div>') : '') + (canSee ?
    div('billSample', '<h3>' + e(fillMessage(s.expiredTitle, u, fmt(u.end))) + '</h3>' + small(e(u.name) +
    ' · মাসিক বিল ' + money(u.fee)) + btn('Open bill page', 'portal(' + u.id + ')', 'mini soft')) : '') +
    div('row gap', btn(ic('refresh') + ' Reconnect', 'labReconnect()', 'mini') + btn(lab.drop ? 'Connect' :
    'Disconnect', 'labSet("drop",!lab.drop)', 'mini')) + small('Reconnect checks · ' + lab.run));
  let labels = [['WAN', wan ? 'Online' : 'Offline', wan], ['Address / DHCP', !macOk ? 'No link' :
    issue === 'DHCP conflict' ? 'Conflict' : 'OK', macOk && issue !== 'DHCP conflict'], ['DNS', dns ? 'OK' :
    'Unavailable', dns], ['Internet access', account, allow], ['Portal', canSee ? lab.notice ? 'Detected' :
    'Manual only' : 'No redirect', !canSee]];
  return result + div('probeRows', labels.map(([k, v, ok]) => line(k, chip(v, ok ? 'ok' : 'warn'))).join(''));
}
function routerTest() {
  let ds = s.dev,
    selected = findMac(lab.mac) || ds.find(d => d.kind === 'Wired DHCP' && d.online) || ds.find(d => d.online) || ds[0];
  if (!selected) return card('No devices', isOW() ? btn('Switch to Kahaf OS', 'changeMode()') : btn('Add device', 'go(2)'));
  lab.mac = selected.mac;
  let u = user(selected.id),
    nat = ['Wired DHCP', 'WISP'].includes(lab.path);
  let names = ds.map(d => [d.mac, owner(d) + ' · ' + d.name + ' · ' + (isOW() ? 'Bypass' : d.id > 0 ?
    state(user(d.id)) : d.id === -1 ? 'Home' : 'Unknown')]);
  let picker = (l, k, v, choices) => pick(l, k, v, choices, 'labSet("' + k + '",this.value)');
  let info = div('pathMap', [['globe', 'ISP'], ['router', 'Main'], [nat ? 'router' : 'wifi',
    lab.path === 'Main Wi-Fi' ? 'Wi-Fi' : lab.path], ['phone', lab.client]].map(([icon, l]) => '<div>' + ic(icon) +
    small(l) + '</div>').join('<i></i>'));
  let controls = card('Connection test', picker('Test an existing device', 'mac', selected.mac, names) +
    fields(picker('Test path', 'path', lab.path, ['Wired DHCP', 'WISP', 'Bridge AP', 'Main Wi-Fi']) + picker('Client',
      'client', lab.client, ['Android', 'iPhone', 'Smart TV', 'Laptop'])) + info + line(nat ? lab.path === 'WISP' ?
    'WISP MAC' : 'Router WAN MAC' : 'Client MAC', '<code>' + selected.mac + '</code>') + small(nat ?
    'One account covers all clients behind the NAT router.' : 'Each bridged client needs its own approved MAC.') +
    div('gap', picker('Simulated fault', 'fault', lab.fault, ['None', 'DHCP conflict', 'DNS failure', 'MTU problem',
    'Slow link'])) + div('gap', pick('Portal detection', 'detection', lab.notice ? 'on' : 'off', [['on',
    'Detected by client'], ['off', 'No automatic pop-up']], 'labSet("notice",this.value==="on")')) + div('row gap',
      btn('View result ' + ic('down'), "document.querySelector('.probe').scrollIntoView()", 'mini soft') +
    btn('Toggle WAN', 'toggleWan()', 'mini')) + div('gap',
      small('নির্বাচিত MAC-এর বর্তমান অনুমতি দিয়ে টেস্ট হবে। গতি ও ফলাফল সিমুলেটেড।')), btn('Reset test', 'labStart()', 'text'));
  let account = isOW() ? note('Kahaf OS controls are paused in OpenWrt mode.') : u ? card('Customer access',
      between(person(u), tag(u)) + line('Paid through', u.fee ? fmt(u.end) : 'Free') + div('row gap', (u.fee ?
    btn('Record payment', 'pay(' + u.id + ')', 'primary') : '') + btn('Portal', 'portal(' + u.id + ')') + btn('Edit',
      'edit(' + u.id + ')')) + div('gap', small('Payments and account changes affect the demo customer.'))) :
    note('Personal traffic bypasses billing. Unknown MACs have no internet on customer networks.');
  return div('labIntro', between('<div>' + bold('Access checks') +
    small('12 simulated cases · no account changes') + '</div>', btn(ic('pulse') + ' Run checks', 'runCases()',
      'soft'))) + div('grid labLayout', '<div>' + controls + '</div><div>' + testPhone() + account + '</div>');
}
function runCases() {
  let saved = s,
    rows = [];
  try {
    s = base();
    s.ready = true;
    seed(60);
    const check = (title, d, expected) => {
      let result = route(d);
      rows.push([title, expected, result]);
    };
    let d = s.dev[3],
      u = user(d.id);
    check('LAN to WAN · DHCP', d, 'Allowed');
    d.kind = 'WISP';
    d.ap = 'Main Wi-Fi';
    d.band = 1;
    check('WISP · active', d, 'Allowed');
    u.end = day(s.date, -2);
    check('WISP · grace', d, 'Allowed');
    u.end = day(s.date, -6);
    check('WISP · expired', d, 'Notice');
    Object.assign(u, calc(u, {
      amount: u.fee,
      basis: 'auto'
    }));
    check('After monthly renewal', d, 'Allowed');
    check('Bridge AP · active', {
      ...s.dev[0],
      ap: 'East AP',
      band: 1
    }, 'Allowed');
    check('Unapproved MAC', findMac(mac(210)), 'Denied');
    s.dev[4].online = true;
    check('Blocked customer', s.dev[4], 'Denied');
    check('Personal LAN', findMac(mac(231)), 'Allowed');
    s = JSON.parse(JSON.stringify(s));
    check('After state reload', s.dev[3], 'Allowed');
    s.mode = 'OpenWrt';
    check('OpenWrt bypass', findMac(mac(210)), 'Allowed');
    s.mode = 'Kahaf OS';
    check('Back to Kahaf OS', findMac(mac(210)), 'Denied');
  } finally {
    s = saved;
  }
  let pass = rows.filter(r => r[1] === r[2]).length;
  modal('Access checks', between('<strong class="money">' + pass + ' / ' + rows.length + '</strong>',
      chip('Isolated demo')) +
    small('Temporary sample accounts. This checks the emulator’s access rules. It does not measure router speed or real phone behaviour.') +
    rows.map(([label, expected, actual]) => line(label, chip(actual, actual === expected ? 'ok' :
    'bad') + (actual === expected ? '' : small('Expected ' + expected)))).join('') +
    note('Notice means internet access is paused and the bill page is available. Your accounts and settings were left unchanged.') +
    btn('Done', 'closeBox()', 'primary'));
}
