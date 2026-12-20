// Presence is the device's local link, independent of WAN and billing status.
// Keep legacy date-only records. The demo date follows the calendar control.
function linkUp(d) {
  return !!(d.online && available(d));
}
function linkTime() {
  return s.date + 'T' + new Date(Date.now() + 21600000).toISOString().slice(11, 16);
}
function trackLink(d, wasUp, time = linkTime()) {
  const up = linkUp(d);
  if (up === wasUp) return;
  if (up) d.connectedAt = time;
  else {
    [d.seen, d.seenTime] = time.split('T');
    delete d.connectedAt;
  }
}
function updateLinks(change) {
  const before = s.dev.map(linkUp);
  change();
  const time = linkTime();
  s.dev.forEach((d, i) => trackLink(d, before[i], time));
}
function lastStamp(d) {
  return d.seen ? d.seen + (d.seenTime ? 'T' + d.seenTime : '') : '';
}
function stampText(stamp) {
  if (!stamp) return 'Never connected';
  const [date, time] = stamp.split('T');
  if (!time) return fmt(date) + ' · Time unknown';
  const [hour, minute] = time.split(':');
  return fmt(date) + ' · ' + (+hour % 12 || 12) + ':' + minute + (+hour < 12 ? ' AM' : ' PM');
}
function linkLabel(d) {
  return linkUp(d) ? 'Online now' : stampText(lastStamp(d));
}
function linkDetail(d) {
  if (!linkUp(d)) return e(linkLabel(d));
  return '<span class="liveLink">Online now</span>' +
    (d.connectedAt ? small('Since ' + e(stampText(d.connectedAt))) : '');
}
function linkRow(ds) {
  if (!ds.length) return '';
  let active=0, latest='';
  for (const d of ds) {
    const up = linkUp(d);
    if (up) {
      if (!active) latest='';
      active++;
    }
    if (!up && active) continue;
    const time = up ? d.connectedAt || '' : lastStamp(d);
    if (time>latest) latest=time;
  }
  if (active && !latest) return '';
  const title = !active ? 'Last online' : active === 1 ? 'Online since' : 'Latest connection';
  return div('linkRow', '<span>' + ic('clock') + title + '</span><b>' + e(stampText(latest)) + '</b>');
}
