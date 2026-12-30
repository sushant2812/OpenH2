# searches.sh LIST REC:STOP ...: bisect17 culprit searches over lists/LIST.txt (base none), one recording after another;
# stops if a game is running or bisect17.stop exists. Log per search: bisect17_<tag>_<stop>_<LIST>.out
cd /g/RecompProjects/Halo-2-Classic/tools/clang
L=$1; shift
export MSYS2_ENV_CONV_EXCL=B17_LINK B17_BASE=none B17_LIST=$L B17_LINK=/home/claude/clangmix12/link.sh
for r in "$@"; do
  rec=${r%%:*}; stop=${r#*:}; tag=${rec%%_*}
  B17_REC=$rec BS_STOP=$stop python bisect17.py >> bisect17_${tag}_${stop}_$L.out 2>&1 || { echo "search $rec stopped ($?)"; exit 1; }
  grep "culprits found" bisect17_${tag}_${stop}_$L.out | sed "s/^/$tag $stop: /"
done
