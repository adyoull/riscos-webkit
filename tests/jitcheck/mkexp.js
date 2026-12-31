// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
const fs=require('fs'),vm=require('vm');
vm.runInThisContext(fs.readFileSync('suite.js','utf8')+fs.readFileSync('wasm.js','utf8'));
vm.runInThisContext(`var x=new WebAssembly.Instance(new WebAssembly.Module(wmodule())).exports; var E=WOPS.map((o,i)=>wrun(x["f"+i],o).h)`);
fs.writeFileSync('wexp.js','var WEXP='+JSON.stringify(E)+';');
const old=JSON.parse(fs.readFileSync('wexp-v2.js','utf8').replace(/^.*?=/,'').replace(/;\s*$/,''));
console.log(E.length,'old same:',old.every((v,i)=>v===E[i]));
vm.runInThisContext('var WEXP='+JSON.stringify(E)); console.log(vm.runInThisContext('JSON.stringify(runWasm(WEXP))').slice(0,300));
