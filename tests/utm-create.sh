#!/bin/bash
# Adds a ready-to-run "GlassOS" virtual machine to UTM, using out/GlassOS.iso.
# Run it again after every build: UTM may open only the file it was given, and a build makes a new one.
set -euo pipefail
cd "$(dirname "$0")/.."
[ -d /Applications/UTM.app ] || { echo "Install UTM first: https://mac.getutm.app"; exit 1; }
[ -f out/GlassOS.iso ] || { echo "out/GlassOS.iso is missing. Run ./build.sh first."; exit 1; }
osascript - "$PWD/out/GlassOS.iso" <<'A'
on run argv
  set iso to POSIX file (item 1 of argv)
  tell application "UTM"
    if (exists virtual machine named "GlassOS") then
      set vm to virtual machine named "GlassOS"
      if status of vm is not stopped then return "Shut GlassOS down first."
      set config to configuration of vm
      set old to drives of config
      set drives of config to {(item 1 of old) & {source:iso}, item 2 of old}
      update configuration of vm with config
      return "The new ISO is attached."
    end if
    make new virtual machine with properties {backend:qemu, configuration:{name:"GlassOS", architecture:"aarch64", memory:4096, cpu cores:4, hypervisor:true, uefi:true, drives:{{removable:true, source:iso}, {guest size:32768}}, displays:{{hardware:"virtio-gpu-gl-pci", dynamic resolution:true, native resolution:true}}}}
    return "Created. Open UTM, select GlassOS and press Play."
  end tell
end run
A
