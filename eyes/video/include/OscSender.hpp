#pragma once

#include <netinet/in.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/// @file OscSender.hpp
/// @brief Tiny OSC-over-UDP link to the visualizer (no external dependencies).

/// @brief One OSC argument: an int32 ('i'), float32 ('f') or string ('s').
struct OscArg {
    char type = 'f';    ///< Type tag: 'i', 'f', 's' or 'b' (a blob, received only).
    int i = 0;          ///< Value when @ref type is 'i'.
    float f = 0.0f;     ///< Value when @ref type is 'f'.
    std::string s;      ///< Value when @ref type is 's', or the blob's bytes when 'b'.

    static OscArg integer(int v) { OscArg a; a.type = 'i'; a.i = v; return a; }        ///< @brief Make an int32 arg.
    static OscArg real(float v) { OscArg a; a.type = 'f'; a.f = v; return a; }         ///< @brief Make a float32 arg.
    static OscArg text(std::string v) { OscArg a; a.type = 's'; a.s = std::move(v); return a; }  ///< @brief Make a string arg.
};

/// @brief A decoded OSC message.
struct OscMessage {
    std::string path;           ///< Address pattern, e.g. "/zero/item".
    std::vector<OscArg> args;   ///< Arguments in order.

    /// @brief Whether the arguments match the type tags in @p types (e.g. "isi").
    bool matches(const char* types) const;
};

/// @brief Minimal Open Sound Control link: one UDP datagram per message, encoded by hand.
///
/// Used to push the sequencer's beat/trigger envelopes and the shader parameters to the Pi Zero
/// visualizer (zeroapp), which maps an OSC path like `/u_hit` onto `uniform float u_hit`, and to
/// read its replies (the shader catalog) back on the same socket via @ref receive.
/// Fully optional: if no target is configured the sender is inactive and every send is a no-op,
/// so the core runs unchanged when the second screen is not attached. The socket is non-blocking
/// and best-effort (a dropped visual packet is harmless), so sending is cheap on the control thread.
class OscSender {
public:
    OscSender() = default;
    ~OscSender();
    OscSender(const OscSender&) = delete;
    OscSender& operator=(const OscSender&) = delete;

    /// @brief Open the UDP socket to @p host : @p port. @return true on success.
    bool open(const std::string& host, int port);

    /// @brief Open from an env var of the form "host:port" (default @c TWONK_OSC_TARGET), or
    ///        "auto": no target until a visualizer announces itself (below).
    ///
    /// Either way the socket also listens on TWONK_OSC_LISTEN (default 8001): a visualizer
    /// on the network - the ODROID-C2, which gets its address by DHCP - sends "/zero/hello" there
    /// and becomes the target, at the address and port it sent from.
    /// @return true if the var was set and the socket opened; false (and inactive) otherwise.
    bool openFromEnv(const char* var = "TWONK_OSC_TARGET");

    /// @brief Whether a target is configured and the socket is open.
    bool active() const { return fd >= 0; }

    /// @brief Send one float argument to an OSC address (e.g. "/u_hit", 0.8f).
    void sendFloat(const std::string& path, float value);
    /// @brief Send one int32 argument to an OSC address (e.g. "/u_step", 4).
    void sendInt(const std::string& path, int value);
    /// @brief Send a message with any number of int/float/string arguments (none is fine).
    void send(const std::string& path, const std::vector<OscArg>& args = {});

    /// @brief Read one pending reply from the target, if any. Non-blocking.
    /// @param[out] message The decoded message.
    /// @return @c true if a well-formed message was read.
    bool receive(OscMessage& message);

    /// @brief Close the socket (inactive afterwards).
    void close();

private:
    void sendRaw(const void* data, std::size_t len);

    bool openSocket();        ///< @brief The socket, non-blocking, on the listening port.
    int fd = -1;              ///< UDP socket, or -1 when inactive.
    sockaddr_in addr{};       ///< Resolved destination.
    bool hasTarget = false;   ///< addr is set (not with "auto" before a hello)
};
