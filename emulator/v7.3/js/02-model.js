const key = 'kahaf.os.emulator.v7',
  roles = ['Customer', 'Personal + Recovery', 'Guest', 'Off'],
  zones = ['Home', 'Customer', 'Guest'],
  bands = ['2.4 GHz', '5 GHz'],
  ways = ['Device', 'Wired DHCP', 'WISP'],
  periods = ['Day', 'Week', 'Month', 'Year'],
  modes = ['Kahaf OS', 'OpenWrt'];
function base() {
  return {
    ready: false,
    admin: 'admin',
    sample: '6 customers',
    date: now(),
    mode: 'Kahaf OS',
    wan: 'DHCP',
    link: true,
    lan1: 'Customer',
    lan2: 'Customer',
    lan3: roles[1],
    lan4: roles[1],
    ...Object.fromEntries(zones.flatMap((z, i) => [[z, z], [z + 'Names', 'split'], [z + '24', z + '_2.4G'], [z +
      '5', z + '_5G'], [z + 'Sec', 'None'], [z + 'Band', i === 2 ? 'Off' : 'Dual band']])),
    ch0: 'Auto',
    ch1: 'Auto',
    power0: 'High',
    power1: 'High',
    users: [],
    dev: [],
    pay: [],
    logs: [],
    grace: 5,
    brand: 'Kahaf OS',
    reminderTitle: 'বিল পরিশোধের সময় হয়েছে',
    expiredTitle: 'ইন্টারনেটের মেয়াদ শেষ',
    contact: '',
    supportPhone: '',
    showCustomerPhone: 'Hide',
    expired: 'আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।',
    reminder: 'আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।',
    schedule: 'Off',
    time: '04:00',
    zt: 'Off',
    ip: '10.144.0.5',
    peer: '10.144.0.8',
    network: '',
    boots: 0
  };
}
let s = base(),
  p = 0,
  step = 0,
  tm,
  mem = false,
  period = 2,
  offset = 0,
  who = 0,
  sel = 0,
  preview = 0,
  dt = 0,
  search = '',
  filter = 'All',
  apFilter = 'All';
// Copy compatible demo state only on the first launch. V6 remains read-only.
try {
  const saved = localStorage.getItem(key);
  const prior = JSON.parse(saved === null ? localStorage.getItem('kahaf.os.emulator.v1') : saved);
  if (prior && Array.isArray(prior.users) && Array.isArray(prior.dev) && Array.isArray(prior.pay) && Array.isArray(prior.logs)) {
    s = {
      ...base(),
      ...prior
    };
    if (saved === null) {
      delete s.release;
      localStorage.setItem(key, JSON.stringify(s));
    }
  }
} catch {
  mem = true;
}
function save(msg) {
  if (msg) s.logs.unshift(s.date + ' · ' + msg);
  s.logs.length = Math.min(100, s.logs.length);
  try {
    localStorage.setItem(key, JSON.stringify(s));
  } catch {
    mem = true;
  }
  if (msg) {
    $('toast').textContent = msg;
    clearTimeout(tm);
    tm = setTimeout(() => $('toast').textContent = '', 2600);
  }
}
function done(msg) {
  closeBox();
  save(msg);
  render();
}
function go(i, status = 'All', tab = 0, rangeOffset = 0) {
  if (busy) return;
  picking = false;
  p = i;
  search = '';
  filter = status;
  apFilter = 'All';
  offset = rangeOffset;
  dt = tab;
  preview = 0;
  document.body.className = '';
  closeBox();
  window.scrollTo(0, 0);
  render();
}
const user = id => s.users.find(u => u.id == id),
  devices = u => s.dev.filter(d => d.id === u.id),
  mac = i => '02:7A:34:C0:10:' + i.toString(16).padStart(2, '0').toUpperCase(),
  until = u => u.grace < 0 ? 'Unlimited' : fmt(day(u.end, u.grace)),
  state = u => !u ? 'Unknown' : u.block ? 'Blocked' : u.force ? 'Expired' : !u.fee ? 'Free' : s.date <= u.end ?
    'Active' : u.grace < 0 || s.date <= day(u.end, u.grace) ? 'Grace' : 'Expired',
  tag = (u, k = state(u)) => chip(k, ['Active', 'Free'].includes(k) ? 'ok' : k === 'Grace' ? 'warn' : 'bad'),
  person = u => div('row', '<span class="avatar">' + e(u.name[0].toUpperCase()) + '</span><div class="break">' +
    bold(e(u.name)) + small(u.phone ? e(u.phone) : 'KH-' + String(u.id).padStart(3, '0')) + '</div>');
function signal(i) {
  return {
    ap: ['Main Wi-Fi', 'East AP', 'West AP', 'LAN1', 'Main Wi-Fi', 'LAN2'][i % 6],
    band: [0, 1, 0, 2, 1, 2][i % 6]
  };
}
function seed(n) {
  let first = day(s.date, -400);
  for (let i = 0; i < n; i++) {
    let end = day(s.date, [9, -2, -8, 16, 1, 12][i % 6]),
      id = i + 1;
    s.users.push({
      id,
      name: ['Arif Hasan', 'Nadia Akter', 'Karim Ahmed', 'Rima Sultana', 'Sajib Khan',
        'Fahim Rahman'][i % 6] + (i > 5 ? ' ' + id : ''),
      phone: '',
      fee: i % 6 === 5 ? 0 : 500 + 100 * (i % 3),
      end,
      anchor: +end.slice(-2),
      grace: 5,
      block: i % 6 === 4,
      force: false,
      down: 0,
      up: 0,
      limit: 0,
      priority: 'Normal',
      credit: 0
    });
    s.dev.push({
      id,
      mac: mac(id),
      name: ['Galaxy A54', 'Redmi Note', 'iPhone', 'Cudy router', 'Pixel 7', 'Smart TV'][i % 6],
      kind: i % 6 === 3 ? ways[1] : ways[0],
      online: i % 6 !== 4,
      seen: day(s.date, -1),
      ...signal(i),
      first,
      seed: id,
      extra: []
    });
  }
  for (let i = 0; i < 5; i++) s.dev.push({
    id: 0,
    mac: mac(210 + i),
    name: ['Vivo Y21', 'Laptop', 'Android TV', 'WISP router', 'Tablet'][i],
    kind: 'Device',
    online: i < 2,
    seen: day(s.date, -i),
    ...signal(i),
    first: s.date,
    seed: 0,
    extra: []
  });
  if (n) {
    s.dev.push({
      id: -1,
      mac: mac(230),
      name: 'Home laptop',
      kind: 'Device',
      online: true,
      seen: s.date,
      ap: 'Home Wi-Fi',
      band: 1,
      first,
      seed: 91,
      extra: []
    }, {
      id: -1,
      mac: mac(231),
      name: 'Home PC',
      kind: 'Device',
      online: true,
      seen: s.date,
      ap: 'LAN3',
      band: 2,
      first,
      seed: 92,
      extra: []
    });
  }
  // Illustrative offline times are only assigned to newly generated demo records.
  const start = linkTime();
  s.dev.forEach((d, i) => {
    if (linkUp(d)) {
      d.connectedAt = start;
      d.seen = '';
    } else if (!d.online) {
      d.seenTime = (10 + i % 13) + ':' + String((i * 13 + 18) % 60).padStart(2, '0');
    } else d.seen = '';
  });
  s.start = s.date;
}
function available(d) {
  let zone = d.ap.startsWith('LAN') ? s[d.ap.toLowerCase()] : d.ap === 'Home Wi-Fi' ? 'Home' :
    d.ap === 'Guest Wi-Fi' ? 'Guest' : d.ap === 'East AP' ? s.lan1 : d.ap === 'West AP' ? s.lan2 : 'Customer';
  if (zone === 'Off' || d.ap.endsWith('Wi-Fi') && !['Dual band', bands[d.band]].includes(s[zone + 'Band'])) return false;
  return zone;
}
// Resolve per-account device limits once per render, before any search
// filters. Limited customers keep their original device order.
function accessIndex() {
  const accounts = new Map(s.users.map(u => [u.id, u]));
  const excess = new Set();
  if (s.users.some(u=>u.limit)) {
    const counts = new Map();
    for (const d of s.dev) {
      const max = accounts.get(d.id)?.limit;
      if (!max || !linkUp(d)) continue;
      const n = counts.get(d.id) || 0;
      if (n >= max) excess.add(d);
      counts.set(d.id,n+1);
    }
  }
  return {accounts,excess};
}
function route(d, index) {
  if (!d.online) return 'Offline';
  let zone = available(d);
  if (!zone) return 'Link off';
  if (!s.link) return 'WAN down';
  if (s.mode === 'OpenWrt' || zone !== 'Customer') return 'Allowed';
  let u = index ? index.accounts.get(d.id) : user(d.id);
  if (!u || u.block) return 'Denied';
  if (state(u) === 'Expired') return 'Notice';
  if (u.limit && (index ? index.excess.has(d) : devices(u).filter(linkUp).indexOf(d) >= u.limit)) return 'Limit reached';
  return 'Allowed';
}
function netChip(d) {
  let a = route(d);
  return chip(a, a === 'Allowed' ? 'ok' : a === 'Offline' ? '' : 'bad');
}
// A snapshot per list or dashboard render keeps ID lookups local to one view.
function customerIndex() {
  const entries = s.users.map((u, key) => ({
    u,
    key,
    ds: [],
    history: [],
    st: state(u)
  }));
  const byId = new Map(entries.map(entry => [entry.u.id, entry]));
  for (const d of s.dev) {
    const item = byId.get(d.id);
    if (item) {
      item.ds.push(d);
      item.history.push(d);
    }
  }
  for (const d of s.pastTraffic || []) byId.get(d.id)?.history.push(d);
  return entries;
}
