# groovecan C2: fetch the system from the core over TFTP; if that fails, boot this card's copy.
# The core's address can be changed in groovecan.txt on the card (core=...).
# The blue LED on (it is active low): U-Boot runs this script. Linux then makes it blink
# (heartbeat), so: blue off = U-Boot never got here, steady = stuck before Linux, blinking = Linux.
gpio clear GPIOAO_13
setenv core 192.168.41.184
test -n "${devnum}" || setenv devnum 0
if load mmc ${devnum}:1 ${scriptaddr} groovecan.txt; then env import -t ${scriptaddr} ${filesize}; fi

setenv from card
setenv autoload no
setenv netretry once   # no DHCP answer: give up quickly and boot the card
if dhcp; then
    setenv serverip ${core}
    echo "> loading from the core ${core}"
    if tftpboot ${kernel_addr_r} c2/Image && tftpboot ${fdt_addr_r} c2/meson-gxbb-odroidc2.dtb && tftpboot ${ramdisk_addr_r} c2/rootfs.cpio.gz; then
        setenv from net
    fi
fi
if test "${from}" = "card"; then
    echo "> network boot failed, booting the card's copy"
    load mmc ${devnum}:1 ${kernel_addr_r} Image
    load mmc ${devnum}:1 ${fdt_addr_r} meson-gxbb-odroidc2.dtb
    load mmc ${devnum}:1 ${ramdisk_addr_r} rootfs.cpio.gz
fi
setenv bootargs "console=ttyAML0,115200n8 groovecan.core=${core} groovecan.boot=${from} groovecan.card=${devnum}"
booti ${kernel_addr_r} ${ramdisk_addr_r}:${filesize} ${fdt_addr_r}
