#!/bin/bash
# Builds out/GlassOS.iso. Usage: ./build.sh [clean]
# Source goes in and the ISO comes out through pipes, so no folder is shared with the build VM.
set -euo pipefail
cd "$(dirname "$0")"
PROFILE=glassos
D=(docker --context "colima-$PROFILE")

for c in docker colima; do
  command -v $c >/dev/null || { echo "Missing '$c'. Run: brew install colima docker"; exit 1; }
done
if ! "${D[@]}" info >/dev/null 2>&1; then
  colima start $PROFILE --cpus 8 --memory 8 --disk 24 --root-disk 10 --vm-type vz \
    --mount none --activate=false --ssh-config=false
fi

[ "${1:-}" = clean ] && "${D[@]}" volume rm -f glassos-lb >/dev/null
[ -f assets/wallpaper.jpg ] || echo "WARNING: assets/wallpaper.jpg is missing, the ISO will show a plain gradient."

"${D[@]}" build -q -t glassos-builder build >/dev/null
# Only files git knows: an app that is still being written cannot break the build. New files need "git add".
git ls-files -z -- . ":!screenshots" | COPYFILE_DISABLE=1 tar --no-xattrs --null -T - -cf - |
  "${D[@]}" run --rm -i --privileged -v glassos-lb:/lb glassos-builder
mkdir -p out
"${D[@]}" run --rm -v glassos-lb:/lb glassos-builder cat /lb/GlassOS.iso > out/GlassOS.iso.part
mv out/GlassOS.iso.part out/GlassOS.iso
"${D[@]}" run --rm -v glassos-lb:/lb glassos-builder rm -f /lb/GlassOS.iso
"${D[@]}" image prune -f >/dev/null
colima ssh -p $PROFILE -- sudo fstrim -a || true   # give the freed space back to macOS
ls -lh out/GlassOS.iso
