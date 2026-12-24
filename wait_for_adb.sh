#!/usr/bin/env bash
set -euo pipefail

IP="${1:-192.168.1.51}"
PORT="${2:-5555}"
INTERVAL="${3:-1}"
TARGET="${IP}:${PORT}"

echo "Polling wireless ADB on ${TARGET} every ${INTERVAL}s (Ctrl+C to stop)..."

attempt=0
while true; do
    attempt=$((attempt + 1))

    if nc -z -G 1 "$IP" "$PORT" >/dev/null 2>&1; then
        echo ""
        echo "[$(date '+%H:%M:%S')] Port ${PORT} is OPEN on ${IP} (attempt #${attempt})! Connecting..."
        adb connect "$TARGET"
        adb devices -l
        exit 0
    fi

    printf '\r[%s] Attempt #%d: %s not open yet...' "$(date '+%H:%M:%S')" "$attempt" "$TARGET"
    sleep "$INTERVAL"
done
