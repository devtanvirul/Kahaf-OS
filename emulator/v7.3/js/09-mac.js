const speeds = [[0, 'Unlimited'], 10, 20, 25, 50, 100, 'Custom'],
  graces = [[5, '5 days'], [7, '7 days'], [-1, 'Unlimited'], 'Custom'],
  freeMac = () => s.dev.filter(d => d.id === 0),
  findMac = m => s.dev.find(d => d.mac === m);
function macField(m = '') {
  return pick('From connection history', 'history', m, [['', 'Enter manually'], ...freeMac().map(d => [d.mac,
    d.name + ' · ' + d.mac + ' · ' + linkLabel(d)])],
      'this.form.elements.mac.value=this.value;syncKind(this.form)') + field('MAC address', 'mac', m, 'text',
      'placeholder="AA:BB:CC:DD:EE:FF" maxlength=17 oninput="formatMac(this)"') + pick('MAC belongs to', 'kind',
      findMac(m)?.kind || 'Device', [[ways[0], 'Phone / device'], [ways[1], 'Router · wired DHCP'], [ways[2], 'Router · WISP']]);
}
function syncKind(f) {
  f.elements.kind.value = findMac(f.elements.mac.value)?.kind || 'Device';
}
function formatMac(x) {
  x.value = (x.value.replace(/[^a-f0-9]/gi, '').toUpperCase().slice(0, 12).match(/.{1,2}/g) || []).join(':');
  if (x.form.elements.history) x.form.elements.history.value = x.value;
}
function preset(l, k, v, arr) {
  let match = arr.some(a => (Array.isArray(a) ? a[0] : a) == v);
  return '<div>' + pick(l, k, match ? v : 'Custom', arr, 'syncEdit()') + '<div id="' + k + 'More">' +
    num('Custom ' + (k === 'grace' ? 'days' : 'Mbps'), k + 'N', match ? 1 : v, 9999) + '</div></div>';
}
function syncEdit() {
  let f = $('box').querySelector('form');
  for (let k of ['plan', 'down', 'up', 'grace']) {
    let off = k === 'plan' ? f.elements.plan.value === 'Free' : f.elements[k].value !== 'Custom';
    $(k + 'More').hidden = off;
    $(k + 'More').querySelectorAll('input,select').forEach(x => x.disabled = off);
  }
  if (f.elements.grace) f.elements.graceN.disabled = f.elements.plan.value === 'Free' || f.elements.grace.value !== 'Custom';
}
function trafficRecords(u) {
  let all = s.dev.concat(s.pastTraffic || []);
  return u ? all.filter(d => d.id === u.id) : all;
}
function archiveUsage(d) {
  if (!d.seed && !d.extra.length) return;
  if (!s.pastTraffic) s.pastTraffic = [];
  s.pastTraffic.push({
    id: d.id,
    mac: d.mac,
    name: d.name,
    seed: d.seed,
    first: d.first,
    extra: d.extra,
    archived: s.date
  });
  d.seed = 0;
  d.extra = [];
  d.first = s.date;
}
function usageMac(d) {
  return small(d.mac) + (d.archived ? small('Previous · ' + fmt(d.archived)) : '');
}
function approvedList(u) {
  let ds = devices(u);
  return between(bold('Approved devices'), small(ds.length +
    ' linked')) + (ds.map(d => line('<div class="break">' + bold(e(d.name)) + small(d.mac) + small(linkUp(d) ? linkDetail(d) : 'Last online · ' + e(linkLabel(d))) + '</div>',
      div('batchActions', btn('Replace MAC', 'openSwap(' + u.id + ',' + s.dev.indexOf(d) + ')', 'mini soft') +
    btn('Unlink', 'unlink(' + s.dev.indexOf(d) + ')') + trash('dev', s.dev.indexOf(d),
      'Delete device')))).join('') || small('No approved devices.')) + (u.macChanges?.length ?
    '<details class="changeLog"><summary>MAC change history (' + u.macChanges.length + ')</summary>' +
    u.macChanges.map(x => div('line', small(fmt(x.date)) + '<code>' + e(x.from) + ' → ' + e(x.to) +
    '</code>')).join('') + '</details>' : '');
}
function replaceShortcut(u, ds) {
  if (!ds.length) return '';
  return div('macShortcut', '<span>' + ic('devices') + ' ' + (ds.length === 1 ? '<code>' + ds[0].mac + '</code>' :
    ds.length + ' approved MACs') + '</span>' + btn('Replace MAC', 'openSwap(' + u.id + ')', 'mini soft'));
}
function openSwap(uid, i = -1) {
  let u = user(uid),
    ds = devices(u),
    d = i < 0 ? ds[0] : s.dev[i];
  if (!d || d.id !== uid) return;
  let box = $('swapBox'),
    list = freeMac().sort((a, b) => Number(linkUp(b)) - Number(linkUp(a)) || lastStamp(b).localeCompare(lastStamp(a)));
  let old = pick('Current device', 'old', d.mac, ds.map(x => [x.mac, x.name + ' · ' + x.mac]), 'swapOld(this.form)');
  let hist = pick('Choose from connection history', 'history', '', [['', 'Enter a new MAC manually'],
    ...list.map(x => [x.mac, linkLabel(x) + ' · ' + x.name + ' · ' + x.mac])], 'swapHistory(this.form)');
  let input = field('New MAC address', 'mac', '', 'text',
      'required placeholder="AA:BB:CC:DD:EE:FF" autocomplete="off" autocapitalize="characters" spellcheck="false" oninput="swapFormat(this)"');
  let kind = pick('New device type', 'kind', d.kind, [[ways[0], 'Phone / device'], [ways[1],
    'Router · wired DHCP'], [ways[2], 'Router · WISP']]);
  box.innerHTML = between('<h2>Replace MAC</h2>', btn(ic('close'), 'cancelSwap()', 'text', 'Close replacement')) +
    div('swapUser', person(u) + tag(u)) + form('reviewSwap', '<input type="hidden" name="uid" value="' + uid + '">' +
    old + div('swapDivider', ic('down') + ' Replacement') + hist + input + kind +
    '<div id="swapFeedback" aria-live="polite"></div>' +
    note('Only this device approval will change. The current MAC will lose customer access. Billing, speed limits and usage history stay with this customer.') +
    between(btn('Cancel', 'cancelSwap()'), sub('Review change ' + ic('right')))) + '<div id="swapReview" hidden></div>';
  box.showModal();
  box.scrollTop = 0;
}
function cancelSwap() {
  $('swapBox').close();
  $('swapBox').innerHTML = '';
}
function swapOld(f) {
  if (!f.elements.mac.value) f.elements.kind.value = findMac(f.elements.old.value).kind;
  swapStatus(f);
}
function swapHistory(f) {
  let a = f.elements;
  a.mac.value = a.history.value;
  a.kind.value = findMac(a.mac.value)?.kind || findMac(a.old.value).kind;
  swapStatus(f);
}
function swapFormat(x) {
  let raw = x.value.replace(/[.\s:-]/g, '').toUpperCase();
  if (/^[0-9A-F]{0,12}$/.test(raw)) x.value = (raw.match(/.{1,2}/g) || []).join(':');
  x.form.elements.history.value = x.value;
  if (findMac(x.value)) x.form.elements.kind.value = findMac(x.value).kind;
  swapStatus(x.form);
}
function swapError(o) {
  if (!o.mac) return 'Enter a new MAC or choose a device.';
  if (!user(o.uid) || findMac(o.old)?.id !== +o.uid) return 'Current approval changed. Open the customer again.';
  if (o.mac === o.old) return 'Select a different MAC address.';
  if (!/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(o.mac) || parseInt(o.mac.slice(0, 2),
      16) % 2 || o.mac === '00:00:00:00:00:00') return 'Enter a valid device MAC with 12 hexadecimal digits.';
  let d = findMac(o.mac);
  if (d?.id) return d.id === +o.uid ? 'Already approved for this customer.' : 'Already assigned to ' + owner(d) +
    '. Choose an unassigned device.';
  return '';
}
function swapStatus(f) {
  let o = Object.fromEntries(new FormData(f)),
    error = swapError(o),
    d = findMac(o.mac);
  $('swapFeedback').innerHTML = !o.mac ? '' : error ? '<small class="swapError">' + e(error) + '</small>' :
    small(d ? e(d.name) + ' · ' + e(d.ap) + ' · ' + e(linkLabel(d)) :
    'New device · approval starts when it connects.');
  return !error;
}
function reviewSwap(o, f) {
  if (!swapStatus(f)) return;
  let d = findMac(o.mac),
    old = findMac(o.old),
    panel = $('swapReview');
  panel.innerHTML = div('swapCompare', swapTile('Remove approval', old.name, o.old, 'bad') + div('swapArrow',
      ic('down')) + swapTile('Approve', d?.name || o.kind, o.mac, 'ok')) + line('Device type', e(o.kind)) +
    line('Customer status', tag(user(o.uid))) +
    note('আগের MAC-এর অনুমতি সরিয়ে নতুন MAC যোগ করা হবে। বিল, মেয়াদ ও আগের ডেটা ব্যবহারের হিসাব একই থাকবে।') +
    between(btn('Back', 'backSwap()'), btn('Confirm replacement', 'commitSwap()', 'primary'));
  f.hidden = true;
  panel.hidden = false;
  $('swapBox').scrollTop = 0;
}
function swapTile(label, name, m, c) {
  return div('swapTile', chip(label, c) + div('gap break', bold(e(name))) + '<code>' + e(m) + '</code>');
}
function backSwap() {
  let f = $('swapBox').querySelector('form');
  $('swapReview').hidden = true;
  f.hidden = false;
  swapStatus(f);
}
function commitSwap() {
  let box = $('swapBox'),
    f = box.querySelector('form');
  if (!f || !f.hidden || !box.open) return;
  let o = Object.fromEntries(new FormData(f));
  if (swapError(o)) return backSwap();
  let u = user(o.uid),
    old = findMac(o.old);
  let i = s.dev.indexOf(old);
  archiveUsage(old);
  old.id = 0;
  attach(o, u.id);
  let next = findMac(o.mac),
    j = s.dev.indexOf(next);
  s.dev[i] = next;
  s.dev[j] = old;
  if (!u.macChanges) u.macChanges = [];
  u.macChanges.unshift({
    date: s.date,
    from: o.old,
    to: o.mac
  });
  u.macChanges.length = Math.min(u.macChanges.length, 100);
  cancelSwap();
  save('MAC replaced · ' + khid(u));
  render();
  if ($('box').open && $('approvedList')) $('approvedList').innerHTML = approvedList(u) + div('note',
      'MAC replaced · ' + e(o.mac));
}
function edit(id = 0, m = '') {
  let u = user(id) || {
    name: '',
    fee: 500,
    grace: 5,
    end: day(month(s.date, 1, +s.date.slice(-2)), -1),
    down: 0,
    up: 0,
    limit: 0,
    priority: 'Normal'
  };
  modal(id ? 'Customer #' + id : 'Add customer', form('storeUser', '<input type=hidden name=id value="' + id +
    '">' + fields(field('Full name', 'name', u.name, 'text', 'required maxlength=50') + field('Phone (optional)',
      'phone', u.phone, 'tel', 'maxlength=24')) + '<label>Plan</label><div class="row gap">' + ['Monthly',
    'Free'].map(k => '<label class="radio"><input name="plan" type="radio" value="' + k + '" ' + (k === (u.fee ?
    'Monthly' : 'Free') ? 'checked' : '') + ' onchange="syncEdit()">' + k + '</label>').join('') + '</div>' +
    '<div id="planMore">' + fields(field('Monthly fee · ৳', 'fee', u.fee || 500, 'number',
      'required min=1 max=999999') + field('Paid through', 'end', u.end, 'date',
      'required min=2000-01-01 max=2199-12-31') + preset('Grace period', 'grace', u.grace, graces)) + '</div>' +
    bold('Connection limits') + fields(preset('Download · Mbps', 'down', u.down, speeds) + preset('Upload · Mbps',
      'up', u.up, speeds) + num('Device limit · 0 unlimited', 'limit', u.limit, 999) + pick('Priority', 'priority',
      u.priority, ['Normal', 'High', 'Low'])) + (id ? '<div id="approvedList">' + approvedList(u) + '</div>' : '') +
    '<details ' + (!id || m ? 'open' : '') + '><summary>Add another MAC or enter one later</summary>' +
    fields(macField(m)) +
    small('Use the phone MAC through a bridge AP. For a NAT router, use its WAN or WISP client MAC.') +
    '</details>' + (id ? div('row gap', btn(u.block ? 'Unblock' : 'Block', 'flag(' + id + ',0)') + btn(u.force ?
    'Use plan dates' : 'Expire now', 'flag(' + id + ',1)', 'bad') + btn('Delete', 'removeUser(' + id + ')', 'text')) :
    '') + div('gap', between(btn('Cancel', 'closeBox()'), sub('Save customer')))));
  syncEdit();
}
function validMac(m) {
  if (!/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(m) || parseInt(m.slice(0, 2), 16) % 2 || m === '00:00:00:00:00:00') {
    alert('Enter a valid unicast MAC address.');
    return false;
  }
  if (findMac(m)?.id) {
    alert('This MAC is already assigned.');
    return false;
  }
  return true;
}
function attach(o, id) {
  let d = findMac(o.mac);
  if (d && d.id !== id) archiveUsage(d);
  if (!d) {
    d = {
      name: o.kind,
      mac: o.mac,
      online: false,
      seen: '',
      ap: o.kind === 'Wired DHCP' ? 'LAN1' : 'Main Wi-Fi',
      band: o.kind === 'Wired DHCP' ? 2 : 0,
      first: s.date,
      seed: 0,
      extra: []
    };
    s.dev.push(d);
  }
  d.id = id;
  d.kind = o.kind;
}
function storeUser(o) {
  if (o.mac && !validMac(o.mac)) return;
  let u = user(o.id),
    v = k => +(o[k] === 'Custom' ? o[k + 'N'] : o[k]),
    fee = +o.fee || 0;
  if (!o.name.trim()) return alert('Add a name.');
  if (['up', 'down'].some(k => o[k] === 'Custom' && v(k) < 1)) return alert('Use Unlimited or set a positive speed.');
  if (!u) {
    u = {
      id: Math.max(0, ...s.users.map(u => u.id), ...s.pay.map(x => x.id)) + 1,
      credit: 0,
      force: false,
      block: false
    };
    s.users.push(u);
  }
  let end = o.end || u.end || s.date;
  if (u.end !== end) u.anchor = +end.slice(-2);
  Object.assign(u, {
    name: o.name.trim(),
    phone: o.phone,
    fee,
    end,
    grace: fee ? v('grace') : 5,
    down: v('down'),
    up: v('up'),
    limit: +o.limit,
    priority: o.priority
  });
  if (o.mac) attach(o, u.id);
  done('Customer saved');
}
function flag(id, k) {
  let u = user(id),
    f = k ? 'force' : 'block';
  if (!confirm('Change access for ' + u.name + '? Unsaved edits will be discarded.')) return;
  u[f] = !u[f];
  if (k) u.forcedAt = u.force ? s.date : null;
  done('Customer · ' + state(u));
}
function unlink(i) {
  if (confirm('Remove approval for this MAC?')) {
    archiveUsage(s.dev[i]);
    s.dev[i].id = 0;
    done('MAC unlinked');
  }
}
