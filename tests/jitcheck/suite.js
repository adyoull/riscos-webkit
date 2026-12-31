// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// Strada JIT self-check: each function's answers when cold (interpreted) against hot (compiled)
function ser(v, d) {
  d = d || 0;
  if (typeof v === "number") return Object.is(v, -0) ? "-0" : String(v);
  if (typeof v === "string") return JSON.stringify(v);
  if (typeof v === "bigint") return v + "n";
  if (typeof v === "symbol") return "sym";
  if (typeof v === "function") return "fn";
  if (v === null || typeof v !== "object") return String(v);
  if (d > 3) return "...";
  if (ArrayBuffer.isView(v) && !(v instanceof DataView)) return v.constructor.name + "[" + Array.from(v, x => ser(x, d + 1)) + "]";
  if (Array.isArray(v)) { var a = []; for (var i = 0; i < v.length && i < 200; i++) a.push(i in v ? ser(v[i], d + 1) : "hole"); return "[" + a + "]" + v.length; }
  if (v instanceof Map) return "Map" + ser(Array.from(v), d + 1);
  if (v instanceof Set) return "Set" + ser(Array.from(v), d + 1);
  if (v instanceof Error) return v.name;
  return "{" + Object.keys(v).map(k => k + ":" + ser(v[k], d + 1)) + "}";
}
var NUM = [0, -0, 1, -1, 2, 3, 7, 10, 255, 256, 65535, 65536, 0x3fffffff, 0x40000000, 2147483647, -2147483648, 2147483648, 4294967295, 4294967296, 0.5, -0.5, 1.5, 2.5, -1.5, 1e10, -1e10, 1e300, NaN, Infinity, -Infinity, 5e-324, 9007199254740993, 123456.789];
var INT = [0, 1, -1, 2, 5, -7, 13, 31, 32, 33, 100, -100, 65535, 0x3fffffff, 2147483647, -2147483648];
var STR = ["", "a", "ab", "abc", "abcd", "abcde", "abcdef", "abcdefg", "abcdefgh", "abcdefghi", "hello world", "hello worle", "\u2019", "ab\u2019cd", "ab\u2019ce", "\u00e9t\u00e9", "0", "1", "10", "-1", "length", "toString", "0123456789abcdef0123456789abcdef"];
function pairs(a, b) { var r = []; for (var i = 0; i < a.length; i++) for (var j = 0; j < b.length; j++) r.push([a[i], b[j]]); return r; }
function ones(a) { return a.map(x => [x]); }
var MIX = [1, -5, 1.5, "a", "7", null, undefined, true, false, {}, [], [3], -0, NaN, 2147483647];
var T = [];
function t(name, args, body, inputs, pre) { T.push({ name, args, body, inputs, pre: pre || "" }); }
["+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", ">>>", "<", "<=", ">", ">=", "==", "===", "!=", "**"].forEach(o => {
  t("num " + o, "a,b", "return a " + o + " b;", pairs(NUM, NUM));
  t("int " + o, "a,b", "return ((a|0) " + o + " (b|0));", pairs(INT, INT));
  t("int|0 " + o, "a,b", "return ((a|0) " + o + " (b|0))|0;", pairs(INT, INT));
  t("mix " + o, "a,b", "return a " + o + " b;", pairs(MIX, MIX));
});
["abs", "floor", "ceil", "round", "trunc", "sqrt", "fround", "clz32", "sign", "sin", "exp", "log", "cbrt"].forEach(f => t("Math." + f, "a", "return Math." + f + "(a);", ones(NUM.concat(["3", null]))));
["min", "max", "pow", "imul", "atan2", "hypot"].forEach(f => t("Math." + f, "a,b", "return Math." + f + "(a,b);", pairs(NUM, NUM)));
t("neg inc dec", "a", "var b=a; b++; var c=a; c--; return [-a,~a,b,c,+a,!a,typeof a];", ones(NUM.concat(MIX)));
t("floor|0", "a", "return [Math.floor(a)|0, a>>>0, Math.round(a)|0, Math.ceil(a/3)];", ones(NUM));
t("mod const", "a", "a=a|0; return [a%8, a%10, a%7, (a/8)|0, (a/3)|0, a%-3];", ones(INT));
t("int loop", "n", "var s=0; n=n&1023; for (var i=0;i<n;i++) s=(s*31+i*i)|0; return s;", ones(INT));
t("dbl loop", "n", "var s=0.5; n=n&255; for (var i=0;i<n;i++) s=s*1.0001+i/3; return s;", ones(INT));
t("many doubles", "a", "var b=a+.1,c=a+.2,d=a+.3,e=a+.4,f=a+.5,g=a+.6,h=a+.7,i=a+.8,j=a+.9,k=a+1.1,l=a+1.2,m=a+1.3,n=a+1.4,o=a+1.5; var x=Math.sin(b); return b*c+d*e-f*g+h*i-j*k+l*m-n*o+x+b+c+d+e+f+g+h+i+j+k+l+m+n+o;", ones(NUM));
// strings
t("str ==", "a,b", "return [a===b, a==b, a!==b, a<b, a>=b];", pairs(STR, STR.map(s => (s + "x").slice(0, s.length))));
t("str sub ==", "a,b", "return a.substring(1) === b.substring(1) ? 1 : a.slice(1,4) === 'bcd' ? 2 : 0;", pairs(STR, STR));
t("str const ==", "a", "return [a.substring(0,4)==='abcd', a.slice(0,5)==='abcde', a.slice(0,7)==='abcdefg', a.slice(1,9)==='bcdefghi', a==='hello world', a==='hello worle', a==='ab\\u2019cd'];", ones(STR));
t("str methods", "a,b", "return [a.indexOf(b), a.startsWith(b), a.endsWith(b), a.includes(b), a.lastIndexOf(b)];", pairs(STR, STR));
t("str index", "a,i", "return [a.charCodeAt(i), a.charAt(i), a[i], a.at(i), a.codePointAt(i), a.length];", pairs(STR, [0, 1, 2, 5, -1, 100]));
t("str slice", "a,i", "return [a.slice(i), a.substring(i), a.substr(i,2), a.slice(-2,i), a.substring(3,i), a.substr(-3,i)];", pairs(STR, [0, 1, 2, 5, -1, 100]));
t("str concat", "a,b", "var c=a+b; var d=a+'-'+b+1; return [c, c.length, d, `${a}|${b}`, (a+b)[0], (a+b)===(a+b)];", pairs(STR, STR));
t("str case", "a", "return [a.toUpperCase(), a.toLowerCase(), a.trim(), a.split(''), a.repeat(2), a.padStart(12,'z')];", ones(STR));
t("str num", "a", "return [parseInt(a), parseFloat(a), +a, a*2, Number(a), String(+a)];", ones(STR.concat(["12px", "0x1f", " 42 ", "1e3"])));
t("switch str", "a", "switch(a){case 'abc':return 1;case 'abcd':return 2;case 'hello world':return 3;case '\\u2019':return 4;case '10':return 5;case '':return 6;default:return 0;}", ones(STR));
t("switch int", "a", "switch(a){case 0:return 'z';case 1:return 'o';case 2:case 3:return 't';case 7:return 's';case -1:return 'm';default:return 'd';}", ones(INT.concat(MIX)));
t("switch chr", "a", "switch(a[0]){case 'a':return 1;case 'h':return 2;case '0':return 3;case '\\u2019':return 4;default:return 0;}", ones(STR));
t("num2str", "a", "return [a+'', String(a), a.toString(16), (a|0).toString(), a.toFixed ? a.toFixed(2):0];", ones(NUM));
// arrays
t("arr sum", "a", "var s=0; for(var i=0;i<a.length;i++) s+=a[i]; return s;", [[[1, 2, 3]], [[1.5, 2.5]], [["a", 1]], [[1, , 3]], [[]], [[2147483647, 1]], [[{}, 1]]]);
t("arr oob", "a,i", "return [a[i], a[i+1], i in a, a.at(i)];", pairs([[1, 2, 3], [1.5, , 2], ["x"], []], [0, 1, 2, 3, -1, 100]));
t("arr push", "x", "var a=[]; for(var i=0;i<20;i++) a.push(i&1?x:i); var p=a.pop(); a.length=5; a[7]=x; return [a,p,a.length];", ones(MIX));
t("arr push3", "x,y", "var a=[1]; a.push(x,y,2); return a;", pairs(MIX, MIX));
t("arr shift", "x", "var a=[x,1,2.5,'s']; var s=a.shift(); a.unshift(9,x); a.splice(1,1); a.reverse(); return [a,s];", ones(MIX));
t("arr find", "x", "var a=[1,-5,1.5,'a','7',null,undefined,true,NaN,'abcdefg']; return [a.indexOf(x),a.includes(x),a.lastIndexOf(x)];", ones(MIX.concat(STR)));
t("arr find str", "x", "var a=['ab','abcde','abcdefg','hello worle','hello world','abcdefgh']; return [a.indexOf(x),a.includes(x),a.indexOf(x+''),a.includes(('_'+x).slice(1))];", ones(STR));
t("arr find num", "x", "return [[1,2,3,-5].indexOf(x),[1.5,2.5,NaN,-0].indexOf(x),[1.5,2.5,NaN,-0].includes(x),[1,2,7].includes(x)];", ones(MIX.concat(NUM)));
t("arr sort", "x", "var a=[3,x,1,undefined,10,2]; a.sort(function(p,q){return p-q}); var b=['b',x,'a',,undefined].sort(); return [a,b];", ones([5, 0, -1, 1.5, 100]));
t("arr hof", "x", "return [1,2,x,4].map(function(v){return v*2}).filter(function(v){return v>2}).reduce(function(p,c){return p+c},0);", ones(NUM));
t("spread", "x", "var a=[1,x,3]; var b=[...a,...'hi',...new Set([x,x,2])]; function f(...r){return r.length+':'+r[1]} return [b,f(...a),Math.max(...a)];", ones(MIX));
t("varargs", "n", "var a=[]; n=n&15; for(var i=0;i<n;i++)a.push(i*1.5); function f(){return arguments.length+arguments[0]} function g(x,y,z){return [x,y,z]} return [f.apply(null,a),g.apply(null,a),Reflect.apply(g,null,a)];", ones(INT));
t("arguments", "a,b", "function f(x,y){x=5;arguments[1]=9;return [arguments[0],y,arguments.length,arguments[2]]} return [f(a,b),f(a),f(a,b,3)];", pairs(MIX.slice(0, 6), MIX.slice(0, 6)));
t("destruct", "a,b", "var [x,y=4,...z]=[a,undefined,b,1]; var {p,q:{r}={r:b},...s}={p:a,m:1,n:b}; return [x,y,z,p,r,s];", pairs(MIX.slice(0, 5), MIX.slice(0, 5)));
["Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array", "Uint16Array", "Int32Array", "Uint32Array", "Float32Array", "Float64Array"].forEach(c => {
  t(c, "x", "var a=new " + c + "(9); for(var i=0;i<9;i++) a[i]=i&1?x:i; a[9]=1; var s=0; for(i=0;i<9;i++) s+=a[i]; return [a,s,a[9],a[-1],a.length,a.byteOffset,a.subarray(2,4)];", ones(NUM));
  t(c + " sub", "x", "var b=new ArrayBuffer(64); var a=new " + c + "(b,8,3); a[0]=x;a[2]=x+1; return [a[0],a[1],a[2],new Uint8Array(b).join()];", ones(NUM));
});
t("DataView", "x", "var d=new DataView(new ArrayBuffer(24)); d.setInt32(1,x);d.setFloat64(5,x,true);d.setUint16(13,x);d.setInt8(15,x);d.setFloat32(17,x); return [d.getInt32(1),d.getUint32(1,true),d.getFloat64(5,true),d.getUint16(13),d.getInt16(13,true),d.getInt8(15),d.getUint8(15),d.getFloat32(17)];", ones(NUM));
// objects and caches
t("obj shapes", "x,k", "var os=[{a:x},{b:1,a:x},{c:1,b:2,a:x},{d:1,a:x},{e:1,a:x},{f:1,a:x},{g:1,a:x},{h:1,a:x},{i:1,a:x},{j:1,a:x}]; var r=[]; for(var i=0;i<os.length;i++){var o=os[i]; r.push(o.a,o.zz); o.a=i; o.n=x; r.push(o.a,o.n,'a' in o,'q' in o);} return r;", pairs(MIX.slice(0, 5), [0]));
t("get_by_val", "o,k", "return [o[k], k in o, Object.prototype.hasOwnProperty.call(o,k)];", pairs([{ a: 1, 5: 2, ab: 3 }, [1, 2.5, "x"], [1.5, 2.5], new Float64Array(3), new Uint8Array([9, 8])], ["a", "ab", 0, 1, 2, 5, "0", "1", "length", -1, 1.5]));
t("put_by_val", "v,k", "var os=[[1,2,3],[1.5,2.5],['s'],{},new Int8Array(4),new Float32Array(4),new Uint32Array(4),new Uint8ClampedArray(4),[,1]]; for(var i=0;i<os.length;i++) os[i][k]=v; return os;", pairs(MIX.concat([300, -300, 3e9]), [0, 1, 3, "x", "1"]));
t("put_by_val setter", "v,k", "var got=[]; var os=[{set a(z){got.push(z)}},{set a(z){got.push(1,z)},b:2},{a:0},Object.create({set a(z){got.push(2,z)}})]; for(var i=0;i<4;i++) os[i][k]=v; return [got,os[2]];", pairs(MIX, ["a", "b"]));
t("getters", "v", "var os=[{get a(){return v}},{b:1,get a(){return this.b}},{a:v},Object.create({get a(){return 'p'}}),new (class{get a(){return v+'c'}})]; var r=[]; for(var i=0;i<5;i++){r.push(os[i].a); r.push(os[i]['a']);} return r;", ones(MIX.slice(0, 9)));
t("proto miss", "v", "function A(){this.x=v} A.prototype.m=function(){return this.x}; class B extends A{m(){return [super.m(),2]}} var o=new A,b=new B; return [o.m(),b.m(),o instanceof A,o instanceof B,b instanceof A,v instanceof Object,o.constructor===A];", ones(MIX));
t("transition", "v", "var o={}; for(var i=0;i<12;i++) o['k'+i]=i&1?v:i; delete o.k3; o.k3=1; return [o,Object.keys(o).length,JSON.stringify(o)];", ones(MIX.slice(0, 9)));
t("for in", "v", "var o={a:1,b:v,2:3},p={},r=''; for(var k in o){p[k]=o[k]; r+=k; if(o.hasOwnProperty(k)) r+='.';} for(k in [5,,6]) r+=k; return [p,r];", ones(MIX.slice(0, 9)));
t("delete", "v", "var o={a:v,b:2,c:3}; var d=[delete o.b, delete o.zz, 'b' in o]; var n='a'; d.push(delete o[n]); return [d,o];", ones(MIX.slice(0, 6)));
t("private", "v", "class P{#x=v;static #c=0;get(){return this.#x}set(z){this.#x=z;P.#c++;return P.#c}has(o){return #x in o}#m(){return 7}call(){return this.#m()}} var p=new P; return [p.get(),p.set(3),p.get(),p.has(p),p.has({}),p.call()];", ones(MIX.slice(0, 9)));
t("map set", "v", "var m=new Map([[1,v],['a',2],[v,3]]); m.set(1.5,v); m.delete('a'); var s=new Set([v,v,1]); var r=[]; for(var [k,x] of m) r.push(k,x); for(var y of s) r.push(y); m.forEach(function(x,k){r.push(k)}); return [r,m.get(v),m.get(1),m.has('a'),m.size,s.has(v),s.size,[...m.keys()],[...m.values()],[...s.entries()]];", ones(MIX.concat(NUM)));
t("weakmap", "v", "var k={},w=new WeakMap([[k,v]]),s=new WeakSet([k]); return [w.get(k),w.has({}),s.has(k),w.delete(k),w.get(k)];", ones(MIX.slice(0, 9)));
t("closure", "v", "var n=0; function f(){n++; return function(){n+=v; return n}} var g=f(); g(); return [g(),n];", ones(NUM));
t("try", "v", "var r=[]; for(var i=0;i<3;i++){try{ if(i==1) throw v; if(i==2) null.x; r.push(i);}catch(e){r.push(e)}finally{r.push('f')}} return r;", ones(MIX.slice(0, 9)));
t("generator", "v", "function* g(){var x=yield 1; yield x; yield* [v,2]} var i=g(); return [i.next(),i.next(v),i.next(),[...i]];", ones(MIX.slice(0, 9)));
t("bigint", "a,b", "a=BigInt(a);b=BigInt(b); return [a+b,a*b,a-b,b?a/b:0n,b?a%b:0n,a<b,a==b,a&b,a|b,a^b,-a,BigInt.asIntN(32,a*b),BigInt.asUintN(64,a)];", pairs(INT, INT));
t("optional", "v", "var o={a:{b:v}}; return [o?.a?.b,o.z?.b,v??'n',v||'o',v&&'x',o.a?.c?.()];", ones(MIX));
t("isnan etc", "v", "return [isNaN(v),isFinite(v),Number.isInteger(v),Number.isSafeInteger(v),Array.isArray(v),Object.is(v,-0),Object.is(v,NaN),!!v,v?1:2,v==null,typeof v];", ones(MIX.concat(NUM)));
t("json", "v", "return [JSON.stringify({a:[v,1,'x'],b:{c:v}}),JSON.parse('{\"a\":[1,2.5,\"x\"],\"b\":null}')];", ones([1, 1.5, "a", null, true, -0]));
t("date", "v", "var d=new Date(v*86400000); return [d.getTime(),d.getUTCDay(),d.getUTCFullYear(),d.getUTCMonth()];", ones([0, 1, 365, -1, 20000, 1.5]));
t("recursion", "n", "function f(n){return n<2?n:f(n-1)+f(n-2)} return f(n&15);", ones(INT));
t("bound", "v", "var f=function(a,b){return [this.q,a,b]}.bind({q:v},1); return [f(v),f.length,new (function(x){this.x=x}).bind(null,v)()];".replace("new (function(x){this.x=x}).bind(null,v)()", "0"), ones(MIX.slice(0, 9)));
t("symbol", "v", "var s=Symbol('q'),o={[s]:v,a:1}; o[Symbol.toPrimitive]=function(){return 5}; return [o[s],s in o,o+1,s.description];", ones(MIX.slice(0, 9)));
t("regexp", "a", "return [/b(c)?d*/.exec(a),a.replace(/[a-c]/g,'<$&>'),a.split(/l+/),/^h.*d$/.test(a),a.match(/o/g),a.replace(/(l)(o)/,function(m,x,y){return y+x}),a.search(/w/)];", ones(STR));
t("inline depth", "x", "function a(x){return b(x+1)*2} function b(x){return c(x)-1} function c(x){return x>5?x*1.5:x|0} return a(x);", ones(NUM));
t("osr", "x", "var o={v:x},s=0; for(var i=0;i<300;i++){ if(i==200) o={w:1,v:x}; if(i==250) o={v:'7'}; s=s+o.v*1;} return s;", ones([1, 1.5, "2", -1, 2147483647]));
t("poly add", "a,b", "function add(p,q){return p+q} return [add(a,b),add(1,2),add('x',a),add(1.5,b)];", pairs(MIX, MIX));
t("uint32", "a", "var u=a>>>0; return [u+1,u/2,u%10,u>5,-u,u*u,u>>>1,u|0,u===4294967295];", ones(NUM));
t("negzero", "a,b", "return [a*b,0*a,-a*b,a%b,Math.round(-a/3),a/b];", pairs([0, -0, 1, -1, 5, -5], [0, -0, 1, -1, 5, -5]));

function runTests(hot) {
  var bad = [], n = 0, checks = 0;
  for (const x of T) {
    n++;
    var mk = () => new Function(x.args, x.body);
    var call = f => x.inputs.map(i => { try { return ser(f.apply(null, x.clone ? i : i.map(copy))); } catch (e) { return "throws " + (e && e.name); } });
    var cold = [];
    for (var i = 0; i < x.inputs.length; i++) { var f0 = mk(); var a = x.inputs[i].map(copy); try { cold.push(ser(f0.apply(null, a))); } catch (e) { cold.push("throws " + (e && e.name)); } }
    var f = mk(), rounds = Math.max(3, Math.ceil(hot / x.inputs.length)), wrong = null;
    for (var r = 0; r < rounds && !wrong; r++) {
      if (r % 16 && r != rounds - 1) { for (var q = 0; q < x.inputs.length; q++) { try { f.apply(null, x.inputs[q].map(copy)); } catch (e) { } } continue; }
      var h = call(f);
      for (var i = 0; i < h.length; i++) { checks++; if (h[i] !== cold[i]) { wrong = x.name + "(" + x.inputs[i].map(v => ser(v)).join(",") + ") round " + r + ": cold " + cold[i].slice(0, 90) + " hot " + h[i].slice(0, 90); break; } }
    }
    // again with one kind of input at a time (so the DFG speculates)
    if (!wrong) for (var s = 0; s < x.inputs.length && !wrong; s += Math.max(1, x.inputs.length >> 3)) {
      var g = mk(); for (var r = 0; r < hot >> 2; r++) { try { g.apply(null, x.inputs[s].map(copy)); } catch (e) { } }
      var h = call(g);
      for (var i = 0; i < h.length; i++) { checks++; if (h[i] !== cold[i]) { wrong = x.name + "(" + x.inputs[i].map(v => ser(v)).join(",") + ") after " + x.inputs[s].map(v => ser(v)).join(",") + ": cold " + cold[i].slice(0, 90) + " hot " + h[i].slice(0, 90); break; } }
    }
    if (wrong) bad.push(wrong);
  }
  return { bad, n, checks };
}
function copy(v) { return Array.isArray(v) ? v.slice() : ArrayBuffer.isView(v) ? v.slice() : (v && typeof v === "object") ? Object.assign({}, v) : v; }

// RegExps: the same Latin-1 text held as 8-bit and as 16-bit must give the same answer
function runRegExps(count, seed) {
  function rnd(n) { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return (seed >> 8) % n; }
  var bad = [], hits = 0;
  function atom() { var k = rnd(10); if (k < 7) return "abch"[rnd(4)]; if (k == 7) return "."; if (k == 8) return "[ab]"; return "(?:ab|ha)"; }
  for (var i = 0; i < count; i++) {
    var p = "", L = 2 + rnd(9); for (var j = 0; j < L; j++) { p += atom(); if (!rnd(12)) p += "+"; }
    var s = ""; for (j = 0; j < 40; j++) s += "abch"[rnd(4)];
    if (rnd(2)) { var lit = p.replace(/\(\?:ab\|ha\)/g, "ab").replace(/\[ab\]/g, "b").replace(/\./g, "c").replace(/\+/g, ""); s = s.slice(0, 11) + lit + s.slice(11); }
    var fl = rnd(3) ? "" : "i", w = (s + "\u2019");
    var a = new RegExp(p, fl).exec(s), b = new RegExp(p, fl).exec(w);
    if (a) hits++;
    // '.' never needs the quote here: a match that doesn't use the last character must agree
    if ((a ? a.index + a[0] : "none") !== (b ? b.index + b[0] : "none") && !(b && b[0].indexOf("\u2019") >= 0)) bad.push("/" + p + "/" + fl + " on " + s + ": 8-bit " + (a ? a.index : "none") + " 16-bit " + (b ? b.index : "none"));
  }
  return { bad, count, hits };
}
