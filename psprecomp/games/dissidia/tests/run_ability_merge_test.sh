#!/bin/sh
# Host test of runtime/ability_merge.cpp against tools/ability_add.py's reference merge (same bytes expected).
#   PSPRECOMP_DISC0=<extracted disc0> [ADD_FILES="a.add b.add"] tests/run_ability_merge_test.sh
# Without ADD_FILES it builds the additions of the character folders in $CHARMOD_SRC (default mods/) itself.
set -e
here=$(cd "$(dirname "$0")" && pwd)
work=${ABILMERGE_TMP:-$(mktemp -d)}
mkdir -p "$work"
g++ -std=c++17 -O1 -Wall -Wextra -o "$work/cli" "$here/ability_merge_cli.cpp" "$here/../runtime/ability_merge.cpp"
py="python3 -I $here/../tools/ability_add.py"
$py extract "$PSPRECOMP_DISC0" "$work/base"
n=0
for f in $ADD_FILES; do n=$((n+1)); done
[ "$n" -gt 0 ] || { echo "ADD_FILES=... needed (abilities.add files of packaged folders)"; exit 2; }
$py apply "$PSPRECOMP_DISC0" "$work/py" $ADD_FILES
"$work/cli" "$work/base" "$work/cpp" $ADD_FILES
(cd "$work/py" && find . -type f | sort) > "$work/py.list"
(cd "$work/cpp" && find . -type f | sort) > "$work/cpp.list"
cmp "$work/py.list" "$work/cpp.list"
while read -r f; do cmp "$work/py/$f" "$work/cpp/$f"; done < "$work/py.list"
echo "ability merge: C++ == python on $(wc -l < "$work/py.list") files"
