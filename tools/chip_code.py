#!/usr/bin/env python3
"""chip_code.py LIST IN.s OUT.s: puts the functions named in LIST into one section that can run from anywhere.

The calculator's on-chip memory answers the code cache five times as fast as the rest.
IN.s is what GCC makes of render.c with -ffunction-sections. The functions go to .text.chip in one piece, so calls among
them stay as they are when the piece is copied (src/chipcode_nspire.c). Calls that leave it, and calls into it from outside,
go through a word with the whole address; chip_code_fixes lists every word that holds an address inside, to be moved along."""
import re
import sys

names = {l.split()[0] for l in open(sys.argv[1]) if l.strip() and not l.startswith('#')}
lines = open(sys.argv[2]).read().split('\n')
base = lambda f: f.split('.')[0]
section = re.compile(r'\t\.section\t\.text\.([\w.]+)(?:,"ax",%progbits)?$')
shared = {m[1] for m in (re.match(r'\t\.global\t(\S+)', l) for l in lines) if m}
found = {m[1] for m in map(section.match, lines) if m}
chip = {f for f in found if base(f) in names and f not in shared}
missing = names - {base(f) for f in chip}
if missing:
    sys.exit('chip_code.py: not there, or called from other files: ' + ' '.join(sorted(missing)))

call = re.compile(r'(\t(?:bl?|bl?(?:eq|ne|cs|cc|mi|pl|vs|vc|hi|ls|ge|lt|gt|le|hs|lo))\t)([A-Za-z_][\w.]*)\s*$')
word = re.compile(r'\t\.(?:word|4byte|long)\t([A-Za-z_][\w.]*)((?:[+-]\d+)?)\s*$')
out, fixes, leave, enter = ['\t.section\t.text.chip,"ax",%progbits', '\t.align\t5', '\t.global\tchip_code_start', 'chip_code_start:', '\t.text'], 0, set(), set()
inside = False
for l in lines:
    m = section.match(l)
    if m:
        inside = m[1] in chip
        out.append('\t.section\t.text.chip,"ax",%progbits' if inside else l)
        continue
    if re.match(r'\t\.(text|data|bss|section)\b', l):
        inside = False
    m = call.match(l)
    if m and (m[2] in chip) != inside:
        (leave if inside else enter).add(m[2])
        out.append(m[1] + ('.Lleave_' if inside else '.Lenter_') + m[2])
        continue
    m = word.match(l)
    if m and m[1] in chip:
        out.append('.Lfix%d:' % fixes)
        fixes += 1
    elif re.match(r'\t\.(word|4byte|long|short|byte)\b', l) and any(t in chip for t in re.findall(r'[A-Za-z_][\w.]*', l.split('\t', 2)[2])):
        sys.exit('chip_code.py: an address this does not know how to move: ' + l)
    out.append(l)
out += ['\t.section\t.text.chip,"ax",%progbits', '\t.align\t2']
for f in sorted(leave):
    out += ['.Lleave_%s:' % f, '\tldr\tpc, [pc, #-4]', '\t.word\t' + f]
out += ['\t.align\t5', '\t.global\tchip_code_end', 'chip_code_end:', '\t.text', '\t.align\t2']
for f in sorted(enter):
    out += ['.Lenter_%s:' % f, '\tldr\tpc, [pc, #-4]', '.Lfix%d:' % fixes, '\t.word\t' + f]
    fixes += 1
out += ['\t.data', '\t.align\t2', '\t.global\tchip_code_fixes', 'chip_code_fixes:'] + ['\t.word\t.Lfix%d' % i for i in range(fixes)] + ['\t.word\t0', '']
open(sys.argv[3], 'w', newline='\n').write('\n'.join(out))
print('chip_code.py: %d functions, %d calls out, %d in, %d addresses' % (len(chip), len(leave), len(enter), fixes))
