#!/bin/sh
# lime-backup.sh - back up critical partitions of a Redmi 9T (lime) over SSH
# from the Linux running on the phone.
#
# Usage: ./lime-backup.sh [phone-ip] [user] [outdir]
# Env:   LIME_SUDO_PASS - sudo password (if not NOPASSWD)
#
# Dumps: boot dtbo persist persistbak modemst1 modemst2 fsg fsgall vbmeta
set -e
IP=${1:-172.16.42.1}
USR=${2:-user}
OUT=${3:-lime-backup-$(date +%Y%m%d-%H%M%S)}
mkdir -p "$OUT"
echo "== backing up $USR@$IP -> $OUT =="

ssh -o StrictHostKeyChecking=accept-new "$USR@$IP" "cat > /tmp/lime-backup.sh" <<'REMOTE'
#!/bin/sh
PARTS="boot dtbo persist persistbak modemst1 modemst2 fsg fsgall vbmeta"
rm -rf /tmp/lime-backup; mkdir -p /tmp/lime-backup
for p in $PARTS; do
    dev=""
    for f in /sys/class/block/*/uevent; do
        if grep -q "PARTNAME=$p$" "$f" 2>/dev/null; then
            d=${f%/uevent}; dev="/dev/${d##*/}"; break
        fi
    done
    if [ -z "$dev" ]; then echo "SKIP $p"; continue; fi
    echo "DUMP $p $dev"
    dd if="$dev" of="/tmp/lime-backup/$p.img" bs=4M 2>/dev/null
done
echo DONE
REMOTE

if [ -n "$LIME_SUDO_PASS" ]; then
    ssh "$USR@$IP" "echo '$LIME_SUDO_PASS' | sudo -S sh /tmp/lime-backup.sh" 2>/dev/null
else
    ssh -t "$USR@$IP" "sudo sh /tmp/lime-backup.sh"
fi

echo "== copying images back =="
scp "$USR@$IP:/tmp/lime-backup/*.img" "$OUT/" || {
    ssh "$USR@$IP" 'ls /tmp/lime-backup' | while read -r f; do
        scp "$USR@$IP:/tmp/lime-backup/$f" "$OUT/"; done
}
( cd "$OUT" && sha256sum *.img > SHA256SUMS )
echo "== done =="; ls -la "$OUT"
