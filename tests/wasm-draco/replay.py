import re,subprocess
s=open('d.wat').read()
i=s.index(' (func $431 '); j=s.index('\n )\n',i)+4; f=s[i:j]
imp=' (import "a" "pre" (func $pre (param i32 i32 i32 i32 i32 i32 i32)))\n (import "a" "post" (func $post (param i32)))\n'
k=s.index(' (import ')
stub=''' (func $431 (param $0 i32) (param $1 i32) (param $2 i32) (param $3 i32) (param $4 i32) (param $5 i32) (result i32) (local $r i32)
 (call $pre (local.get $0)(local.get $1)(local.get $2)(local.get $3)(local.get $4)(local.get $5)(global.get $global$0))
 (local.set $r (call $431r (local.get $0)(local.get $1)(local.get $2)(local.get $3)(local.get $4)(local.get $5)))
 (call $post (local.get $r)) (local.get $r))
'''
open('hook.wat','w').write(s[:k]+imp+s[k:i]+stub+f.replace('$431 ','$431r ',1)+s[j:])
exp=''' (export "run" (func $431))
 (func $setg (export "setg") (param $0 i32) (global.set $global$0 (local.get $0)))
'''
def variant(body,name):
    open(name+'.wat','w').write(s[:i]+exp+body+s[j:])
    r=subprocess.run(['node_modules/.bin/wasm-as','--enable-bulk-memory','--enable-sign-ext','--enable-nontrapping-float-to-int','--enable-mutable-globals',name+'.wat','-o',name+'.wasm'],capture_output=True,text=True)
    if r.returncode: print(name,r.stderr[:500])
variant(f,'v_plain')
# probes: every (local.tee $N / (local.set $N in it, value kept at 100000+8*n (memory low enough: 256 pages)
P=0x700000; n=0; types={}
for m in re.finditer(r'\((?:param|local) \$(\d+) (i\d\d)\)',f): types[m[1]]=m[2]
def match(t,a):
    d=0
    for p in range(a,len(t)):
        if t[p]=='(':d+=1
        elif t[p]==')':
            d-=1
            if d==0:return p+1
out=f; pos=[]; 
starts=[m.start() for m in re.finditer(r'\(local\.(tee|set) \$\d+',f)]
for a in reversed(starts):
    e=match(out,a); t=out[a:e]; m=re.match(r'\(local\.(tee|set) \$(\d+)',t); ty=types[m[2]]; idx=starts.index(a); ad=P+idx*8
    st='(%s.store (i32.const %d) '%(ty,ad)
    new=(t+' '+st+'(local.get $%s))'%m[2]) if m[1]=='set' else '(block (result %s) %s%s) (local.get $%s))'%(ty,st,t,m[2])
    out=out[:a]+new+out[e:]
import json
lines=[]
for a in starts: lines.append([re.match(r'\(local\.(\w+) \$(\d+)',f[a:]).group(0)[1:],f[:a].count('\n')+1,types[re.match(r'\(local\.\w+ \$(\d+)',f[a:])[1]]])
json.dump(lines,open('probes.json','w')); variant(out,'v_all')
subprocess.run(['node_modules/.bin/wasm-as','--enable-bulk-memory','--enable-sign-ext','--enable-nontrapping-float-to-int','--enable-mutable-globals','hook.wat','-o','hook.wasm'])
print(len(starts))
# trimmed module: only what run needs; and one variant for each probe
import os
def trim(name):
    r=subprocess.run(['node_modules/.bin/wasm-opt','--enable-bulk-memory','--enable-sign-ext','--enable-nontrapping-float-to-int','--enable-mutable-globals',name+'.wasm','--remove-unused-module-elements','-o',name+'.wasm'],capture_output=True,text=True)
    if r.returncode: print(r.stderr[:300])
b=re.sub(r'\n \(export [^\n]*(func|table)[^\n]*','',s); b=re.sub(r'\n \(elem [^\n]*','',b)
i2=b.index(' (func $431 '); j2=b.index('\n )\n',i2)+4
def variant2(body,name):
    open(name+'.wat','w').write(b[:i2]+exp+body+b[j2:])
    r=subprocess.run(['node_modules/.bin/wasm-as','--enable-bulk-memory','--enable-sign-ext','--enable-nontrapping-float-to-int','--enable-mutable-globals',name+'.wat','-o',name+'.wasm'],capture_output=True,text=True)
    if r.returncode: print(name,r.stderr[:500])
    trim(name)
variant2(f,'p_plain')
for idx,a in enumerate(starts):
    e=match(f,a); t=f[a:e]; m=re.match(r'\(local\.(tee|set) \$(\d+)',t); ty=types[m[2]]; ad=P+idx*8
    st='(%s.store (i32.const %d) '%(ty,ad)
    new=(t+' '+st+'(local.get $%s))'%m[2]) if m[1]=='set' else '(block (result %s) %s%s) (local.get $%s))'%(ty,st,t,m[2])
    variant2(f[:a]+new+f[e:],'p_%03d'%idx)
