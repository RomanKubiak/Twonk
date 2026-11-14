#!/bin/bash
# cat_notify.sh — desktop notification on a Plasma box over SSH
# Motion calls it as:
#   on_event_start  /home/atom/cat_notify.sh "%Y-%m-%d %H:%M:%S" %v %D
#   on_picture_save /home/atom/cat_notify.sh "%Y-%m-%d %H:%M:%S" %v %f

set -u

# ---- edit these ----
DESK_USER="atom"
DESK_HOST="192.168.41.112"
DESK_UID="1000"                          # `id -u` on the desktop, usually 1000
SSH_KEY="/var/lib/motion/.ssh/id_ed25519"          # ABSOLUTE path; key of the user Motion runs as
PI_HOST="192.168.41.184"                   # how the DESKTOP reaches the Pi (IP/hostname)
SERVE_ROOT="/media/usb1/motion"       # dir your web server exposes as its root
SERVE_PORT="8000"

# --------------------

TS="${1:-$(date '+%F %T')}"
EVENT="${2:-?}"
ARG3="${3:-}"

# notify-send needs the desktop session's bus — SSH won't carry it over
RENV="XDG_RUNTIME_DIR=/run/user/${DESK_UID} DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/${DESK_UID}/bus DISPLAY=:0"

SSHOPTS="-i $SSH_KEY -o BatchMode=yes -o ConnectTimeout=5"
TARGET="${DESK_USER}@${DESK_HOST}"

if [[ -f "$ARG3" ]]; then
    # Strip the served root to get the path relative to the web server, build the URL
    REL="${ARG3#"$SERVE_ROOT"/}"
    URL="http://${PI_HOST}:${SERVE_PORT}/${REL}"
    BODY="Movement at ${TS} (event #${EVENT})
<a href=\"${URL}\">View caught frame</a>"
else
    BODY="Movement at ${TS} (event #${EVENT})${ARG3:+ ??? ${ARG3}px}"
fi

ssh $SSHOPTS "$TARGET" \
    "${RENV} notify-send -a 'Cat cam' -u critical 'Cat cam' '${BODY}'"
