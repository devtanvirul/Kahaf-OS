const latest = id => s.pay.find(x => x.id === id && !x.void);
function pay(id) {
  let u = user(id);
  modal('Record payment', between(person(u), tag(u)) + note('Monthly fee ' + money(u.fee) + ' · Credit ' +
    money(u.credit) + '<br>Paid through ' + fmt(u.end)) + form('record', '<input type=hidden name=id value="' + id +
    '">' + fields(field('Amount · ৳', 'amount', Math.max(0, u.fee - u.credit), 'number',
      'required min=0 max=99999999 oninput="quote(this.form,0)"') + field('Months', 'months', 1, 'number',
      'min=0 max=120 required oninput="quote(this.form,1)"')) + row([1, 3, 6, 12].map(n => btn(n + ' mo',
      'this.form.elements.months.value=' + n + ';quote(this.form,1)')).join('')) + fields(pick('Renew from', 'basis',
      'auto', [['auto', 'Today or paid end'], ['end', 'Paid end · include dues']], 'quote(this.form,0)') +
    pick('Method', 'method', 'Cash', ['Cash', 'bKash', 'Nagad', 'Bank', 'Other'])) + field('Reference (optional)',
      'ref', '', 'text', 'maxlength=64') + '<div id="quote"></div>' + between(btn('Cancel', 'closeBox()'), sub('Record payment'))));
  quote($('box').querySelector('form'), 0);
}
function calc(u, o) {
  let amount = +o.amount,
    credit = u.credit + amount,
    n = Math.floor(credit / u.fee),
    current = o.basis === 'auto' && u.end < s.date,
    start = current ? s.date : day(u.end, 1),
    anchor = current ? +start.slice(-2) : u.anchor,
    end = n ? current ? day(month(start, n, anchor), -1) : month(u.end, n, anchor) : u.end;
  return {
    amount,
    n,
    credit: credit - n * u.fee,
    anchor: current && n ? +end.slice(-2) : u.anchor,
    end
  };
}
function quote(f, byMonth) {
  let a = f.elements,
    u = user(a.id.value);
  if (byMonth) a.amount.value = Math.max(0, +a.months.value * u.fee - u.credit);
  if (+a.amount.value < 0 || +a.amount.value + u.credit >= 121 * u.fee) {
    $('quote').innerHTML = note('Maximum 120 months.');
    return;
  }
  let q = calc(u, Object.fromEntries(new FormData(f)));
  if (!byMonth || +a.months.value !== q.n) a.months.value = q.n;
  $('quote').innerHTML = note(between('Paid through', bold(fmt(q.end))) + between('Remaining credit',
      money(q.credit)) + small('Only full months extend access.' + (u.block ? ' Manual block stays active.' : '')));
}
function record(o) {
  let u = user(o.id),
    q = calc(u, o);
  if (q.n > 120 || !q.amount && !q.n) return alert('Enter a payment up to 120 months.');
  let {
    end,
    anchor,
    credit,
    force
  } = u;
  s.pay.unshift({
    ...q,
    id: u.id,
    name: u.name,
    date: s.date,
    method: o.method,
    ref: o.ref,
    before: {
      end,
      anchor,
      credit,
      force
    },
    fee: u.fee
  });
  Object.assign(u, {
    end: q.end,
    credit: q.credit,
    anchor: q.anchor,
    force: q.n ? false : force
  });
  preview = 0;
  done('Payment saved · ' + state(u));
}
function reverse(i, again) {
  let r = s.pay[i],
    u = user(r.id);
  if (!u || r !== latest(u.id) || u.end !== r.end || u.credit !== r.credit || u.fee !== r.fee || u.force !== (r.n ?
    false : r.before.force)) return alert('Account changed. Only reverse the latest unchanged payment.');
  if (!confirm('Reverse ' + money(r.amount) + ' and restore the previous expiry and credit?')) return;
  r.void = true;
  Object.assign(u, r.before);
  done('Payment reversed');
  if (again) {
    pay(u.id);
    let x = $('box').querySelector('[name=amount]');
    x.value = r.amount;
    quote(x.form, 0);
  }
}
// dt is reset on navigation. Only the visible billing tab creates a grid.
function billing() {
  const month = s.date.slice(0,7);
  let collected=0, due=0, free=0, credit=0;
  for (const r of s.pay) if (!r.void && r.date.startsWith(month)) collected+=r.amount;
  for (const u of s.users) {
    credit+=u.credit;
    if (!u.fee) free++;
    else if (['Grace','Expired'].includes(state(u))) due++;
  }
  const summary=stats([['wallet','Collected this month',money(collected)], ['clock','Due accounts',due],
    ['users','Free plans',free], ['wallet','Credit balance',money(credit)]]);
  const options=dt ? [['All','All records'],'Recorded','Reversed'] :
    [['All','All states'],['Needs attention','Due now'],'Active','Grace','Expired','Blocked'];
  return div('billStats',summary) +
    div('deviceTabs billTabs',tabs(['Collect bill','Payment history · '+s.pay.length],dt,i=>'go(3,"All",'+i+')')) +
    cardSearch(dt ? 'Customer, ID, method or reference' : 'Name, ID, phone or MAC',
      dt ? 'Name, ID or ref' : 'Name, ID or MAC',
      pick('<span class="sr">Filter '+(dt ? 'payments' : 'accounts')+'</span>','filter',filter,options,
      'filter=this.value;billList()')) + '<div id="list"></div>' +
    (dt && s.pay.length ? div('gap',small('Correct reverses the latest payment first. Save the revised amount to post a replacement.')) : '');
}
function billTotals(label,value,label2,value2) {
  const amount = (name,v) => '<span class="readout">'+name+'<strong>'+v+'</strong></span>';
  return div('billTotals',amount(label,value)+amount(label2,value2));
}
function billCard(entry) {
  const {u,key,ds,st}=entry;
  let end = between('Paid through',bold(fmt(u.end)));
  if (st==='Grace') end += div('between graceText','<span>Grace until</span>'+bold(until(u)));
  else if (u.force) end += div('expText','Expired manually');
  if (u.phone) end += between('Phone',e(u.phone));
  const actions = picking ? '' : div('clientActions billActions',
    btn('Edit','edit('+u.id+')') + btn('Portal','portal('+u.id+')') +
    btn('Pay / advance','pay('+u.id+')','soft') +
    trash('users',key,'Delete customer '+u.name));
  return '<article class="client billCard">' + accountHead(entry) + linkRow(ds) +
    billTotals('Monthly bill',money(u.fee),'Credit',money(u.credit)) +
    div('planLine',end) + actions + '</article>';
}
function receiptCard([r,i,canUndo]) {
  const head=cardHead(i,r.name,khid(r)+' · '+e(r.method),r.void ? chip('Reversed') : chip('Recorded','ok'));
  const date=div('linkRow','<span>'+ic('clock')+'Payment date</span>'+bold(fmt(r.date)));
  const details=between('New end',bold(fmt(r.end)))+between('Credit',bold(money(r.credit)))+
    (r.ref ? between('Reference',e(r.ref)) : '');
  const buttons=canUndo ? btn(ic('edit')+'Correct','reverse('+i+',true)','soft')+
    btn(ic('refresh')+'Undo','reverse('+i+',false)') : '';
  return '<article class="client receiptCard">'+head+date+
    billTotals('Amount paid',money(r.amount),'Months',r.n)+div('planLine',details)+
    (picking ? '' : div('clientActions receiptActions',buttons+trash('pay',i,'Delete payment for '+r.name)))+'</article>';
}
function paymentHistory() {
  // Check newest non-reversed record before filtering, never just the newest visible one.
  const q=search.trim().toLowerCase(), ids=new Set(s.users.map(u=>u.id)), list=[];
  let total=0;
  s.pay.forEach((r,i)=>{
    const canUndo=!r.void && ids.delete(r.id);
    if (filter!=='All' && filter!==(r.void?'Reversed':'Recorded')) return;
    if (q && ![r.name,khid(r),r.method,r.ref].join(' ').toLowerCase().includes(q)) return;
    if (!r.void) total+=r.amount;
    list.push([r,i,canUndo]);
  });
  cardList('pay',list,money(total)+' recorded',receiptCard);
}
function billList() {
  if (dt) return paymentHistory();
  const entries=matchingAccounts(true);
  const due=entries.reduce((n,x)=>n+Number(x.st==='Grace' || x.st==='Expired'),0);
  cardList('users',entries,due+' due',billCard);
}
