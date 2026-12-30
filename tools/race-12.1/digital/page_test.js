// Minimal DOM stand-in for the private offline dashboard. No browser needed.
const fs=require("node:fs"),vm=require("node:vm"),assert=require("node:assert/strict");
const html=fs.readFileSync(__dirname+'/index.html','utf8');
const elements={},buttons=[];
class Box{
 constructor(v=""){this.value=v;this.children=[];this.dataset={};}
 checkValidity(){return true}
 append(...s){this.children.push(...s)}
 replaceChildren(){this.children=[]}
 setAttribute(k,v){this[k]=v}
}
for(const e of html.matchAll(/<[^>]+ id="([^"]+)"[^>]*>/g)){
 elements[e[1]]=new Box(e[0].match(/value="([^"]+)"/)?.[1]??"");
}
for(const q of ['4-1','5-1','6-1']){let x=new Box();x.dataset.q=q;buttons.push(x)}
const document={querySelectorAll:s=>s.startsWith('button')?buttons:[],getElementById:k=>elements[k],createElement:()=>new Box()};
elements.refresh.value=elements.input.value="60";
const c=vm.createContext({document,Lab:require('./model.js')});
vm.runInContext([...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].at(-1)[1],c);
for(let b of buttons){
 b.onclick();
 assert(elements.hardware.children.length===5&&elements.results.children.length===4);
 assert(!elements.chart.innerHTML.match(/NaN|Infinity/));
}
elements.example.onclick();
assert(elements.result.textContent.includes("1 of 1 retained"));
console.log("PASS offline page logic, 3 profile selections, chart, computed statistics and synthetic log");

