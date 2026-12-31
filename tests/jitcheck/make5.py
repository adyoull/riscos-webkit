# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
s=open('suite.js').read()+open('wasm.js').read()+open('wexp.js').read()+open('/tmp/tc/tail.js').read()+open('/tmp/n5/newe.js').read()
page='''<!doctype html><meta charset=utf-8><title>JIT check</title><body style="font:20px sans-serif;background:#fff;color:#000"><h2 id=h>Running...</h2><pre id=o style="font:15px monospace;white-space:pre-wrap"></pre>
<script id=s>'''+s+'''</script><script>
var o=document.getElementById("o"),h=document.getElementById("h"),fails=0;
function say(x){o.textContent+=x+"\\n";console.log("JITCHECK "+x)}
function show(w,r){fails+=r.bad.length; say(w+": "+(r.n?r.n+" functions, "+r.checks+" answers":r.count+" patterns, "+r.hits+" matching")+", "+r.bad.length+" wrong"); r.bad.slice(0,14).forEach(function(b){say("  "+b)})}
say("/abab/ in 16-bit text: "+/abab/.test("xxabab\\u2019")+", /there/: "+/there/.test("is there\\u2019")+", /hehe/: "+/hehe/.test("hehe \\u2019"));
setTimeout(function(){var t0=Date.now(); show("RegExp",runRegExps(6000,7)); show("WebAssembly",runWasm(WEXP)); show("Tail calls",runTail(TCE)); show("Shapes, maps, u regexps",runNew(NEWE)); setTimeout(function(){
 show("Page",runTests(1200)); say("page: "+(Date.now()-t0)+" ms");
 var src=document.getElementById("s").textContent+"\\nonmessage=function(){try{var a=runTests(1200),b=runWasm(WEXP),c=runTail(TCE),d=runNew(NEWE);a.bad=a.bad.concat(b.bad,c.bad,d.bad);a.checks+=d.checks;a.n+=d.n;a.checks+=c.checks;a.n+=c.n;a.n+=b.n;a.checks+=b.checks;postMessage(a)}catch(e){postMessage({bad:['worker threw '+e],n:0,checks:0,count:0})}}";
 var u=URL.createObjectURL(new Blob([src])),left=3;
 for(let i=0;i<3;i++){var w=new Worker(u); w.onmessage=function(e){show("Worker "+i,e.data); if(!--left){h.textContent=fails?"DONE: "+fails+" WRONG":"DONE: all right"; say("done, "+(Date.now()-t0)+" ms, wrong "+fails)}}; w.onerror=function(e){say("worker "+i+" error "+e.message)}; w.postMessage(1)}
},50)},300);
</script>'''
open('jitcheck5.html','w').write(page)
