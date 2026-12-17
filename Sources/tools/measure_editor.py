#!/usr/bin/env python3
"""실제 편집기의 첫 화면 시간과 최대 메모리를 잰다 (macOS, Linux).

편집기를 가상 터미널(pty)에서 실행해, 실행한 때부터 상태 표시줄이 처음 나올
때까지의 시간을 재고, 키를 넣은 뒤 Ctrl+Q 두 번으로 끝낸다. 최대 메모리는
끝난 자식 프로세스의 ru_maxrss로 읽는다.

사용법: python3 tools/measure_editor.py <terdoc> <문서.tdoc> [횟수]
"""

import os
import pty
import resource
import select
import struct
import sys
import time
import fcntl
import termios

STATUS = '터독터독'.encode('utf-8')  # 상태 표시줄 맨 앞 글자


def read_until(fd, needle, timeout):
  data = b''
  end = time.monotonic() + timeout
  while needle not in data:
    left = end - time.monotonic()
    if left <= 0:
      raise SystemExit('상태 표시줄이 나오지 않음')
    ready, _, _ = select.select([fd], [], [], left)
    if ready:
      data += os.read(fd, 65536)
  return data


def drain(fd, quiet):
  """quiet초 동안 새 출력이 없을 때까지 읽는다."""
  while True:
    ready, _, _ = select.select([fd], [], [], quiet)
    if not ready:
      return
    try:
      if not os.read(fd, 65536):
        return
    except OSError:
      return


def run_once(program, document, keys):
  start = time.monotonic()
  pid, fd = pty.fork()
  if pid == 0:
    os.execv(program, [program, document])
  fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
  read_until(fd, STATUS, 10)
  first = time.monotonic() - start
  for key in keys:
    os.write(fd, key)
    drain(fd, 0.05)
  os.write(fd, b'\x11')  # Ctrl+Q: 저장하지 않았으면 한 번 더 물음
  drain(fd, 0.2)
  os.write(fd, b'\x11')
  drain(fd, 0.2)
  _, status, usage = os.wait4(pid, 0)
  os.close(fd)
  peak = usage.ru_maxrss / (1024 * 1024 if sys.platform == 'darwin' else 1024)
  return first * 1000, peak


def main():
  if len(sys.argv) < 3:
    raise SystemExit(__doc__)
  program, document = sys.argv[1], sys.argv[2]
  times = int(sys.argv[3]) if len(sys.argv) > 3 else 5
  # 한글 입력(디스크 가득참)과 ↓ 30번
  keys = [bytes([c]) for c in b'elxmzmrk rkemrcna'] + [b'\x1b[B'] * 30
  firsts, peaks = [], []
  for _ in range(times):
    first, peak = run_once(program, document, keys)
    firsts.append(first)
    peaks.append(peak)
  size = os.path.getsize(document) / (1024 * 1024)
  print(f'{os.path.basename(document)} {size:.1f}MB, {times}번: '
        f'첫 화면 {min(firsts):.1f}~{max(firsts):.1f}ms '
        f'(가운데 {sorted(firsts)[times // 2]:.1f}ms), '
        f'최대 메모리 {min(peaks):.1f}~{max(peaks):.1f}MB')


if __name__ == '__main__':
  main()
