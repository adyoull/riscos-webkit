// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
const fs=require('fs');require('wabt')().then(w=>{const m=w.parseWat('t.wat',fs.readFileSync('t.wat','utf8'),{threads:true});
const b=Buffer.from(m.toBinary({}).buffer).toString('base64');
const js=fs.readFileSync('t.js','utf8').replace('@W@',b);
fs.writeFileSync('threads.html','<!DOCTYPE html><meta charset=utf-8><title>Threads</title><style>body{margin:14px;font:18px sans-serif}pre{font-size:17px;line-height:1.35}</style><h2>WebAssembly threads</h2><pre id=o></pre><script>\n'+js+'</script>');fs.writeFileSync('n.js',js)})
