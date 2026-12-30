# clangnone (no clang game files, the same link script and layer as the searches): the whole film of each recording,
# then clang36 compared with it
cd /g/RecompProjects/Halo-2-Classic/tools/clang
out=$(MSYS_NO_PATHCONV=1 wsl -e bash -c "sh /home/claude/clangmix12/link.sh /mnt/g/RecompProjects/Halo-2-Classic/tools/clang/lists/empty.txt clangnone 2>&1 | tail -1"); echo "$out"
echo "$out" | grep -q "linked clangnone" || exit 1
echo "== 01b"; python film.py clangnone clang36 || exit 1
for r in 04b_floodlab_heroic 08a_deltacliffs_easy 03b_newmombasa_easy 06b_floodzone_easy; do echo "== $r"; python film2.py $r clangnone clang36 || exit 1; done
