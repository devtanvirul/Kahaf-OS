const machine = 'Cudy WR3000S v1',
  version = () => s.release || '7.3.0',
  isOW = () => s.mode === 'OpenWrt';
const routerGraphic = (() => {
  let slots = '',
    lines = '',
    rods = '',
    waves = '';
  for (let i = 0; i < 16; i++) lines += '<path d="M' + (i * 44 - 80) + ' 290l160-130M' + (i * 44 - 80) + ' 140l160 130"/>';
  for (let i = 0; i < 23; i++) slots += '<path d="M' + i * 4 + ' 0v19" stroke="#24272d" stroke-width="2.4"/>';
  for (let [x, y, a] of [[152, 167, -16], [354, 159, 14], [219, 130, -5], [295, 129,
    6]]) rods += '<g transform="translate(' + x + ' ' + y + ') rotate(' + a +
    ')"><rect x="-8" y="-106" width="16" height="109" rx="5" fill="url(#rod)"/><path d="M-5 -101v75" stroke="#e8efff" opacity=".36"/><rect x="-9" y="-16" width="18" height="23" rx="5" fill="#17191d"/><path d="M-8 -13H8" stroke="#ff6a37" stroke-width="2"/></g>';
  for (let i = 0; i < 6; i++) waves += '<ellipse cx="252" cy="194" rx="' + (159 + i * 34) + '" ry="' + (53 +
    i * 15) + '" fill="none" stroke="#ff6b37" opacity="' + .82 / (i + 1) + '" stroke-width="1"/>';
  return `<svg class="hardwareArt" viewBox="0 0 506 280" aria-hidden="true"><defs>
<linearGradient id="shell" x2=".25" y2="1"><stop stop-color="#777c86"/><stop offset=".18" stop-color="#424852"/><stop offset="1" stop-color="#181b21"/></linearGradient>
<linearGradient id="edge"><stop stop-color="#35383e"/><stop offset=".7" stop-color="#101116"/><stop offset=".71" stop-color="#373a40"/><stop offset="1" stop-color="#16171d"/></linearGradient>
<linearGradient id="rod"><stop stop-color="#545960"/><stop offset=".45" stop-color="#292c33"/><stop offset="1" stop-color="#090b0e"/></linearGradient>
<radialGradient id="heat"><stop stop-color="#ff4819" stop-opacity=".85"/><stop offset=".55" stop-color="#ff5314" stop-opacity=".36"/><stop offset="1" stop-color="#ff2900" stop-opacity="0"/></radialGradient>
<pattern id="ribs" width="5" height="4" patternUnits="userSpaceOnUse" patternTransform="skewX(-58)"><path d="M1 0v4" stroke="#111318" stroke-width="2"/><path d="M3 0v4" stroke="#cbd1de" stroke-opacity=".23" stroke-width="1"/></pattern></defs>
<g stroke="#ff784d" stroke-width=".5" opacity=".15" fill="none">${lines}</g><ellipse fill="url(#heat)" cx="252" cy="197" rx="251" ry="81"/>${waves}
<ellipse cx="247" cy="194" rx="141" ry="34" fill="#000" opacity=".65"/>${rods}
<path d="M103 155l205 20 95-31v30q0 7-10 11l-94 41q-9 4-22 2l-162-36q-12-3-12-11Z" fill="url(#edge)"/>
<path d="M106 160l173 37q12 3 23-2l98-43" fill="none" stroke="#ff5324" stroke-width="2"/>
<path d="M110 148l107-37q7-2 18-1l158 25q23 5 3 15l-94 42q-8 4-23 2l-166-35q-20-4-3-11Z" fill="url(#shell)" stroke="#a6a9b3" stroke-width="1"/>
<path d="M117 151l108-37 163 26-96 45Z" fill="url(#ribs)" opacity=".78"/>
<g transform="matrix(1 .2 -1 .5 246 144)"><rect x="-27" y="-17" rx="6" width="54" height="34" fill="#272a32"/><path d="M-11 -10V10M10 -10L-10 1 11 10" stroke="#f7f7fa" stroke-width="4" fill="none"/></g>
<g transform="translate(128 177) skewY(12)" stroke="#6effba" stroke-width="3" stroke-linecap="round"><path d="M0 0h1m8 0h1m8 0h1m8 0h1"/><path stroke="#ff6532" d="M112 0h28"/></g>
<g transform="translate(305 199) skewY(-24)">${slots}</g></svg>`;
})();
function landing() {
  $('root').innerHTML = div('launch', div('launchTop', brand +
    row('<span class="demoLabel">Offline emulator</span>' + appearance.picker())) + div('entry', div('studio',
      div('eyebrow', 'KAHAF OS &nbsp; / &nbsp; ' + version()) + '<h1>Your network.<br>One console.</h1>' +
    routerGraphic + div('modelLine', bold(machine) +
    small('Wi-Fi 6 &nbsp; · &nbsp; Dual band &nbsp; · &nbsp; 4 LAN'))) + div('firstForm', div('eyebrow',
      '01 &nbsp; / &nbsp; 03 &nbsp; · &nbsp; GET STARTED') +
    '<h1>Set up your router</h1><p>Set up a new network or try the offline demo.</p>' + form('advance',
      fields(field('Admin name', 'admin', s.admin) + field('Demo password', 'pass', 'demo', 'password',
      'placeholder="Optional"')) + pick('Sample network', 'sample', s.sample, ['6 customers', '60 customers',
    'No customers']) + div('entryActions', sub('Start setup ' + ic('right')) + btn(ic('home') + ' Try demo',
      'finishSetup()', 'demoBtn')) + (backupData() ? btn('Restore pre-update backup', 'recoverUpdate()', 'text') :
    '')) + div('welcomeInfo', ic('wifi') + '<div>' + bold('Kahaf OS Setup') + small('Open Wi-Fi · 192.168.1.1') +
    '</div>') + small('ডেমোতে শুধু নমুনা তথ্য দিন। আসল রাউটারে কোনো পরিবর্তন হবে না।'))) + author);
}
function banner() {
  return div('banner', div('heroInfo', div('heroTags', chip(s.link ? 'Connected' : 'Disconnected', s.link ? 'ok' :
    'bad') + '<span>WI-FI 6 &nbsp; / &nbsp; ' + s.wan + '</span>') + '<h2>' + machine + '</h2>' + small('Kahaf OS ' +
    version() + ' &nbsp; · &nbsp; 192.168.1.1') + div('heroActions', btn(ic('chart') + '<span>' +
    bold(gb(todayFor(trafficRecords()).t)) + ' today</span>', 'period=0;offset=0;report(0)', 'glass usageLink',
      'Today’s router usage') + btn(ic('pulse') + ' Router test', 'go(9)', 'glass'))) + routerGraphic);
}
function changeMode() {
  let target = isOW() ? 'Kahaf OS' : 'OpenWrt';
  modal('Switch to ' + target + '?', note(isOW() ?
    'Restore MAC checks, account expiry and the billing portal. Unapproved customer devices will lose internet access.' :
    'Open the simulated LuCI console. Devices on the customer network can use the internet without MAC checks, blocks or billing limits. Saved accounts and payments stay in place.') +
    small('One console is active at a time. No firmware installation is needed.') + div('gap', between(btn('Cancel',
      'closeBox()'), btn('Switch to ' + target, 'switchNow()', 'primary'))));
}
function switchNow() {
  s.mode = isOW() ? 'Kahaf OS' : 'OpenWrt';
  save('Switched to ' + s.mode);
  go(0);
}
function owPage() {
  let list = online();
  return '<div class="owHome">' + div('owHeader', between('<div>' + bold('OpenWrt') +
    ' &nbsp; / &nbsp; LuCI demo</div>', appearance.picker() + btn('Return to Kahaf OS', 'changeMode()', 'mini'))) +
    div('owMain', note('OpenWrt mode · Customer billing and MAC checks are off. Kahaf OS data is retained.') +
    div('row gap', [[0, 'Status'], [6, 'Network'], [10, 'Backup / Flash'], [9, 'Router test']].map(([i, n]) => btn(n,
      'go(' + i + ')', p === i ? 'primary' : '')).join('') + btn('Reboot', 'reboot(false)')) + div('gap', p === 6 ?
    network() : p === 10 ? firmware() : p === 9 ? routerTest() : card('System', line('Model', machine) +
    line('Firmware', 'Kahaf OS ' + version()) + line('Management', 'OpenWrt mode') + line('Internet', btn(s.link ?
    'WAN online' : 'WAN down', 'toggleWan()', 'mini')) + line('Connection', s.wan) + line('Devices', list.length) +
    line('Reboots', s.boots)) + card('Active devices', table(['Device', 'MAC', 'Interface', 'Internet'],
      list.map(d => [e(d.name), d.mac, e(d.ap), netChip(d)]))))) + '</div>';
}
function toggleWan() {
  s.link = !s.link;
  done(s.link ? 'WAN restored' : 'WAN disconnected');
}
