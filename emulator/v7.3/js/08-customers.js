let picking = false;
const todayFor = ds => totals(ds, [s.date, s.date]),
  khid = u => 'KH-' + String(u.id).padStart(3, '0');
const niceDate = d => {
  let [y, m, n] = d.split('-');
  return +n + ' ' + ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov',
    'Dec'][+m - 1] + (y !== s.date.slice(0, 4) ? ' ' + y : '');
};
function clientCard(entry) {
  const {u,key,ds,st,amt} = entry;
  let expiry = !u.fee ? 'No expiry' : st === 'Grace' ? 'Grace until ' + (u.grace < 0 ? '∞' : niceDate(day(u.end,
      u.grace))) : u.force ? 'Expired manually' : (st === 'Expired' ? 'Ended ' : 'Valid to ') + niceDate(u.end);
  const head = accountHead(entry);
  const daily = usageButton(amt.t,'dailyReport(' + u.id + ')',u.name);
  let plan = between('<span class="planName">' + (u.fee ? bold(money(u.fee)) + ' / month' : bold('Free plan')) +
    '</span>', '<span class="endLabel ' + (st === 'Grace' ? 'graceText' : st === 'Expired' ? 'expText' : '') + '">' +
    e(expiry) + '</span>');
  let actions = picking ? '' : div('clientActions', btn(ic('edit') + 'Edit', 'edit(' + u.id + ')', '') + btn(ic('phone') +
    'Portal', 'portal(' + u.id + ')', '') + (u.fee ? btn(ic('wallet') + 'Pay bill', 'pay(' + u.id + ')', 'soft') :
    '') + trash('users', key, 'Delete ' + u.name));
  return '<article class="client">' + head + linkRow(ds) + daily + div('planLine', plan) + replaceShortcut(u, ds) + actions + '</article>';
}
function customers() {
  const counts = {};
  for (const u of s.users) {
    const st = state(u);
    counts[st] = (counts[st] || 0) + 1;
  }
  const choices = ['Active', 'Grace', 'Expired', 'Free', 'Blocked'].map(st => [st, st + ' (' + (counts[st] || 0) + ')']);
  return cardSearch('Search name, ID, phone or MAC','Name, ID, phone or MAC',
    pick('<span class="sr">Account state</span>', 'filter', filter, [['All','All states'],...choices,'Needs attention'],
      'filter=this.value;listCustomers()')) + '<div id="list"></div>';
}
function matchingAccounts(paidOnly=false) {
  const q = search.trim().toLowerCase();
  return customerIndex().filter(({
    u,
    ds,
    st
  }) => (!paidOnly || u.fee) && (filter === 'All' || st === filter || filter === 'Needs attention' && ['Expired',
    'Grace'].includes(st)) && (!q || [u.name, khid(u), u.phone, ...ds.map(d => d.mac + ' ' +
    d.mac.split(':').join(''))].join(' ').toLowerCase().includes(q)));
}
function listCustomers() {
  const list = matchingAccounts();
  let amount = 0;
  for (let item of list) {
    item.amt = todayFor(item.history);
    amount += item.amt.t;
  }
  cardList('users',list,gb(amount)+' today',clientCard);
}
// Device reports include this device only, even for multi-MAC accounts.
function dailyReport(id, mode = 0, delta = 0, index = -1) {
  const d = s.dev[index], u = user(id);
  if (!d && !u) return;
  const jumpTo = (m,n) => 'dailyReport('+id+','+m+','+n+','+index+')';
  const ds = d ? [d] : trafficRecords(u),
    range = span(mode, delta);
  const summary = ['Today', 'This week', 'This month', 'This year'].map((title, i) => btn('<span>' + title +
    '</span>' + bold(gb(totals(ds, span(i, 0)).t)), jumpTo(i,0), mode === i && !delta ?
    'chosen' : '')).join('');
  const graph = chart(ds, n => jumpTo(mode,Math.min(0,delta+n)), true, mode, delta);
  const identity = d ? div('break',bold(e(d.name))+small(e(owner(d)))) + netChip(d) : person(u) + tag(u);
  let body = div('usagePerson', identity) + div('quickRanges', summary) + div('customerPlot', graph) +
    div('deviceSplit', between(bold('By device'), small(delta ? 'Selected period' : ['Today', 'This week',
    'This month', 'This year'][mode])) + (ds.map(d => line('<div class="break">' + e(d.name) + usageMac(d) + '</div>',
      bold(gb(usage(d, ...range).t)))).join('') || small('No devices assigned.'))) + div('allRecorded',
      between('All recorded data', bold(gb(totals(ds, ['0001-01-01', s.date]).t))));
  modal('Data usage', body);
}
