function wifiName(cfg, z, i) {
  return cfg[z + 'Names'] === 'split' ? cfg[z + (i ? '5' : '24')] || cfg[z] : cfg[z];
}
const wifiZone = ap => ({
  'Home Wi-Fi': 'Home',
  'Main Wi-Fi': 'Customer',
  'Guest Wi-Fi': 'Guest'
})[ap];
function deviceWifi(d) {
  const z = wifiZone(d.ap);
  return z && bands[d.band] ? wifiName(s, z, d.band) : '';
}
const demoPasswords = new Map();
let keySerial = 0;
function wifiSlot(o, z, i) {
  return o[z + 'Names'] === 'split' ? z + (i ? '5' : '24') : z;
}
function bandSec(o, k) {
  return o[k + 'Sec'] || o[k.replace(/(24|5)$/, '') + 'Sec'] || 'None';
}
function storedWifi(o, k) {
  return demoPasswords.get(o[k + 'PwdId']) || '';
}
function wifiSummary(z) {
  let active = s[z + 'Band'];
  if (active === 'Off') return line(z + ' Wi-Fi', chip('Off'));
  return div('line', bold(z + ' Wi-Fi') + bands.map((b, i) => {
    if (active !== 'Dual band' && active !== b) return '';
    let k = wifiSlot(s, z, i);
    return div('wifiReview', '<div>' + bold(b) + small(e(s['radio' + i] || 'Wi-Fi 6 mixed')) +
      '</div><div class="reviewName">' + bold(e(wifiName(s, z, i))) + small(e(bandSec(s, k))) + '</div>');
  }).join(''));
}
function wifiProfile(o, z, suffix, label) {
  let k = z + suffix,
    sec = bandSec(o, k);
  let name = o[k] || (suffix === '5' ? o[z].slice(0, 29) + '_5G' : o[z]);
  let nameInput = field('Wi-Fi name (SSID)', k, name, 'text',
      'maxlength="32" autocapitalize="off" spellcheck="false" autocorrect="off"');
  let security = pick('Security', k + 'Sec', sec, [['None', 'None · Open'], 'WPA2', 'WPA2 / WPA3', 'WPA3'],
      'securityChange(this)');
  let passInput = '<label class="passLabel" for="pw' + k + '">' + label +
    ' password</label><div class="passWrap"><input id="pw' + k +
    '" type="password" autocomplete="new-password" name="' + k +
    'Pass" minlength="8" maxlength="63" oninput="updatePass(this.closest(\'.wifiProfile\'))" placeholder="8–63 characters">' +
    btn(ic('eye'), 'viewDemoPass(this)', 'eyeBtn', 'Show ' + label + ' password') + '</div>';
  return '<div class="wifiProfile" data-slot="' + k + '"><div class="bandCaption">' + ic('wifi') + label +
    '</div>' + nameInput + security + '<div class="credentials" hidden>' + passInput +
    '<small class="pwHint"></small></div></div>';
}
function wifiPanel(o, z) {
  const split = o[z + 'Names'] === 'split',
    mode = o[z + 'Band'];
  let options = [['same', 'Shared Wi-Fi'], ['split',
    'Separate Wi-Fi']].map(([v, l]) => '<label><input type="radio" name="' + z + 'Names" value="' + v +
    '" ' + (v === 'split' === split ? 'checked' : '') + ' onchange="syncNet()"><span>' + l + '</span></label>').join('');
  let controls = div('wifiChoice', options);
  let groups = wifiProfile(o, z, '', 'Shared') + wifiProfile(o, z, '24', bands[0]) + wifiProfile(o, z, '5', bands[1]);
  return '<div class="wifiZone" id="zone' + z + '">' + between('<h3>' + z + '</h3>', pick('<span class="sr">' +
    z + ' broadcast</span>', z + 'Band', mode, ['Off', 'Dual band', ...bands], 'syncNet()')) + controls +
    div('wifiProfiles', groups) + '<small class="wifiOff">Choose Dual band to set up both networks.</small></div>';
}
function viewDemoPass(b) {
  let x = b.previousElementSibling,
    visible = x.type === 'password';
  x.type = visible ? 'text' : 'password';
  b.setAttribute('aria-pressed', String(visible));
  b.setAttribute('aria-label', (visible ? 'Hide' : 'Show') + ' password');
  b.innerHTML = ic(visible ? 'eyeOff' : 'eye');
}
function updatePass(group) {
  const open = group.hidden || group.querySelector('select').value === 'None';
  const x = group.querySelector('.passWrap input');
  group.querySelector('.credentials').hidden = open;
  x.disabled = open;
  x.required = !open;
  if (!open) group.querySelector('.pwHint').textContent = !x.value ? 'Enter a demo password' :
    x.value.length < 8 ? 'At least 8 characters' : 'Password set';
}
function securityChange(select) {
  const group = select.closest('.wifiProfile');
  if (select.value === 'None') {
    const x = group.querySelector('.passWrap input');
    x.value = '';
    if (x.type === 'text') viewDemoPass(x.nextElementSibling);
  }
  updatePass(group);
}
function wifiSync(f, z) {
  const part = $('zone' + z),
    mode = f.elements[z + 'Band'].value,
    off = mode === 'Off',
    dual = mode === 'Dual band',
    split = f.elements[z + 'Names'].value === 'split';
  part.querySelector('.wifiOff').hidden = !off;
  part.querySelector('.wifiChoice').hidden = !dual;
  part.querySelector('.wifiProfiles').hidden = off;
  part.querySelector('.wifiProfiles').classList.toggle('separate', dual && split);
  for (let [k, visible] of [[z, !split], [z + '24', split && (dual || mode === bands[0])], [z + '5',
    split && (dual || mode === bands[1])]]) {
    let group = f.elements[k].closest('.wifiProfile'),
      enabled = !off && visible;
    group.hidden = !enabled;
    group.querySelectorAll('input,select,button').forEach(x => x.disabled = !enabled);
    f.elements[k].required = enabled;
    let x = f.elements[k + 'Pass'];
    if (!x.dataset.initialized) {
      x.value = storedWifi(s, k);
      x.dataset.initialized = 'yes';
    }
    updatePass(group);
  }
}
function saveWifiCredentials(o) {
  for (let z of zones) for (let k of [z, z + '24', z + '5']) {
    if (!(k + 'Sec' in o)) continue;
    let pass = o[k + 'Pass'];
    if (o[k + 'Sec'] === 'None') {
      demoPasswords.delete(s[k + 'PwdId']);
      o[k + 'PwdId'] = '';
      continue;
    }
    let id = 'demo-' + Date.now() + '-' + ++keySerial;
    demoPasswords.delete(s[k + "PwdId"]);
    demoPasswords.set(id, pass);
    o[k + 'PwdId'] = id;
  }
}
function testBand() {
  let choices = [];
  zones.forEach(z => bands.forEach((b, i) => {
    if (['Dual band', b].includes(s[z + 'Band'])) choices.push([z + '-' + i, z + ' · ' + b + ' · ' + wifiName(s, z, i)]);
  }));
  if (!choices.length) return alert('All Wi-Fi networks are off.');
  modal('Test saved Wi-Fi', form('testSecret', pick('Network', 'which', choices[0][0], choices,
      'clearTest(this.form)') + div('gap', field('Demo password', 'trial', '', 'password',
      'placeholder="Saved demo password"')) + div('gap', sub('Test connection')) +
    '<div id="testWifiResult" aria-live="polite"></div>') + note('Tests the settings last applied in this emulator.'));
  clearTest($('box').querySelector('form'));
}
function clearTest(f) {
  const [zone, band] = f.elements.which.value.split('-');
  const open = bandSec(s, wifiSlot(s, zone, +band)) === 'None';
  f.elements.trial.closest('.gap').hidden = open;
  f.elements.trial.disabled = open;
  f.elements.trial.value = '';
  $('testWifiResult').innerHTML = '';
}
function testSecret(o) {
  let [z, i] = o.which.split('-'),
    k = wifiSlot(s, z, +i),
    open = bandSec(s, k) === 'None',
    expected = storedWifi(s, k);
  let ok = open ? !o.trial : !!expected && o.trial === expected;
  $('testWifiResult').innerHTML = div('gap', chip(ok ? 'Connected · demo' : !open && !expected ?
    'Set password again after reload' : 'Incorrect password', ok ? 'ok' : 'bad'));
}
function radioSettings(o) {
  return card(ic('wifi') + ' Radio settings', bands.map((b, i) => div('radioSettings', bold(b) +
    fields(pick('Wi-Fi standard', 'radio' + i, o['radio' + i] || 'Wi-Fi 6 mixed', [['Wi-Fi 6 mixed',
    'Wi-Fi 6 · 802.11ax mixed'], i ? 'Wi-Fi 5 · 802.11ac' : 'Wi-Fi 4 · 802.11n']) + pick('Channel width', 'width' + i,
      o['width' + i] || 'Auto', i ? ['Auto', '20 MHz', '40 MHz', '80 MHz'] : ['Auto', '20 MHz', '40 MHz']) +
    pick('Channel', 'ch' + i, o['ch' + i], ['Auto', ...(i ? [36, 40, 44, 48, 149, 153, 157, 161] : Array.from({
    length: 11
  }, (_, i) => i + 1))]) + pick('Transmit power', 'power' + i, o['power' + i], ['Low', 'Medium',
    'High'])))).join('') + small('Simulated dual-band Wi-Fi 6 router. Available radio settings depend on the actual model.'));
}
function validWifi(o) {
  const existing = new Map();
  for (let z of zones) {
    let mode = o[z + 'Band'];
    if (mode === 'Off') continue;
    let split = o[z + 'Names'] === 'split';
    if (split && mode === 'Dual band' && o[z + '24'].trim() === o[z + '5'].trim()) return alert(z +
      ' · Enter two different names or choose Same name.');
    for (let i = 0; i < 2; i++) {
      if (mode !== 'Dual band' && mode !== bands[i]) continue;
      let k = split ? z + (i ? '5' : '24') : z;
      if (o[k + 'Sec'] !== 'None' && (!o[k + 'Pass'] || o[k + 'Pass'].length < 8 || o[k +
        'Pass'].length > 63)) return alert('Enter 8–63 characters for ' + z + ' · ' + bands[i]);
      let v = o[k].trim();
      if (!v || new TextEncoder().encode(v).length > 32) return alert(z + ' · ' + bands[i] + ' needs a name of 1–32 bytes.');
      if (existing.has(v) && existing.get(v) !== z) return alert('Choose different Wi-Fi names for ' +
        existing.get(v) + ' and ' + z + '.');
      existing.set(v, z);
      o[k] = v;
    }
  }
  return true;
}
function config(o) {
  return card(ic('globe') + ' Internet', fields(pick('ISP connection', 'wan', o.wan, ['DHCP', 'PPPoE',
    'Static IP'], 'syncNet()') + pick('Operating mode', 'mode', o.mode, modes, 'syncNet()')) + '<div id="pp">' +
    fields(field('ISP username', 'account', o.account) + field('Demo password', 'ispPass', '', 'password', o.account ?
    'placeholder="Keep existing"' : 'required')) + '</div><div id="static">' + fields(['Address', 'Gateway',
    'Netmask', 'DNS'].map((k, i) => field(k, k, o[k] || ['192.0.2.2', '192.0.2.1', '255.255.255.0',
    '1.1.1.1'][i])).join('')) + '</div><div id="bypass">' +
    note('OpenWrt mode bypasses customer billing, blocks and MAC checks. Switch back to Kahaf OS to restore them.') +
    '</div>') + card(ic('port') + ' LAN ports', div('ports', [1, 2, 3, 4].map(i => pick(ic('port') + 'LAN ' + i,
      'lan' + i, o['lan' + i], roles)).join('')) +
    note('Keep one Personal + Recovery port for admin access. East AP uses LAN 1 and West AP uses LAN 2 in the demo. Guest and Home bypass billing.')) +
    card(ic('wifi') + ' Wi-Fi networks', div('wifiIntro',
      'Separate Wi-Fi gives each band its own name and password. Use demo passwords only.') +
    zones.map(z => wifiPanel(o, z)).join('') + div('wifiHint',
      small('Passwords stay in this tab until reload. Wi-Fi names and security modes are saved locally.') + (s.ready ?
    btn(ic('wifi') + ' Test saved Wi-Fi', 'testBand()', 'soft') : '')), '<span class="wifi6">Wi-Fi 6</span>') + radioSettings(o);
}
function syncNet() {
  let f = document.querySelector('select[name=wan]').form;
  for (let [id, type] of [['pp', 'PPPoE'], ['static', 'Static IP'], ['bypass', 'OpenWrt']]) {
    let off = id === 'bypass' ? f.mode.value !== type : f.wan.value !== type;
    $(id).hidden = off;
    $(id).querySelectorAll('input').forEach(x => x.disabled = off);
  }
  for (let z of zones) wifiSync(f, z);
}
function validateNet(o) {
  if (!validWifi(o)) return;
  if (![1, 2, 3, 4].some(i => o['lan' + i] === roles[1])) return alert('Keep at least one Personal + Recovery port.');
  if (o.wan === 'Static IP' && ['Address', 'Gateway', 'Netmask',
    'DNS'].some(k => !ipv4(o[k]))) return alert('Check the IPv4 settings.');
  saveWifiCredentials(o);
  for (let k in o) if (k.endsWith('Pass')) delete o[k];
  return true;
}
function applyNet(o) {
  if (o.mode !== s.mode && !confirm('Switch management to ' + o.mode +
    ' and apply settings? OpenWrt bypasses customer access controls.')) return;
  if (validateNet(o)) {
    let changed = o.mode !== s.mode;
    updateLinks(() => Object.assign(s, o));
    done('Network settings applied');
    if (changed) go(0);
  }
}
function wizard() {
  let body = step === 1 ? config(s) + between(btn('Back', 'step=0;render()'), sub('Review ' + ic('right'))) :
    card('Review setup', line('Admin', e(s.admin)) + line('Mode', s.mode) + line('Internet', s.wan) + line('Router',
      'Dual-band Wi-Fi 6') + line('Sample data', s.sample) + [1, 2, 3, 4].map(i => line('LAN ' + i, s['lan' +
    i])).join('') + zones.map(wifiSummary).join('') +
    note('Setup Wi-Fi will turn off. Customer access requires an approved MAC in Kahaf OS mode. Open networks have no password.') +
    between(btn('Back', 'step=1;render()'), sub('Apply & open console')));
  $('root').innerHTML = div('setup', between(brand, appearance.picker()) + div('steps', ['01   Welcome',
    '02   Network', '03   Review'].map((x, i) => '<span class="' + (step >= i ? 'active' : '') + '">' + x +
    '</span>').join('')) + form('advance', body));
  if (step === 1) syncNet();
}
function advance(o) {
  if (!step) {
    s.admin = o.admin;
    s.sample = o.sample;
  } else if (step === 1) {
    if (!validateNet(o)) return;
    Object.assign(s, o);
  } else return finishSetup();
  step++;
  render();
  scrollTo(0, 0);
}
function finishSetup() {
  if (!step) {
    s.sample = document.querySelector('[name=sample]').value;
    s.admin = document.querySelector('[name=admin]').value || 'admin';
  }
  s.ready = true;
  seed(parseInt(s.sample) || 0);
  save('Setup complete');
  go(0);
}
