"""Host <-> xv6 bridge: runs xv6 in QEMU, sends fixed shell commands,
captures output up to the next shell prompt, errors out on timeout."""
import os, shutil, subprocess, threading, time
from pathlib import Path


class BridgeError(Exception):
    pass


class Xv6Bridge:
    def __init__(self, root, rawlog=None, cpus=1):
        self.root = Path(root)
        self.cpus = cpus
        self.rawlog = open(rawlog, "w") if rawlog else None
        self.buf = ""
        self.cv = threading.Condition()
        self.p = None

    def start(self, timeout=60):
        img = self.root / "agent_run.img"  # disposable disk copy
        shutil.copyfile(self.root / "fs.img", img)
        cmd = ["qemu-system-riscv64", "-machine", "virt", "-bios", "none",
               "-kernel", str(self.root / "kernel/kernel"), "-m", "128M",
               "-smp", str(self.cpus), "-nographic",
               "-global", "virtio-mmio.force-legacy=false",
               "-drive", f"file={img},if=none,format=raw,id=x0",
               "-device", "virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0"]
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, bufsize=0)
        threading.Thread(target=self._reader, daemon=True).start()
        self._wait_prompt(timeout)

    def _reader(self):
        fd = self.p.stdout.fileno()
        while True:
            try:
                data = os.read(fd, 4096)
            except OSError:
                break
            if not data:
                break
            txt = data.decode(errors="replace")
            if self.rawlog:
                self.rawlog.write(txt)
                self.rawlog.flush()
            with self.cv:
                self.buf += txt
                self.cv.notify_all()

    def _wait_prompt(self, timeout):
        end = time.time() + timeout
        with self.cv:
            while not (self.buf.endswith("$ ") and "\n" in self.buf):
                left = end - time.time()
                if left <= 0:
                    raise BridgeError("timeout waiting for shell prompt; "
                                      "partial output: " + repr(self.buf[-200:]))
                if self.p.poll() is not None:
                    raise BridgeError("QEMU exited unexpectedly")
                self.cv.wait(min(left, 0.5))
            return self.buf

    def run(self, cmd, timeout=30):
        """Send ONE fixed command line; return its cleaned output."""
        if "\n" in cmd or len(cmd) > 100:
            raise BridgeError(f"refusing malformed command ({len(cmd)} chars; max 100, xv6 console line is 128)")
        with self.cv:
            self.buf = ""
        for ch in (cmd + "\n").encode():   # paced: avoid UART FIFO overflow
            self.p.stdin.write(bytes([ch]))
            self.p.stdin.flush()
            time.sleep(0.003)
        raw = self._wait_prompt(timeout)
        t = raw.replace("\r", "")
        if t.endswith("$ "):
            t = t[:-2]
        lines = t.split("\n")
        if lines and lines[0].strip() == cmd.strip():
            lines = lines[1:]
        return "\n".join(lines).strip()

    def stop(self):
        try:
            self.p.stdin.write(b"\x01x")  # Ctrl-A x quits QEMU
            self.p.stdin.flush()
            self.p.wait(timeout=5)
        except Exception:
            self.p.kill()
