# The C2's hardware H.264 encoder

The S905 has a video encoder (HCODEC). Mainline Linux has no driver for it. This is one: a module for the kernel the C2
runs (Armbian, 6.18), with a V4L2 node that ffmpeg uses as `h264_v4l2m2m`.

    ./install.sh                  # firmware, build on the C2, install, load (also at each start)

Run it again after a kernel update: a module fits one kernel. Without it only the encoder is missing.

    ffmpeg -f rawvideo -pix_fmt nv12 -s 1280x720 -r 30 -i - -c:v h264_v4l2m2m -b:v 4500k -g 60 -f flv rtmp://...

## Firmware

`h264_enc_mc_gx.bin` (8280 bytes, Amlogic's, no licence to pass on) is **not in git**. `fetch-firmware.py` takes it from
khadas/linux at a pinned commit and checks its sha256; on the C2 it is `/lib/firmware/amvenc/h264_enc_mc_gx.bin`.

## Where it comes from

| File | From |
|---|---|
| `vendor_encoder.inc`, `vendor_encoder.h`, `hcodec_regs.h`, `dos_regs.h` | Amlogic's `encoder.c` of their 3.14 kernel (GPL) |
| `amvenc.c`, `amvenc_limits.h`, `amvenc_v4l2.c`, `rc.h` | [s905-hwenc](https://github.com/BondarenkoArtur/s905-hwenc) at `3ea1085` by Artur Bondarenko (GPL), for the S905L |

Changed here for the ODROID-C2:

- the chip is GXBB: Amlogic's own code then leaves out what only later chips have (it is all still in the file), and the
  firmware is the `gx` one. The power, clock and reset sequence and the interrupt (SPI 45) are those of Hardkernel's
  3.14 kernel for this board;
- the device tree node is `amlogic,gxbb-vdec`;
- the 28 MB frame buffer is taken once, when the module loads. Taken at each open it failed once the page cache had
  filled the CMA area (`cma: alloc failed, ret: -16`);
- `v4l2_fh_add` and `v4l2_fh_del` as 6.18 has them.

## What it does

H.264 Baseline without CABAC or B frames, NV12 in, one stream at a time, width a multiple of 32, up to 1920x1088.

Measured on the C2 (December 2026), with c2app running and its frame rate unchanged:

| | |
|---|---|
| Speed, our shaders at 720p | 97 to 121 fps |
| Speed, noise | 58 fps at 720p, 66 at 1024x608, 26 at 1080p |
| Quality at 4.5 Mbit/s, 720p, six shaders | 37 to 59 dB PSNR, 0.8 to 5.4 Mbit/s used |
| An hour of 720p30 with AAC sound, sent as RTMP to the C2 itself | 107,999 frames, none dropped, 64 °C at most, 24 % of one core |
| Stream killed while it runs (10 times), a second one started beside it | the next stream is complete |

A program finds the node by its name (`amvenc_v4l2` in `/sys/class/video4linux/*/name`): its number changes.

### From the GPU to the encoder

Do not read the picture back with `glReadPixels`: a 720p frame costs 55 ms of CPU. The GPU can write NV12 itself into a
buffer both share (GBM on `/dev/dri/card0`, linear, 320x1080 RGBA standing for 1280x720 NV12), which the encoder takes
as `V4L2_MEMORY_DMABUF`. That costs about 1 ms of CPU and 5 ms of GPU a frame, and 9 to 11 ms in the encoder.
It needs the module's `copy_in` at `N` when the stream opens. `tools/nocopy.c` does all of it. ffmpeg cannot.

A picture of noise from edge to edge does not fit any bit rate of a stream: at the coarsest setting it still takes
20 Mbit/s at 720p.
