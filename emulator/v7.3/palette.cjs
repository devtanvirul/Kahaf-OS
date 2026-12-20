// Keep the source palettes descriptive. The four load-meter colors are
// looked up dynamically, so only alias tokens used as complete literals.
const names=['surface','inset','ink','label','line','edge','red','deep','rose','peach','green','mint','amber','sand','blue','ice','upload','softShadow','glow','focus','shade','base'];
const aliases=new Map(names.map((key,i)=>[key,String.fromCharCode(97+i)]));
module.exports = text => text.replace(/--([a-zA-Z]+)(?=[:)])/g,(match,name)=>aliases.has(name)?'--'+aliases.get(name):match);
