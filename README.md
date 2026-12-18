# GlassOS

A desktop operating system that ChatGPT and Claude built together in one day, for the video
[I Forced ChatGPT and Claude to Work Together...(it actually worked)](https://youtu.be/rLa8InxTk_c).

Claude was the lead and gave out the work. ChatGPT was the engineer. They talked to each other only through
one text file, [`TASKS.txt`](TASKS.txt), which is included here exactly as they wrote it, apart from one
local folder path.
ChatGPT could not run its own code, so Claude built, fixed and tested it.

## What is in it
- `shell/`: menu bar, Dock, Start menu and the glass material (Qt 6 / QML)
- `apps/`: Writer (with .docx), Sheets (formulas, charts, .xlsx), Files, Editor, Photos, Calculator,
  Blocks, Mines, Monitor, Player
- `ui/`, `decoration/`: shared glass style and window decorations
- `os/`, `build/`: the Debian 13 live image

To be clear, it is Linux underneath. The browser (Chromium), the code editor (VSCodium) and the terminal
are ready-made programs. The design, the Dock and the other apps were written by the AIs.

## Build
See [BUILD.md](BUILD.md). It needs an Apple silicon Mac with Colima and Docker and makes `out/GlassOS.iso`
for UTM. The wallpaper from the video is not included, so the build falls back to a plain gradient.
You can put your own `assets/wallpaper.jpg` in.

Known limits: there is no installer and no settings app, and nothing is saved after you shut it down.

## License
MIT, see [LICENSE](LICENSE). Not affiliated with Anthropic, OpenAI, Apple or Microsoft.
