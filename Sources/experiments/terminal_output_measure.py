#!/usr/bin/env python3
"""제안서의 사전 측정에 사용한 스크립트.

터미널 편집기를 80x24 가상 터미널에서 실행해 첫 화면 출력량, 글자 입력당 출력량,
실제 메모리 사용량을 측정한다. macOS의 vmmap을 사용한다.
macOS의 /usr/bin/nano는 pico를 가리키므로, 이 환경에서 nano로 실행하면 GNU nano가 아니라 pico를 측정한다.

실행: python3 terminal_output_measure.py nano
"""
import fcntl
import os
import pty
import re
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios


def drain(fd, wait):
    """대기 시간 안에 더 오는 출력이 없을 때까지 읽고 바이트 수를 돌려준다."""
    total = 0
    while select.select([fd], [], [], wait)[0]:
        try:
            data = os.read(fd, 65536)
        except OSError:
            break
        if not data:
            break
        total += len(data)
    return total


def measure(editor, path):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "xterm-256color"
        args = ["vim", "-n", "-N", "-u", "NONE", path] if editor == "vim" else [editor, path]
        os.execvp(editor, args)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
    first_screen = drain(fd, 1.5)
    if editor == "vim":
        os.write(fd, b"i")
        drain(fd, 0.3)

    keys = 200
    total = 0
    for key in range(keys):
        os.write(fd, b"a" if (key + 1) % 60 else b"\r")
        total += drain(fd, 0.02)
    total += drain(fd, 0.3)

    report = subprocess.run(["vmmap", "--summary", str(pid)], capture_output=True, text=True).stdout
    found = re.search(r"Physical footprint:\s*(\S+)", report)
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    os.close(fd)
    return first_screen, total / keys, found.group(1) if found else "?"


def main():
    editor = sys.argv[1]
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "sample.txt")
        for _ in range(3):
            open(path, "w").close()
            first_screen, per_key, footprint = measure(editor, path)
            print(f"{editor}: 첫 화면 {first_screen} B, 글자당 {per_key:.1f} B, 메모리 {footprint}")


if __name__ == "__main__":
    main()
