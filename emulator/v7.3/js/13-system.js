const ipv4 = x => x.split('.').length === 4 && x.split('.').every(v => /^(0|[1-9]\d{0,2})$/.test(v) && +v <= 255),
  priv = x => ipv4(x) && /^(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.)/.test(x);
function network() {
  return form('applyNet', between(btn(ic('wifi') + ' Wi-Fi 6 settings',
      "document.getElementById('zoneHome').parentElement.scrollIntoView()", 'soft'), btn('Test saved Wi-Fi',
      'testBand()', 'mini')) + '<div class="gap"></div>' + config(s) +
    between(small('Simulation only · no hardware changes'), sub('Apply network')));
}
const weekdays = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
function nextBoot() {
  let d = day(s.date, 1);
  if (s.schedule === 'Weekly') while (new Date(d).getUTCDay() !== +(s.weekday || 0)) d = day(d, 1);
  return d;
}
function system() {
  return appearance.settings() + card('System controls', div('row', btn(ic('update') + ' Firmware update',
      'go(10)', 'primary') + btn(ic('refresh') + ' Switch to OpenWrt', 'changeMode()') + btn(ic('pulse') +
    ' Router test', 'go(9)')), chip('v' + version())) + div('grid', '<div>' + card('Portal messages',
      messageFields()) + card(ic('lock') + ' Administrator', form('adminSave', fields(field('Admin name', 'admin',
      s.admin) + field('Demo password', 'pw', '', 'password', 'placeholder="Optional"')) +
    small('Simple passwords accepted in this simulator. No real authentication. Passwords are discarded.') +
    div('gap', sub('Apply demo login')))) + card(ic('clock') + ' Auto reboot', form('scheduler',
      fields(pick('Schedule', 'schedule', s.schedule, ['Off', 'Daily', 'Weekly'],
      "this.form.elements.weekday.disabled=this.value!=='Weekly'") + field('Dhaka time', 'time', s.time, 'time') +
    pick('Day', 'weekday', s.weekday || 0, weekdays.map((x, i) => [i, x]))) +
    sub('Save schedule')) + (s.schedule === 'Off' ? small('Automatic reboot is off.') : note('Next test · ' +
    fmt(nextBoot()) + ' ' + s.time) + btn('Simulate next restart', 'reboot(true)')) +
    small('Runs while the demo is open on today’s date. Use Simulate for future days.') + small('Reboots · ' +
    s.boots + ' · ' + e(s.last || 'No restarts yet'))) + '</div><div>' + card(ic('globe') + ' ZeroTier',
      form('ztSave', pick('Remote admin', 'zt', s.zt, ['Off', 'On'], 'ztFields()') + '<div id="ztFields">' + div('gap',
      field('Demo network ID · 16 hex digits', 'network', s.network || '8056c2e21c000123', 'text',
      'required pattern="[a-fA-F0-9]{16}"')) + fields(field('Router private IP', 'ip', s.ip) +
    field('Approved admin IP', 'peer', s.peer)) + '</div>' +
    note('Private network simulation only. No public WAN login, DNS or Cloudflare. HTTPS preview assumes a trusted certificate for the private IP. Do not enter real credentials.') +
    sub('Save ZeroTier')) + (s.zt === 'On' ? div('gap', line('Private console', bold('https://' + e(s.ip))) +
    btn('Test remote access', 'remote()')) : '')) + card('Recovery', small('Browser data · ' +
    (JSON.stringify(s).length / 1024).toFixed(1) + ' KB approx. Reset keeps the emulator and returns to setup.') +
    div('row gap', btn('Reboot', 'reboot(false)') + btn('Save snapshot', 'snapshot()') + btn('Restore snapshot',
      'restore()') + btn('Factory reset', 'resetDemo()', 'mini bad'))) + card('Recent events', s.logs.slice(0,
      8).map((x, i) => line(small(e(x)), trash('logs', i, 'Delete event'))).join(''), btn('Database ' + ic('right'),
      'go(8)')) + '</div>');
}
function adminSave(o) {
  s.admin = o.admin;
  done('Demo login updated');
}
function scheduler(o) {
  Object.assign(s, o);
  s.ran = '';
  done('Schedule updated');
}
function tick() {
  if (!s.ready || s.schedule === 'Off' || s.date !== now()) return;
  let t = new Date(Date.now() + 21600000),
    slot = s.date + ' ' + s.time;
  if (t.toISOString().slice(11,
      16) !== s.time || s.ran === slot || s.schedule === 'Weekly' && t.getUTCDay() !== +s.weekday) return;
  s.ran = slot;
  s.boots++;
  s.last = slot;
  save('Scheduled restart simulated');
  if (p === 7 && !$('box').open) render();
}
let bootTimer;
function updateSchedule() {
  const enabled=s.ready && s.schedule !== 'Off';
  if (enabled && !bootTimer) bootTimer=setInterval(tick,15000);
  if (!enabled && bootTimer) {
    clearInterval(bootTimer);
    bootTimer=null;
  }
}
function reboot(f) {
  if (f) {
    if (!confirm('Advance demo date to the next restart? This also advances billing.')) return;
    s.date = nextBoot();
  }
  s.boots++;
  s.last = s.date + ' · ' + (f ? s.time : 'Manual');
  save('Reboot complete · settings retained');
  go(f ? 7 : 0);
}
function ztFields() {
  let off = document.querySelector('[name=zt]').value === 'Off';
  $('ztFields').hidden = off;
  $('ztFields').querySelectorAll('input').forEach(x => x.disabled = off);
}
function ztSave(o) {
  if (o.zt === 'On' && (!priv(o.ip) || !priv(o.peer) || o.ip === o.peer)) return alert('Use two different private IPv4 addresses.');
  Object.assign(s, o);
  done('Demo remote settings saved');
}
function remote() {
  modal('Test private access', form('checkPeer', fields(field('Source address', 'src', s.peer) +
    pick('Membership', 'auth', 'Approved', ['Approved', 'Pending'])) + sub('Test access') + '<div id="result"></div>'));
}
function checkPeer(o) {
  $('result').innerHTML = note(!s.link ? 'WAN offline' : o.src === s.peer && o.auth === 'Approved' ?
    'Allowed · https://' + e(s.ip) : 'Denied · unapproved source');
}
function snapshot() {
  try {
    localStorage.setItem(key + 'copy', JSON.stringify(s));
  } catch {
    return alert('Storage unavailable');
  }
  done('Snapshot saved');
}
function restore() {
  let copy;
  try {
    copy = JSON.parse(localStorage.getItem(key + 'copy'));
  } catch {}
  if (!copy) return alert('No snapshot');
  if (confirm('Replace current demo data?')) {
    let ver = version();
    s = copy;
    s.release = ver;
    who = sel = 0;
    resetUpdate();
    save('Snapshot restored');
    go(0);
  }
}
function resetDemo() {
  if (confirm('Clear current data and restart setup? Saved snapshot is retained.')) {
    let ver = version();
    demoPasswords.clear();
    s = base();
    s.release = ver;
    s.sample = 'No customers';
    resetUpdate();
    step = who = sel = profile = 0;
    save();
    go(0);
  }
}
function menu() {
  document.body.classList.toggle('opened');
}
