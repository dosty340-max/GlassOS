#!/usr/bin/env python3
"""Headless test VM for out/GlassOS.iso (QEMU arm64, hardware virtualisation).

  tests/vm.py start [WxH] [--disk]  boot the ISO and wait for the desktop
  tests/vm.py shot NAME             screenshots/<date>-NAME.png
  tests/vm.py sh 'COMMAND'          run as root in the guest, print the output
  tests/vm.py move X Y | click X Y  pointer, in screen pixels
  tests/vm.py rclick X Y | drag X Y X2 Y2
  tests/vm.py key meta_l-spc        press a key chord (QEMU key names)
  tests/vm.py push FILE GUESTPATH   copy a file into the guest
  tests/vm.py stop
"""
import base64, datetime, json, os, pathlib, socket, subprocess, sys, tempfile, threading, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
RUN = pathlib.Path(tempfile.gettempdir()) / "glassos-vm"  # short path: unix sockets allow ~100 chars
FIRMWARE = "/opt/homebrew/share/qemu/edk2-aarch64-code.fd"


def qmp(*commands):
    s = socket.socket(socket.AF_UNIX)
    s.connect(str(RUN / "qmp"))
    f = s.makefile("rw")
    f.readline()
    result = None
    for name, args in (("qmp_capabilities", {}), *commands):
        f.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        f.flush()
        while True:
            reply = json.loads(f.readline())
            if "error" in reply:
                sys.exit(f"QMP {name}: {reply['error']['desc']}")
            if "return" in reply:
                result = reply["return"]
                break
    s.close()
    return result


def sh(command, timeout=60):
    """Run a command in the guest's serial root shell. Returns (exit code, output) or None on timeout."""
    s = socket.socket(socket.AF_UNIX)
    s.connect(str(RUN / "serial"))
    s.settimeout(1)
    mark = f"END{time.time_ns()}"
    data = base64.b64encode(command.encode()).decode()
    s.sendall(b"stty -echo -onlcr 2>/dev/null\n")
    for i in range(0, len(data), 900):  # the tty line buffer is 4096 bytes
        s.sendall(f"printf %s {data[i:i+900]} {'>' if i == 0 else '>>'} /run/cmd.b64\n".encode())
        time.sleep(0.01)
    s.sendall(f"echo {mark[:3]}''{mark[3:]}; base64 -d /run/cmd.b64 | bash 2>&1; echo {mark[:3]}''{mark[3:]} ${{PIPESTATUS[1]}}\n".encode())
    out, end = "", time.time() + timeout
    while time.time() < end:
        try:
            out += s.recv(65536).decode(errors="replace")
        except TimeoutError:
            pass
        parts = out.split(mark)
        if len(parts) >= 3 and "\n" in parts[2]:
            return int(parts[2].split()[0] or 0), parts[1].strip("\r\n")
    return None


def screen_size():
    return json.loads((RUN / "size").read_text())


def pointer(x, y, *buttons, button="left"):
    w, h = screen_size()
    move = [{"type": "abs", "data": {"axis": a, "value": int(v * 32767 / m)}} for a, v, m in (("x", x, w), ("y", y, h))]
    qmp(("input-send-event", {"events": move}))
    for down in buttons:
        time.sleep(0.06)
        qmp(("input-send-event", {"events": [{"type": "btn", "data": {"button": button, "down": down}}]}))


def start(args):
    size = next((a for a in args if "x" in a and a[0].isdigit()), "1920x1200")
    w, h = map(int, size.split("x"))
    if (RUN / "pid").exists():
        stop()
    RUN.mkdir(exist_ok=True)
    (RUN / "size").write_text(json.dumps([w, h]))
    cmd = ["qemu-system-aarch64", "-M", "virt", "-accel", "hvf", "-cpu", "host", "-smp", "6", "-m", "4096",
           "-drive", f"if=pflash,format=raw,readonly=on,file={FIRMWARE}",
           "-device", f"virtio-gpu-pci,xres={w},yres={h}", "-display", "none",
           "-device", "qemu-xhci", "-device", "usb-kbd", "-device", "usb-tablet",
           "-nic", "user,model=virtio-net-pci",
           "-drive", f"if=none,id=cd,format=raw,readonly=on,file={ROOT / 'out/GlassOS.iso'}",
           "-device", "usb-storage,drive=cd,bootindex=0",
           "-fw_cfg", "name=opt/glassos/debug,string=1",
           "-serial", f"unix:{RUN / 'serial'},server=on,wait=off", "-qmp", f"unix:{RUN / 'qmp'},server=on,wait=off"]
    if "--disk" in args:
        disk = RUN / "disk.qcow2"
        subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", disk, "32G"], check=True)
        cmd += ["-drive", f"if=virtio,format=qcow2,file={disk}"]
    p = subprocess.Popen(cmd, stdout=(RUN / "log").open("w"), stderr=subprocess.STDOUT, start_new_session=True)
    (RUN / "pid").write_text(str(p.pid))
    t = time.time()
    while time.time() - t < 180:
        time.sleep(2)
        if p.poll() is not None:
            sys.exit((RUN / "log").read_text())
        r = sh("pgrep -x glass-shell", 3)
        if r and r[0] == 0:
            time.sleep(4)
            print(f"desktop up after {time.time() - t:.0f} s")
            return
    sys.exit("desktop did not come up in 180 s, take a 'shot' to see why")


def stop():
    try:
        qmp(("quit", {}))
    except (OSError, ValueError):
        pass
    (RUN / "pid").unlink(missing_ok=True)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    verb, args = sys.argv[1], sys.argv[2:]
    if verb == "start":
        start(args)
    elif verb == "stop":
        stop()
    elif verb == "shot":
        out = ROOT / "screenshots" / f"{datetime.date.today()}-{args[0]}.png"
        qmp(("screendump", {"filename": str(out), "format": "png"}))
        print(out)
    elif verb == "sh":
        r = sh(args[0], 120)
        if r is None:
            sys.exit("guest did not answer")
        print(r[1])
        sys.exit(r[0])
    elif verb == "push":
        data = pathlib.Path(args[0]).read_bytes()
        with socket.create_server(("127.0.0.1", 0)) as server:  # the guest sees the host as 10.0.2.2
            def serve():
                with server.accept()[0] as c:
                    c.sendall(data)
            threading.Thread(target=serve, daemon=True).start()
            port = server.getsockname()[1]
            r = sh(f"cat < /dev/tcp/10.0.2.2/{port} > {args[1]} && [ $(stat -c %s {args[1]}) = {len(data)} ]", 120)
        sys.exit(r[0] if r else 1)
    elif verb in ("move", "click"):
        pointer(int(args[0]), int(args[1]), *((True, False) if verb == "click" else ()))
    elif verb == "rclick":
        pointer(int(args[0]), int(args[1]), True, False, button="right")
    elif verb == "drag":
        x, y, x2, y2 = map(int, args)
        pointer(x, y, True)
        for i in range(1, 21):
            time.sleep(0.03)
            pointer(x + (x2 - x) * i // 20, y + (y2 - y) * i // 20)
        time.sleep(0.4)
        pointer(x2, y2, False)
    elif verb == "key":
        qmp(("send-key", {"keys": [{"type": "qcode", "data": k} for k in args[0].split("-")]}))
    else:
        sys.exit(__doc__)


main()
