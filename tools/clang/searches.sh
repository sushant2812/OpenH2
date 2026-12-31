# searches.sh LIST REC:STOP ...: bisect17 culprit searches over lists/LIST.txt (base none), one recording after another;
# stops if a game is running or bisect17.stop exists. Log per search: bisect17_<tag>_<stop>_<LIST>.out (BS_SCRIPT=bisect18:
# bisect18.py, BS_PAR tests at a time, log bisect18_<tag>_<stop>_<LIST>.out)
cd /g/RecompProjects/Halo-2-Classic/tools/clang
L=$1; shift; B=${BS_SCRIPT:-bisect17}
export MSYS2_ENV_CONV_EXCL=B17_LINK B17_BASE=none B17_LIST=$L B17_LINK=/home/claude/clangmix12/link.sh
for r in "$@"; do
  rec=${r%%:*}; stop=${r#*:}; tag=${rec%%_*}
  B17_REC=$rec BS_STOP=$stop python $B.py >> ${B}_${tag}_${stop}_$L.out 2>&1 || { echo "search $rec stopped ($?)"; exit 1; }
  grep "culprits found" ${B}_${tag}_${stop}_$L.out | sed "s/^/$tag $stop: /"
done
