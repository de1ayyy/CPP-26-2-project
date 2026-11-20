#!/usr/bin/env python3
"""제안서의 차별점 비교에 사용한 스크립트.

기본 설정의 vim에 글자를 입력한 뒤 신호로 종료하고, 복구 파일에서 되살아나는 글자 수를 센다.
SIGKILL은 프로그램이 저장할 틈 없이 멈추는 경우를, SIGHUP은 터미널 연결이 끊긴 경우를 재현한다.

실행: python3 vim_crash_recovery.py
"""
import fcntl
import os
import pty
import select
import signal
import struct
import subprocess
import tempfile
import termios

REPEAT = 3
CASES = [
    (signal.SIGKILL, 50, 0),
    (signal.SIGKILL, 150, 0),
    (signal.SIGKILL, 199, 0),
    (signal.SIGKILL, 250, 0),
    (signal.SIGKILL, 450, 0),
    (signal.SIGKILL, 50, 5),
    (signal.SIGHUP, 150, 0),
    (signal.SIGHUP, 450, 0),
]


def drain(fd, wait):
    """대기 시간 안에 더 오는 출력이 없을 때까지 읽어서 버린다."""
    while select.select([fd], [], [], wait)[0]:
        try:
            if not os.read(fd, 65536):
                break
        except OSError:
            break


def recovered_chars(sig, chars, wait):
    with tempfile.TemporaryDirectory() as folder:
        pid, fd = pty.fork()
        if pid == 0:
            os.environ["TERM"] = "xterm-256color"
            os.chdir(folder)
            os.execvp("vim", ["vim", "-N", "-u", "NONE", "report.txt"])
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
        drain(fd, 0.5)

        os.write(fd, b"i")
        drain(fd, 0.05)
        for _ in range(chars):
            os.write(fd, b"a")
            drain(fd, 0.002)
        drain(fd, wait or 0.05)

        os.kill(pid, sig)
        if sig != signal.SIGKILL:
            drain(fd, 0.5)  # SIGHUP을 받은 vim이 복구 파일을 쓸 시간을 준다.
        os.waitpid(pid, 0)
        os.close(fd)

        subprocess.run(
            ["vim", "-N", "-u", "NONE", "-es", "-r", "report.txt", "-c", "w! recovered.txt", "-c", "qa!"],
            cwd=folder, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)
        path = os.path.join(folder, "recovered.txt")
        return open(path).read().count("a") if os.path.exists(path) else 0


def main():
    for sig, chars, wait in CASES:
        results = [recovered_chars(sig, chars, wait) for _ in range(REPEAT)]
        print(f"{signal.Signals(sig).name}: 입력 {chars}자, 종료 전 대기 {wait}초, 복구 {results}")


if __name__ == "__main__":
    main()
