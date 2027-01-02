set -e
S=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
sh $S/mix15_rw.sh
cd /home/claude
python3 $S/mk_alias.py $S/lists/list28.txt /home/claude/clangmix6/aliases.txt
sh $S/mix15_link.sh $S/lists/list27.txt clang27r
sh $S/mix15_link.sh $S/lists/list28.txt clang28
grep -ic "warning" /mnt/g/RecompProjects/h2c-build/build_clang28.log || true
