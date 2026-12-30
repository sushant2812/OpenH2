# clang36 (list36): the whole film of each recording, against vc71mask2 (01b against clang30a)
cd /g/RecompProjects/Halo-2-Classic/tools/clang
out=$(MSYS_NO_PATHCONV=1 wsl -e bash -c "sh /home/claude/clangmix12/link.sh /mnt/g/RecompProjects/Halo-2-Classic/tools/clang/lists/list36.txt clang36 2>&1 | tail -1"); echo "$out"
echo "$out" | grep -q "linked clang36" || exit 1
echo "== 01b"; python film.py clang36 clang30a || exit 1
for r in 04b_floodlab_heroic 08a_deltacliffs_easy 03b_newmombasa_easy 06b_floodzone_easy; do echo "== $r"; python film2.py $r clang36 vc71mask2 || exit 1; done
