#!/bin/bash
# layer_vc71_check.sh save|check [FILE...]: guards the shipping build while the layer's C++ files gain port-header
# branches (H2C_PORT_HEADERS, tools/clang/port_layer.h). Each file (default: xd3d xdsound xsave selftest xpad) is built
# as build_clangmix4.sh builds it - the SDK's CL.Exe, XDK headers - and its preprocessed text (blank lines dropped) and
# disassembly kept. save: keep them in /home/claude/layer_vc71/before. check: build again and compare with before;
# prints SAME or the first differences. Run in WSL.
set -e
L=/mnt/g/RecompProjects/Halo-2-Classic/layer3
D=/mnt/g/RecompProjects/h2c-build/layer_vc71   # (on G: - the SDK compiler cannot write into the WSL home)
mode=$1; shift
FILES="${*:-xd3d xdsound xsave selftest xpad}"
out=$D/$([ "$mode" = save ] && echo before || echo after); mkdir -p $out
export WINEDEBUG=-all H2N_NOLAUNCHER=1
rc=0
for c in $FILES; do
  (cd "$L" && INCLUDE='Z:\home\claude\sdk\xbox\include' /home/claude/xdkw/bin/vc71/CL.Exe /nologo /EP /O2 /Zl /W3 "$c.cpp" 2>/dev/null) \
    | tr -d '\r' | grep -v '^[[:space:]]*$' > $out/$c.i
  (cd "$L" && INCLUDE='Z:\home\claude\sdk\xbox\include' /home/claude/xdkw/bin/vc71/CL.Exe /nologo /c /O2 /Zl /W3 "$c.cpp" \
    "/FoZ:\\mnt\\g\\RecompProjects\\h2c-build\\layer_vc71\\$(basename $out)\\$c.obj" > $out/$c.log 2>&1) || { cat $out/$c.log; exit 1; }
  llvm-objdump -d -r --no-show-raw-insn $out/$c.obj | sed 1,3d > $out/$c.dis
  if [ "$mode" = check ]; then
    if cmp -s $D/before/$c.i $out/$c.i && cmp -s $D/before/$c.dis $out/$c.dis; then echo "$c SAME";
    else rc=1; echo "$c DIFFERS"; diff $D/before/$c.i $out/$c.i | head -6; diff $D/before/$c.dis $out/$c.dis | head -6; fi
  else echo "$c saved ($(wc -l < $out/$c.i) lines, $(wc -l < $out/$c.dis) instructions)"; fi
done
exit $rc
