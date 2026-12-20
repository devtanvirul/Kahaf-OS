// Only the administrator's support number may be used as a dial target.
function dialNumber(value) {
  const digits = String(value || '').replace(/[০-৯]/g, c => c.charCodeAt(0) - 0x09e6).replace(/[\s().-]/g, '');
  return /^\+?[0-9]{5,15}$/.test(digits) ? digits : '';
}
function supportLink() {
  const number = dialNumber(s.supportPhone);
  return number ? '<a class="helpPhone" href="tel:' + number + '">' + ic('call') +
    '<span>যোগাযোগ করুন</span><b dir="ltr">' + e(s.supportPhone) + '</b></a>' : '';
}
function messageFields() {
  const phoneFields = fields(field('Support phone', 'supportPhone', s.supportPhone, 'tel',
    'maxlength=24 placeholder="Optional"') +
    pick('Customer phone on portal', 'showCustomerPhone', s.showCustomerPhone || 'Hide',['Hide','Show']));
  return form('prefs', fields(field('Display name', 'brand', s.brand, 'text', 'required maxlength=30') +
    field('Payment instructions', 'contact', s.contact, 'text', 'maxlength=180')) +
    phoneFields + small('Leave Support phone blank to hide the call button. Customer phone comes from the customer profile.') +
    div('gap',small('Use {name}, {bill} and {date} in headings and messages.')) +
    ['reminder', 'expired'].map((key, i) => div('gap',
      field((i ? 'Expired' : 'Grace') + ' heading', key + 'Title', s[key + 'Title'], 'text', 'required maxlength=90') +
    '<label class="gap">' + (i ? 'Expired message' : 'Grace reminder') + '<textarea required maxlength=650 name="' +
    key + '">' + e(s[key]) + '</textarea></label>')).join('') + div('gap', sub('Save messages')));
}
function messageEdit() {
  modal('Portal messages & phone', messageFields());
}
function prefs(o) {
  o.supportPhone = (o.supportPhone || '').trim();
  if (o.supportPhone && !dialNumber(o.supportPhone)) return alert('Enter a phone number with 5 to 15 digits.');
  Object.assign(s, o);
  done('Portal settings saved');
}
function fillMessage(str, u, date) {
  return String(str).replace(/\{(name|bill|date)\}/g, (_, k) => ({
    name: u.name,
    bill: money(u.fee),
    date
  })[k]);
}
function portal(id) {
  sel = id;
  go(5);
}
function jump(t) {
  if (t && t >= '2000-01-01' && t <= '2199-12-31') {
    s.date = t;
    offset = 0;
    preview = 0;
    save();
    render();
  }
}
function mobilePortal() {
  let area = document.querySelector('.portalLayout');
  if (!area) return;
  let phone = area.querySelector('.phone'),
    info = area.querySelector('.portalInfo');
  if (innerWidth <= 800) info.before(phone);else area.appendChild(phone);
}
window.addEventListener('resize', mobilePortal);
function notices() {
  let u = user(sel) || s.users.find(u => u.fee) || s.users[0] || {
    name: 'Demo customer',
    id: 0,
    fee: 500,
    end: day(s.date, -1),
    grace: 5,
    credit: 0
  };
  sel = u.id;
  let st = preview === 1 ? 'Grace' : preview === 2 ? 'Expired' : s.mode === 'OpenWrt' ? 'Bypass' : state(u),
    g = st === 'Grace',
    x = st === 'Expired',
    mock = preview && state(u) !== st,
    fee = u.fee,
    end = mock ? day(s.date, g ? -1 : -8) : x && u.force ? u.forcedAt || s.date : u.end,
    grace = mock && u.grace <= 0 ? 5 : u.grace,
    deadline = g ? grace < 0 ? 'সীমাহীন' : fmt(day(end, grace)) : fmt(end),
    title = x ? s.expiredTitle : g ? s.reminderTitle : st === 'Blocked' ? 'সংযোগ বন্ধ আছে' : 'ইন্টারনেট চালু আছে',
    msg = x ? s.expired : g ? s.reminder : st === 'Blocked' ? 'সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।' :
      'অনুমোদিত ডিভাইসে কোনো পোর্টাল দেখানো হবে না।';
  return div('grid portalLayout', card('Test a customer', pick('Customer', 'sel', sel, s.users.length ?
    s.users.map(u => [u.id, u.name + ' · ' + state(u)]) : [[0, 'Sample customer']],
      'sel=+this.value;preview=0;render()') + div('gap', tabs(['Actual', 'Grace', 'Expired'], preview, i => 'preview=' +
    i + ';render()')) + between(small('Customer screen'), btn(ic('edit') + ' Edit text & phone', 'messageEdit()', 'text')) +
    '<div class="portalInfo">' + note(preview ?
    'Preview only. Customer dates and access stay unchanged. Sample dates are used when needed.' :
    'Account policy for approved MACs. Grace keeps internet on. Expired customers see the bill page when detected. Test a missing pop-up in Router test.') +
    line('Account', tag(u)) + line('Paid through', u.fee ? fmt(u.end) : 'Free') + line('Grace ends',
      u.fee && !u.force ? until(u) : '—') + (u.id && u.fee ? div('row gap', btn('Record payment', 'pay(' + u.id + ')',
      'primary') + btn('Edit customer', 'edit(' + u.id + ')') + trash('users', s.users.indexOf(u), 'Delete customer')) :
    '') + div('gap', small('Change the demo date for the entire router') + div('row gap', btn('+1 day',
      'jump(day(s.date,1))') + btn('+7 days', 'jump(day(s.date,7))') + btn('Today', 'jump(now())'))) + div('gap',
      btn('Router test', 'go(9)', 'mini')) + '</div>') + div('phone',
      div('screen', between('<div class="brand">' + ic('logo') + e(s.brand) + '</div>', chip(st, g ? 'warn' :
    x || st === 'Blocked' ? 'bad' : 'ok')) + div('tile ' + (g ? 'warn' : x || st === 'Blocked' ? 'bad' : 'ok'), ic(g ?
    'clock' : x || st === 'Blocked' ? 'lock' : 'wifi')) + '<h2>' + e(fillMessage(title, u, deadline)) + '</h2><p>' +
    e(fillMessage(msg, u, deadline)) + '</p>' + (x || g ? div('dueBill' + (g ? ' gr' : ''), 'মাসিক বিল<strong>' +
    money(fee) + '</strong>') : '') + note(between('গ্রাহক', bold(e(u.name))) +
    (s.showCustomerPhone === 'Show' && u.phone ? between('মোবাইল',bold(e(u.phone))) : '') +
    (g || x ? between('জমা আছে',
      money(u.credit)) + between(g ? 'শেষ সময়' : 'মেয়াদ শেষ', bold(deadline)) : '')) + (g || x ? btn(ic('wallet') +
    ' বিল পরিশোধের তথ্য', "$('contact').hidden=false", 'primary') + '<div id="contact" hidden class="gap">' +
    e(fillMessage(s.contact || 'বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।', u, deadline)) +
    '</div>' : '') + supportLink() + author)));
}
