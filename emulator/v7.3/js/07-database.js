const labels = {
  users: 'customers',
  dev: 'devices',
  pay: 'payments',
  usage: 'usage histories',
  logs: 'events',
  copy: 'saved snapshot',
  all: 'all records'
};
const itemsFor = k => k === 'usage' ? trafficRecords() : s[k];
const trash = (k, i, label = 'Delete') => btn(ic('trash'), 'requestErase("' + k + '",[' + i + '])', 'mini remove', label);
function batch(k, ids, heads, rows, action = true) {
  if (!rows.length) return div('empty', 'No matching records');
  let view = rows.map((row, j) => {
    let idx = ids[j],
      r = row.slice();
    r[0] = div('pickrow', '<input aria-label="Select ' + labels[k] + ' row ' + (j + 1) +
      '" class="check mark" type="checkbox" value="' + idx + '" onchange="selectionChanged(this)"><div>' + r[0] + '</div>');
    let last = r.length - 1;
    if (action) r[last] = div('batchActions', r[last] + trash(k, idx, k === 'usage' ? 'Clear usage' : 'Delete ' +
      labels[k] + ' row ' + (j + 1)));
    return r;
  });
  return '<section data-kind="' + k + '">' + bulkBar(ids.length) + table(heads, view) + '</section>';
}
function selectPage(x) {
  x.closest('section').querySelectorAll('.mark').forEach(y => y.checked = x.checked);
  selectionChanged(x);
}
function selectionChanged(x) {
  let area = x.closest('section'),
    els = [...area.querySelectorAll('.mark')],
    n = els.filter(x => x.checked).length,
    master = area.querySelector('.master'),
    b = area.querySelector('.marked');
  master.checked = n === els.length;
  master.indeterminate = n > 0 && n < els.length;
  b.disabled = !n;
  b.textContent = 'Delete selected' + (n ? ' (' + n + ')' : '');
  els.forEach(y => y.closest('tr,article').classList.toggle('checked', y.checked));
}
function batchErase(x, all) {
  let area = x.closest('section'),
    ids = [...area.querySelectorAll(all ? '.mark' : '.mark:checked')].map(y => +y.value);
  requestErase(area.dataset.kind, ids);
}
function removeUser(id) {
  let i = s.users.findIndex(u => u.id === id);
  if (i >= 0) requestErase('users', [i]);
}
function hasCopy() {
  try {
    return !!localStorage.getItem(key + 'copy');
  } catch {
    return false;
  }
}
function prepareClean(k) {
  let group = k === 'orphans' ? 'dev' : k;
  requestErase(group, ['copy', 'all'].includes(k) ? [] :
    itemsFor(group).map((_, i) => i).filter(i => k !== 'orphans' || !s.dev[i].id));
}
function requestErase(k, indices) {
  let items = itemsFor(k),
    records = indices.map(i => items[i]),
    n = records.length;
  if (!n && !['all', 'copy'].includes(k)) return;
  let ids = new Set(k === 'users' ? records.map(u => u.id) : []),
    linked = s.dev.filter(d => ids.has(d.id)).length,
    payments = s.pay.filter(r => ids.has(r.id)).length;
  let detail = {
    users: 'Also removes ' + linked + ' linked devices, their usage and ' + payments +
      ' payment records. Their MAC approvals will end.',
    dev: 'Removes the selected MACs, approvals and all their usage, including previous customers’ history for those MACs. Customer plans and payments stay unchanged.',
    usage: 'Clears all dates for the selected devices, including earlier periods. MAC approvals and plans stay unchanged.',
    pay: 'Deletes payment history only. Paid-through dates and credit stay unchanged. Use Undo in Billing to reverse a payment.',
    logs: 'Removes these activity entries.',
    copy: 'Removes the saved recovery snapshot. Current records stay unchanged.',
    all: 'Clears ' + s.users.length + ' customers, ' + s.dev.length + ' devices, all usage, ' + s.pay.length +
      ' payments, event history and both browser backups. Router settings, custom messages and the setup state are kept.'
  }[k];
  let summary = n ? records.slice(0, 4).map(r => e(k === 'logs' ? r : r.name) + (k === 'dev' || k === 'usage' ?
    ' · ' + e(r.mac) : k === 'pay' ? ' · ' + money(r.amount) : '')).join('<br>') + (n > 4 ? '<br>+ ' + (n - 4) + ' more' : '') : '';
  pending = {
    k,
    indices,
    ids,
    records
  };
  modal('Delete permanently?', div('note confirm', bold((n ? n + ' ' : '') + labels[k]) + detail) + (summary ?
    div('line break', summary) : '') + form('eraseConfirmed', (k === 'all' ? field('Type DELETE to confirm', 'phrase',
      '', 'text', 'required pattern="DELETE" placeholder="DELETE"') : hasCopy() && k !== 'copy' ?
    '<label class="radio gap"><input type="checkbox" name="backup"> Delete the saved snapshot too</label>' +
    small('An existing snapshot may still contain these records.') : '') + div('gap',
      small('This removes data from this emulator. There is no undo.')) + div('gap', between(btn('Cancel',
      'closeBox()'), '<button class="danger">Delete permanently</button>'))));
}
function eraseConfirmed(o) {
  if (!pending) return;
  let {
      k,
      indices,
      ids,
      records
    } = pending,
    selected = new Set(indices);
  const pool = itemsFor(k);
  if (indices.some((idx, i) => pool[idx] !== records[i])) {
    closeBox();
    render();
    return alert('The list changed. Please select the records again.');
  }
  if (k === 'all' && o.phrase !== 'DELETE') return;
  if (k === 'all' || k === 'copy' || o.backup) {
    try {
      localStorage.removeItem(key + 'copy');
      if (k === 'all') localStorage.removeItem(key + 'upgrade');
    } catch {
      if (hasCopy()) return alert('Could not remove the snapshot.');
    }
  }
  if (k === 'all') {
    s.users = [];
    s.dev = [];
    s.pastTraffic = [];
    s.pay = [];
    s.logs = [];
    sel = who = 0;
  } else if (k === 'users') {
    let names = s.users.filter(u => ids.has(u.id)).map(u => u.name);
    s.users = s.users.filter(u => !ids.has(u.id));
    s.dev = s.dev.filter(d => !ids.has(d.id));
    s.pastTraffic = (s.pastTraffic || []).filter(d => !ids.has(d.id));
    s.pay = s.pay.filter(r => !ids.has(r.id));
    s.logs = s.logs.filter(msg => !names.some(name => msg.includes(' · ' + name + ' · ')));
    if (ids.has(who)) who = 0;
    if (ids.has(sel)) sel = 0;
  } else if (k === 'usage') {
    for (let d of records) {
      d.seed = 0;
      d.extra = [];
    }
    s.pastTraffic = (s.pastTraffic || []).filter(d => !records.includes(d));
  } else if (k === 'dev') {
    s.dev = s.dev.filter(d => !records.includes(d));
    s.pastTraffic = (s.pastTraffic || []).filter(d => !records.some(r => r.mac === d.mac));
    for (let u of s.users) if (u.macChanges) u.macChanges = u.macChanges.filter(x => !records.some(r => x.from === r.mac || x.to === r.mac));
  } else if (k !== 'copy') {
    s[k] = s[k].filter((_, i) => !selected.has(i));
  }
  pending = null;
  closeBox();
  save();
  render();
  clearTimeout(tm);
  $('toast').textContent = 'Deleted · ' + labels[k];
  tm = setTimeout(() => $('toast').textContent = '', 2200);
}
function database() {
  let size = (new Blob([JSON.stringify(s)]).size / 1024).toFixed(1),
    entries = trafficRecords().filter(d => d.seed || d.extra.length).length;
  let blocks = [['users', 'Customers', s.users.length, 'Includes linked devices and payments.'], ['orphans',
    'Unassigned devices', freeMac().length, 'Only MACs without a customer.'], ['dev', 'All devices', s.dev.length,
    'Includes approved and personal devices.'], ['usage', 'Traffic history', entries,
    'All dates. Keeps MAC approvals.'], ['pay', 'Payment history', s.pay.length, 'Keeps plan dates and credit.'],
    ['logs', 'Activity log', s.logs.length, 'Events from this emulator.'], ['copy', 'Recovery snapshot', hasCopy() ?
    1 : 0, 'The saved copy used by Restore.']];
  return div('grid cleanGrid', '<div>' + card('Database cleanup',
      blocks.map(([k, name, n, hint]) => line('<div>' + bold(name + ' · ' + n) + small(hint) + '</div>', n ?
    btn('Clear', 'prepareClean("' + k + '")', 'mini remove') : small('Empty'))).join(''), chip(size + ' KB')) +
    div('card dangerZone', '<h2>Delete all data</h2>' +
    small('Clear customers, devices, traffic, billing, logs and both saved backups. Keep setup, network settings and portal text.') +
    div('gap', btn('Delete all data', 'prepareClean("all")', 'danger'))) + '</div><div>' + card('Storage',
      small('The size shown is the current browser database. The snapshot is separate. Router storage on Overview is simulated.') +
    div('row gap', btn('Save snapshot', 'snapshot()') + btn('Restore snapshot', 'restore()'))) + card('Activity log',
      div('ledger', batch('logs', s.logs.map((_, i) => i), ['Event', ''], s.logs.map(x => [e(x), ''])))) + '</div>');
}
