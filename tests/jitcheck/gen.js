// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
const fs=require('fs');
let seed=20261222; const rnd=n=>{seed=(Math.imul(seed,1103515245)+12345)>>>0; return (seed>>>8)%n};
const T=['i32','i64','f32','f64'];
const RS=[[],['i32'],['i64'],['f64'],['f32'],['i64','i64'],['i64','f32','i32','f64','i64','i64','i64'],['i32','f64','i64','f64','f64','f64','f64','f64','f64','f64','f64','i32']];
const N=350; const kinds=['wasm','js','tabwasm','tabjs','tablocal','local','call'];
const sig=(p,r)=>`${p.length?'(param '+p.join(' ')+')':''} ${r.length?'(result '+r.join(' ')+')':''}`;
const params=(v)=>{const n=[0,1,2,3,4,6,9,14,20][rnd(9)],a=[];for(let i=0;i<n;i++)a.push(v&&rnd(mode==1?2:6)==0?'v128':mode==2&&rnd(4)?'i64':T[rnd(4)]);return a};let mode=0;
// value of a type -> i64 bits
const bits=t=>({i32:'i64.extend_i32_s',i64:'',f32:'f64.promote_f32 i64.reinterpret_f64',f64:'i64.reinterpret_f64',v128:null})[t];
const hashParams=p=>{let s='';p.forEach((t,i)=>{ if(t=='v128') s+=`(local.set $h (i64.add (i64.mul (local.get $h) (i64.const 31)) (i64.xor (i64x2.extract_lane 0 (local.get ${i})) (i64.rotl (i64x2.extract_lane 1 (local.get ${i})) (i64.const 7)))))\n`; else s+=`(local.set $h (i64.add (i64.mul (local.get $h) (i64.const 31)) (local.get ${i}) ${bits(t)?'':''}))\n`.replace(`(local.get ${i}) `, t=='i64'?`(local.get ${i})`: t=='i32'?`(i64.extend_i32_s (local.get ${i}))`: t=='f32'?`(i64.reinterpret_f64 (f64.promote_f32 (local.get ${i})))`:`(i64.reinterpret_f64 (local.get ${i}))`);});return s};
const fromH=(t,k)=>({i32:`(i32.wrap_i64 (i64.rotl (local.get $h) (i64.const ${k*5+1})))`,i64:`(i64.rotl (local.get $h) (i64.const ${k*7+3}))`,f32:`(f32.convert_i32_s (i32.wrap_i64 (i64.rotl (local.get $h) (i64.const ${k*3+2}))))`,f64:`(f64.convert_i64_s (i64.rotl (local.get $h) (i64.const ${k*11+5})))`})[t];
let B=[],A=[],Aimp=[],Bimp='',cases=[],elemA=[];
const mem=(m)=>`(i64.load (i32.const 8))`;
for(let k=0;k<N;k++){ mode=k<120?0:1+((k/7|0)%2);
  const kind=kinds[k%kinds.length], R=RS[rnd(RS.length)], js=/js/.test(kind), Sc=params(!0), St=params(!js);
  cases.push({kind,R,Sc,St});
  const calleeBody=`(local $h i64)\n(local.set $h (i64.add (global.get $g) ${mem()}))\n${hashParams(St)}(global.set $g (i64.add (global.get $g) (i64.const 1)))\n${R.map(fromH).join('\n')}`;
  if(js) Aimp.push(`(import "js" "f${k}" (func $t${k} ${sig(St,R)}))`);
  else if(kind=='wasm'||kind=='tabwasm'){ B.push(`(func (export "f${k}") ${sig(St,R)} ${calleeBody})`); Aimp.push(`(import "b" "f${k}" (func $t${k} ${sig(St,R)}))`); }
  else A.push(`(func $t${k} ${sig(St,R)} ${calleeBody})`);
  // the function that tail calls: arguments passed on, made up, constant
  let args=St.map((t,i)=>{ const same=Sc.map((x,j)=>x==t?j:-1).filter(j=>j>=0), c=rnd(5);
    if(same.length&&c<3) return `(local.get ${same[rnd(same.length)]})`;
    if(t=='v128') return `(i64x2.splat (i64.add (local.get $h) (i64.const ${i})))`;
    if(c==3) return `(${t}.const ${rnd(100000)-50000})`;
    return fromH(t,i%8); }).join('\n');
  elemA.push(`$t${k}`);
  const how=/^tab/.test(kind)?`return_call_indirect ${sig(St,R)}`:kind=='call'?`call $t${k}`:`return_call $t${k}`;
  A.push(`(func $m${k} ${sig(Sc,R)} (local $h i64)\n(local.set $h (i64.xor (global.get $g) ${mem()}))\n${hashParams(Sc)}${args}\n${/^tab/.test(kind)?`(i32.const ${k}) `:''}${how})`);
  // its caller, in the same module: its instance must be right afterwards
  const outP=Sc.map(t=>t=='v128'?'i64':t);
  const regs=R.map((t,i)=>`(local $r${i} ${t})`).join(' ');
  const pass=Sc.map((t,i)=>t=='v128'?`(i64x2.replace_lane 1 (i64x2.splat (local.get ${i})) (i64.const ${i*77+5}))`:`(local.get ${i})`).join('\n');
  const get=R.map((_,i)=>`(local.set $r${R.length-1-i})`).join('\n');
  const mix=R.map((t,i)=>`(local.set $h (i64.add (i64.mul (local.get $h) (i64.const 31)) ${t=='i64'?`(local.get $r${i})`:t=='i32'?`(i64.extend_i32_s (local.get $r${i}))`:t=='f32'?`(i64.reinterpret_f64 (f64.promote_f32 (local.get $r${i})))`:`(i64.reinterpret_f64 (local.get $r${i}))`}))`).join('\n');
  A.push(`(func (export "o${k}") ${sig(outP,['i64'])} (local $h i64) (local $k i64) (local $d f64) ${regs}
(local.set $k (i64.add (global.get $g) (i64.const ${k})))
(local.set $d (f64.convert_i64_s (local.get $k)))
${pass}
call $m${k}
${get}
${mix}
(global.set $g (i64.add (global.get $g) (i64.const 3)))
(i64.store (i32.const 16) (local.get $h))
(i64.add (i64.xor (local.get $h) ${mem()}) (i64.add (i64.load (i32.const 16)) (i64.add (local.get $k) (i64.add (global.get $g) (i64.trunc_sat_f64_s (local.get $d))))))
)`);
  // the same with the callee throwing through it (JavaScript only)
  if(js) A.push(`(func (export "x${k}") ${sig(outP,['i64'])} (local $h i64) (local $k i64)
(local.set $k (i64.add (global.get $g) (i64.const 9)))
try
${pass}
call $m${k}
${R.map(()=>'drop').join(' ')}
catch_all
(local.set $h (i64.const 1000))
end
(global.set $g (i64.add (global.get $g) (i64.const 5)))
(i64.add (local.get $h) (i64.add (local.get $k) (i64.add (global.get $g) ${mem()})))
)`);
}
// long chains between the two modules, and on to JavaScript
const ping=(self,other,c)=>`(func $p (export "ping") (param i32 i64) (result i64) (global.set $g (i64.add (global.get $g) (i64.const 1)))
 (if (i32.eqz (local.get 0)) (then (return (i64.add (local.get 1) ${mem()}))))
 (return_call ${other} (i32.sub (local.get 0) (i32.const 1)) (i64.add (i64.mul (local.get 1) (i64.const 3)) ${mem()}) (f64.const 1.5) (i64.const 1) (i64.const 2) (i64.const 3)))`;
const pong=`(func (export "pong") (param i32 i64 f64 i64 i64 i64) (result i64) (global.set $g (i64.add (global.get $g) (i64.const 1)))
 (if (i32.eqz (local.get 0)) (then (return (i64.add (local.get 1) ${mem()}))))
 (return_call_indirect (param i32 i64) (result i64) (i32.sub (local.get 0) (i32.const 1)) (i64.add (i64.xor (local.get 1) (local.get 5)) ${mem()}) (i32.const 0)))`;
Aimp.push(`(import "b" "pong" (func $pong (param i32 i64 f64 i64 i64 i64) (result i64)))`,`(import "js" "end" (func $end (param i64 i32) (result i64)))`);
A.push(ping('A','$pong'));
A.push(`(func (export "chain") (param i32) (result i64) (local i64) (local.set 1 (global.get $g)) (i64.add (call $p (local.get 0) (i64.const 7)) (i64.add (global.get $g) (i64.sub ${mem()} (local.get 1)))))`);
A.push(`(func $js (param i32 i64) (result i64) (if (i32.eqz (local.get 0)) (then (return_call $end (local.get 1) (i32.const 5)))) (return_call $js (i32.sub (local.get 0) (i32.const 1)) (i64.add (local.get 1) ${mem()})))`);
A.push(`(func (export "chainjs") (param i32) (result i64) (i64.add (call $js (local.get 0) (i64.const 7)) (i64.add (global.get $g) ${mem()})))`);
const wa=`(module ${Aimp.join('\n')} (memory (export "mem") 1 20) (global $g (export "g") (mut i64) (i64.const 1000)) (table (export "tab") ${N} funcref) (elem (i32.const 0) ${elemA.join(' ')}) (data (i32.const 8) "AaAaBbBb") ${A.join('\n')})`;
const wb=`(module (memory 1) (global $g (export "g") (mut i64) (i64.const 5000)) (table (export "tab") 1 funcref) (data (i32.const 8) "zZyYxXwW") ${pong} ${B.join('\n')})`;
fs.writeFileSync('a.wat',wa);fs.writeFileSync('b.wat',wb);
const run=fs.readFileSync('run.js','utf8');
require('wabt')().then(w=>{ const f={tail_call:true,multi_value:true,exceptions:true,simd:true,reference_types:true,bulk_memory:true,sat_float_to_int:true,mutable_globals:true};
 const enc=(n,t)=>Buffer.from(w.parseWat(n,t,f).toBinary({}).buffer).toString('base64');
 const data=`var TCA="${enc('a.wat',wa)}",TCB="${enc('b.wat',wb)}",TCC=${JSON.stringify(cases.map(c=>[c.kind,c.R,c.Sc]))};\n`;
 const src=data+run; const exp=new Function(src+';return runTail(null)')();
 console.log(exp.n,exp.checks,exp.bad.slice(0,5)); const out=src+`\nvar TCE=${JSON.stringify(exp.got)};\n`; fs.writeFileSync('tail.js',out);
 const again=new Function(out+';return runTail(TCE)')(); console.log('again',again.bad.length,again.checks,out.length);
}).catch(e=>console.log(String(e).slice(0,1500)));
