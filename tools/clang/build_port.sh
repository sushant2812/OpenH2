#!/bin/sh
# build_port.sh LIST NAME: the build with no Xbox SDK. Run in WSL.
#  - Game files named in lists/LIST.txt: their clang objects built on upstream's port headers, each from the compile of
#    the kind the XDK-header mixed build used (lists/sources15.txt by port_sources.py, or env PORT_SOURCES=<name>: plain,
#    GAME_BUILD or choice, old or new float step; /home/claude/clangport4, clangport5, clangport_gb, clangport5gb,
#    clangport4c, clangport5c), rewritten as build_set.sh does (rewrite, trap destructors
#    made private, misaligned aligned moves made unaligned) into /home/claude/portmix/obj_r; their helper objects from
#    /home/claude/porthelp/obj_r (helper_build.py with HELP_DRIVER=clangcl_port2.py); the ??_E=??_G aliases.
#  - Every other game file: vc71's prebuilt object (native/objects_r.rsp), and the donor destructors (vc71 copies).
#  - The layer: C and asm files by zig cc as build_clangmix4.sh; the C++ files by clang on the port headers
#    (layer_port.sh port); the stand-ins in assembly (mkstubs_port.py); port_aliases.txt as /alternatename.
# Exe: launcher/H2C_NAME_test.exe, map tools/clang/NAME.map. Nothing here reads /home/claude/sdk or runs CL.Exe.
# Another checkout's layer (a worktree's): LAYER3=<its layer3 folder>, with PORT_OUT, PORT_LAYERBUILD and PORT_MAPDIR for
# folders of its own (the defaults are h2c-build/out_port, h2c-build/layerbuild_port and tools/clang).
set -e
T=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
L=$T/lists/$1.txt; NAME=$2
N=/home/claude/native
R=/home/claude/portmix
rm -rf $R/obj_r; mkdir -p $R/obj_r
SRC=$T/lists/${PORT_SOURCES:-sources15}.txt   # (each file's compile kind, from port_sources.py; a file not named there: old)
python3 - $L $R/in.rsp $SRC <<'PY'
import os, sys, collections
D = {'old': 'clangport4', 'new': 'clangport5', 'oldgb': 'clangport_gb', 'newgb': 'clangport5gb', 'oldchoice': 'clangport4c',
     'newchoice': 'clangport5c'}
kind = dict(l.split() for l in open(sys.argv[3]) if l.strip())
out = []; k = collections.Counter()
for l in open(sys.argv[1]):
    b = l.strip()
    if not b: continue
    p = '/home/claude/%s/obj/%s' % ('clangstub_port' if b.startswith('stubs_') else D[kind.get(b, 'old')], b)   # (src/stubs: CL_SRC=src/stubs)
    if not os.path.exists(p): sys.exit('no port object ' + p)
    out.append(p); k[kind.get(b, 'old')] += 1
open(sys.argv[2], 'w').write('\n'.join(out) + '\n'); print('port objects', len(out), dict(k))
PY
cd $N
python3 $T/mix_rewrite.py $R/in.rsp $R/obj_r > $R/rw.txt; grep -v "  field:" $R/rw.txt | tail -2
python3 $T/trap_dtors.py $R/obj_r /home/claude/porthelp/obj_r | tail -1
python3 $T/donor_dtors.py $R/donor $(tr -d '\r' < $T/lists/donor_names.txt) '??_Gc_query_callback@@UAEPAXI@Z' | grep -v '^donor ' || true
python3 $T/align_fix.py $T/align_ref.map $R/obj_r/*.obj | tail -2
cd /home/claude
python3 $T/mk_alias.py $L $R/aliases.txt
python3 - $L $R <<'PY'
import os, sys, glob
L, R = sys.argv[1], sys.argv[2]
want = {l.strip() for l in open(L) if l.strip()}
mine = {os.path.basename(l.strip()): l.strip() for l in open(R + '/obj_r/list.rsp') if l.strip()}
out = []; n = 0
for l in open('/home/claude/native/objects_r.rsp'):
    l = l.strip()
    if not l: continue
    b = os.path.basename(l)
    if b in want and b in mine: out.append(mine[b]); n += 1
    else: out.append(l)
out += [l.strip() for l in open(R + '/aliases.txt') if l.strip()]
out += ['/alternatename:??_Ec_collision_instance_query@@UAEPAXI@Z=??_Gc_collision_instance_query@@UAEPAXI@Z']
dn = sorted(glob.glob(R + '/donor/donor_*.obj')); out += dn
out += [l.strip() for l in open(R + '/donor/aliases.txt') if l.strip()]
H = '/home/claude/porthelp/obj_r'; hs = [os.path.join(H, b) for b in sorted(want) if os.path.exists(os.path.join(H, b))]; out += hs
for l in open('/mnt/g/RecompProjects/Halo-2-Classic/tools/clang/port_aliases.txt'):
    if l.strip() and not l.startswith('#'):
        p, x = l.split(); out.append('/alternatename:%s=%s' % (p, x))
open(R + '/objects.rsp', 'w').write('\n'.join(out) + '\n')
print('swapped', n, 'of', len(want), '- donor objects', len(dn), '- helper objects', len(hs))
PY
# vc71's objects were built on the XDK's headers. Where they call an xd3d function whose record or numbers upstream's
# port headers change (D3DLOCKED_RECT's field order, D3DLOCKED_BOX, the depth-clip flags, D3DRTYPE_SURFACE), aim them
# at the port-built xd3d's XDK twin, NAME_xdk (layer3/xd3d.cpp). Every other xd3d function they call compiles the same
# on both header sets (2026-12-31: 98 functions compared).
python3 - $R <<'PY'
import os, sys, subprocess
R = sys.argv[1]
XDK = ['_D3DSurface_LockRect@16', '_D3DTexture_LockRect@20', '_D3DCubeTexture_LockRect@24', '_D3DVolumeTexture_LockBox@20',
       '_D3DDevice_SetDepthClipPlanes@12', '_D3DSurface_GetDesc@8']
D = R + '/xdkref'; os.makedirs(D, exist_ok=True)
for f in os.listdir(D): os.remove(os.path.join(D, f))
lines = open(R + '/objects.rsp').read().split('\n'); n = 0
for i, l in enumerate(lines):
    if not l.startswith('/home/claude/native/') or not l.endswith('.obj'): continue
    und = set(subprocess.run(['llvm-nm', '-u', l], capture_output=True, text=True).stdout.split())
    hit = [s for s in XDK if s in und]
    if not hit: continue
    out = os.path.join(D, os.path.basename(l))
    args = ['llvm-objcopy']
    for s in hit: args += ['--redefine-sym', '%s=%s' % (s, s.replace('@', '_xdk@'))]
    subprocess.run(args + [l, out], check=True); lines[i] = out; n += 1
    print('  %s: %s' % (os.path.basename(l), ' '.join(s.split('@')[0][1:] for s in hit)))
open(R + '/objects.rsp', 'w').write('\n'.join(lines))
print('vc71 objects aimed at the XDK twins:', n)
PY

# the layer (build_clangmix4.sh's steps, with the C++ files and the stand-ins on the port headers)
LY=${LAYER3:-$N/layer3}
M=$N/mingw
O=${PORT_OUT:-/mnt/g/RecompProjects/h2c-build/out_port}
B=${PORT_LAYERBUILD:-/mnt/g/RecompProjects/h2c-build/layerbuild_port}
mkdir -p "$O" "$B"
Z="python3 -m ziglang"
BUILD_ID="${BUILD_ID:-hudhires}"
CF="-target x86-windows-gnu -O1 -Wall -Wno-unused-function -DH2N_BUILD=\"$BUILD_ID\""
CF2="-target x86-windows-gnu -O2 -Wall -Wno-unused-function -DH2N_BUILD=\"$BUILD_ID\""
CSRC="main xapi crt physmem timing dump retail gfx9 gfx_aa gfx_dlss input padicons hidpad xsign xiso interp apu apu_dsp xnet xnetx xlan xkernel xcrypt content pcopts bots bots_control bots_nav bots_sense bots_fight bots_goal bots_vehicle"
for c in $CSRC; do
  case $c in
    apu|apu_dsp) $Z cc $CF2 -c "$LY/$c.c" -o "$B/$c.o" ;;
    *) $Z cc $CF -c "$LY/$c.c" -o "$B/$c.o" ;;
  esac
done
XSRC="xd3d xdsound xsave selftest xpad"
LAYER3="$LY" bash $T/layer_port.sh port "$B" $XSRC > "$B/layer_port.log" 2>&1 || { cat "$B/layer_port.log"; exit 1; }
$Z cc -target x86-windows-gnu -O1 -c "$LY/helpers64.c" -o "$B/helpers64.o"
for s in reserve helpers nettramp; do $Z cc -target x86-windows-gnu -c "$LY/$s.S" -o "$B/$s.o"; done
$Z cc -target x86-windows-gnu -DH2N_V15_LIST_SIZE=0x100000 -c "$LY/v15list.S" -o "$B/v15list.o"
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
python3 $T/mkstubs_port.py "$N/unresolved3.json" "$B/defined.txt" "$B/stubs.S" "$N/stub_returns.json" > "$B/stubs.log" 2>&1 || { cat "$B/stubs.log"; exit 1; }
tail -3 "$B/stubs.log"
$Z cc -target x86-windows-gnu -c "$B/stubs.S" -o "$B/stubs.o"
lld-link -lldmingw -NOLOGO -DEBUG -PDB:"$O/halo2_native.pdb" -STACK:16777216 -BASE:0x10000 -FIXED -DYNAMICBASE:NO -LARGEADDRESSAWARE \
  -MACHINE:X86 -SUBSYSTEM:WINDOWS -ENTRY:mainCRTStartup -MAP:"$O/halo2_native.map" -OUT:"$O/halo2_native.exe" -LIBPATH:"$N/layer/lib" \
  "$B/reserve.o" @$R/objects.rsp $LAYER_OBJS "$B/stubs.o" "$N/res/h2classic.res" \
  -ALTERNATENAME:__image_base__=___ImageBase "$M/crt2.obj" "$M/libmingw32.lib" "$M/zigc.lib" "$M/compiler_rt.lib" "$M/ws2_32.lib" \
  $M/api-ms-win-crt-*.lib "$M/advapi32.lib" "$M/kernel32.lib" "$M/ntdll.lib" "$M/shell32.lib" "$M/user32.lib" \
  > "$O/link.log" 2>&1 || { grep -v 'ignoring section' "$O/link.log" | head -40; exit 1; }
grep -v 'ignoring section' "$O/link.log" | head -5
grep -E " _h2n_retail_range(_end)? " "$O/halo2_native.map" | awk '{print $2, $3}'
cp "$O/halo2_native.exe" /mnt/g/RecompProjects/Halo-2-Classic/launcher/H2C_${NAME}_test.exe
cp "$O/halo2_native.map" ${PORT_MAPDIR:-$T}/$NAME.map
echo linked $NAME
