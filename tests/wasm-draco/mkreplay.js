// mkreplay.js OUT VARIANT... : a page replaying the captured call in each variant module
const fs=require('fs'),zlib=require('zlib');const [,,out,...vs]=process.argv;
const c=JSON.parse(fs.readFileSync('calls.json'))[0],mem=fs.readFileSync('mem0.bin').subarray(0,163840);const probes=JSON.parse(fs.readFileSync('probes.json'));
const core=`async function replay(bytes){var im={a:{a:function(){throw 'abort';},b:function(){throw 'exc';},d:function(e,b,c){new Uint8Array(ex.e.buffer).copyWithin(e,b,b+c);},c:function(){return 0;}}},ex;
var m=await WebAssembly.compile(bytes);ex=(await WebAssembly.instantiate(m,im)).exports;var u=new Uint8Array(ex.e.buffer);u.fill(0,0,8388608);u.set(MEM);ex.setg(CALL.a[6]);
var ret;try{ret=ex.run.apply(null,CALL.a.slice(0,6));}catch(e){ret='threw '+e;}var p=[],d=new DataView(ex.e.buffer);for(var i=0;i<PROBES.length;i++)p.push(PROBES[i][2]=='i64'?String(d.getBigInt64(0x700000+i*8,true)):String(d.getInt32(0x700000+i*8,true)));return [ret,p];}`;
globalThis.MEM=mem;globalThis.CALL=c;globalThis.PROBES=probes;require('vm').runInThisContext(core);
(async()=>{const want={},mods={};for(const v of vs){const b=fs.readFileSync(v+'.wasm');want[v]=await replay(b);mods[v]=zlib.gzipSync(b,{level:9}).toString('base64');console.log(v,want[v][0]);}
fs.writeFileSync(out,'<!DOCTYPE html><meta charset="utf-8"><title>Replay</title><pre id=o></pre><script>'+core+`
async function gz(s){var a=Uint8Array.from(atob(s),c=>c.charCodeAt(0));return new Uint8Array(await new Response(new Blob([a]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());}
var MEM,CALL=${JSON.stringify(c)},PROBES=${JSON.stringify(probes)},want=${JSON.stringify(want)},mods=${JSON.stringify(mods)};function say(t){o.textContent+=t+'\\n';console.log('REPLAY '+t);}
(async function(){MEM=await gz("${zlib.gzipSync(mem).toString('base64')}");for(var v in mods){var r=await replay(await gz(mods[v]));say(v+' returned '+r[0]+' (wanted '+want[v][0]+')');for(var i=0;i<PROBES.length;i++)if(r[1][i]!==want[v][1][i])say('  '+PROBES[i][0]+' line '+PROBES[i][1]+' (probe '+i+'): '+r[1][i]+' wanted '+want[v][1][i]);}say('finished');document.title='Replay finished';})();</script>`);})();
