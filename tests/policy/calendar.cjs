// Evaluate the approved calendar helpers without booting the demo or using seeds.
const fs = require('node:fs');
const vm = require('node:vm');
const read = name => fs.readFileSync(__dirname + '/../../emulator/v7.3/js/' + name,'utf8');
const ui = read('00-ui.js');
const accounting = read('03-accounting.js');
const ctx = vm.createContext({s:{}});
vm.runInContext('const ' + ui.slice(ui.indexOf('iso = d =>'),ui.indexOf('const btn =')) +
    accounting.slice(0,accounting.indexOf('// Seeded')),ctx);
const key = d => d.replaceAll('-','');
for (const date of ['2023-01-01','2024-02-29','2024-03-31','2024-12-30','2025-01-01',
                    '2026-12-31','2027-01-01','2028-03-01','2038-01-20','2099-12-28']) {
    ctx.s.date = date;
    const localMidnight = Date.parse(date+'T00:00:00+06:00')/1000;
    for (let mode=0; mode<4; mode++) for (const offset of [0,-1,-2]) {
        const [start,end] = ctx.span(mode,offset);
        console.log(localMidnight,mode,offset,key(start),key(end));
    }
}
