// Stable IDs are referenced by navigation links in the demo.
const routes = [['Overview', 'home', overview, ''], ['Customers', 'users', customers, '', listCustomers],
  ['Devices', 'devices', hardware, '', listDevices], ['Billing', 'wallet', billing,
  '', billList], ['Traffic', 'chart', traffic, 'Router and customer usage'],
  ['Portal preview', 'phone', notices, 'Preview customer messages', mobilePortal], ['Network', 'router', network,
  'Internet, Ethernet and Wi-Fi 6', syncNet], ['System', 'gear', system, 'Administration and recovery', () => {
  ztFields();
  document.querySelector('[name=weekday]').disabled = s.schedule !== 'Weekly';
}], ['Database', 'db', database, 'Manage saved records'], ['Router test', 'pulse', routerTest,
  'Test a second router or direct Wi-Fi client'], ['Firmware update', 'update', firmware, 'Simulate a local firmware update']];
function quickNav() {
  return div('dock', [[0, 'home', 'Home'], [1, 'users', 'Customers'], [2, 'devices', 'Devices'], [3, 'wallet',
    'Billing'], [-1, 'menu', 'More']].map(([i, key, name]) => btn(ic(key) + '<span>' + name + '</span>', i < 0 ?
    'menu()' : 'go(' + i + ')', p === i ? 'here' : '')).join(''));
}
function navigate() {
  let groups = [['Workspace', [0, 1, 2, 3]], ['Insights', [4, 5, 9]], ['Router', [6, 10, 8, 7]]];
  return '<div id="shade" onclick="menu()"></div><aside>' + between(brand, btn(ic('close'), 'menu()',
      'mobile text', 'Close menu')) + groups.map(([title, ids]) => div('cap', title) +
    ids.map(i => btn(ic(routes[i][1]) + routes[i][0] + (i === 2 ? '<span>' + online().length + '</span>' : ''),
      'go(' + i + ')', 'nav ' + (i === p ? 'on' : ''))).join('')).join('') + div('foot', btn(ic('refresh') +
    ' Switch mode', 'changeMode()', 'switchLink') + small('Offline emulator · v' + version()) + author) + '</aside>';
}
function render() {
  stopCards();
  updateSchedule();
  scheduleMeters();
  document.body.classList.toggle('startView', !s.ready);
  if (!s.ready) return step === 0 ? landing() : wizard();
  if (isOW()) {
    if (![0, 6, 9, 10].includes(p)) p = 0;
    $('root').innerHTML = owPage();
    if (p === 6) syncNet();
    return;
  }
  const [pageTitle,, view, subtitle, afterRender] = routes[p];
  let top = div('top', row(btn(ic('menu'), 'menu()', 'mini mobile', 'Menu') +
    '<span class="desktop crumb">Kahaf OS &nbsp; / &nbsp; ' + bold(pageTitle) + '</span>' +
    btn('<span class="chip ' + (s.link ? 'ok' : 'bad') + '">WAN<span class="wanText">' + (s.link ? 'online' :
    'down') + '</span></span>', 'toggleWan()', 'text', s.link ? 'WAN online · Disconnect' : 'WAN down · Connect')) +
    row('<small class="desktop">Demo date</small><input type="date" aria-label="Demo date" min="2000-01-01" max="2199-12-31" value="' +
    s.date + '" onchange="jump(this.value)">' + btn(ic('clock'), 'jump(now())', 'mini desktop', 'Today') + appearance.picker()));
  let heading = div('between heading', '<div><h1>' + pageTitle + '</h1>' + (!subtitle ? '' : small(subtitle)) +
    '</div>' + (p < 2 ? btn(ic('plus') + 'Add customer', 'edit()', 'primary') :
    p === 2 ? btn(ic('plus')+'Simulate join','join()','primary') : ''));
  $('root').innerHTML = navigate() + div('frame', top + div('content', heading + (mem ?
    note('Browser storage unavailable. Changes last until this page closes.') : '') + view() + author)) + quickNav();
  if (afterRender) afterRender();
}
document.addEventListener('keydown', ev => {
  if (ev.key === 'Escape') document.body.classList.remove('opened');
});
render();
