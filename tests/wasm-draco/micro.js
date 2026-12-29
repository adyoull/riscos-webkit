const fs=require('fs');const wabt=require('wabt');
const abs=(x,t)=>`(i64.sub (i64.xor ${x} (local.tee ${t} (i64.shr_s ${x} (i64.const 63)))) (local.get ${t}))`;
const T={
 abs1:['i64',`(i64.sub (i64.xor (local.tee $c (local.get $a)) (local.tee $d (i64.shr_s (local.get $c) (i64.const 63)))) (local.get $d))`],
 absx:['i64',`(i64.sub (i64.xor (local.tee $c (i64.extend_i32_s (i32.wrap_i64 (local.get $a)))) (local.tee $d (i64.shr_s (local.get $c) (i64.const 63)))) (local.get $d))`],
 divu:['i64',`(i64.div_u (i64.const 9223372036854775807) (i64.or (local.get $a) (i64.const 1)))`],
 divs:['i64',`(i64.div_s (i64.mul (local.get $a) (local.get $b)) (i64.or (local.get $a) (i64.const 1)))`],
 sel:['i64',`(select (local.get $a) (local.get $b) (i64.lt_u (local.get $b) (local.get $a)))`],
 sels:['i64',`(select (local.get $a) (local.get $b) (i64.gt_s (local.get $b) (local.get $a)))`],
 selt:['i64',`(select (local.tee $c (i64.add (local.get $a) (i64.const 1))) (local.tee $d (i64.add (local.get $b) (i64.const 3))) (i64.lt_u (local.get $d) (local.get $c)))`],
 maxabs:['i64',`(select (local.tee $c (i64.sub (i64.xor (local.tee $e (i64.extend_i32_s (i32.wrap_i64 (local.get $a)))) (local.tee $d (i64.shr_s (local.get $e) (i64.const 63)))) (local.get $d))) (local.tee $d (i64.sub (i64.xor (local.tee $f (i64.extend_i32_s (i32.wrap_i64 (local.get $b)))) (local.tee $d (i64.shr_s (local.get $f) (i64.const 63)))) (local.get $d))) (i64.lt_u (local.get $d) (local.get $c)))`],
 brltu:['i32',`(block $x (br_if $x (i64.lt_u (i64.div_u (i64.const 9223372036854775807) (i64.or (local.get $a) (i64.const 1))) (select (local.get $a) (local.get $b) (i64.lt_u (local.get $b) (local.get $a))))) (return (i32.const 7))) (i32.const 9)`],
 breqz:['i32',`(block $x (br_if $x (i64.eqz (local.tee $c (i64.add (i64.add (i64.mul (local.tee $d (i64.sub (local.get $a) (local.tee $e (local.get $b)))) (local.get $d)) (i64.mul (local.get $e) (local.get $e))) (i64.const 0))))) (return (i32.const 7))) (i32.const 9)`],
 brgts:['i32',`(block $x (br_if $x (i64.gt_s (local.tee $c (i64.mul (local.get $a) (local.get $b))) (i64.div_s (i64.const 9223372036854775807) (i64.or (local.get $a) (i64.const 1))))) (return (i32.const 7))) (i32.const 9)`],
 brleu1:['i32',`(block $x (br_if $x (i64.le_u (local.tee $c (i64.mul (local.get $a) (local.get $b))) (i64.const 1))) (return (i32.const 7))) (i32.const 9)`],
 brgtu7:['i32',`(block $x (br_if $x (i64.gt_u (local.get $a) (i64.const 7))) (return (i32.const 7))) (i32.const 9)`],
 sqrt:['i64',`(local.set $c (i64.shr_u (local.get $a) (i64.const 8))) (local.set $d (i64.const 1)) (loop $l (local.set $d (i64.shl (local.get $d) (i64.const 1))) (local.set $i (i64.gt_u (local.get $c) (i64.const 7))) (local.set $c (i64.shr_u (local.get $c) (i64.const 2))) (br_if $l (local.get $i))) (local.get $d)`],
 newton:['i64',`(local.set $c (i64.shr_u (local.get $a) (i64.const 20))) (local.set $d (i64.const 1048576)) (loop $l (local.set $d (i64.shr_u (i64.add (local.get $d) (i64.div_u (local.get $c) (local.get $d))) (i64.const 1))) (br_if $l (i64.gt_u (i64.mul (local.get $d) (local.get $d)) (local.get $c)))) (local.get $d)`],
 shls:['i64',`(i64.add (i64.shl (local.get $a) (i64.const 33)) (i64.add (i64.shr_s (local.get $b) (i64.const 40)) (i64.shr_u (local.get $b) (i64.const 63))))`],
 dot:['i64',`(i64.add (i64.add (i64.mul (local.tee $c (i64.sub (local.get $a) (local.tee $d (i64.shr_s (local.get $b) (i64.const 7))))) (local.get $c)) (i64.mul (local.tee $e (i64.sub (local.get $b) (local.get $d))) (local.get $e))) (i64.mul (i64.sub (local.get $a) (local.get $e)) (local.get $c)))`],
};
(async()=>{const W=await wabt();let wat='(module\n';for(const n in T)wat+=`(func (export "${n}") (param $a i64)(param $b i64)(result ${T[n][0]})(local $c i64)(local $d i64)(local $e i64)(local $f i64)(local $i i32) ${T[n][1]})\n`;wat+=')';
const b=W.parseWat('m.wat',wat).toBinary({}).buffer;fs.writeFileSync('micro.wasm',b);
const run=`function vals(){var v=[0n,1n,-1n,2n,7n,8n,-8n,255n,65536n,2147483647n,-2147483648n,4294967295n,4294967296n,-4294967296n,9223372036854775807n,-9223372036854775808n],s=1;for(var i=0;i<60;i++){s=(Math.imul(s,1103515245)+12345)>>>0;var a=BigInt(s);s=(Math.imul(s,1103515245)+12345)>>>0;v.push(BigInt.asIntN(64,((a<<32n)|BigInt(s))>>BigInt(s%64)));}return v;}
function go(e){var v=vals(),r={};for(var n in e){r[n]=[];for(var i=0;i<v.length;i++)for(var j=0;j<v.length;j++){var x;try{x=String(e[n](v[i],v[j]));}catch(q){x='trap';}r[n].push(x);}}return r;}`;
const vm=require('vm');vm.runInThisContext(run);const want=go((await WebAssembly.instantiate(b)).instance.exports);
fs.writeFileSync('micro.html','<!DOCTYPE html><meta charset="utf-8"><title>Micro</title><pre id=o></pre><script>'+run+`
var want=${JSON.stringify(want)};function say(t){o.textContent+=t+'\\n';console.log('MICRO '+t);}
WebAssembly.instantiate(Uint8Array.from(atob("${Buffer.from(b).toString('base64')}"),c=>c.charCodeAt(0))).then(function(m){var g=go(m.instance.exports),v=vals();for(var n in want){var bad=0,f='';for(var i=0;i<want[n].length;i++)if(g[n][i]!==want[n][i]){if(bad++<3)f+=' ['+v[i/v.length|0]+','+v[i%v.length]+' got '+g[n][i]+' want '+want[n][i]+']';}say(n+(bad?' WRONG '+bad+f:' right'));}say('finished');document.title='Micro finished';});</script>`);
fs.writeFileSync('micro.wat',wat);console.log(b.length);})();
