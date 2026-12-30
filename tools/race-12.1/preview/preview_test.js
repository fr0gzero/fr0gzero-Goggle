const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict');
const html=fs.readFileSync(__dirname+'/index.html','utf8');
class Element {
  children=[];attrs={};
  append(...args){this.children.push(...args)}
  setAttribute(k,v){this.attrs[k]=v}
  focus(){this.focused=true}
}
const nodes={frame:new Element(),steps:new Element(),caption:new Element()};
const document={createElement:()=>new Element(),getElementById:k=>nodes[k]};
let key;
vm.runInNewContext(html.split('<script>')[1].split('</script>')[0],{document,window:{addEventListener:(k,f)=>{key=f}}});
assert.equal(nodes.frame.src,'hud4.png');
assert.equal(nodes.steps.children.length,6);
for(const [n,b] of nodes.steps.children.entries()){
  b.onclick();
  assert.equal(nodes.frame.src,'hud'+n+'.png');
  const png=fs.readFileSync(__dirname+'/'+nodes.frame.src);
  assert.equal(png.readUInt32BE(16),1280);
  assert.equal(png.readUInt32BE(20),720);
  assert.equal(b.attrs['aria-pressed'],'true');
  assert.equal(nodes.caption.textContent,nodes.frame.alt);
}
key({key:'ArrowRight',preventDefault(){}});
assert.equal(nodes.frame.src,'hud0.png');
key({key:'ArrowLeft',preventDefault(){}});
assert.equal(nodes.frame.src,'hud5.png');
console.log('PASS six 1280 x 720 frame references, buttons, captions and keyboard navigation');
