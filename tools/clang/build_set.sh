#!/bin/sh
# build_set.sh LIST DIR NAME: the whole mixed-build pipeline for one list of clang files (lists/LIST.txt):
# rewrite into /home/claude/DIR/obj_r, trap destructors made private, misaligned aligned moves made unaligned,
# the ??_E=??_G aliases, donors, link -> launcher/H2C_NAME_test.exe (LAYER_CLANG=1 in the environment: layer C++ by clang)
set -e
T=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
L=$T/lists/$1.txt; R=/home/claude/$2; mkdir -p $R/obj_r
sed 's#^#/home/claude/clangtest4/obj/#' $L > $R/in.rsp
cd /home/claude/native
python3 $T/mix_rewrite.py $R/in.rsp $R/obj_r > $R/rw_clang.txt; grep -v "  field:" $R/rw_clang.txt | tail -2
python3 $T/trap_dtors.py $R/obj_r /home/claude/clanghelp/obj_r | tail -1
python3 $T/donor_dtors.py /home/claude/clangmix9/donor $(cat $T/lists/donor_names.txt) | grep -v '^donor ' || true
MAP=$T/align_ref.map   # global addresses for align_fix (a copy of clang36.map; retail addresses do not move)
python3 $T/align_fix.py $MAP $R/obj_r/*.obj | tail -2
cd /home/claude
python3 $T/mk_alias.py $L /home/claude/clangmix6/aliases.txt
sed -e "s#clangmix10/obj_r#$2/obj_r#g" $T/mix17_link.sh > $R/link.sh
sh $R/link.sh $L $3
