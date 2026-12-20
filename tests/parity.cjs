// Use the actual frozen simulator functions as an independent oracle.
const fs=require('node:fs'), vm=require('node:vm'), assert=require('node:assert/strict');
const {execFileSync}=require('node:child_process');
const code=['00-ui','02-model','11-billing'].map(name=>
  fs.readFileSync('emulator/v7.3/js/'+name+'.js','utf8')).join('\n');
const oracle=vm.runInNewContext(code+'\n({state,calc,s,day})');
const rows=[],expected=[];
const num=d=>Number(d.replaceAll('-',''));
for(const year of [2000,2023,2024,2026,2099,2100])
for(let m=1;m<=12;m++)
for(const tail of [0,-1,-3]) {
  const end=oracle.day(new Date(Date.UTC(year,m,0)).toISOString().slice(0,10),tail);
  for(const offset of [-1,0,1,5,6,31])
  for(const basis of ['auto','end'])
  for(const amount of [1,650,700,2150,84000]) {
    const u={end,anchor:tail===0?31:+end.slice(-2),grace:[-1,0,5,7][m%4],fee:700,credit:50};
    oracle.s.date=oracle.day(end,offset);
    const q=oracle.calc(u,{basis,amount});
    const st=['Invalid','Blocked','Expired','Free','Active','Grace'].indexOf(oracle.state(u));
    rows.push([num(end),u.anchor,u.grace,u.fee,u.credit,num(oracle.s.date),Number(basis==='end'),amount].join(' '));
    expected.push([st,num(q.end),q.anchor,q.n,q.credit].join(' '));
  }
}
const got=execFileSync(process.argv[2],['oracle'],{input:rows.join('\n')+'\n',encoding:'utf8'}).trim().split('\n');
assert.equal(got.length,expected.length);
got.forEach((line,i)=>assert.equal(line,expected[i],rows[i]));
console.log(got.length,'v7.3 vs C state and payment comparisons passed');
