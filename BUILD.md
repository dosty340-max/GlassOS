# Building GlassOS

```
./build.sh          # writes out/GlassOS.iso
./build.sh clean    # throws away the package cache first
```

Needs an Apple silicon Mac with `brew install colima docker` and about 12 GB of free disk.
The first build takes about 9 minutes, later ones about 5.

How it works:

1. `build.sh` starts its own Colima VM (profile `glassos`), so other Docker work is untouched.
   `colima delete glassos --data` removes it and everything it stored.
2. `build/Dockerfile` is a Debian 13 arm64 container with live-build and the Qt 6 / KDE headers.
3. `build/in-container.sh` compiles `shell/`, adds `os/` and `assets/`, and runs live-build.

| Path | What |
|---|---|
| `os/packages.list` | Debian packages in the image |
| `os/rootfs/` | files copied over the system as they are |
| `os/hooks/` | commands run inside the image during the build |
| `shell/` | menu bar, dock, wallpaper, glass material |
| `design/DESIGN.md` | design system |

Packages come from the current Debian 13 mirrors, so two builds on different days can contain
different security updates.
