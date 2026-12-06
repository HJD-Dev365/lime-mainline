#!/bin/sh
# lime-uart-log.sh - capture the debug UART of the Redmi 9T (lime).
#
# UART pads: T (phone TX, 1.8V) and R (phone RX, 1.8V) on the mainboard.
#   phone T -> USB-TTL RX
#   phone R -> USB-TTL TX via 1k/1k divider (only needed to send)
#   GND     -> GND
#
# Usage: ./lime-uart-log.sh [seconds] [output-file]
set -e
SECS=${1:-60}
OUT=${2:-lime-uart-$(date +%Y%m%d-%H%M%S).log}
DEV=""
for d in /dev/ttyUSB* /dev/ttyACM*; do
    [ -e "$d" ] && { DEV=$d; break; }
done
if [ -z "$DEV" ]; then
    echo "error: no USB serial adapter (/dev/ttyUSB* or /dev/ttyACM*)" >&2
    exit 1
fi
echo "== capturing $DEV @115200 8N1 for ${SECS}s -> $OUT =="
python3 - "$DEV" "$SECS" "$OUT" <<'PYINNER'
import os, sys, termios, time, select
dev, secs, out = sys.argv[1], float(sys.argv[2]), sys.argv[3]
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = 0; a[1] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
a[3] = 0
sp = termios.B115200
a[4] = sp; a[5] = sp
a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
termios.tcsetattr(fd, termios.TCSANOW, a)
start = time.time(); last = start; total = 0
with open(out, 'wb') as f:
    while time.time() - start < secs:
        r, _, _ = select.select([fd], [], [], 0.2)
        if not r:
            continue
        try:
            data = os.read(fd, 8192)
        except BlockingIOError:
            continue
        if not data:
            continue
        now = time.time()
        if now - last > 0.5:
            f.write(('\n--- gap %.1fs ---\n' % (now - last)).encode())
        f.write(data); f.flush()
        last = now; total += len(data)
os.close(fd)
print("captured %d bytes" % total)
PYINNER
echo "== done: $OUT =="
