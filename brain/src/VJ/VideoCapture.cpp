#include "VideoCapture.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <csetjmp>
#include <jpeglib.h>
#endif

/// @file VideoCapture.cpp
/// @brief The capture thread: V4L2, the conversions and the measuring.

VideoCapture::~VideoCapture()
{
    stop();
}

void VideoCapture::start(const std::string& device)
{
    if (thread.joinable()) return;
    wanted = device;
    quit = false;
    thread = std::thread([this] { run(); });
}

void VideoCapture::stop()
{
    quit = true;
    if (thread.joinable()) thread.join();
    std::lock_guard<std::mutex> guard(lock);
    state.open = false;
}

namespace {
double secondsNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace

bool VideoCapture::latest(std::vector<std::uint8_t>& rgba, int& width, int& height, std::uint64_t& seen) const
{
    rgbaAsked = secondsNow();   // the RGBA is wanted: made for the next second's frames
    std::lock_guard<std::mutex> guard(lock);
    if (rgbaSequence == seen || frame.empty()) return false;
    rgba = frame;
    width = state.width;
    height = state.height;
    seen = rgbaSequence;
    return true;
}

bool VideoCapture::latestYuyv(std::vector<std::uint8_t>& yuyv, int& width, int& height, std::uint64_t& seen) const
{
    std::lock_guard<std::mutex> guard(lock);
    if (sequence == seen || raw.empty()) return false;
    yuyv = raw;
    width = state.width;
    height = state.height;
    seen = sequence;
    return true;
}

VideoCapture::Status VideoCapture::status() const
{
    std::lock_guard<std::mutex> guard(lock);
    return state;
}

#ifndef __linux__
void VideoCapture::run()
{
    std::lock_guard<std::mutex> guard(lock);
    state.error = "video capture needs Linux (V4L2)";
}
#else

namespace {

int xioctl(int fd, unsigned long request, void* arg)
{
    int r;
    do r = ioctl(fd, request, arg);
    while (r == -1 && errno == EINTR);
    return r;
}

/// @brief The first capture device that is a USB (UVC) one - not the Pi's codecs or ISP.
std::string findGrabber(std::string& card)
{
    for (int n = 0; n < 64; ++n) {
        const std::string path = "/dev/video" + std::to_string(n);
        const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK);
        if (fd < 0) continue;
        v4l2_capability cap{};
        const bool ok = xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0;
        ::close(fd);
        if (!ok) continue;
        const std::uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
        if (!(caps & V4L2_CAP_VIDEO_CAPTURE) || !(caps & V4L2_CAP_STREAMING)) continue;
        if (std::strcmp(reinterpret_cast<const char*>(cap.driver), "uvcvideo") != 0) continue;
        card = reinterpret_cast<const char*>(cap.card);
        return path;
    }
    return "";
}

/// @brief The size to ask for: the composite picture whole if the grabber offers it (PAL
///        720 x 576, then NTSC 720 x 480), else the largest of the usual ones it has.
void pickSize(int fd, std::uint32_t& width, std::uint32_t& height)
{
    static const std::pair<std::uint32_t, std::uint32_t> wanted[] = {{720, 576}, {720, 480}, {640, 480}, {480, 320}, {320, 240}};
    std::vector<std::pair<std::uint32_t, std::uint32_t>> offered;
    v4l2_frmsizeenum size{};
    size.pixel_format = V4L2_PIX_FMT_YUYV;
    for (size.index = 0; xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &size) == 0; ++size.index)
        if (size.type == V4L2_FRMSIZE_TYPE_DISCRETE) offered.push_back({size.discrete.width, size.discrete.height});
        else { offered.push_back({size.stepwise.max_width, size.stepwise.max_height}); break; }
    for (const auto& w : wanted)
        for (const auto& o : offered)
            if (o == w) { width = w.first, height = w.second; return; }
    width = 480, height = 320;   // nothing listed: ask, and take what the driver makes of it
}

/// @brief An HDMI grabber: it also offers MJPEG at 1280 x 720 or more (an analog one tops out
///        at a TV frame). Its YUYV frames are the HDMI picture scaled to their size.
bool isHdmi(int fd)
{
    v4l2_frmsizeenum size{};
    size.pixel_format = V4L2_PIX_FMT_MJPEG;
    for (size.index = 0; xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &size) == 0; ++size.index) {
        const std::uint32_t w = size.type == V4L2_FRMSIZE_TYPE_DISCRETE ? size.discrete.width : size.stepwise.max_width;
        const std::uint32_t h = size.type == V4L2_FRMSIZE_TYPE_DISCRETE ? size.discrete.height : size.stepwise.max_height;
        if (w >= 1280 && h >= 720) return true;
        if (size.type != V4L2_FRMSIZE_TYPE_DISCRETE) break;
    }
    return false;
}

/// @brief The MJPEG size an HDMI grabber is read at: TWONK_GRABBER=WxH, else 640 x 480 at
///        30 frames a second - the 16:9 picture squeezed in (Status::aspect), and a third of the
///        JPEG data of 1280 x 720: unpacking that data is most of the decoding, whatever size it
///        is decoded to (measured on the Pi 4: 1280 x 720 32% of a core, decoded at half 20%).
///        "yuyv" there: no MJPEG at all.
bool mjpegSize(std::uint32_t& width, std::uint32_t& height)
{
    const char* env = std::getenv("TWONK_GRABBER");
    width = 640, height = 480;
    if (!env || !*env) return true;
    if (std::strcmp(env, "yuyv") == 0) return false;
    unsigned w = 0, h = 0;
    if (std::sscanf(env, "%ux%u", &w, &h) == 2 && w >= 64 && h >= 64) width = w, height = h;
    return true;
}

/// @brief How much smaller MJPEG frames @p width wide are decoded: TWONK_GRABBER_SCALE 1, 2,
///        4 or 8, else half from 1280 wide up and whole below - libjpeg leaves out the detail
///        instead of scaling after.
int mjpegScale(int width)
{
    const char* env = std::getenv("TWONK_GRABBER_SCALE");
    const int s = env ? std::atoi(env) : 0;
    return s == 1 || s == 2 || s == 4 || s == 8 ? s : width >= 1280 ? 2 : 1;
}

/// @brief One MJPEG frame (@p width x @p height) into YUYV at 1 / @p scale of that size (rows
///        packed), the way the rest reads frames. False for a broken frame, or one of another
///        size: skipped.
class MjpegDecoder {
public:
    MjpegDecoder()
    {
        info.err = jpeg_std_error(&err.base);
        err.base.error_exit = [](j_common_ptr c) { std::longjmp(reinterpret_cast<Error*>(c->err)->jump, 1); };
        err.base.output_message = [](j_common_ptr) {};   // a torn frame now and then is normal
        jpeg_create_decompress(&info);
    }
    ~MjpegDecoder() { jpeg_destroy_decompress(&info); }
    MjpegDecoder(const MjpegDecoder&) = delete;
    MjpegDecoder& operator=(const MjpegDecoder&) = delete;

    bool decode(const std::uint8_t* data, std::size_t size, int width, int height, int scale, std::vector<std::uint8_t>& yuyv)
    {
        if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
        if (setjmp(err.jump)) {   // libjpeg gave up on it
            jpeg_abort_decompress(&info);
            return false;
        }
        jpeg_mem_src(&info, data, static_cast<unsigned long>(size));   // no Huffman tables in it (MJPEG): libjpeg-turbo supplies the standard ones
        jpeg_read_header(&info, TRUE);
        if (static_cast<int>(info.image_width) != width || static_cast<int>(info.image_height) != height) {
            jpeg_abort_decompress(&info);
            return false;
        }
        info.out_color_space = JCS_YCbCr;   // straight from the JPEG: no colour conversion
        info.dct_method = JDCT_IFAST;
        info.do_fancy_upsampling = FALSE;
        info.scale_num = 1;
        info.scale_denom = static_cast<unsigned>(scale);
        jpeg_start_decompress(&info);
        if (static_cast<int>(info.output_width) != width / scale || static_cast<int>(info.output_height) != height / scale) {
            jpeg_abort_decompress(&info);
            return false;
        }
        width /= scale;
        yuyv.resize(static_cast<std::size_t>(width) * info.output_height * 2);
        row.resize(static_cast<std::size_t>(width) * 3);
        while (info.output_scanline < info.output_height) {
            const int y = static_cast<int>(info.output_scanline);
            JSAMPROW r = row.data();
            if (jpeg_read_scanlines(&info, &r, 1) != 1) break;
            const std::uint8_t* in = row.data();
            std::uint8_t* out = yuyv.data() + static_cast<std::size_t>(y) * width * 2;
            for (int x = 0; x + 1 < width; x += 2, in += 6, out += 4) {
                out[0] = in[0];
                out[1] = static_cast<std::uint8_t>((in[1] + in[4] + 1) >> 1);
                out[2] = in[3];
                out[3] = static_cast<std::uint8_t>((in[2] + in[5] + 1) >> 1);
            }
        }
        jpeg_finish_decompress(&info);
        return true;
    }

private:
    struct Error {
        jpeg_error_mgr base;
        std::jmp_buf jump;
    };
    jpeg_decompress_struct info{};
    Error err{};
    std::vector<std::uint8_t> row;
};

inline std::uint8_t clamp8(int v) { return static_cast<std::uint8_t>(v < 0 ? 0 : v > 255 ? 255 : v); }

}  // namespace

void VideoCapture::run()
{
    struct Buffer {
        void* start = nullptr;
        std::size_t length = 0;
    };
    while (!quit) {
        // find it, open it: an HDMI grabber as MJPEG 1280 x 720 at 30 frames a second (decoded
        // here), anything else as YUYV, the PAL frame at 25 if it has it
        std::string card;
        const std::string path = wanted.empty() ? findGrabber(card) : wanted;
        const auto fail = [&](const std::string& why) {
            {
                std::lock_guard<std::mutex> guard(lock);
                state = Status{};
                state.device = path;
                state.card = card;
                state.error = why;
            }
            for (int i = 0; i < 20 && !quit; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        };
        if (path.empty()) { fail("no USB video grabber found"); continue; }
        const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK);
        if (fd < 0) { fail(path + ": " + std::strerror(errno)); continue; }
        if (card.empty()) {
            v4l2_capability cap{};
            if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) card = reinterpret_cast<const char*>(cap.card);
        }
        const bool hdmi = isHdmi(fd);
        v4l2_format fmt{};
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        bool mjpeg = false;
        std::uint32_t askW = 480, askH = 320;
        if (hdmi && mjpegSize(askW, askH)) {
            fmt.fmt.pix.width = askW;
            fmt.fmt.pix.height = askH;
            fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
            fmt.fmt.pix.field = V4L2_FIELD_ANY;
            mjpeg = xioctl(fd, VIDIOC_S_FMT, &fmt) == 0 && fmt.fmt.pix.pixelformat == V4L2_PIX_FMT_MJPEG;
        }
        if (!mjpeg) {
            pickSize(fd, askW, askH);
            fmt = v4l2_format{};
            fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            fmt.fmt.pix.width = askW;
            fmt.fmt.pix.height = askH;
            fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
            fmt.fmt.pix.field = V4L2_FIELD_ANY;
            if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0 || fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) {
                ::close(fd);
                fail(path + ": no uncompressed YUYV format");
                continue;
            }
        }
        const int captureW = static_cast<int>(fmt.fmt.pix.width), captureH = static_cast<int>(fmt.fmt.pix.height);
        const int scale = mjpeg ? mjpegScale(captureW) : 1;
        const int width = captureW / scale, height = captureH / scale;   // the frames as the rest sees them
        // MJPEG is decoded into packed YUYV, so from here on every frame reads the same way
        const int stride = mjpeg ? width * 2 : static_cast<int>(fmt.fmt.pix.bytesperline ? fmt.fmt.pix.bytesperline : fmt.fmt.pix.width * 2);
        v4l2_streamparm parm{};
        parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        parm.parm.capture.timeperframe.numerator = 1;
        parm.parm.capture.timeperframe.denominator = height == 576 && !mjpeg ? 25 : 30;   // PAL's rate, or what the rest run at
        xioctl(fd, VIDIOC_S_PARM, &parm);   // a request; what it does is measured below

        v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
            ::close(fd);
            fail(path + ": cannot get capture buffers");
            continue;
        }
        std::vector<Buffer> buffers(req.count);
        bool mapped = true;
        for (unsigned i = 0; i < req.count && mapped; ++i) {
            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            mapped = xioctl(fd, VIDIOC_QUERYBUF, &b) == 0;
            if (!mapped) break;
            buffers[i].length = b.length;
            buffers[i].start = mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
            mapped = buffers[i].start != MAP_FAILED;
            if (mapped) mapped = xioctl(fd, VIDIOC_QBUF, &b) == 0;
        }
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (!mapped || xioctl(fd, VIDIOC_STREAMON, &type) < 0) {
            for (Buffer& b : buffers)
                if (b.start && b.start != MAP_FAILED) munmap(b.start, b.length);
            ::close(fd);
            fail(path + ": cannot start streaming");
            continue;
        }
        {
            std::lock_guard<std::mutex> guard(lock);
            state = Status{};
            state.open = true;
            state.device = path;
            state.card = card;
            state.width = width;
            state.height = height;
            state.hdmi = hdmi;
            state.aspect = state.hdmi                             ? 16.0f / 9.0f
                           : width == 720 && (height == 576 || height == 480) ? 4.0f / 3.0f
                                                                  : static_cast<float>(width) / static_cast<float>(height);
            char f[48];
            if (scale > 1) std::snprintf(f, sizeof f, "MJPEG %dx%d /%d", captureW, captureH, scale);
            else std::snprintf(f, sizeof f, "%s %dx%d", mjpeg ? "MJPEG" : "YUYV", width, height);
            state.format = f;
            frame.assign(static_cast<std::size_t>(width) * height * 4, 0);
        }
        std::printf("video: %s (%s) %dx%d %s%s, frames %dx%d\n", path.c_str(), card.c_str(), captureW, captureH, mjpeg ? "MJPEG" : "YUYV", hdmi ? ", HDMI" : "",
                    width, height);
        double spentDecode = 0.0, spentPicture = 0.0, spentProbes = 0.0;   // seconds, for the log once
        int timed = 0;
        bool timingReported = false;
        double previewCredit = 1.0;   // the preview's RGBA: at most 25 frames a second
        auto lastFrameAt = std::chrono::steady_clock::now();
        MjpegDecoder decoder;
        std::vector<std::uint8_t> decoded;   // the MJPEG frame as YUYV

        // read until told to stop or the device goes
        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(width) * height * 4);
        std::vector<std::uint8_t> yuyv;   // the frame as it came, while wantYuyv
        auto windowStart = std::chrono::steady_clock::now();
        const auto openedAt = windowStart;
        bool reported = false;
        int windowFrames = 0;
        double fps = 0.0;
        std::uint64_t count = 0;
        std::string lost;
        while (!quit) {
            pollfd p{fd, POLLIN, 0};
            const int r = ::poll(&p, 1, 250);
            if (r < 0 && errno != EINTR) { lost = std::string("poll: ") + std::strerror(errno); break; }
            if (r <= 0) {   // nothing for a quarter second: say so, but keep waiting
                std::lock_guard<std::mutex> guard(lock);
                state.fps = 0.0;
                continue;
            }
            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            if (xioctl(fd, VIDIOC_DQBUF, &b) < 0) {
                if (errno == EAGAIN) continue;
                lost = std::string("read: ") + std::strerror(errno);
                break;
            }
            // YUYV to RGBA (BT.601, studio range), measuring the luma as it goes - while someone
            // takes the RGBA (the VJ page); else only the luma, from every other pixel of every
            // other row (a stream to the build host takes the YUYV)
            const std::uint8_t* src = static_cast<const std::uint8_t*>(buffers[b.index].start);
            bool good = true;
            const auto t0 = std::chrono::steady_clock::now();
            if (mjpeg) {
                good = decoder.decode(src, b.bytesused, captureW, captureH, scale, decoded);
                src = decoded.data();
            }
            std::array<int, 64> bins{};
            int lo = 255, hi = 0;
            long long sum = 0, counted = 0;
            const bool whole = mjpeg ? good : b.bytesused >= static_cast<unsigned>(stride * height);
            const auto arrived = std::chrono::steady_clock::now();
            previewCredit = std::min(2.0, previewCredit + std::chrono::duration<double>(arrived - lastFrameAt).count() * 25.0);
            lastFrameAt = arrived;
            const bool convert = secondsNow() - rgbaAsked.load() < 1.0 && previewCredit >= 0.999 && whole;
            if (convert) previewCredit -= 1.0;
            for (int y = 0; y < height && whole && !convert; y += 2) {
                const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
                for (int x = 0; x < width; x += 2) {
                    const int yy = row[x * 2];
                    lo = std::min(lo, yy), hi = std::max(hi, yy), sum += yy, ++counted;
                    ++bins[static_cast<std::size_t>(yy >> 2)];
                }
            }
            if (convert) counted = static_cast<long long>(width) * height;
            for (int y = 0; y < height && whole && convert; ++y) {
                const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
                std::uint8_t* out = rgba.data() + static_cast<std::size_t>(y) * width * 4;
                for (int x = 0; x + 1 < width; x += 2) {
                    const int y0 = row[x * 2], u = row[x * 2 + 1] - 128, y1 = row[x * 2 + 2], v = row[x * 2 + 3] - 128;
                    for (const int yy : {y0, y1}) {
                        const int c = 298 * (yy - 16);
                        out[0] = clamp8((c + 409 * v + 128) >> 8);
                        out[1] = clamp8((c - 100 * u - 208 * v + 128) >> 8);
                        out[2] = clamp8((c + 516 * u + 128) >> 8);
                        out[3] = 255;
                        out += 4;
                        lo = std::min(lo, yy), hi = std::max(hi, yy), sum += yy;
                        ++bins[static_cast<std::size_t>(yy >> 2)];
                    }
                }
            }
            const auto t1 = std::chrono::steady_clock::now();
            // the probes: the brightest 5x5 patch near each point, straight from the YUYV. Near,
            // not at: the composite picture lands some way off where the C2 drew it (overscan)
            std::vector<float> at, level;
            {
                std::lock_guard<std::mutex> guard(lock);
                at = probeAt;
            }
            if (whole && !at.empty()) {
                level.resize(at.size() / 2);
                const int reach = std::max(4, height / 20), step = std::max(2, height / 120);
                for (std::size_t k = 0; k + 1 < at.size(); k += 2) {
                    const int px = static_cast<int>(at[k] * static_cast<float>(width));
                    const int py = static_cast<int>(at[k + 1] * static_cast<float>(height));
                    int best = 0;
                    for (int oy = -reach; oy <= reach; oy += step)
                        for (int ox = -reach; ox <= reach; ox += step) {
                            const int cx = std::clamp(px + ox, 2, width - 3), cy = std::clamp(py + oy, 2, height - 3);
                            int total = 0;
                            for (int yy = cy - 2; yy <= cy + 2; ++yy)
                                for (int xx = cx - 2; xx <= cx + 2; ++xx) total += src[static_cast<std::size_t>(yy) * stride + static_cast<std::size_t>(xx) * 2];
                            best = std::max(best, total);
                        }
                    level[k / 2] = std::clamp((static_cast<float>(best) / 25.0f - 16.0f) / 219.0f, 0.0f, 1.0f);
                }
            }
            const auto t2 = std::chrono::steady_clock::now();
            spentDecode += std::chrono::duration<double>(arrived - t0).count();
            spentPicture += std::chrono::duration<double>(t1 - arrived).count();
            spentProbes += std::chrono::duration<double>(t2 - t1).count();
            ++timed;
            xioctl(fd, VIDIOC_QBUF, &b);
            if (!whole) continue;   // a short frame: skipped
            const bool keepRaw = wantYuyv.load();
            if (keepRaw) {   // as it came, the rows packed (the stream to the build host)
                const std::size_t row = static_cast<std::size_t>(width) * 2;
                yuyv.resize(row * static_cast<std::size_t>(height));
                for (int y = 0; y < height; ++y)
                    std::memcpy(yuyv.data() + row * static_cast<std::size_t>(y), src + static_cast<std::size_t>(y) * stride, row);
            }
            ++count;
            ++windowFrames;
            const auto now = std::chrono::steady_clock::now();
            const double span = std::chrono::duration<double>(now - windowStart).count();
            if (span >= 1.0) fps = windowFrames / span, windowFrames = 0, windowStart = now;
            const int most = std::max(1, *std::max_element(bins.begin(), bins.end()));
            if (!timingReported && std::chrono::duration<double>(now - openedAt).count() > 10.0) {   // where a frame's time goes
                timingReported = true;
                std::printf("video: per frame %.2f ms decode, %.2f ms luma/preview, %.2f ms %zu probes\n", 1000.0 * spentDecode / timed,
                            1000.0 * spentPicture / timed, 1000.0 * spentProbes / timed, at.size() / 2);
            }
            if (!reported && std::chrono::duration<double>(now - openedAt).count() > 2.0) {   // for the log: is there a picture
                reported = true;
                std::printf("video: %.1f fps, luma min %d mean %.1f max %d%s\n", fps, lo, static_cast<double>(sum) / static_cast<double>(std::max(1LL, counted)), hi,
                            hi < 24 ? " - pure black: no signal" : "");
            }
            std::lock_guard<std::mutex> guard(lock);
            if (convert) frame.swap(rgba), ++rgbaSequence;
            if (keepRaw) raw.swap(yuyv);
            else raw.clear();
            if (level.size() * 2 == probeAt.size()) probeLevel.swap(level);
            ++sequence;
            state.frames = count;
            state.fps = fps;
            state.lumaMin = static_cast<float>(lo);
            state.lumaMax = static_cast<float>(hi);
            state.lumaMean = static_cast<float>(static_cast<double>(sum) / static_cast<double>(std::max(1LL, counted)));
            for (std::size_t i = 0; i < bins.size(); ++i) state.histogram[i] = static_cast<float>(bins[i]) / static_cast<float>(most);
            if (rgba.size() != frame.size()) rgba.resize(frame.size());
        }
        xioctl(fd, VIDIOC_STREAMOFF, &type);
        for (Buffer& b : buffers)
            if (b.start && b.start != MAP_FAILED) munmap(b.start, b.length);
        ::close(fd);
        if (!quit) {
            std::printf("video: %s lost (%s), looking again\n", path.c_str(), lost.c_str());
            fail(path + " lost: " + lost);
        }
    }
}
#endif

void VideoCapture::setProbes(const std::vector<float>& xy)
{
    std::lock_guard<std::mutex> guard(lock);
    if (probeAt != xy) {
        probeAt = xy;
        probeLevel.clear();
    }
}

bool VideoCapture::probes(std::vector<float>& out, std::uint64_t& seen) const
{
    std::lock_guard<std::mutex> guard(lock);
    if (sequence == seen || probeLevel.empty()) return false;
    out = probeLevel;
    seen = sequence;
    return true;
}
