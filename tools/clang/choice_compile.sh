#!/bin/bash
# choice_compile.sh OUT [FLOAT_UNIT]: compiles the 13 game files that use t_slot_choice_argument with upstream's
# GAME_BUILD branch of that one type on (slot_handler.h: long, not bool), objects to OUT/obj (GAME_BUILD files through
# gb_compile.py, to OUT/obj too), then renames the choose functions back to their bool names.
#
# Why: the behaviour chooser calls each choose function with a pointer (aim_assist_and_behavior_choice.cpp passes
# &data) and actor_behavior_choose_prioritized reads the whole stack slot back (*(long *)&active). vc71 passes the
# dword through as it came; clang keeps one byte of a bool, so a clang file in the chain hands on 0 or 1 and an
# evaluator that reads it as a slot crashes (clist39g, 2026-12-31: actor_behavior_retreat_leader_trigger,
# actor_behavior_cover_evaluate). The decomp tree is not touched: the header is a copy, read first (CL_PRE_INCLUDE).
# The C++ names change with the type (_N -> J), so llvm-objcopy gives them back the names vc71 objects and the plan use.
set -e
T=/mnt/g/RecompProjects/Halo-2-Classic/tools/clang
ROOT=/mnt/g/RecompProjects/h2c-build/halo2-decompiled-latest
OUT=$1; FU=${2:-/home/claude/upfloat/port/compat/float_unit.py}
H=/home/claude/choiceinc; mkdir -p $H $OUT/obj
python3 - $ROOT/include/slot_handler.h $H/slot_handler.h <<'PY'
import sys
s = open(sys.argv[1], encoding='utf-8').read()
old = "#if GAME_BUILD // some evaluators take the slot's address here"
assert s.count(old) == 1, 'slot_handler.h changed: look again'
open(sys.argv[2], 'w', encoding='utf-8').write(s.replace(old, "#if 1 /* H2C choice_compile.sh: upstream's GAME_BUILD type */ // some evaluators take the slot's address here"))
PY
FILES="actor_behavior_combat actor_behavior_cover_triggers actor_behavior_evasion actor_behavior_group_assault actor_behavior_postcombat actor_behavior_rally actor_behavior_retreat_group actor_behavior_target_search actor_behavior_x87 ai_joint_behaviors aim_assist_and_behavior_choice swarm_behaviors"
GB="actor_behavior"
cd $T
D=${CHOICE_DRIVER:-clangcl_test4.py}   # (CHOICE_DRIVER=clangcl_port2.py: on upstream's port headers, no SDK)
CL_OUT=$OUT CL_FU=$FU CL_PRE_INCLUDE=$H/slot_handler.h python3 $D 4 $(for f in $FILES; do echo $f.cpp; done) | tail -2
GB_DRIVER=$D GB_OUT=$OUT CL_FU=$FU CL_PRE_INCLUDE=$H/slot_handler.h python3 gb_compile.py $(for f in $GB; do echo $f.cpp; done)
NAMES="actor_behavior_choose_prioritized actor_behavior_combat_choose actor_behavior_cover_group_choose actor_behavior_group_assault_choose actor_behavior_postcombat_choose actor_behavior_postcombat_choose_initial actor_behavior_rally_choose actor_behavior_retreat_group_choose actor_behavior_retreat_wait_choose actor_behavior_search_choose actor_behavior_swarm_choose actor_behavior_wait_choose joint_choose_behavior"
R=""; for n in $NAMES; do R="$R --redefine-sym ?$n@@YGFJFJ@Z=?$n@@YGFJF_N@Z"; done
for f in $FILES $GB; do llvm-objcopy $R $OUT/obj/$f.obj; done
echo "renamed in $(echo $FILES $GB | wc -w) objects"
