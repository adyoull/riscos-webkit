// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
const fs=require('fs'),vm=require('vm');vm.runInThisContext(fs.readFileSync('new.js','utf8'));
vm.runInThisContext(fs.readFileSync("spec.js","utf8"));
const t=Date.now(),r=vm.runInThisContext('runNew(null)');fs.writeFileSync('newe.js',fs.readFileSync('new.js','utf8')+'\nvar NEWE='+JSON.stringify(r.got)+';\n');
vm.runInThisContext('var NEWE='+JSON.stringify(r.got));const a=vm.runInThisContext('runNew(NEWE)');console.log(r.n,r.checks,'again bad',a.bad.length,Date.now()-t,'ms');
