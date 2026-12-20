function span(mode = period, delta = offset) {
  let t = s.date,
    a,
    b;
  if (!mode) a = b = day(t, delta);
  if (mode === 1) {
    a = day(t, delta * 7 - (new Date(t).getUTCDay() + 6) % 7);
    b = day(a, 6);
  }
  if (mode === 2) {
    a = month(t, delta, 1);
    b = day(month(a, 1, 1), -1);
  }
  if (mode === 3) {
    a = +t.slice(0, 4) + delta + '-01-01';
    b = a.slice(0, 4) + '-12-31';
  }
  return [a, b];
}
// Seeded demo traffic repeats every 113 days. One prefix table serves every
// seed: a shift of 6 days adds 6*31 = 73 (mod 113) to the daily pattern.
// Manually added usage is kept separately and never repeated.
const cycle = 113;
const prefix = Array.from({
  length: 2
}, () => new Uint16Array(cycle + 1));
for (let i = 0; i < cycle; i++) {
  const x = i * 31 % cycle;
  prefix[0][i + 1] = prefix[0][i] + x;
  prefix[1][i + 1] = prefix[1][i] + x % 17;
}
function cumulative(table, n) {
  return Math.floor(n / cycle) * table[cycle] + table[n % cycle];
}
function usage(d, a, b) {
  let down = 0,
    up = 0;
  if (d.seed) {
    const start = d.first > a ? d.first : a;
    let stop = b < s.date ? b : s.date;
    if (s.start < stop) stop = s.start;
    if (stop >= start) {
      const shift = 6 * d.seed;
      const from = Date.parse(start) / 864e5 + shift,
        to = Date.parse(stop) / 864e5 + shift + 1;
      down = (cumulative(prefix[0], to) - cumulative(prefix[0], from)) * (1 + d.seed % 4) / 35;
      up = (cumulative(prefix[1], to) - cumulative(prefix[1], from)) / 15;
    }
  }
  for (const z of d.extra) if (z.day >= a && z.day <= b && z.day <= s.date) {
    down += z.down;
    up += z.up;
  }
  return {
    down,
    up,
    t: down + up
  };
}
function totals(ds, range = span()) {
  return ds.reduce((v, d) => {
    let z = usage(d, ...range);
    return {
      down: v.down + z.down,
      up: v.up + z.up,
      t: v.t + z.t
    };
  }, {
    down: 0,
    up: 0,
    t: 0
  });
}
