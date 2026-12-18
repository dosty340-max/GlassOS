#!/bin/bash
# Runs inside the builder container: source tar on stdin -> /lb/GlassOS.iso
set -euo pipefail
rm -rf /src && mkdir /src && tar -xf - -C /src
mkdir -p /lb/tree && cd /lb/tree

QML=/usr/lib/aarch64-linux-gnu/qt6/qml
cp -r /src/ui/GlassStyle $QML/
rm -rf /lb/stage && mkdir -p /lb/stage$QML && cp -r /src/ui/GlassStyle /lb/stage$QML/
for dir in /src/shell /src/decoration /src/apps/*/; do
  name=$(basename "$dir")
  echo "== $name"
  cmake -S "$dir" -B "/lb/cc/$name" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -Wno-dev >/dev/null
  cmake --build "/lb/cc/$name"
  DESTDIR=/lb/stage cmake --install "/lb/cc/$name" >/dev/null
done

echo "== live-build config"
lb clean >/dev/null 2>&1 || true        # keeps cache/, so rebuilds do not download again
rm -rf config
mkdir -p /lb/deb
lb config \
  --distribution trixie --architectures arm64 --archive-areas "main contrib non-free-firmware" \
  --binary-images iso --bootloaders grub-efi --uefi-secure-boot disable \
  --debian-installer none --memtest none --apt-recommends false \
  --firmware-chroot false --firmware-binary false --backports false \
  --checksums sha256 --zsync false --chroot-squashfs-compression-type zstd \
  --iso-application GlassOS --iso-volume GLASSOS --iso-publisher GlassOS --image-name GlassOS \
  --bootappend-live "boot=live components username=live hostname=glassos quiet loglevel=3 systemd.show_status=false rd.udev.log_level=3 vt.global_cursor_default=0" \
  >/dev/null

install -D -m644 /src/os/packages.list config/package-lists/glassos.list.chroot
mkdir -p config/includes.chroot_after_packages config/hooks/normal config/bootloaders config/packages.chroot /lb/deb
# Packages that Debian does not have: NAME SHA256 URL, checked on every build
while read -r name sha url; do
  [ -n "$name" ] || continue
  deb=/lb/deb/$name
  echo "$sha  $deb" | sha256sum -c --status 2>/dev/null || /usr/lib/apt/apt-helper download-file "$url" "$deb" "SHA256:$sha"
  cp "$deb" config/packages.chroot/
done < /src/os/external-packages.list
cp -r /src/os/rootfs/. config/includes.chroot_after_packages/
cp -r /lb/stage/. config/includes.chroot_after_packages/
A=config/includes.chroot_after_packages/usr/share/glassos
mkdir -p $A
cp /src/assets/*.svg $A/
if [ -f /src/assets/wallpaper.jpg ]; then
  bash /src/build/wallpaper.sh /src/assets/wallpaper.jpg $A/wallpaper.jpg
  cp $A/wallpaper.jpg config/includes.chroot_after_packages/usr/share/chromium/extensions/glassos-start/
fi
chown -R 0:0 config
cp /src/os/hooks/* config/hooks/normal/ && chmod +x config/hooks/normal/*
cp -r /usr/share/live/build/bootloaders/grub-pc config/bootloaders/
cp /src/os/bootloader/* config/bootloaders/grub-pc/

echo "== lb build"
lb build 2>&1 | tee /lb/build.log | grep -E '^\[|^E:|rror|^P: Begin' || true
ISO=$(ls -t GlassOS*.iso 2>/dev/null | head -1)
[ -n "$ISO" ] || { tail -40 /lb/build.log; echo "BUILD FAILED"; exit 1; }
mv "$ISO" /lb/GlassOS.iso
lb clean >/dev/null 2>&1 || true        # free the disk again, the package cache stays
rm -rf /lb/shell-build
