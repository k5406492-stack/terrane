#!/bin/bash
# Count the ARM instructions each stage of pc/bench.c runs, using QEMU's ARM926 emulation.
# QEMU logs each translated block's code ("IN:" + OBJD-T hex, 4 bytes an instruction) and
# each block it runs ("Trace ... [flags/pc/...]"); awk adds up instructions per run.
cd "$(dirname "$0")/.."
count() {
  qemu-arm -cpu arm926 -d in_asm,exec,nochain -D /dev/stdout ./build/bench "$@" 2>/dev/null | awk '
    /^IN:/ { inblk = 1; pc = ""; n = 0; next }
    inblk && /^0x[0-9a-f]+:/ { pc = substr($1, 3, length($1) - 3); sub(/^0+/, "", pc); next }
    inblk && /^OBJD-T:/ { n += length($2) / 8; next }
    inblk && (/^$/ || /^----/) { if (pc != "") size[pc] = n; inblk = 0; next }
    /^Trace/ { split($4, f, "/"); p = f[2]; sub(/^0+/, "", p); total += size[p]; next }
    END { printf "%d\n", total }'
}
for stage in "start" "gen" "frames 1 8" "frames 2 8"; do
  printf '%-12s ' "$stage"; count $stage
done
