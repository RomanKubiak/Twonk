# The brain's files on the network

One SMB (CIFS) share, `twonk`, for putting files into the brain and taking them out from a desktop, while it plays.

| Folder | What | On the brain | Seen by the app |
|---|---|---|---|
| `DX7` | cartridges for DEXED, `.syx` | `~/twonk/cartridges` | in a few seconds |
| `FV-1` | programs for the 99€ rack's [FV-1](cells/modular.md), `.spn`, `.bin`, `.hex` | `~/twonk/fv1` | in a few seconds, also when saved again |
| `AVR` | programs for the [AVR](cells/avr.md), `.hex` for an Arduino Uno or Nano | `~/twonk/avr` | in two seconds, also when saved again |
| `CELLS` | the instruments' and effects' programs, and in `99E` your own modules for the 99€ rack, [a folder each](cells/modular-folder.md) | `~/twonk/cells` | in a second, also when saved again |
| `LOOPS` | `.wav` for the LOOPER's and the SLICER's lists, here or one folder down; `racks/`, the looper's saved racks | `/media/ssd/twonk/loops` | in a few seconds |
| `SLICER` | the slicer's kit as it is now: `sample.wav`, `kit.json` | `/media/ssd/twonk/slicer` | only as the app starts; it writes them after every change |

The user is `twonk`: for the share alone, without a shell. What is written belongs to `atom`, as whom the app runs.

## Mounting it

    sudo apt install cifs-utils
    sudo mkdir -p /mnt/twonk
    sudo mount -t cifs //192.168.41.184/twonk /mnt/twonk -o username=twonk,uid=$(id -u),gid=$(id -g)

Each time the desktop starts: a line in its `/etc/fstab`, and the password in a file only root can read
(`/etc/twonk.cred`, `chmod 600`: `username=twonk` and `password=...`, a line each):

    //192.168.41.184/twonk  /mnt/twonk  cifs  credentials=/etc/twonk.cred,uid=1000,gid=1000,nofail,_netdev,x-systemd.automount  0  0

A file manager opens `smb://192.168.41.184/twonk` (Windows `\\192.168.41.184\twonk`). The brain does not announce itself.

## Setting it up

    brain/build.sh install-share atom@192.168.41.184
    ssh -t atom@192.168.41.184 sudo smbpasswd -a twonk     # the first time, and to change the password

It installs Samba, [smb.conf](../../brain/os/etc/samba/smb.conf) and [twonk-share](../../brain/os/usr/local/sbin/twonk-share),
which makes the folder. The password is on the brain only, not in this repository.

- `/srv/twonk` holds links to where the app keeps things, so nothing was moved. It takes no files itself.
- SMB 3 on port 445 only; no guests, no NetBIOS.
- `numbers.txt` in DX7, FV-1 and AVR says which number each file has, by which sessions know it. The share does not show it.
- CELLS is the whole folder of the cells: leave alone what is not in `99E`, an update writes it again. Whoever has the share's password can run
  programs on the brain through it: that is what a module is.
- LOOPS and SLICER are on the USB drive: they are empty or missing while it is away, and what the app saves then goes to its data
  folder ([os.md](os.md)).
- Copying comes after everything else for the processor and the disk
  ([twonk.conf](../../brain/os/etc/systemd/system/smbd.service.d/twonk.conf)). 60 MB went over at 108 MB/s.
