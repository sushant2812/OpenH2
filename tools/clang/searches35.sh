# the list35 culprit searches on the other recordings, one after another (each stops if a game is running or bisect17.stop exists)
cd /g/RecompProjects/Halo-2-Classic/tools/clang
export MSYS2_ENV_CONV_EXCL=B17_LINK B17_BASE=none B17_LIST=list35 B17_LINK=/home/claude/clangmix12/link.sh
for r in "06b_floodzone_easy 1500" "08a_deltacliffs_easy 1500" "03b_newmombasa_easy 4000"; do
  set -- $r
  B17_REC=$1 BS_STOP=$2 python bisect17.py > bisect17_${1%%_*}.out 2>&1 || { echo "search $1 stopped ($?)"; exit 1; }
  grep "culprits found" bisect17_${1%%_*}.out
done
