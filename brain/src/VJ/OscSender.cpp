#include "OscSender.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

/// @file OscSender.cpp
/// @brief OSC messages over UDP, packed and unpacked.

namespace {

void pad4(std::vector<std::uint8_t>& b)
{
    while (b.size() % 4 != 0)
        b.push_back(0);
}

/// OSC string: the characters, a terminating NUL, then NUL-padded to a 4-byte boundary.
void putString(std::vector<std::uint8_t>& b, const char* s)
{
    for (const char* p = s; *p; ++p)
        b.push_back(static_cast<std::uint8_t>(*p));
    b.push_back(0);
    pad4(b);
}

/// OSC int32/float32 arguments are big-endian 4-byte values.
void putBE32(std::vector<std::uint8_t>& b, std::uint32_t v)
{
    v = htonl(v);
    const std::uint8_t* p = reinterpret_cast<const std::uint8_t*>(&v);
    b.insert(b.end(), p, p + 4);
}

/// Read an OSC string at @p offset; advances it past the padding. False if unterminated.
bool getString(const std::uint8_t* data, std::size_t len, std::size_t& offset, std::string& out)
{
    std::size_t end = offset;
    while (end < len && data[end] != 0)
        ++end;
    if (end >= len)
        return false;
    out.assign(reinterpret_cast<const char*>(data + offset), end - offset);
    offset = (end + 4) & ~static_cast<std::size_t>(3);
    return true;
}

bool getBE32(const std::uint8_t* data, std::size_t len, std::size_t& offset, std::uint32_t& out)
{
    if (offset + 4 > len)
        return false;
    out = (static_cast<std::uint32_t>(data[offset]) << 24) | (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
          (static_cast<std::uint32_t>(data[offset + 2]) << 8) | data[offset + 3];
    offset += 4;
    return true;
}

}  // namespace

bool OscMessage::matches(const char* types) const
{
    std::size_t i = 0;
    for (; types[i] != '\0'; ++i)
        if (i >= args.size() || args[i].type != types[i])
            return false;
    return i == args.size();
}

OscSender::~OscSender()
{
    close();
}

bool OscSender::open(const std::string& host, int port)
{
    close();
    if (host.empty() || port <= 0 || port > 65535)
        return false;

    addrinfo hints{};
    hints.ai_family = AF_INET;      // glslViewer listens on IPv4
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || res == nullptr) {
        std::fprintf(stderr, "osc: cannot resolve '%s'\n", host.c_str());
        return false;
    }
    addr = *reinterpret_cast<sockaddr_in*>(res->ai_addr);
    addr.sin_port = htons(static_cast<std::uint16_t>(port));
    freeaddrinfo(res);

    if (!openSocket())
        return false;
    hasTarget = true;
    std::fprintf(stderr, "osc: sending to %s:%d\n", host.c_str(), port);
    return true;
}

bool OscSender::openSocket()
{
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        std::perror("osc: socket");
        return false;
    }
    // Non-blocking: a visual packet must never stall the control thread.
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    // The visualizer's catalog comes as one burst of a packet per shader and per parameter, and
    // each small packet holds a whole network buffer: the default 208 KB dropped the tail of a
    // 13-shader catalog, so the list never arrived complete. 1 MB holds several hundred.
    const int rcvbuf = 1 << 20;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
    // a known port, for a visualizer's /c2/hello (busy: it just cannot be found that way)
    const char* listen = std::getenv("TWONK_OSC_LISTEN");
    const int port = listen && *listen ? std::atoi(listen) : 8001;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(static_cast<std::uint16_t>(port));
    if (port > 0 && ::bind(fd, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0)
        std::fprintf(stderr, "osc: cannot listen on port %d\n", port);
    return true;
}

bool OscSender::openFromEnv(const char* var)
{
    const char* target = std::getenv(var);
    if (target == nullptr || *target == '\0')
        return false;

    const std::string spec(target);
    if (spec == "auto") {   // wait for a visualizer's hello
        close();
        if (!openSocket())
            return false;
        hasTarget = false;
        std::fprintf(stderr, "osc: waiting for a visualizer's /c2/hello\n");
        return true;
    }
    const std::string::size_type colon = spec.rfind(':');
    if (colon == std::string::npos) {
        std::fprintf(stderr, "osc: %s must be host:port (got '%s')\n", var, target);
        return false;
    }
    const std::string host = spec.substr(0, colon);
    const int port = std::atoi(spec.c_str() + colon + 1);
    return open(host, port);
}

void OscSender::close()
{
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

void OscSender::sendRaw(const void* data, std::size_t len)
{
    if (fd < 0 || !hasTarget)
        return;
    // Best-effort: ignore EWOULDBLOCK/errors; a dropped visualizer packet is harmless.
    (void)::sendto(fd, data, len, 0, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
}

void OscSender::sendFloat(const std::string& path, float value)
{
    if (fd < 0)
        return;
    std::vector<std::uint8_t> msg;
    putString(msg, path.c_str());
    putString(msg, ",f");
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));  // reinterpret the float's bit pattern
    putBE32(msg, bits);
    sendRaw(msg.data(), msg.size());
}

void OscSender::sendInt(const std::string& path, int value)
{
    if (fd < 0)
        return;
    std::vector<std::uint8_t> msg;
    putString(msg, path.c_str());
    putString(msg, ",i");
    putBE32(msg, static_cast<std::uint32_t>(value));
    sendRaw(msg.data(), msg.size());
}

void OscSender::send(const std::string& path, const std::vector<OscArg>& args)
{
    if (fd < 0)
        return;
    std::vector<std::uint8_t> msg;
    putString(msg, path.c_str());
    std::string types = ",";
    for (const OscArg& a : args)
        types += a.type;
    putString(msg, types.c_str());
    for (const OscArg& a : args) {
        if (a.type == 'i') {
            putBE32(msg, static_cast<std::uint32_t>(a.i));
        } else if (a.type == 'f') {
            std::uint32_t bits;
            std::memcpy(&bits, &a.f, sizeof(bits));
            putBE32(msg, bits);
        } else {
            putString(msg, a.s.c_str());
        }
    }
    sendRaw(msg.data(), msg.size());
}

bool OscSender::receive(OscMessage& message)
{
    if (fd < 0)
        return false;
    std::uint8_t data[1536];
    for (;;) {
        sockaddr_in from{};
        socklen_t fromLen = sizeof(from);
        const ssize_t n = ::recvfrom(fd, data, sizeof(data), 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0)
            return false;  // nothing pending (EWOULDBLOCK) or an error
        static const char hello[] = "/c2/hello";
        if (static_cast<std::size_t>(n) >= sizeof(hello) && std::memcmp(data, hello, sizeof(hello)) == 0) {
            // a visualizer announcing itself: it becomes the target, where it sent from
            if (!hasTarget || from.sin_addr.s_addr != addr.sin_addr.s_addr || from.sin_port != addr.sin_port) {
                char ip[INET_ADDRSTRLEN] = "?";
                inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
                std::fprintf(stderr, "osc: visualizer at %s:%d\n", ip, ntohs(from.sin_port));
            }
            addr = from;
            hasTarget = true;
            continue;
        }
        if (!hasTarget || from.sin_addr.s_addr != addr.sin_addr.s_addr)
            continue;      // only the visualizer we talk to

        const std::size_t len = static_cast<std::size_t>(n);
        std::size_t offset = 0;
        std::string types;
        message.path.clear();
        message.args.clear();
        if (!getString(data, len, offset, message.path) || message.path.empty() || message.path[0] != '/')
            continue;
        if (offset < len && data[offset] == ',' && !getString(data, len, offset, types))
            continue;
        bool ok = true;
        for (std::size_t t = 1; ok && t < types.size(); ++t) {
            std::uint32_t bits = 0;
            OscArg arg;
            arg.type = types[t];
            switch (arg.type) {
            case 'i':
                ok = getBE32(data, len, offset, bits);
                arg.i = static_cast<int>(bits);
                break;
            case 'f':
                ok = getBE32(data, len, offset, bits);
                std::memcpy(&arg.f, &bits, sizeof(arg.f));
                break;
            case 's':
                ok = getString(data, len, offset, arg.s);
                break;
            case 'b': {   // int32 size, the bytes, zeros to a multiple of 4
                ok = getBE32(data, len, offset, bits) && bits <= len - offset;
                if (ok) {
                    arg.s.assign(reinterpret_cast<const char*>(data + offset), bits);
                    offset += (bits + 3u) & ~3u;
                    ok = offset <= len;
                }
                break;
            }
            default:
                ok = false;  // unsupported type tag
                break;
            }
            if (ok)
                message.args.push_back(std::move(arg));
        }
        if (ok)
            return true;
    }
}
