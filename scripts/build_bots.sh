#!/bin/sh
# (bots branch) h2c-build/build_wt.sh with bots.c, bots_control.c, bots_nav.c, bots_sense.c, bots_fight.c, bots_goal.c and bots_vehicle.c added to CSRC; run from Windows as
#   wsl.exe bash -l /mnt/g/RecompProjects/bots-wt/scripts/build_bots.sh bots1 /mnt/g/RecompProjects/bots-wt/layer3 bots
# build_wt.sh <id> <layer3 dir (a WSL path)> <name>: build_v10.sh for an agent's worktree - its own layer3 sources,
# intermediate folder (layerbuild_<name>) and output (out_<name>/halo2_native.exe). One build runs at a time
# (the lock /tmp/h2c_build.lock): a second waits. Made from build_v10.sh by a script; keep the two in step.
[ -n "$H2C_BUILD_LOCKED" ] || { export H2C_BUILD_LOCKED=1; exec flock /tmp/h2c_build.lock sh "$0" "$@"; }
# 1.0 link of the current layer. The 1.5 title update's XBE is not on this machine, so the
# h2n15 tables are a second copy of the 1.0 tables under the names the layer references.
# version_wanted() stays on 1.0 unless settings ask for 1.5.
set -e
N=/home/claude/native
L="${2:?layer3 dir}"
WT="${3:?name}"
M=$N/mingw
O=/mnt/g/RecompProjects/h2c-build/out_$WT
B=/mnt/g/RecompProjects/h2c-build/layerbuild_$WT
mkdir -p "$O" "$B"
Z="python3 -m ziglang"
BUILD_ID="${1:-hudhires}"
CF="-target x86-windows-gnu -O1 -Wall -Wno-unused-function -DH2N_BUILD=\"$BUILD_ID\""
CSRC="main xapi crt physmem timing dump retail gfx9 gfx_aa gfx_dlss input padicons hidpad xsign xiso interp apu apu_dsp xnet xnetx xlan xkernel xcrypt content pcopts bots bots_control bots_nav bots_sense bots_fight bots_goal bots_vehicle"
CF2="-target x86-windows-gnu -O2 -Wall -Wno-unused-function -DH2N_BUILD=\"$BUILD_ID\""
[ -n "$LINES" ] && { CF="$CF -gline-tables-only -gcodeview"; CF2="$CF2 -gline-tables-only -gcodeview"; }   # (LINES=1: line tables for scripts/profile.py; the code is the same)
for c in $CSRC; do
  case $c in
    apu|apu_dsp) $Z cc $CF2 -c "$L/$c.c" -o "$B/$c.o" ;;
    *) $Z cc $CF -c "$L/$c.c" -o "$B/$c.o" ;;
  esac
done
export H2N_NOLAUNCHER=1 WINEDEBUG=-all
XSRC="xd3d xdsound xsave selftest xpad"
for c in $XSRC; do
  (cd "$L" && INCLUDE='Z:\home\claude\sdk\xbox\include' /home/claude/xdkw/bin/vc71/CL.Exe /nologo /c /O2 /Zl /W3 \
    "$c.cpp" "/FoZ:\\mnt\\g\\RecompProjects\\h2c-build\\layerbuild_$WT\\$c.obj" > "$B/$c.cl.log" 2>&1) || { cat "$B/$c.cl.log"; exit 1; }
  grep -E "error|warning C4(0|1|7)" "$B/$c.cl.log" | head -20 || true
done
$Z cc -target x86-windows-gnu -O1 -c "$L/helpers64.c" -o "$B/helpers64.o"
for s in reserve helpers nettramp; do $Z cc -target x86-windows-gnu -c "$L/$s.S" -o "$B/$s.o"; done
$Z cc -target x86-windows-gnu -DH2N_V15_LIST_SIZE=0x100000 -c "$L/v15list.S" -o "$B/v15list.o"
$Z cc -target x86-windows-gnu -c "$N/layer/retail_syms.S" -o "$B/retail_syms.o"
$Z cc -target x86-windows-gnu -c "$N/layer/retail_tables.S" -o "$B/retail_tables.o"
$Z cc -target x86-windows-gnu -c "$N/layer/retail_code.S" -o "$B/retail_code.o"
RN='s/\b_h2n_(all_functions|code_immediates|code_sections|delta|fixups|game_patches|kernel_imports|kernel_table|library_patches|pointer_retail|routes|sections)\b/_h2n15_\1/g'
sed -E "$RN" "$N/layer/retail_tables.S" > "$B/retail_tables15.S"
sed -E "$RN" "$N/layer/retail_code.S" > "$B/retail_code15.S"
$Z cc -target x86-windows-gnu -c "$B/retail_tables15.S" -o "$B/retail_tables15.o"
$Z cc -target x86-windows-gnu -c "$B/retail_code15.S" -o "$B/retail_code15.o"
LAYER_OBJS=""
for c in $CSRC helpers64 helpers nettramp v15list retail_syms retail_tables retail_code retail_tables15 retail_code15; do
  LAYER_OBJS="$LAYER_OBJS $B/$c.o"
done
for c in $XSRC; do LAYER_OBJS="$LAYER_OBJS $B/$c.obj"; done
llvm-nm $LAYER_OBJS 2>/dev/null | awk 'NF==3 && $2 ~ /^[TDBR]$/ {print $3}' | sort -u > "$B/defined.txt"
echo '[]' > "$B/stubs_skip.json"
for attempt in 1 2 3 4 5 6; do
  python3 -I /home/claude/scripts/mkstubs3.py "$N/unresolved3.json" "$B/defined.txt" "$B/stubs.S" "$B/stubs_typed.cpp" "$N/stub_returns.json" /home/claude/sdk/xbox/include "$B/stubs_skip.json"
  if (cd "$B" && INCLUDE='Z:\home\claude\sdk\xbox\include' /home/claude/xdkw/bin/vc71/CL.Exe /nologo /c /O2 /Zl /W3 stubs_typed.cpp /Fostubs_typed.obj > stubs_typed.cl.log 2>&1); then break; fi
  python3 -I - "$B" << 'PY' || { head -20 "$B/stubs_typed.cl.log"; exit 1; }
import json,re,sys
b=sys.argv[1]; lines=json.load(open(b+'/stubs_typed.cpp.lines.json')); skip=set(json.load(open(b+'/stubs_skip.json'))); n=len(skip)
for l in open(b+'/stubs_typed.cl.log',errors='replace'):
    m=re.search(r'stubs_typed\.cpp\((\d+)\)\s*:\s*(?:fatal )?error',l)
    if m and m.group(1) in lines: skip.add(lines[m.group(1)])
json.dump(sorted(skip),open(b+'/stubs_skip.json','w'))
print('typed stand-ins that do not compile, now plain:',len(skip)); sys.exit(0 if len(skip)>n else 1)
PY
done
$Z cc -target x86-windows-gnu -c "$B/stubs.S" -o "$B/stubs.o"
LAYER_OBJS="$LAYER_OBJS $B/stubs_typed.obj"
lld-link -lldmingw -NOLOGO -DEBUG -PDB:"$O/halo2_native.pdb" -STACK:16777216 -BASE:0x10000 -FIXED -DYNAMICBASE:NO -LARGEADDRESSAWARE \
  -MACHINE:X86 -SUBSYSTEM:WINDOWS -ENTRY:mainCRTStartup -MAP:"$O/halo2_native.map" -OUT:"$O/halo2_native.exe" -LIBPATH:"$N/layer/lib" \
  "$B/reserve.o" @"$N/objects_r.rsp" $LAYER_OBJS "$B/stubs.o" "$N/res/h2classic.res" \
  -ALTERNATENAME:__image_base__=___ImageBase "$M/crt2.obj" "$M/libmingw32.lib" "$M/zigc.lib" "$M/compiler_rt.lib" "$M/ws2_32.lib" \
  $M/api-ms-win-crt-*.lib "$M/advapi32.lib" "$M/kernel32.lib" "$M/ntdll.lib" "$M/shell32.lib" "$M/user32.lib" \
  > "$O/link.log" 2>&1 || { grep -v 'ignoring section' "$O/link.log" | head -40; exit 1; }
grep -v 'ignoring section' "$O/link.log" | head -5
grep -E " _h2n_retail_range(_end)? " "$O/halo2_native.map" | awk '{print $2, $3}'
ls -la "$O/halo2_native.exe"
