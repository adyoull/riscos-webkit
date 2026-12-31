# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# annotate-dfg-dump.py DUMP FUNCNAME [NTH] [BLOCK...]: Thumb-2 disassembly of one DFG compile,
# each DFG node followed by its instructions. DUMP is jsc's output with JSC_dumpDFGDisassembly=true
# (RISC OS builds print the code as "raw ADDRESS: hhhh ..." lines: Disassembler.cpp). NTH picks the
# compile (-1 = the last); BLOCKs limit it to those DFG blocks. OBJDUMP names the objdump to use.
import re,sys,subprocess,os,tempfile
OBJDUMP=__import__('os').environ.get('OBJDUMP', 'arm-riscos-gnueabihf-objdump')
path,name=sys.argv[1],sys.argv[2]; nth=int(sys.argv[3]) if len(sys.argv)>3 else -1
blocks=set(sys.argv[4:])
sections=[]; cur=None
for l in open(path,errors='replace'):
    m=re.match(r'Generated DFG JIT code for (\S+?)#',l)
    if m: cur=[] ; sections.append((m.group(1),cur)); continue
    if cur is not None: cur.append(l.rstrip('\n'))
sec=[s for s in sections if s[0]==name][nth][1]
def dis(addr, halves):
    data=b''.join(int(h,16).to_bytes(2,'little') for h in halves)
    with tempfile.NamedTemporaryFile(delete=False) as f: f.write(data); fn=f.name
    out=subprocess.run([OBJDUMP,'-D','-b','binary','-m','arm','-M','force-thumb','--adjust-vma=%#x'%addr,fn],capture_output=True,text=True).stdout
    os.unlink(fn)
    return [x for x in out.split('\n') if re.match(r'\s*[0-9a-f]+:\t',x)]
blk=None; show=not blocks; pending=[]; paddr=None
def flush():
    global pending,paddr
    if pending and show:
        for x in dis(paddr,pending): print('        '+x.strip())
    pending=[]; paddr=None
for l in sec:
    m=re.match(r'\s+Block #(\d+) \(bc#(\d+)\)',l)
    if m:
        flush(); blk=m.group(1); show=(not blocks) or blk in blocks
        if show: print(l.strip())
        continue
    m=re.match(r'\s+raw (0x[0-9a-f]+):((?: [0-9a-f]{4})+)',l)
    if m:
        a=int(m.group(1),16); h=m.group(2).split()
        if paddr is None: paddr=a
        if paddr+2*len(pending)!=a: flush(); paddr=a
        pending+=h; continue
    m=re.match(r'\s+(D@\d+:<[^>]*>\s+\w+\(.{0,110})',l)
    if m:
        flush()
        if show: print('   '+m.group(1))
flush()
