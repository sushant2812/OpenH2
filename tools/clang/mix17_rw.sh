set -e
S=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
M=/home/claude/clangmix6; R=/home/claude/clangmix10; mkdir -p $R/obj_r
sed 's#^#/home/claude/clangtest4/obj/#' $S/lists/list30a.txt > $R/in.rsp
sed 's#^#/mnt/g/RecompProjects/h2c-build/obj2_latest/#' $S/lists/list25.txt > $M/in_vc.rsp
cd /home/claude/native
python3 $S/mix_rewrite.py $R/in.rsp $R/obj_r > $R/rw_clang.txt; grep -v "  field:" $R/rw_clang.txt | tail -5; exit 0
python3 $S/mix_rewrite.py $M/in_vc.rsp $M/vc_r > $M/rw_vc.txt
for f in rw_clang rw_vc; do echo "== $f"; grep -v "  field:" $M/$f.txt; grep -c "re-aimed" $M/$f.txt || true; done
grep "  field:" $M/rw_clang.txt | sort > $M/a.txt; grep "  field:" $M/rw_vc.txt | sort > $M/b.txt
echo "report lines differing:"; diff $M/a.txt $M/b.txt | head -20 || true
