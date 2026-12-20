// Generate a disposable, isolated browser test. It cannot read the demo's saved data.
const fs = require('node:fs');
process.chdir(__dirname);
const app = fs.readFileSync('Kahaf-OS-v7.3.html','utf8');
const tests = fs.readFileSync('browser-tests.js','utf8');
const test = app.includes('.clientGrid') ? tests : require('./selectors.cjs')(tests);
const prelude = `'use strict';
const memory=new Map();
const temporaryStore={
  getItem:k=>memory.get(k)??null,
  setItem:(k,v)=>memory.set(k,String(v)),
  removeItem:k=>memory.delete(k)
};
window.confirm=()=>true;
window.alert=msg=>{throw new Error(msg)};
`;
const doc = app.replace(/\blocalStorage\b/g,'temporaryStore')
 .replace('<script>',()=>'<script>'+prelude)
 .replace('</body>',()=>'<script>'+test+'</script></body>');
fs.writeFileSync('browser-tests.html',doc);
console.log('Open browser-tests.html and check the test result in your browser.');
