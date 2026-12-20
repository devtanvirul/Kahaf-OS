// Share list controls across customers, devices, billing and receipts. Original
// array indices are preserved even after a search or connection filter.
function bulkBar(n) {
  return div('bulk', between('<label class="radio"><input type="checkbox" class="check master" onchange="selectPage(this)"> Select all (' +
    n + ')</label>', div('batchActions',
    '<button type="button" class="mini remove marked" disabled onclick="batchErase(this,false)">Delete selected</button>' +
    btn('Delete all shown', 'batchErase(this,true)', 'mini remove'))));
}
function cardAvatar(key, title, icon) {
  return picking ? '<input type="checkbox" class="check mark" value="' + key +
    '" aria-label="Select ' + e(title) + '" onchange="selectionChanged(this)">' :
    '<span class="initial">' + (icon || e(title.trim().charAt(0).toUpperCase())) + '</span>';
}
// Limit the number of DOM nodes created on the first screen. Selection
// always covers the full filtered list, including items below the viewport.
let cardObserver;
function stopCards() {
  if (cardObserver) cardObserver.disconnect();
  cardObserver = null;
}
function cardList(kind, items, info, make) {
  stopCards();
  const count=items.length;
  let drawn = picking || !window.IntersectionObserver ? count :
    Math.min(count, 12 + 4 * Math.ceil(window.scrollY / 230));
  const html = items.slice(0,drawn).map(make).join('');
  const label = kind==='pay' ? 'payment' : kind==='dev' ? 'device' : 'customer';
  const summary = div('listSummary', '<div>' + bold(count + ' ' + label + (count === 1 ? '' : 's')) +
    (info ? '<span class="summaryDot"> · </span>' + info : '') + '</div>' +
    (count || picking ? btn(picking ? 'Done' : 'Select', 'picking=!picking;refreshList()', 'mini') : ''));
  const reset = search || filter!=='All' || apFilter!=='All';
  const empty = reset ? 'No matching ' + label + 's.' + div('gap',btn('Clear filters','go(p,"All",dt)')) :
    kind==='pay' ? 'No payments yet.' : p===3 ? 'No monthly plans.' :
    kind==='dev' && dt===0 ? 'No devices online.' : 'No ' + label + 's to show.';
  $('list').innerHTML = summary + (count ? '<section class="clientSection' + (picking ? ' picking' : '') +
    '" data-kind="' + kind + '">' + (picking ? bulkBar(count) : '') + div('clientGrid', html) + '</section>' :
    div('card empty',empty));
  if (drawn >= count) return;
  const grid=$('list').querySelector('.clientGrid');
  const more=document.createElement('button');
  more.type='button';
  more.className='mini moreCards';
  more.textContent='Show more';
  grid.after(more);
  function append() {
    if (!more.isConnected) return;
    const page=items.slice(drawn,drawn+12);
    grid.insertAdjacentHTML('beforeend',page.map(make).join(''));
    drawn+=page.length;
    if (drawn>=count) {
      more.remove();
      stopCards();
    } else {
      // Fast scrolling can leave the sentinel visible between two frames.
      // Force a fresh observation even if the intersection did not change.
      cardObserver.unobserve(more);
      cardObserver.observe(more);
    }
  }
  more.onclick=append;
  cardObserver=new IntersectionObserver(entries=>{
    if(entries.some(item=>item.isIntersecting)) append();
  },{rootMargin:'650px'});
  cardObserver.observe(more);
}
function refreshList() {
  routes[p][4]();
}
function cardSearch(label, placeholder, selector) {
  return div('clientTools','<label class="findClient">' + ic('search') +
    '<input type="search" name="q" aria-label="' + label + '" value="' + e(search) +
    '" placeholder="' + placeholder + '" oninput="search=this.value;refreshList()"></label>' + selector);
}
// Keep device connectivity separate from internet permission and account state.
function cardHead(key, title, subtitle, badge, icon) {
  return div('clientHead',cardAvatar(key,title,icon) +
    div('clientName',bold(e(title)) + small(subtitle)) + badge);
}
function presence(connected,total=1) {
  return connected ? '<span class="liveLink">Online now</span>' +
    (total>1 ? ' ('+connected+'/'+total+')' : '') : total ? 'Offline' : 'No devices';
}
function accountHead({u,key,ds,st}) {
  return cardHead(key,u.name,khid(u)+' · '+presence(ds.filter(linkUp).length,ds.length),
    p===1 ? tag(u,st) : showTag(u));
}
function usageButton(value,action,name) {
  return btn('<span class="readout"><span>Today’s total</span><strong>' + value.toFixed(2) +
    ' <em>GB</em></strong></span><span class="openUsage">' + ic('chart') + ' Data usage ' + ic('right') + '</span>',
    action,'usageOpen','Data usage for '+name);
}
