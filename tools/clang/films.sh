# films.sh LIST: link lists/LIST.txt as H2C_clang_LIST_test.exe and play every recording whole against clangnone (the
# same link and layer with no clang game files)
cd /g/RecompProjects/Halo-2-Classic/tools/clang
L=$1; N=c$L
out=$(MSYS_NO_PATHCONV=1 wsl -e bash -c "sh /home/claude/clangmix12/link.sh /mnt/g/RecompProjects/Halo-2-Classic/tools/clang/lists/$L.txt $N 2>&1 | tail -1"); echo "$out"
echo "$out" | grep -q "linked $N" || exit 1
echo "== 01b"; python film.py $N clangnone || exit 1
for r in 08a_deltacliffs_easy 06b_floodzone_easy 03b_newmombasa_easy 04b_floodlab_heroic; do echo "== $r"; python film2.py $r $N clangnone || exit 1; done
