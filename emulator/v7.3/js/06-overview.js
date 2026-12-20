let profile = 0,
  pending = null;
function filterGo(status) {
  go(1, status);
}
function goDevices(tab) {
  go(2, 'All', tab);
}
function summaryTiles(entries) {
  let counts = new Map();
  for (const {
    st
  } of entries) counts.set(st, (counts.get(st) || 0) + 1);
  const count = k => counts.get(k) || 0;
  let items = [['All customers', s.users.length, 'users', 'blue', 'filterGo("All")'], ['Active', count('Active'),
    'check', 'ok'], ['Grace', count('Grace'), 'clock', 'warn'], ['Expired', count('Expired'), 'wallet', 'bad'],
    ['Online devices', online().length, 'wifi', 'ok', 'goDevices(0)'], ['Free', count('Free'), 'users', 'blue'],
    ['Blocked', count('Blocked'), 'lock', 'slate'], ['Unassigned', freeMac().length, 'devices', 'slate', 'goDevices(2)']];
  return div('tiles', items.map(([label, n, icon, c, fn]) => btn('<i class="' + c + '">' + ic(icon) +
    '</i><span>' + bold(n) + label + '</span>' + ic('right'), fn || 'filterGo("' + label + '")', 'count', label +
    ' · ' + n)).join(''));
}
let readings = [[], [], [], []],
  monitorKey = '';
function series(val, i) {
  let history = readings[i],
    time = Math.floor(Date.now() / 2500);
  for (let t = Math.max(time - 24, history.length ? history[history.length - 1].t + 1 : time - 24); t <= time; t++) {
    let wave = Math.sin(t * .72 + i) + .6 * Math.cos(t * 2.3 + i) + .5 * Math.sin(t * 1.6 + i);
    let y = val ? Math.round(Math.min(100, Math.max(1, val + wave * [1.7, .35, 2, 2][i]))) : 0;
    history.push({
      t,
      y
    });
    if (history.length > 25) history.shift();
  }
  return history.map(q => q.y);
}
function sparkPath(values) {
  let pts = values.map((v, j) => (j * 208 / 24).toFixed(2) + ',' + (29 - 26 * v / 100).toFixed(2));
  return 'M' + pts.join(' L');
}
function spark(path, i) {
  return '<svg class="spark" viewBox="0 0 208 32" preserveAspectRatio="none" aria-hidden="true"><defs><linearGradient id="area' +
    i + '" x2="0" y2="100%"><stop stop-color="currentColor" stop-opacity=".25"/><stop offset="1" stop-color="currentColor" stop-opacity=".01"/></linearGradient></defs><path stroke="none" fill="url(#area' +
    i + ')" d="' + path + 'V32H0Z"/><path vector-effect="non-scaling-stroke" d="' + path + '"/></svg>';
}
const meterTypes = [['RAM', 'ram', 256, 'MB'], ['Storage', 'drive', 128, 'MB'], ['Internet', 'globe', 100,
  'Mbps'], ['LAN', 'port', 100, 'Mbps']];
let liveTimer = 0,
  loadValues = [];
function meterSample(i) {
  const [label, icon, cap, unit] = meterTypes[i];
  const values = series(loadValues[i], i),
    value = values[values.length - 1],
    level = value >= 85 ? 2 : value >= 70 ? 1 : 0,
    offline = i === 2 && !s.link;
  const status = offline ? 'Offline' : ['Normal', 'Busy', 'High'][level];
  const color = offline ? 'gray' : ['success', 'caution', 'danger'][level];
  const stateClass = offline ? '' : ['ok', 'warn', 'bad'][level];
  const text = +(cap * value / 100).toFixed(1) + ' / ' + cap + ' ' + unit;
  return {
    value,
    path: sparkPath(values),
    status,
    style: 'var(--' + color + ')',
    stateClass,
    text
  };
}
function refreshMeters() {
  const group = document.querySelector('.monitor .meters');
  if (!group || document.hidden || $('box').open) return;
  const {
    top,
    bottom
  } = group.getBoundingClientRect();
  if (bottom < 0 || top > innerHeight) return;
  Array.from(group.children).forEach((item, i) => {
    const m = meterSample(i),
      badge = item.querySelector('.chip'),
      plot = item.querySelector('.reading');
    const lines = plot.querySelectorAll('path');
    lines[0].setAttribute('d', m.path + 'V32H0Z');
    lines[1].setAttribute('d', m.path);
    const label = plot.querySelector('strong');
    if (label.textContent === m.value + '%') return;
    label.textContent = m.value + '%';
    item.querySelector('small').textContent = m.text;
    plot.querySelector('i').style.width = m.value + '%';
    plot.style.color = m.style;
    badge.className = 'chip ' + m.stateClass;
    badge.textContent = m.status;
  });
}
function scheduleMeters() {
  clearInterval(liveTimer);
  if (!document.hidden && s.ready && p === 0 && !isOW()) liveTimer = setInterval(refreshMeters, 2500);
}
document.addEventListener('visibilitychange', scheduleMeters);
function monitor() {
  let index = accessIndex(),
    ds = online(),
    n = ds.filter(d => route(d, index) === 'Allowed').length,
    wired = ds.filter(d => d.ap.startsWith('LAN') || ['East AP', 'West AP'].includes(d.ap)).length;
  let vals = [[32 + ds.length * .83, 42 + s.dev.length * .45, n ? 12 + n * 1.25 : 0, wired ? 9 + wired * 1.7 : 0],
    [42, 54, 32, 23], [76, 79, 81, 73], [92, 89, 96, 90]][profile].map(x => Math.min(99, Math.round(x)));
  if (!s.link) vals[2] = 0;
  let newKey = profile + ':' + vals.join(',') + ':' + s.link;
  if (monitorKey !== newKey) {
    monitorKey = newKey;
    readings = [[], [], [], []];
  }
  loadValues = vals;
  let html = meterTypes.map(([label, icon], i) => {
    const m = meterSample(i);
    return div('meter', between(div('metric', ic(icon) + label), chip(m.status, m.stateClass)) +
      '<div class="reading" style="color:' + m.style + '">' + spark(m.path, i) + boldValue(m.value + '%') + div('bar',
        '<i style="width:' + m.value + '%"></i>') + '</div>' + small(m.text));
  }).join('');
  return div('card monitor', between('<div><h2>Router health</h2>' + small('Simulated load · last 60 seconds') +
    '</div>', tabs(['Auto', 'Normal', 'Busy', 'High'], profile, i => 'profile=' + i + ';render()')) + div('meters',
      html) + between(div('watchLegend', small('Green below 70% · Amber 70–84% · Red from 85%')),
      btn('Traffic report ' + ic('right'), 'report(0)', 'text')).replace('class="between"', 'class="between watch"'));
}
function boldValue(v) {
  return '<strong>' + v + '</strong>';
}
function showTag(u) {
  return btn(tag(u), 'filterGo("' + state(u) + '")', 'tagJump', 'View ' + state(u) + ' customers');
}
function overview() {
  let entries = customerIndex(),
    range = span(),
    top = entries.map(({
      u,
      history
    }) => [u, totals(history, range).t]).sort((a, b) => b[1] - a[1]).slice(0, 5),
    due = entries.filter(r => ['Expired', 'Grace'].includes(r.st));
  return banner() + summaryTiles(entries) + monitor() + div('pair', card('Router traffic',
      chart(trafficRecords()), btn('Report ' + ic('right'), 'report(0)', 'text')) + card('Top customers',
      top.map(([u, t]) => between(btn(e(u.name), 'report(' + u.id + ')', 'text'), bold(gb(t))) + div('bar',
      '<i style="width:' + t / Math.max(.01, top[0][1]) * 100 +
    '%"></i>')).join('') || small('Add a customer to start.'), small(periods[period]))) +
    '<section class="attention">' + between('<h2>Needs attention</h2>',
      btn('View all · ' + due.length + ic('right'), 'filterGo("Needs attention")', 'text')) +
    (due.length ? div('clientGrid',due.slice(0,5).map(entry =>
      clientCard({...entry,amt:todayFor(entry.history)})).join('')) :
      div('card empty','No customers in grace or expired.')) + '</section>';
}
