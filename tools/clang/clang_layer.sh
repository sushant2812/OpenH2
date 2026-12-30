#!/bin/sh
# clang_layer.sh OUTDIR: the layer's C++ files (built with vc71 CL.Exe in build_clangmix4.sh) compiled with clang
# instead, Microsoft layout, the XDK headers, cdecl as CL's default; then each object's defined and undefined names
# compared with the vc71 object's.
O=${1:-/home/claude/clanglayer}; mkdir -p $O
L=/home/claude/native/layer3; S=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
V=/mnt/g/RecompProjects/h2c-build/layerbuild_clangmix
for c in xd3d xdsound xsave selftest xpad; do
  clang++ --target=i686-pc-windows-msvc -fms-compatibility-version=13.10 -msse -msse2 -std=gnu++14 -fms-extensions \
    -fms-compatibility -fasm-blocks -Xclang -fno-wchar -fno-exceptions -fno-rtti -fms-omit-default-lib \
    -fno-stack-protector -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -w -O2 \
    -nobuiltininc -include $S/xdk_shim.h -I$S/clangcompat -idirafter /home/claude/sdk/xbox/include \
    -c $L/$c.cpp -o $O/$c.obj 2> $O/$c.log || { echo "== $c FAILED"; head -15 $O/$c.log; continue; }
  llvm-nm --defined-only $O/$c.obj | awk 'NF==3 && $2 ~ /[TDBR]/ {print $3}' | sort -u > $O/$c.def
  llvm-nm --undefined-only $O/$c.obj | awk '{print $2}' | sort -u > $O/$c.und
  llvm-nm --defined-only $V/$c.obj | awk 'NF==3 && $2 ~ /[TDBR]/ {print $3}' | sort -u > $O/$c.vdef
  llvm-nm --undefined-only $V/$c.obj | awk '{print $2}' | sort -u > $O/$c.vund
  echo "== $c ok: defines $(wc -l < $O/$c.def) (vc71 $(wc -l < $O/$c.vdef)), needs $(wc -l < $O/$c.und) (vc71 $(wc -l < $O/$c.vund))"
  echo "   vc71 defines, clang does not: $(comm -13 $O/$c.def $O/$c.vdef | head -8 | tr '\n' ' ')"
  echo "   clang needs, vc71 did not:   $(comm -23 $O/$c.und $O/$c.vund | head -8 | tr '\n' ' ')"
done
