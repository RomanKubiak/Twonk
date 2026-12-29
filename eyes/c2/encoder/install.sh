#!/bin/sh
# The C2's hardware H.264 encoder: fetch its firmware, build the module on the C2, install and load it.
#
#   ./install.sh [user@c2]     default atom@192.168.41.174
#
# To be run again after a kernel update: the module is for one kernel. README.md has the rest.
set -eu
cd "$(dirname "$0")"
host=${1:-atom@192.168.41.174}
python3 fetch-firmware.py
ssh "$host" 'mkdir -p c2encoder; dpkg-query -W -f="\${Status}" ffmpeg 2>/dev/null | grep -q installed && [ -e /lib/modules/$(uname -r)/build ] || {
    v=$(dpkg-query -W -f="\${Version}" linux-image-current-meson64) && sudo apt-get update -q &&
    sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends make gcc ffmpeg "linux-headers-current-meson64=$v"; }'
scp -q Makefile *.c *.h *.inc h264_enc_mc_gx.bin "$host":c2encoder/
ssh "$host" 'cd c2encoder && make -s 2>&1 | grep -E "error|Error" ; test -s amvenc_v4l2.ko &&
    sudo install -D -m 644 h264_enc_mc_gx.bin /lib/firmware/amvenc/h264_enc_mc_gx.bin &&
    sudo install -D -m 644 amvenc_v4l2.ko /lib/modules/$(uname -r)/extra/amvenc_v4l2.ko && sudo depmod &&
    echo amvenc_v4l2 | sudo tee /etc/modules-load.d/twonk-encoder.conf >/dev/null &&
    { ! grep -q "^amvenc_v4l2 " /proc/modules || sudo rmmod amvenc_v4l2; } && sudo modprobe amvenc_v4l2 && sleep 1 &&
    grep -l amvenc_v4l2 /sys/class/video4linux/*/name'
