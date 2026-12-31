// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
const node=typeof document=='undefined';let bad=0;
const say=s=>node?console.log(s):document.getElementById('o').textContent+=s+'\n';
const ok=(c,s)=>{if(!c)bad++;say((c?'ok    ':'WRONG ')+s)};
const now=()=>performance.now();
const code='onmessage=async e=>{const d=e.data;if(d.mod){self.x=(await WebAssembly.instantiate(d.mod,{e:{m:d.mem}})).exports;self.mem=d.mem;postMessage(1);return}try{postMessage({r:x[d.f](...d.a)})}catch(q){postMessage({q:""+q})}}';
const wrap=node?'const{parentPort:p}=require("worker_threads");global.self=global;global.postMessage=m=>p.postMessage(m);p.on("message",d=>onmessage({data:d}));'+code:code;
function mk(){if(node){const w=new(require('worker_threads').Worker)(wrap,{eval:true});return{post:m=>w.postMessage(m),next:()=>new Promise(r=>w.once('message',r)),end:()=>w.terminate()}}
 const w=new Worker(URL.createObjectURL(new Blob([wrap])));return{post:m=>w.postMessage(m),next:()=>new Promise((r,j)=>{w.onmessage=e=>r(e.data);w.onerror=e=>j(e.message)}),end:()=>w.terminate()}}
const call=(w,f,...a)=>{const p=w.next();w.post({f,a});return p};
(async()=>{try{
 say('crossOriginIsolated '+(node?'-':self.crossOriginIsolated)+', SharedArrayBuffer '+typeof SharedArrayBuffer+', cores '+(node?'-':navigator.hardwareConcurrency));
 const by=Uint8Array.from(atob('@W@'),c=>c.charCodeAt(0));
 let mem;try{mem=new WebAssembly.Memory({initial:256,maximum:65536,shared:true})}catch(e){ok(0,'shared memory, 16 MB that may grow to 4 GB: '+e);return}
 ok(mem.buffer instanceof SharedArrayBuffer&&mem.buffer.byteLength==16777216,'shared memory, 16 MB that may grow to 4 GB');
 const mod=await WebAssembly.compile(by),x=(await WebAssembly.instantiate(mod,{e:{m:mem}})).exports,W=[mk(),mk(),mk(),mk()];
 for(const w of W){const p=w.next();w.post({mod,mem});await p}ok(1,'four workers have the module and the memory');
 const N=300000;let t=now();await Promise.all(W.map(w=>call(w,'add',N)));ok(x.peek(64)==4*N,'atomic add from four: '+x.peek(64)+' of '+4*N+', '+(now()-t|0)+' ms');
 t=now();await Promise.all(W.map(w=>call(w,'a64',N)));ok(x.peek(256)==4*N&&x.peek(260)==4*N,'64-bit atomic add from four, '+(now()-t|0)+' ms');
 t=now();await Promise.all(W.map(w=>call(w,'locked',5000)));ok(x.peek(192)==20000,'lock with wait and notify: '+x.peek(192)+' of 20000, '+(now()-t|0)+' ms');
 const ps=W.map(w=>call(w,'wait',320));await new Promise(r=>setTimeout(r,300));t=now();const n=x.wake(320),rs=await Promise.all(ps);ok(n==4&&rs.every(r=>r.r===0),'four asleep, woken by the page: '+n+', '+(now()-t|0)+' ms');
 t=now();const z=await call(W[0],'wait',384);ok(z.r===2,'a wait that times out after 5 s: '+(now()-t|0)+' ms');
 const old=mem.buffer.byteLength;ok(x.grow(256)==256&&x.size()==512,'grown to 32 MB');
 const g=await call(W[1],'size');ok(g.r==512,'a worker sees the new size: '+g.r);
 await call(W[2],'poke',33554428,77);ok(x.peek(33554428)==77,'a worker writes at the new end, the page reads it');
 let tr='';try{x.peek(33554432)}catch(e){tr=e.constructor.name}ok(tr=='RuntimeError','past the end is an error: '+tr);
 const q=await call(W[3],'peek',33554432);ok(!!q.q,'and in a worker: '+q.q);
 let pg=512;while(pg<4096&&x.grow(256)>=0)pg+=256;ok(x.size()==pg,'grows as far as '+pg/16+' MB (stops at 256)');
 ok(x.grow(65000)==-1,'too much is refused, not a crash');
 const M=20000000;t=now();await call(W[0],'work',M,1);const one=now()-t;t=now();await Promise.all(W.map(w=>call(w,'work',M,1)));const four=now()-t;say('      one worker '+(one|0)+' ms, four at once '+(four|0)+' ms: '+(4*one/four).toFixed(1)+' cores\' worth');
 W.forEach(w=>w.end())}catch(e){ok(0,'stopped: '+(e&&e.stack||e))}finally{say(bad?bad+' WRONG':'ALL OK')}})();
