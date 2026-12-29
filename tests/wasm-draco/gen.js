const fs=require('fs'),vm=require('vm');globalThis.require=require;globalThis.__dirname=__dirname;
const D='node_modules/three/examples/jsm/libs/draco/gltf/';const W=fs.readFileSync(D+'draco_wasm_wrapper.js','utf8'),C=fs.readFileSync('core.js','utf8');
vm.runInThisContext(W);vm.runInThisContext(C);const w=fs.readFileSync(D+'draco_decoder.wasm'),l=fs.readFileSync('log.wasm');const ms=JSON.parse(fs.readFileSync('meshes.json'));
(async()=>{const M=await newDecoder(w),L=await newDecoder(l,tracer);const want={},tr={},full={};
for(const k in ms){want[k]=decode(M,b64(ms[k]));}
for(const k in ms){Tn=0;const r=decode(L,b64(ms[k]));if(r!=want[k])console.log('BAD',k,r);tr[k]=blocks();full[k]=Buffer.from(T.buffer,0,Tn*4).toString('base64');console.log(k,Tn);}
fs.writeFileSync('full.json',JSON.stringify(full));
const body=`var ms=${JSON.stringify(ms)},want=${JSON.stringify(want)},tr=${JSON.stringify(tr)},w=b64("${w.toString('base64')}"),l=b64("${l.toString('base64')}");
function say(t){document.getElementById('o').textContent+=t+'\\n';console.log('DRACO '+t);}
(async function(){var bad=0,first=null;for(var round=0;round<3;round++){var M=await newDecoder(w);for(var k in ms){var r;try{r=decode(M,b64(ms[k]));}catch(e){r='threw '+e;}if(r!=want[k]){bad++;first=first||k;say('round '+round+' '+k+' WRONG: '+r+' | wanted '+want[k]);}else if(!round)say(k+' right');}}
say(bad+' wrong of 18');
var L=await newDecoder(l,tracer);for(var k in ms){Tn=0;var r;try{r=decode(L,b64(ms[k]));}catch(e){r='threw '+e;}var b=blocks(),i=0;while(i<b.length&&b[i]===tr[k][i])i++;if(r===want[k]&&i==b.length&&i==tr[k].length){say('traced '+k+' right, same path ('+Tn+')');continue;}
say('traced '+k+' '+(r===want[k]?'right':'WRONG '+r)+'; '+Tn+' steps; path differs in block '+i);if(i<b.length||i<tr[k].length)say('ids '+i+': '+Array.prototype.join.call(T.subarray(i*1024,Math.min(Tn,i*1024+1024)),' '));}
say('finished');document.title='Draco finished, '+bad+' wrong';})();`;
fs.writeFileSync('draco.html','<!DOCTYPE html><meta charset="utf-8"><title>Draco test</title><h2>WebAssembly: the Draco decoder</h2><pre id="o" style="white-space:pre-wrap;font-size:12px"></pre><script>var DracoDecoderModule;'+W+'</script><script>'+C+'</script><script>'+body+'</script>');})();
