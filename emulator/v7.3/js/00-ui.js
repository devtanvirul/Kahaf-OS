'use strict';

const author = '<footer class="author">Developed by <b>Tanvirul Islam</b> <a href="https://devtanvirul.com/" target="_blank" rel="noopener noreferrer">devtanvirul.com</a></footer>';
const paths = {
  call: 'M8 3H4a1 1 0 0 0-1 1c0 9 8 17 17 17a1 1 0 0 0 1-1v-4l-5-2-2 2a15 15 0 0 1-6-6l2-2Z',
  refresh: 'M21 10A9 9 0 0 0 5 6L3 9m0-6v6h6m-6 5a9 9 0 0 0 16 4l2-3m0 6v-6h-6',
  pulse: 'M2 12h5l3-9 4 18 3-9h5',
  update: 'M12 3v12m-5-5 5 5 5-5M4 15v5h16v-5',
  eye: 'M2 12Q12 -4 22 12Q12 28 2 12ZM15 12a3 3 0 1 1-6 0 3 3 0 1 1 6 0',
  eyeOff: 'M3 3l18 18M9 5q8-2 13 7l-3 4M5 8l-3 4q5 9 14 6M9 10q-1 6 5 5',
  search: 'M18 10a7.5 7.5 0 1 1-15 0 7.5 7.5 0 1 1 15 0m-2 5.5L21 21',
  logo: 'M5 4v16M19 4 6 14m4-3 9 9',
  ram: 'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
  drive: 'M3 14h18v6H3zM3 14l3-10h12l3 10M7 17h1m3 0h1',
  db: 'M3 6a9 3.5 0 1 0 18 0a9 3.5 0 1 0-18 0M3 6v12a9 3.5 0 0 0 18 0V6M3 12a9 3.5 0 0 0 18 0',
  trash: 'M3 6h18M9 6V3h6v3M5 6l1 15h12l1-15M10 10v7m4-7v7',
  home: 'M3 3h7v8H3zM14 3h7v5h-7zM3 15h7v6H3zM14 12h7v9h-7z',
  users: 'M15 21v-2a5 5 0 0 0-5-5H7a5 5 0 0 0-5 5v2M12 7a4 4 0 1 1-8 0 4 4 0 1 1 8 0M16 4q6 3 0 7M17 14q5 1 5 7',
  devices: 'M10 17H3V4h17v3M6 21h4M14 10h8v12h-8zM17 19h2',
  wallet: 'M20 8V5H5a3 3 0 0 0-3 3v10a2 2 0 0 0 2 2h16V9H5M22 12h-7v5h7z',
  chart: 'M4 20V10m5 10V4m6 16v-6m5 6V7',
  phone: 'M6 2h12v20H6zM11 19h2',
  router: 'M2 13h20v7H2zM6 16h1m3 0h1M5 13V6m14 7V6M9 6q3-3 6 0M11 9q1-1 2 0',
  gear: 'M4 6h9m4 0h3M4 12h3m4 0h9M4 18h9m4 0h3M17 6a2 2 0 1 1-4 0 2 2 0 1 1 4 0M11 12a2 2 0 1 1-4 0 2 2 0 1 1 4 0M17 18a2 2 0 1 1-4 0 2 2 0 1 1 4 0',
  menu: 'M3 5h18M3 12h18M3 19h18',
  close: 'M5 5l14 14M5 19L19 5',
  plus: 'M12 4v16M4 12h16',
  down: 'M12 3v17m-7-7 7 7 7-7',
  up: 'M12 21V4m-7 7 7-7 7 7',
  clock: 'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2',
  wifi: 'M2 8q10-10 20 0M5 12q7-7 14 0M8 16q4-4 8 0M12 20h.1',
  lock: 'M4 11h16v10H4zM7 11V8a5 5 0 0 1 10 0v3',
  check: 'M4 12l5 5L20 6',
  port: 'M3 4h18v13h-5v3H8v-3H3zM8 8v3m4-3v3m4-3v3',
  globe: 'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M2 12h20M12 2q-9 10 0 20 9-10 0-20',
  left: 'M15 5l-7 7 7 7',
  right: 'M9 5l7 7-7 7',
  edit: 'M3 21l5-1L21 7l-4-4L4 16zM14 6l4 4'
};
const iconCache = Object.create(null);
const ic = k => iconCache[k] || (iconCache[k] = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="' + paths[k] + '"/></svg>'),
  brand = '<div class="brand">' + ic('logo') + 'Kahaf OS</div>',
  $ = id => document.getElementById(id),
  entities = { '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;' },
  e = v => String(v ?? '').replace(/[&<>"']/g,c=>entities[c]),
  iso = d => d.toISOString().slice(0, 10),
  now = () => iso(new Date(Date.now() + 21600000)),
  day = (d, n) => iso(new Date(Date.parse(d) + 864e5 * n)),
  fmt = d => d ? d.split('-').reverse().join('/') : '—',
  money = x => '৳' + (+x).toLocaleString('en-IN'),
  gb = x => x.toFixed(2) + ' GB',
  sum = (a, f) => a.reduce((n, x) => n + f(x), 0);
function month(d, n, a) {
  let t = new Date(d);
  t.setUTCMonth(t.getUTCMonth() + n + 1, 0);
  t.setUTCDate(Math.min(a, t.getUTCDate()));
  return iso(t);
}
const btn = (l, a, c = 'mini', title = '') => `<button type="button" class="${c}" onclick="${e(a)}" ${title ?
  'aria-label="' + e(title) + '"' : ''}>${l}</button>`,
  sub = l => '<button class="primary">' + l + '</button>',
  field = (l, k, v = '', t = 'text', x = 'required') => `<label>${l}<input autocomplete="off" type="${t}" name="${k}" value="${e(v)}" ${x}></label>`,
  num = (l, k, v, m = 999999) => field(l, k, v, 'number', 'required min=0 max=' + m),
  pick = (l, k, v, opts, a = '') => `<label>${l}<select name="${k}" onchange="${e(a)}">${opts.map(o => {
    let [x, y] = Array.isArray(o) ? o : [o, o];
    return '<option value="' + e(x) + '" ' + (x == v ? 'selected' : '') + '>' + e(y) + '</option>';
  }).join('')}</select></label>`,
  div = (c, b) => '<div class="' + c + '">' + b + '</div>',
  row = b => div('row', b),
  wrapTxt = x => String(x).startsWith('<') ? x : '<span>' + x + '</span>',
  between = (l, r) => div('between', wrapTxt(l) + wrapTxt(r)),
  fields = b => div('fields', b),
  note = b => div('note', b),
  small = b => '<small>' + b + '</small>',
  bold = b => '<b>' + b + '</b>',
  card = (h, b, r = '') => div('card', (h ? between('<h2>' + h + '</h2>', r) : '') + b),
  chip = (l, c = '') => '<span class="chip ' + c + '">' + e(l) + '</span>',
  form = (f, b) => '<form autocomplete="off" onsubmit="event.preventDefault();' + f +
    '(Object.fromEntries(new FormData(this)),this)">' + b + '</form>',
  tabs = (arr, v, f) => div('tabs', arr.map((x, i) => btn(x, f(i), i === v ? 'on' : '')).join('')),
  stats = a => div('stats', a.map(([i, l, v]) => '<div>' + div('metric', ic(i) + l) + '<strong>' + v +
    '</strong></div>').join('')),
  line = (l, r) => div('line', between(l, r)),
  table = (h, a) => a.length ? div('wrap stack', '<table><thead><tr>' + h.map(x => '<th>' + x +
    '</th>').join('') + '</tr></thead><tbody>' + a.map(r => '<tr>' + r.map((v, i) => '<td data-h="' + h[i] + '">' +
    v + '</td>').join('') + '</tr>').join('') + '</tbody></table>') : div('empty', 'No matching records');
function modal(t, b) {
  $('box').innerHTML = between('<h2>' + t + '</h2>', btn(ic('close'), "closeBox()", 'text', 'Close')) +
    '<div class="gap">' + b + '</div>';
  if (!$('box').open) $('box').showModal();
  $('box').scrollTop = 0;
}
function closeBox() {
  pending = null;
  $('box').close();
  $('box').innerHTML = '';
}
