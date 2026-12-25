arm = [
 "ldr r1, [r0, #2]", "ldr r1, [r0, #-4]", "ldr r1, [r0, #6]!", "ldr r1, [r0], #10",
 "ldr r1, [r0, r2]", "ldr r1, [r0, r2, lsl #1]", "ldr r1, [r0, -r2, lsr #1]!",
 "ldr r1, [r0], -r2", "str r1, [r0, #2]", "str r1, [r0], #-6", "str r0, [r0, #2]",
 "strh r1, [r0, #2]", "ldrh r1, [r0, #4]", "ldrsh r1, [r0, #2]", "ldrsh r1, [r0, r2]!",
 "strh r1, [r0], r2", "ldrh r1, [r0, #-2]!", "ldrt r1, [r0], #2", "ldrsh r3, [r0, #-8]",
 "ldr r9, [r8, #2]", "str r9, [r8, r2, asr #1]", "ldrne r1, [r0, #2]", "ldrhteq r1, [r0], #2",
]
thumb = [
 "ldr.w r1, [r0, #2]", "ldr r1, [r0, #-4]", "ldr r1, [r0, #6]!", "ldr r1, [r0], #-10",
 "ldr.w r1, [r0, r2]", "ldr.w r1, [r0, r2, lsl #1]", "ldrh.w r1, [r0, #4]",
 "ldrsh.w r1, [r0, #2]", "ldrsh r1, [r0, #-2]!", "strh.w r1, [r0, #2]", "str.w r1, [r0], #6",
 "str r1, [r0, #-2]!", "ldr.n r1, [r0, r2]", "ldr.n r1, [r0, #4]", "str.n r1, [r0, #8]",
 "strh.n r1, [r0, #2]", "ldrh.n r1, [r0, #6]", "ldrsh.n r1, [r0, r2]", "strh.n r1, [r0, r2]",
 "ldr r9, [r8, #2]", "str.w r9, [r8, r2, lsl #3]", "ldrt r1, [r0, #2]", "ldrht r1, [r0, #4]",
 "ldr.w r1, [r0, #4094]", "str.n r1, [r0, r4]",
]
out = ['\t.syntax unified', '\t.text']
names = []
def emit(mode, i, ins):
    n = f"t_{mode}_{i}"; names.append((n, mode, ins))
    out.append(f"\t.{ 'arm' if mode=='a' else 'thumb'}")
    out.append("\t.align 2")
    out.append(f"\t.global {n}\n\t.type {n}, %function")
    if mode=='t': out.append(f"\t.thumb_func")
    out.append(f"{n}:")
    out.append("\tpush {r4-r11, lr}")
    out.append("\tpush {r0}")
    out.append("\tldr r1, [r0, #52]\n\tmsr APSR_nzcvq, r1")
    out.append("\tldm r0, {r0-r12}")
    out.append(f"\t.global {n}_i")
    out.append(f"{n}_i:")
    out.append(f"\t{ins}")
    out.append("\tpush {r0-r12}")
    out.append("\tldr r0, [sp, #52]")
    out.append("\tmov r1, #0")
    out.append(f"1:\tldr r2, [sp, r1]\n\tstr r2, [r0, r1]\n\tadd r1, r1, #4\n\tcmp r1, #52\n\tbne 1b")
    out.append("\tadd sp, sp, #56")
    out.append("\tpop {r4-r11, pc}")
    out.append("\t.ltorg")
for i,x in enumerate(arm):
    if 'ne' in x.split()[0] or 'eq' in x.split()[0]:
        pass
    emit('a', i, x)
for i,x in enumerate(thumb):
    ins = x
    emit('t', i, ins)
open('tests.S','w').write('\n'.join(out)+'\n')
with open('tests.h','w') as f:
    for n,m,ins in names: f.write(f"extern void {n}(unsigned *); extern char {n}_i[];\n")
    f.write("static struct { void (*f)(unsigned*); char *i; int thumb; const char *name; } T[] = {\n")
    for n,m,ins in names: f.write(f'  {{ {n}, {n}_i, {1 if m=="t" else 0}, "{ins}" }},\n')
    f.write("};\n")
