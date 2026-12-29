// i64 operations at many register pressures: N other i64/i32 locals and stack values kept live around each
const fs=require('fs');const W0=require('wabt');
(async()=>{const W=await W0();const ops=[];const K='9223372036854775807';
for(const o of ['div_u','div_s','rem_u','rem_s'])for(const side of [0,1,2])ops.push([o,side]);
for(const o of ['mul','shl','shr_s','shr_u','rotl','rotr','add','sub','and','or','xor'])for(const side of [0,1,2])ops.push([o,side]);
let wat='(module\n',names=[];
for(const [o,side] of ops)for(let ni=0;ni<4;ni++)for(let nq=0;nq<4;nq++)for(let form=0;form<3;form++){const n=`${o}_${side}_${ni}${nq}${form}`;names.push(n);
 let L='',pre='',post='';for(let i=0;i<ni;i++){L+=`(local $i${i} i32)`;pre+=`(local.set $i${i} (i32.add (i32.wrap_i64 (local.get $a)) (i32.const ${i+1})))`;}
 for(let q=0;q<nq;q++){L+=`(local $q${q} i64)`;pre+=`(local.set $q${q} (i64.add (local.get $b) (i64.const ${q+5})))`;}
 const nz='(i64.or (local.get $b) (i64.const 1))';
 // three ways to make the variable operand: a local, a select, a sum just made
 const v=x=>form==0?x:form==1?`(select ${x} (local.get $a) (i64.lt_u (local.get $a) ${x}))`:`(i64.sub (i64.xor ${x} (i64.const 3)) (i64.const -1))`;
 const rhs=o.startsWith('div')||o.startsWith('rem')?`(i64.or ${v(nz)} (i64.const 1))`:v(nz);
 const e=side==0?`(i64.${o} (i64.const ${K}) ${rhs})`:side==1?`(i64.${o} ${v('(local.get $a)')} (i64.const 1234567890123))`:`(i64.${o} ${v('(local.get $a)')} ${rhs})`;
 let sum=`(local.get $r)`;for(let i=0;i<ni;i++)sum=`(i64.add ${sum} (i64.extend_i32_s (local.get $i${i})))`;for(let q=0;q<nq;q++)sum=`(i64.xor ${sum} (local.get $q${q}))`;
 wat+=`(func (export "${n}") (param $a i64)(param $b i64)(result i64)(local $r i64)${L} ${pre} (local.set $r (i64.add (i64.mul (local.get $a) (local.get $b)) ${e})) ${sum})\n`;}
wat+=')';const b=W.parseWat('d.wat',wat).toBinary({}).buffer;
const run=`function vals(){var v=[0n,1n,-1n,293n,-8n,4294967296n,-4294967296n,9223372036854775807n,-9223372036854775808n],s=7;for(var i=0;i<9;i++){s=(Math.imul(s,1103515245)+12345)>>>0;var a=BigInt(s);s=(Math.imul(s,1103515245)+12345)>>>0;v.push(BigInt.asIntN(64,((a<<32n)|BigInt(s))>>BigInt((s>>>3)%64)));}return v;}
function go(e,n){var v=vals(),h=5;for(var i=0;i<v.length;i++)for(var j=0;j<v.length;j++){var x;try{x=e[n](v[i],v[j]);}catch(q){x=77n;}h=(Math.imul(h,31)+Number(x&0xffffffffn))|0;h=(Math.imul(h,31)+Number((x>>32n)&0xffffffffn))|0;}return h;}`;
require('vm').runInThisContext(run);const ex=(await WebAssembly.instantiate(b)).instance.exports;const want=names.map(n=>go(ex,n));
fs.writeFileSync('i64ops.html','<!DOCTYPE html><meta charset="utf-8"><title>i64 operations</title><h2>WebAssembly: 64-bit integers</h2><pre id=o></pre><script>'+run+`
var names=${JSON.stringify(names)},want=${JSON.stringify(want)};function say(t){o.textContent+=t+'\\n';console.log('I64 '+t);}
WebAssembly.instantiate(Uint8Array.from(atob("${Buffer.from(b).toString('base64')}"),c=>c.charCodeAt(0))).then(function(m){var bad=0,by={};names.forEach(function(n,i){if(go(m.instance.exports,n)!==want[i]){bad++;var k=n.replace(/_[0-9]*$/,'');(by[k]=by[k]||[]).push(n.split('_').pop());}});for(var k in by)say(k+' WRONG in '+by[k].length+': '+by[k].join(' '));say(bad+' wrong of '+names.length);say('finished');document.title='i64: '+bad+' wrong';});</script>`);console.log(names.length,b.length);})();
