#!/bin/bash
# layer_port.sh xdk|port OUT [FILE...]: the layer's C++ files (default xd3d xdsound xsave selftest xpad) by clang with the
# flags build_clangmix4.sh gives them under LAYER_CLANG=1, on either the XDK's headers (xdk: as that build) or upstream's
# port headers with H2C's additions (port: port_overrides.h, port_layer.h, portinc/ - no SDK). Objects in OUT; then
#   python3 port_cmp.py XDK_OUT PORT_OUT   compares the two (names mapped by port_aliases.txt).
# The layer's own flags, not the game's: no fastcall default (the layer is built as plain C++ calls). Run in WSL.
set -e
mode=$1; OUT=$2; shift 2
FILES="${*:-xd3d xdsound xsave selftest xpad}"
L=${LAYER3:-/mnt/g/RecompProjects/Halo-2-Classic/layer3}   # (build_port.sh passes another checkout's)
TC=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
R=/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest
mkdir -p "$OUT"
COMMON="--target=i686-pc-windows-msvc -fms-compatibility-version=13.10 -msse -msse2 -std=gnu++14 -fms-extensions
  -fms-compatibility -fasm-blocks -Xclang -fno-wchar -fno-exceptions -fno-rtti -fms-omit-default-lib
  -fno-stack-protector -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -w -O2 $LAYER_CLANG_FLAGS"
if [ "$mode" = xdk ]; then
  HDR="-nobuiltininc -include $TC/xdk_shim.h -I$TC/clangcompat -idirafter /home/claude/sdk/xbox/include"
else
  HDR="-include $R/port/compat/msvc.h -include $TC/port_overrides.h -include $TC/port_layer.h
    -I$TC/portinc -I$TC/clangcompat -I$R/port/compat -I$R/port/platform"
fi
rc=0
for c in $FILES; do
  if clang++ $COMMON $HDR -ferror-limit=0 -c "$L/$c.cpp" -o "$OUT/$c.obj" > "$OUT/$c.log" 2>&1; then echo "$c ok";
  else rc=1; echo "$c FAILED: $(grep -c 'error:' "$OUT/$c.log") errors"; fi
done
exit $rc
