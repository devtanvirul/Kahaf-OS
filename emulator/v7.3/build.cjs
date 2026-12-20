// Node 18+. Default build uses only built-in modules. The optional release
// build uses @babel/core to compact JS without changing public handler names.
const fs=require('node:fs'), path=require('node:path'), vm=require('node:vm');
process.chdir(__dirname);
function combine(dir, extension) {
  return fs.readdirSync(dir).filter(name=>name.endsWith(extension)).sort()
    .map(name=>fs.readFileSync(path.join(dir,name),'utf8').trim()).join('\n');
}
const template=fs.readFileSync('shell.html','utf8');
const css=combine('css','.css').replace(/\s*([{};,>])\s*/g,'$1').replace(/:\s+/g,':').replace(/;}/g,'}');
let script=combine('js','.js');
new vm.Script(script);
if (process.argv.includes('--release')) {
  script=require('@babel/core').transformSync(script,{
    configFile:false,babelrc:false,sourceType:'script',compact:true,minified:true,
    comments:false,plugins:[require('./compact.cjs')],generatorOpts:{jsescOption:{minimal:true}}
  }).code;
}
new vm.Script(script);
if (/<\/script/i.test(script) || /<\/style/i.test(css)) throw new Error('Escape closing tags in the source');
let output=template.replace('<!--STYLES-->',()=>css).replace('<!--SCRIPT-->',()=>script);
if(process.argv.includes('--release')) output=require('./selectors.cjs')(require('./palette.cjs')(output));
const name='Kahaf-OS-v7.3.html';
fs.writeFileSync(name,output);
console.log(name,Buffer.byteLength(output),'bytes');
