function chart(ds, shift = null, detail = false, mode = period, delta = offset) {
  let [a, b] = span(mode, delta),
    v = totals(ds, [a, b]),
    n = [12, 7, Number(b.slice(-2)), 12][mode],
    data = [],
    labels = [];
  for (let i = 0; i < n; i++) {
    let start = mode === 3 ? month(a, i, 1) : day(a, i),
      end = mode === 3 ? day(month(start, 1, 1), -1) : start,
      w = [3, 1, 1, 4, 8, 11, 12, 9, 9, 15, 17, 10][i] / 100;
    data.push(mode ? totals(ds, [start, end]) : {
      down: v.down * w,
      up: v.up * w,
      t: v.t * w
    });
    labels.push(!mode ? String(i * 2).padStart(2, '0') + 'h' : mode === 1 ? ['Mon', 'Tue', 'Wed', 'Thu', 'Fri',
      'Sat', 'Sun'][i] : mode === 2 ? i + 1 : 'JFMAMJJASOND'[i]);
  }
  let max = Math.max(...data.map(z => z.t), 0.01),
    dx = 100 / n;
  let h = '<svg class="chart" role="img" aria-label="Download and upload in GB">' + [5, 30, 55,
    80].map(y => '<line x1="0" x2="100%" y1="' + y + '%" y2="' + y + '%" stroke="var(--line)" stroke-dasharray="3 4"/>').join('');
  data.forEach((z, i) => {
    let x = (i + .2) * dx,
      w = .6 * dx,
      y = 80 - z.t * 75 / max;
    h += '<g><title>' + labels[i] + ' · ' + gb(z.t) + '</title><rect x="' + x + '%" y="' + y + '%" width="' + w +
      '%" height="' + z.t * 75 / max + '%" rx="3" fill="var(--upload)"/><rect x="' + x +
      '%" y="' + (80 - z.down * 75 / max) + '%" width="' + w + '%" height="' + z.down * 75 / max +
      '%" rx="2" fill="var(--red)"/></g>';
    if (mode !== 2 || i % 5 === 0) h += '<text x="' + (x + w / 2) +
      '%" y="94%" fill="var(--gray)" text-anchor="middle" font-size="11">' + labels[i] + '</text>';
  });
  const legend = div('legend', '<span>' + ic('down') + ' ' + bold(gb(v.down)) + small('Download') +
    '</span><span>' + ic('up') + ' ' + bold(gb(v.up)) + small('Upload') + '</span>');
  if (detail) return div('between', btn(ic('left'), shift(-1), 'mini', 'Previous period') + div('rangeTitle',
      bold(gb(v.t)) + small(fmt(a) + (a !== b ? ' – ' + fmt(b) : ''))) + (delta < 0 ? btn(ic('right'), shift(1), 'mini',
      'Next period') : '<button type="button" disabled class="mini" style="opacity:.3" aria-label="Next period">' +
    ic('right') + '</button>')) + h + '</svg>' + legend + (!mode ? small('Estimated two-hour distribution') : '');
  return between('<strong class="money">' + gb(v.t) + '</strong>', tabs(periods, period, i => 'period=' + i +
    ';offset=0;render()')) + h + '</svg>' + legend + div('gap', div('between', btn(ic('left'), 'offset--;render()',
      'mini', 'Earlier') + small(fmt(a) + (a !== b ? ' – ' + fmt(b) : '')) + btn(ic('right'),
      'if(offset<0){offset++;render()}', 'mini', 'Later'))) + (!mode ? small('Estimated two-hour distribution') : '');
}
function report(id) {
  who = id;
  go(4, "All", 0, offset);
}
function traffic() {
  let u = user(who), all = trafficRecords(),
    ds = u ? all.filter(d=>d.id===u.id) : all,
    range = span(),
    ids = new Map(all.map((d, i) => [d, i])),
    rs = ds.map(d => [d, usage(d, ...range)]).sort((a, b) => b[1].t - a[1].t);
  return card('Traffic report', pick('Show usage for', 'scope', who, [[0, 'Entire router'],
    ...s.users.map(u => [u.id, u.name + ' · #' + u.id])], 'who=+this.value;render()') + div('gap', chart(ds))) +
    card('Usage by device', batch('usage', rs.map(([d]) => ids.get(d)), ['Device', 'Customer', 'Download', 'Upload',
    'Total', ''], rs.map(([d, z]) => [bold(e(d.name)) + usageMac(d), e(owner(d)), gb(z.down), gb(z.up), bold(gb(z.t)),
    '']))) + small('Deleting a usage history clears all dates for that device. Add simulated traffic in Devices.');
}
