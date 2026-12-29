#include "HwH264.hpp"

#ifdef __linux__

#include <cerrno>
#include <cstring>
#include <fstream>

#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

/// @file HwH264.cpp
/// @brief The hardware encoder, through V4L2.

namespace {
int xioctl(int fd, unsigned long request, void* arg)
{
    int r;
    do r = ::ioctl(fd, request, arg);
    while (r < 0 && errno == EINTR);
    return r;
}

bool setControl(int fd, std::uint32_t id, std::int32_t value)
{
    v4l2_control c{};
    c.id = id;
    c.value = value;
    return xioctl(fd, VIDIOC_S_CTRL, &c) == 0;
}

/// @brief The bcm2835-codec encoder's node: the one whose name says so, else /dev/video11.
std::string findEncoder()
{
    for (int i = 0; i < 64; ++i) {
        std::ifstream name("/sys/class/video4linux/video" + std::to_string(i) + "/name");
        std::string n;
        if (name && std::getline(name, n) && n.find("bcm2835-codec-encode") != std::string::npos && n.find("image") == std::string::npos)
            return "/dev/video" + std::to_string(i);
    }
    return "/dev/video11";
}
}  // namespace

bool HwH264::open(int w, int h, int fps, int kbps, std::string& error, const std::string& device)
{
    close();
    const std::string path = device.empty() ? findEncoder() : device;
    const auto fail = [&](const std::string& why) {
        error = path + ": " + why + (errno ? std::string(" (") + std::strerror(errno) + ")" : std::string());
        close();
        return false;
    };
    errno = 0;
    fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return fail("cannot open");
    width = w, height = h;

    v4l2_format in{};
    in.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    in.fmt.pix_mp.width = static_cast<std::uint32_t>(w);
    in.fmt.pix_mp.height = static_cast<std::uint32_t>(h);
    in.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_YUYV;
    in.fmt.pix_mp.field = V4L2_FIELD_NONE;
    in.fmt.pix_mp.colorspace = V4L2_COLORSPACE_SMPTE170M;   // standard definition video
    in.fmt.pix_mp.num_planes = 1;
    in.fmt.pix_mp.plane_fmt[0].bytesperline = static_cast<std::uint32_t>(w * 2);
    if (xioctl(fd, VIDIOC_S_FMT, &in) < 0 || in.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_YUYV) return fail("no YUYV input");
    bytesPerLine = in.fmt.pix_mp.plane_fmt[0].bytesperline;
    imageSize = in.fmt.pix_mp.plane_fmt[0].sizeimage;

    v4l2_format out{};
    out.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    out.fmt.pix_mp.width = static_cast<std::uint32_t>(w);
    out.fmt.pix_mp.height = static_cast<std::uint32_t>(h);
    out.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
    out.fmt.pix_mp.field = V4L2_FIELD_NONE;
    out.fmt.pix_mp.num_planes = 1;
    out.fmt.pix_mp.plane_fmt[0].sizeimage = 1u << 20;
    if (xioctl(fd, VIDIOC_S_FMT, &out) < 0 || out.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_H264) return fail("no H.264 output");

    v4l2_streamparm parm{};
    parm.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    parm.parm.output.timeperframe.numerator = 1;
    parm.parm.output.timeperframe.denominator = static_cast<std::uint32_t>(fps);
    xioctl(fd, VIDIOC_S_PARM, &parm);
    setControl(fd, V4L2_CID_MPEG_VIDEO_BITRATE, kbps * 1000);
    setControl(fd, V4L2_CID_MPEG_VIDEO_H264_I_PERIOD, fps);   // a keyframe a second: a decoder joins quickly
    setControl(fd, V4L2_CID_MPEG_VIDEO_GOP_SIZE, fps);
    setControl(fd, V4L2_CID_MPEG_VIDEO_REPEAT_SEQ_HEADER, 1);   // the headers with every keyframe

    // the buffers, mapped
    const auto mapAll = [&](std::uint32_t type, int count, std::vector<Plane>& planes) {
        v4l2_requestbuffers req{};
        req.count = static_cast<std::uint32_t>(count);
        req.type = type;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count == 0) return false;
        planes.resize(req.count);
        for (std::uint32_t i = 0; i < req.count; ++i) {
            v4l2_plane plane{};
            v4l2_buffer b{};
            b.type = type;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            b.m.planes = &plane;
            b.length = 1;
            if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) return false;
            planes[i].length = plane.length;
            planes[i].start = ::mmap(nullptr, plane.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, plane.m.mem_offset);
            if (planes[i].start == MAP_FAILED) { planes[i].start = nullptr; return false; }
        }
        return true;
    };
    if (!mapAll(V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, 4, inputs)) return fail("no frame buffers");
    if (!mapAll(V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, 4, outputs)) return fail("no H.264 buffers");
    inputFree.assign(inputs.size(), true);
    for (std::uint32_t i = 0; i < outputs.size(); ++i) {
        v4l2_plane plane{};
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = i;
        b.m.planes = &plane;
        b.length = 1;
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) return fail("cannot queue an H.264 buffer");
    }
    for (std::uint32_t type : {V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE}) {
        int t = static_cast<int>(type);
        if (xioctl(fd, VIDIOC_STREAMON, &t) < 0) return fail("cannot start");
    }
    serial = 0;
    stamps.clear();
    return true;
}

void HwH264::close()
{
    if (fd >= 0) {
        for (std::uint32_t type : {V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE}) {
            int t = static_cast<int>(type);
            xioctl(fd, VIDIOC_STREAMOFF, &t);
        }
    }
    for (std::vector<Plane>* list : {&inputs, &outputs})
        for (Plane& p : *list)
            if (p.start) ::munmap(p.start, p.length);
    inputs.clear();
    outputs.clear();
    inputFree.clear();
    if (fd >= 0) {
        for (std::uint32_t type : {V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE}) {
            v4l2_requestbuffers req{};
            req.type = type;
            req.memory = V4L2_MEMORY_MMAP;
            xioctl(fd, VIDIOC_REQBUFS, &req);   // count 0: let them go
        }
        ::close(fd);
    }
    fd = -1;
    stamps.clear();
}

bool HwH264::encode(const std::uint8_t* yuyv, double stamp, std::vector<std::pair<double, std::vector<std::uint8_t>>>& out, int waitMs)
{
    if (fd < 0) return false;
    // frames the encoder is done with: free again
    while (true) {
        v4l2_plane plane{};
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        b.memory = V4L2_MEMORY_MMAP;
        b.m.planes = &plane;
        b.length = 1;
        if (xioctl(fd, VIDIOC_DQBUF, &b) < 0) break;
        if (b.index < inputFree.size()) inputFree[b.index] = true;
    }
    std::size_t slot = inputFree.size();
    for (std::size_t i = 0; i < inputFree.size(); ++i)
        if (inputFree[i]) { slot = i; break; }
    if (slot < inputFree.size()) {   // none free: the encoder is behind, this frame is skipped
        auto* dst = static_cast<std::uint8_t*>(inputs[slot].start);
        const std::size_t row = static_cast<std::size_t>(width) * 2;
        for (int y = 0; y < height; ++y) std::memcpy(dst + static_cast<std::size_t>(y) * bytesPerLine, yuyv + static_cast<std::size_t>(y) * row, row);
        v4l2_plane plane{};
        plane.bytesused = imageSize;
        plane.length = static_cast<std::uint32_t>(inputs[slot].length);
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = static_cast<std::uint32_t>(slot);
        b.m.planes = &plane;
        b.length = 1;
        ++serial;
        b.timestamp.tv_sec = static_cast<long>(serial / 1000000);
        b.timestamp.tv_usec = static_cast<long>(serial % 1000000);
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) { close(); return false; }
        inputFree[slot] = false;
        stamps.emplace_back(serial, stamp);
        while (stamps.size() > 64) stamps.pop_front();
    }
    return collect(out, waitMs);
}

bool HwH264::collect(std::vector<std::pair<double, std::vector<std::uint8_t>>>& out, int waitMs)
{
    bool waited = false;
    while (true) {
        v4l2_plane plane{};
        v4l2_buffer b{};
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        b.memory = V4L2_MEMORY_MMAP;
        b.m.planes = &plane;
        b.length = 1;
        if (xioctl(fd, VIDIOC_DQBUF, &b) < 0) {
            if (errno != EAGAIN) { close(); return false; }
            if (!out.empty() || waited || waitMs <= 0) return true;
            pollfd p{fd, POLLIN, 0};
            ::poll(&p, 1, waitMs);   // the frame just queued takes some milliseconds
            waited = true;
            continue;
        }
        const std::uint64_t id = static_cast<std::uint64_t>(b.timestamp.tv_sec) * 1000000u + static_cast<std::uint64_t>(b.timestamp.tv_usec);
        double stamp = -1.0;
        while (!stamps.empty() && stamps.front().first <= id) {
            if (stamps.front().first == id) stamp = stamps.front().second;
            stamps.pop_front();
        }
        if (plane.bytesused > plane.data_offset && b.index < outputs.size()) {
            const auto* p = static_cast<const std::uint8_t*>(outputs[b.index].start) + plane.data_offset;
            out.emplace_back(stamp, std::vector<std::uint8_t>(p, p + (plane.bytesused - plane.data_offset)));
        }
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) { close(); return false; }
    }
}

#else

bool HwH264::open(int, int, int, int, std::string& error, const std::string&)
{
    error = "no hardware encoder here";
    return false;
}
void HwH264::close() {}
bool HwH264::encode(const std::uint8_t*, double, std::vector<std::pair<double, std::vector<std::uint8_t>>>&, int) { return false; }
bool HwH264::collect(std::vector<std::pair<double, std::vector<std::uint8_t>>>&, int) { return false; }

#endif
