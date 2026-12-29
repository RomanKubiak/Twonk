# Bluetooth headphones

The master in Bluetooth headphones or a Bluetooth loudspeaker, besides the sound card's outputs.

## Using them

1. CONFIG > AUDIO > PAIR NEW (or CONFIG > CONTROL > BLUETOOTH).
2. Hold the headphones' pairing button till they blink, then SCAN, and PAIR on their card.
3. They play at once. LEVEL is theirs alone; it starts at 50 %. The outputs stay as they are.

They are remembered. At every start, and when they are lost, Twonk looks for them four times, 20 s
apart; later they connect by themselves when they are switched on. DISCONNECT lets them go until they
are connected again; NONE under CONFIG > AUDIO > BLUETOOTH stops playing to them; FORGET (twice) unpairs.

**They are late.** The panel shows by how much: some 100 ms here, and what Bluetooth and the
headphones add. Good for listening to a mix, not for playing keys or pads by. Headphones that have
to be on time go in the sound card.

The sound card is still needed: its clock runs the engine. Without one there is no sound here either.

## In the code

| | |
|---|---|
| `Bluetooth` | BlueZ: finds, pairs, connects; `looksLikeHeadphones` goes by the icon, the device class or the A2DP sink service |
| `BtHeadphones` | thread `headphones` (SCHED_FIFO 40, under the engine): master to BlueALSA |
| `MasterTap` slot 2 | the engine's blocks, without the engine ever waiting |
| `AsrcStream<2>` | the headphones have a clock of their own: resampled to it, nothing dropped or repeated |

Preferences: `bt.headphones` (address), `bt.headphones.name`, `bt.headphones.level`.

## On the Pi

There is no PipeWire on the brain; BlueALSA does the encoding and the radio (Debian's packages
`bluez-alsa-utils` and `libasound2-plugin-bluez`; the codec is SBC). `os/restore.sh` sets it up:

- `bluealsa.service` with `os/etc/systemd/system/bluealsa.service.d/twonk.conf`: only sends (`a2dp-source`).
- `bluealsa-aplay.service` **off**: it would play any phone that connects through the sound card.

Look: `bluealsa-cli list-pcms` (one line while headphones are connected), `journalctl -u twonk | grep headphones`,
`journalctl -u bluealsa`.

GAPS going up: too far away, or the 2.4 GHz band is full. The Pi's Bluetooth and Wi-Fi share an aerial; its Wi-Fi is off.

## Tests

`make run-test_headphones` in `brain/test`. With a virtual sound card (`snd-aloop`) it also listens to
40 s of a sine from an engine whose clock is 0.1 % fast: the command is at the top of the file.
`TWONK_PAD_DEMO=1 ./build.sh screenshot --view settings --settings-tab 0` draws the page with made-up headphones.
