#!/usr/bin/env bash
# Plays a Twonk's sound on this computer: the other end of CONFIG > NETWORK > LAN AUDIO. Needs PipeWire;
# without it, and on Windows: scripture/manual/lan-audio.md.
#   listen.sh                 play it until CTRL+C
#   listen.sh --source        do not play it: a source "Twonk" that a recorder or a DAW can take
#   listen.sh --install ...   the same from every login on, as a user service; --remove ends that
# --port 5004  --latency 20 (milliseconds; more if it crackles)  --rate 48000 (the brain's)  --group 239.x.x.x (sent to many)
# --print: the configuration only.
set -euo pipefail
port=5004 latency=20 rate=48000 class=Stream/Output/Audio group=0.0.0.0 do=run
number() { [[ "${2:-}" =~ ^[0-9]{1,6}$ ]] || { echo "$1 needs a number" >&2; exit 1; }; echo "$2"; }
while [ $# -gt 0 ]; do
    case $1 in
    --source) class=Audio/Source ;;
    --port) port=$(number "$@"); shift ;;
    --latency) latency=$(number "$@"); shift ;;
    --rate) rate=$(number "$@"); shift ;;
    --group) [[ "${2:-}" =~ ^239\.[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}$ ]] || { echo "--group needs an address from 239.0.0.0 on" >&2; exit 1; }; group=$2; shift ;;
    --install|--remove|--print) do=${1#--} ;;
    *) sed -n '2,7s/^# \?//p' "$0"; exit 1 ;;
    esac
    shift
done
unit=$HOME/.config/systemd/user/twonk-lan.service conf=$HOME/.config/twonk/lan-audio.conf
if [ $do = remove ]; then
    systemctl --user disable --now twonk-lan.service || true
    rm -f "$unit" "$conf"; systemctl --user daemon-reload
    exit
fi
command -v pipewire > /dev/null || { echo "no PipeWire on this computer" >&2; exit 1; }
config() {
    cat <<END
context.properties = { log.level = 1 }
context.spa-libs = { audio.convert.* = audioconvert/libspa-audioconvert  support.* = support/libspa-support }
context.modules = [
    { name = libpipewire-module-rt  flags = [ ifexists nofail ] }
    { name = libpipewire-module-protocol-native }
    { name = libpipewire-module-client-node }
    { name = libpipewire-module-adapter }
    { name = libpipewire-module-rtp-source
      args = {
        source.ip = $group
        source.port = $port
        sess.latency.msec = $latency
        sess.ignore-ssrc = true
        sess.media = audio
        audio.format = S24BE
        audio.rate = $rate
        audio.channels = 2
        audio.position = [ FL FR ]
        rtp.payload = 96
        stream.props = { media.class = "$class"  node.name = twonk-lan  node.description = "Twonk"  media.name = "Twonk over the network" }
      }
    }
]
END
}
case $do in
print) config ;;
run)
    t=$(mktemp --suffix=.conf); trap 'rm -f "$t"' EXIT
    config > "$t"
    echo "listening on port $port - CTRL+C ends it"
    pipewire -c "$t" ;;
install)
    mkdir -p "$(dirname "$unit")" "$(dirname "$conf")"
    config > "$conf"
    cat > "$unit" <<END
[Unit]
Description=A Twonk's sound over the network
After=pipewire.service
[Service]
ExecStart=$(command -v pipewire) -c $conf
Restart=on-failure
RestartSec=5
[Install]
WantedBy=default.target
END
    systemctl --user daemon-reload
    systemctl --user enable twonk-lan.service
    systemctl --user restart twonk-lan.service
    echo "it listens on port $port from now on; listen.sh --remove ends that" ;;
esac
