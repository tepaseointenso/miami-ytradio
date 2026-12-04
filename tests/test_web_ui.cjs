// Host-only DOM/fetch simulation: no network requests and no browser required.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const vm=require('node:vm');
const html=fs.readFileSync(path.join(__dirname,'../src/web_ui.h'),'utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
const nodes=new Map();
function node(id){if(!nodes.has(id))nodes.set(id,{value:'',checked:false,disabled:true,textContent:'',style:{},classList:{add(){},remove(){},toggle(){}},querySelector(){return null;},replaceChildren(){},focus(){}});return nodes.get(id);}
let fail=false,posted=[],statusDeferred=null,networkDeferred=null;
const status={lang:'en',name:'',queue:[],index:0,title:'',state:'',error:'',paused:false,stopped:true,game_ready:false,url:'',volume:100,nano_dns:false,account:{signed_in:false,code:'',state:'',error:''}};
const ctx={console,navigator:{language:'en'},document:{getElementById:node,querySelectorAll(){return[];},documentElement:{},body:{classList:{add(){}}}},setTimeout(){return 1;},clearTimeout(){},confirm(){return true;},fetch:async(url,options)=>{
 if(url==='/api/status'){if(statusDeferred)return statusDeferred;return {json:async()=>({...status})};}
 assert.equal(url,'/api/network');posted.push(JSON.parse(options.body));assert.equal(options.headers['X-VI-YTM'],'1');
 if(networkDeferred)return networkDeferred;
 return {ok:!fail,text:async()=> 'Could not save network settings'};
}};
vm.createContext(ctx);vm.runInContext(script,ctx);
const drain=()=>new Promise(resolve=>setImmediate(resolve));
(async()=>{
 await drain();assert.equal(node('nanoDNS').checked,false);assert.equal(node('nanoDNS').disabled,false);
 node('nanoDNS').checked=true;await node('nanoDNS').onchange();assert.deepEqual(posted.pop(),{nano_dns:true});assert.equal(node('nanoDNS').checked,true);
 fail=true;node('nanoDNS').checked=false;await node('nanoDNS').onchange();assert.equal(node('nanoDNS').checked,true);assert.match(node('toast').textContent,/Could not save/);fail=false;
 // A status response issued before the user's toggle must not undo the saved checkbox.
 let finishStatus;statusDeferred=new Promise(resolve=>{finishStatus=resolve;});const pending=vm.runInContext('update()',ctx);
 node('nanoDNS').checked=false;await node('nanoDNS').onchange();finishStatus({json:async()=>({...status,nano_dns:true})});await pending;assert.equal(node('nanoDNS').checked,false);statusDeferred=null;
 // Polling during a pending save must not re-enable or overwrite the checkbox.
 let finishNetwork;networkDeferred=new Promise(resolve=>{finishNetwork=resolve;});node('nanoDNS').checked=true;const saving=node('nanoDNS').onchange();assert.equal(node('nanoDNS').disabled,true);
 await vm.runInContext('update()',ctx);assert.equal(node('nanoDNS').checked,true);assert.equal(node('nanoDNS').disabled,true);
 finishNetwork({ok:true});await saving;assert.equal(node('nanoDNS').disabled,false);
 assert.match(html,/nanoDNSLabel:'Usar NanoDNS'/);assert.match(html,/nanoDNSLabel:'Use NanoDNS'/);
 console.log('web UI: checkbox, POST marker/boolean, save errors, stale polling and bilingual labels OK');
})().catch(e=>{console.error(e);process.exitCode=1;});
