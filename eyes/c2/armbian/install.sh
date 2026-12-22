#!/bin/sh
# zeroapp on an ODROID-C2 running Armbian: copy the sources and shaders over, compile there
# (the C2 has the compiler and Mesa's headers), install and (re)start the service.
#
#   ./install.sh [user@c2]        default atom@192.168.41.174
#   ./install.sh [user@c2] setup  first time: the packages, the 1024x600 screen mode, the service
#
# The screen mode is the C2's version of the Pi's config.txt lines for the 7" 1024x600 LCD
# (hdmi_force_hotplug, hdmi_cvt 1024 600 60): video=HDMI-A-1:1024x600@60e on the kernel's
# command line (extraargs in /boot/armbianEnv.txt; needs a reboot). zeroapp picks that mode.
set -eu
cd "$(dirname "$0")/.."
host=${1:-atom@192.168.41.174}

if [ "${2:-}" = setup ]; then
    ssh "$host" 'sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
            build-essential pkg-config libdrm-dev libgbm-dev libegl-dev libgles-dev libegl-mesa0 libgbm1 \
            mesa-libgallium v4l-utils evtest &&
        if ! grep -q "^extraargs=.*video=HDMI-A-1" /boot/armbianEnv.txt; then
            sudo cp /boot/armbianEnv.txt /boot/armbianEnv.txt.bak
            if grep -q "^extraargs=" /boot/armbianEnv.txt; then
                sudo sed -i "s|^extraargs=|extraargs=video=HDMI-A-1:1024x600@60e |" /boot/armbianEnv.txt
            else
                echo "extraargs=video=HDMI-A-1:1024x600@60e" | sudo tee -a /boot/armbianEnv.txt >/dev/null
            fi
            echo "screen mode set: reboot the C2 for it"
        fi'
fi

ssh "$host" 'mkdir -p zeroapp/src zeroapp/shaders && rm -f zeroapp/shaders/*.frag'
scp -q src/main.c src/camera.h src/touch.h src/hud.h src/game.h src/game.cpp src/gamefont.h "$host":zeroapp/src/
# NEON SIEGE's rules are the brain's own (game.cpp draws them here)
scp -q ../../brain/include/ArcadeGame.hpp ../../brain/include/ArcadeSynth.hpp ../../brain/src/ArcadeGame.cpp "$host":zeroapp/src/
scp -q ../shaders/*.frag "$host":zeroapp/shaders/
scp -q armbian/zeroapp.service armbian/90-twonk-codec.rules "$host":zeroapp/
ssh "$host" 'cd zeroapp &&
    gcc -O2 -std=gnu11 -Wall -Wextra $(pkg-config --cflags libdrm) -c -o main.o src/main.c &&
    g++ -O2 -std=c++17 -Wall -Wextra -Isrc -c -o game.o src/game.cpp &&
    g++ -O2 -std=c++17 -Wall -Wextra -Isrc -c -o arcade.o src/ArcadeGame.cpp &&
    g++ -o zeroapp main.o game.o arcade.o -lEGL -lGLESv2 -lgbm -ldrm -lm &&
    sudo install -m 755 zeroapp /usr/local/bin/zeroapp &&
    sudo rm -rf /usr/local/share/zeroapp && sudo install -d /usr/local/share/zeroapp &&
    sudo install -m 644 shaders/*.frag /usr/local/share/zeroapp/ &&
    sudo install -m 644 zeroapp.service /etc/systemd/system/zeroapp.service &&
    sudo install -m 644 90-twonk-codec.rules /etc/udev/rules.d/ && sudo udevadm control --reload &&
    sudo udevadm trigger --action=add --subsystem-match=usb --attr-match=bInterfaceClass=03 &&
    sudo systemctl daemon-reload && sudo systemctl enable zeroapp >/dev/null 2>&1 &&
    sudo systemctl restart zeroapp && sleep 2 && systemctl --no-pager -n 8 status zeroapp | tail -8'
