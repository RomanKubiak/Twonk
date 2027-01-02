# LAN AUDIO: the sound on a computer

The brain can send its mix over the network to a computer, to hear it on the computer's speakers or to record it there. It is the sound as
it goes to the brain's own outputs: stereo, 24 bits, not compressed. It takes 2.5 Mbit/s.

- [On the brain](#on-the-brain)
- [Linux](#linux): with PipeWire, or with VLC
- [Windows](#windows): with VLC or ffplay
- [Recording it](#recording-it), [several computers](#several-computers), [if you hear nothing](#if-you-hear-nothing)

You need a network cable on both sides. Over Wi-Fi it works, but it crackles. Both have to be in the same network: it does not pass a router or
go through the internet. It is not encrypted either, so whoever is in that network can listen.

## On the brain

![CONFIG > NETWORK](images/config-network.png)

1. Set up the computer first, as below, and find its address.
2. Go to **CONFIG > NETWORK**, to the part **LAN AUDIO**.
3. Tap **TO COMPUTER** and type the address, for example `192.168.1.5`. Only numbers, no names. For a port other than 5004:
   `192.168.1.5:6000`.
4. Tap **SEND THE MASTER**. It starts again by itself each time the brain is switched on, until you tap **STOP SENDING**.

| The line under the button | means |
|---|---|
| OFF | nothing is sent |
| SENDING TO 192.168.1.5:5004 48.0 KHZ 2.5 MBIT/S | it is on its way. That says nothing about whether the computer lets it in |
| ... 12 LOST | the brain's network did not take so many packets. A few are nothing to worry about |
| NOT SENDING | why is beside it, for example *only within the local network*: the address is one of the internet |
| NOTHING LISTENS THERE YET | the computer is there, but no program is listening. It says to start `listen.sh`, which is for Linux: on Windows start VLC or ffplay |

The address must stay the same. Most routers can give a computer a fixed one; look for *DHCP reservation* or *static lease*.

## Linux

### With PipeWire

Most distributions of the last years play their sound through PipeWire. `pipewire --version` shows whether yours has it. This way has
the shortest delay, about 25 ms, and keeps in time with the brain for as long as it runs.

1. Copy [listen.sh](../../brain/tools/lan-audio/listen.sh) to the computer.
2. Run it. It plays what arrives until you press CTRL+C:

   ```sh
   chmod +x listen.sh
   ./listen.sh
   ```

3. `hostname -I` shows the computer's address. If there are several, take the one that begins like the brain's.
4. If there is a firewall, let it in:

   ```sh
   sudo ufw allow 5004/udp                                                          # Ubuntu, Mint
   sudo firewall-cmd --permanent --add-port=5004/udp && sudo firewall-cmd --reload  # Fedora, openSUSE
   ```

5. Switch the sending on [at the brain](#on-the-brain).

| | |
|---|---|
| `./listen.sh` | plays it. In the volume settings it is called **Twonk**, and you can choose its output there |
| `./listen.sh --source` | does not play it, but makes an input called **Twonk**, like a microphone, for a recorder or a DAW |
| `./listen.sh --install` | plays it from every login on. Also with `--source` |
| `./listen.sh --remove` | ends that |
| `--latency 40` | waits 40 ms before playing instead of 20. For when it crackles. Bluetooth headphones need some 200; it finds that out by itself and says so |
| `--rate 44100` | when the brain does not run at 48 kHz. It says what it runs at |
| `--port 6000` | another port. Put the same one after the address on the brain |

### Without PipeWire

Install VLC and take the file [twonk.sdp](../../brain/tools/lan-audio/twonk.sdp), which tells a player what arrives:

```sh
vlc --network-caching=100 twonk.sdp
```

`--network-caching` is the delay in milliseconds. The rest is as above: address, firewall, sending.

## Windows

There is no driver to install. A player listens, and a small text file tells it what arrives.

### 1. The file

Save [twonk.sdp](../../brain/tools/lan-audio/twonk.sdp) in your folder Documents. Or make it yourself with Notepad:

```
v=0
o=- 0 0 IN IP4 127.0.0.1
s=Twonk
c=IN IP4 0.0.0.0
t=0 0
m=audio 5004 RTP/AVP 96
a=rtpmap:96 L24/48000/2
```

Nothing in it has to be changed. When you save, set *Save as type* to **All files**, or Notepad calls it `twonk.sdp.txt`. If the brain
does not run at 48 kHz, put its rate in place of `48000`.

### 2. The player

Both of these work. Install one from a PowerShell window:

| | Install | Good for |
|---|---|---|
| **VLC** | `winget install VideoLAN.VLC` | listening for hours, and choosing the output |
| **ffplay** | `winget install Gyan.FFmpeg`, then open a new window | a shorter delay. Over hours the delay can grow: start it again then |

Start it in PowerShell:

```powershell
cd $HOME\Documents
& "C:\Program Files\VideoLAN\VLC\vlc.exe" --network-caching=100 twonk.sdp
```

or

```powershell
cd $HOME\Documents
ffplay -nodisp -fflags nobuffer -flags low_delay -protocol_whitelist file,udp,rtp twonk.sdp
```

If Documents is kept in OneDrive, go to the folder where you saved the file instead. `--network-caching` is VLC's delay in milliseconds: more
if it crackles. Opening the file by a double click works too, but VLC then waits a whole second. Q or CTRL+C ends ffplay.

### 3. The firewall

The first time, Windows asks whether the player may use the network. Tick **Private networks** and allow it.

If it does not ask, or you still hear nothing, open PowerShell **as administrator** and allow the port:

```powershell
New-NetFirewallRule -DisplayName "Twonk LAN audio" -Direction Inbound -Protocol UDP -LocalPort 5004 -RemoteAddress LocalSubnet -Action Allow
```

`Remove-NetFirewallRule -DisplayName "Twonk LAN audio"` takes it back.

If you once answered the question with Cancel, Windows keeps a rule that blocks the player, and it wins over this one. Open *Windows Defender
Firewall > Allow an app through the firewall*, find the player and tick **Private**.

### 4. The address

`ipconfig` shows it: the line **IPv4 Address** under the Ethernet adapter. Type it [at the brain](#on-the-brain) and switch the sending on.

### From every login on

Press Windows+R and type `shell:startup`. Make a shortcut in the folder that opens, with this as its target (put your user name in):

```
"C:\Program Files\VideoLAN\VLC\vlc.exe" --qt-start-minimized --network-caching=100 "C:\Users\YOU\Documents\twonk.sdp"
```

### Into a DAW

Windows has no input for what a player plays, so a virtual cable goes between, for example [VB-CABLE](https://vb-audio.com/Cable/):

1. Install it and restart the computer.
2. In VLC choose *Audio > Audio Device > CABLE Input*.
3. In the DAW choose *CABLE Output* as the input.
4. Set both ends of the cable to 48000 Hz in the Windows sound settings, or it is converted twice.

## Recording it

On Linux any recorder can take the input **Twonk** that `./listen.sh --source` makes.

FFmpeg writes a file without any of that, the same on Linux and Windows:

```sh
ffmpeg -protocol_whitelist file,udp,rtp -i twonk.sdp -c:a pcm_s24le twonk.wav
```

Q ends it. Only one program can listen on a port, so close the player first.

## Several computers

The brain can send to a group that any computer can join:

1. On the brain type a group's address instead of a computer's: `239.10.10.10`.
2. On Linux with PipeWire run `./listen.sh --group 239.10.10.10`.
3. With VLC, ffplay or FFmpeg change one line in `twonk.sdp`: `c=IN IP4 239.10.10.10/1`.

The brain sends it once, however many listen. Simple switches pass it to every socket, and Wi-Fi handles it badly: keep it to cables.
NOTHING LISTENS THERE YET is never shown for a group.

## If you hear nothing

Go through these in order:

1. The line on the brain says **SENDING**, and the music plays there.
2. The address is the computer's: compare it with `hostname -I` or `ipconfig`. It may have changed since yesterday.
3. Only one program is listening. A second one on the same port gets nothing or an error.
4. The firewall lets UDP port 5004 in. To try, switch it off for a moment, and on again.
5. A VPN on the computer is off. Many of them cut it off from its own network.
6. Does it arrive at all? On Linux `sudo tcpdump -ni any udp port 5004` shows a line for each packet, hundreds a second. On Windows
   Wireshark does it, with the filter `udp.port == 5004`. If they arrive and you hear nothing, it is the player or its output. If none
   arrive, it is the address or the network.

| If | then |
|---|---|
| it crackles | a cable instead of Wi-Fi, then a longer delay: `--latency 40`, `--network-caching=200` |
| it is too high or too low | the rate is wrong: `--rate`, or the number in `twonk.sdp`, must be what the brain says |
| the log repeats *Delay to device is higher than the target buffer size*, and nothing is heard | an older `listen.sh` with Bluetooth headphones. Take the new one and run it again, with `--install` if you had |
| it stays late after you changed from Bluetooth headphones to speakers | start it again: `systemctl --user restart twonk-lan` if it is installed |
| it is too late to play along | that is the delay of the player. Play along with the brain's own outputs, and use this for listening and recording |
| you hear an echo | the brain's own speakers are on as well |

What is in the packets: [the developer's page](../brain/lan-audio.md).
