#!/bin/sh
# lime has no working RTC battery-backed clock: after every boot the system
# time is 1970, which breaks TLS/HTTPS (and therefore the browser and apk).
# One-shot sync: HTTP Date header from a few plain-HTTP hosts, then a
# one-shot NTP fallback.  No-op if the clock already looks sane.
# Called by /etc/local.d/time-sync.start (with retries) and by the
# NetworkManager dispatcher (when a connection comes up).
year=$(date +%Y)
[ "$year" -ge 2024 ] && exit 0

python3 - <<'PY' 2>/dev/null
import email.utils, subprocess, urllib.request

urls = ("http://www.baidu.com", "http://mirrors.ustc.edu.cn",
        "http://connectivitycheck.gstatic.com/generate_204",
        "http://www.cloudflare.com")
for url in urls:
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "lime-time-sync"})
        with urllib.request.urlopen(req, timeout=6) as r:
            date = r.headers.get("Date")
        ts = int(email.utils.parsedate_to_datetime(date).timestamp())
        if ts > 1700000000:
            subprocess.run(["date", "-s", "@%d" % ts], check=False)
            break
    except Exception:
        continue
PY

# fallback: one-shot NTP (best effort; pool.ntp.org has both A and AAAA)
if [ "$(date +%Y)" -lt 2024 ] && command -v chronyd >/dev/null 2>&1; then
    chronyd -q -t 12 'server pool.ntp.org iburst' >/dev/null 2>&1 || true
fi
exit 0
