#!/bin/bash
# Compiles one app in the Debian 13 container, runs its tests and starts it off screen.
# Usage: tests/app.sh path/to/apps/NAME
set -euo pipefail
app=$(cd "$1" && pwd); name=$(basename "$app")
[[ $name =~ ^[a-z]+$ ]] || { echo "App folder names are lower case letters only."; exit 1; }
cd "$(dirname "$0")/.."
D=(docker --context colima-glassos)
"${D[@]}" info >/dev/null 2>&1 || colima start glassos
"${D[@]}" image inspect glassos-builder >/dev/null 2>&1 || "${D[@]}" build -q -t glassos-builder build
{ COPYFILE_DISABLE=1 tar --no-xattrs -cf - -C "$PWD" ui -C "$(dirname "$app")" "$name"; } |
  "${D[@]}" run --rm -i --network none glassos-builder bash -c '
set -e
n=$1; mkdir /s && tar xf - -C /s
cp -r /s/ui/GlassStyle /usr/lib/aarch64-linux-gnu/qt6/qml/
cmake -S /s/$n -B /b/app -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_INSTALL_PREFIX=/usr -Wno-dev 2>&1 | grep -A8 "CMake Error" || true
cmake --build /b/app 2>&1 | grep -vE "^\[|LC_ALL|qml plugin" || true
cmake --install /b/app >/dev/null
export QT_QPA_PLATFORM=offscreen
for t in $(find /b/app -maxdepth 2 -name "*_test" -type f); do timeout 120 $t && echo "PASS $(basename $t)" || { echo "FAIL $(basename $t)"; bad=1; }; done
echo "== starting glass-$n"
QT_QUICK_CONTROLS_STYLE=GlassStyle QT_QUICK_BACKEND=software timeout 5 glass-$n > /log 2>&1 && r=0 || r=$?
grep -v "propagateSizeHints" /log || true
[ "$r" = 124 ] && echo "RUNS" || { echo "EXITED EARLY ($r)"; bad=1; }
exit ${bad:-0}' _ "$name"
