#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

/// @file Protocol.hpp
/// @brief The telepathy session protocol: what a core, the server and a plugin say to each other.
///
/// One TCP connection carries everything, on one port (@ref defaultPort). Every frame is
///
///     [kind : 1 byte]  [length : uint32 little-endian]  [payload : length bytes]
///
/// and the kind says how to read the payload (@ref Kind). Control is JSON, so it stays readable in
/// a packet capture and costs nothing at the rate it is sent; bulk (loops, live sound) is binary
/// beside it rather than inside it. The old server put JSON lines on 7700 and binary feeds on
/// 7710, with the raw bytes of an upload following a JSON line on the same stream: one reader had
/// to switch between two framings mid-connection. This is the one framing, one socket, one loop.
///
/// Loops are content-addressed: a loop's id is the SHA-256 of its file, so the same bars uploaded
/// twice are stored once, a client can keep a disk cache that never goes stale, and an interrupted
/// transfer resumes at an offset instead of starting again. Nothing in the protocol names a file.
///
/// Times are the server's clock in seconds (@ref Clock), the one thing every peer agrees on: a
/// tempo anchor and an audio packet both say *when*, and a listener works out *where* from that.
namespace telepathy {

/// @brief The one port a session listens on.
constexpr std::uint16_t defaultPort = 7700;

/// @brief What the protocol understands; a peer closes the connection on anything else.
constexpr int version = 1;

/// @brief How many peers a session holds, and so how many slots everyone shows.
///
/// A slot is a peer's place in the session: one person, one loop playing, one set of controls over
/// it. Eight is what fits on a panel and reads at a glance, and it is the same number everywhere, so
/// every peer draws the same session.
constexpr int maxSlots = 8;

/// @brief The largest frame payload accepted, so a bad length cannot ask for a huge allocation.
constexpr std::uint32_t maxPayload = 16u << 20;

/// @brief The largest loop a session will take, whole.
constexpr std::uint64_t maxLoopBytes = 512ull << 20;

/// @brief Bytes before every payload: the kind and the length.
constexpr std::size_t headerBytes = 5;

/// @brief The sound every peer sends and is sent: 48 kHz, stereo, 16-bit, interleaved.
constexpr unsigned audioRate = 48000;
constexpr unsigned audioChannels = 2;
constexpr std::size_t audioBytesPerFrame = audioChannels * sizeof(std::int16_t);

/// @brief What a frame carries.
enum class Kind : std::uint8_t {
    json = 'J',    ///< a control message, UTF-8, keyed by "t" (@ref Message)
    blob = 'B',    ///< a piece of a loop: [request : uint32 LE] then the bytes
    audio = 'A',   ///< live sound: [when : float64 LE, server clock] then interleaved samples
};

/// @brief The "t" of every control message; the wire form is the string, this is for the switch.
///
/// Who sends what, and in what order:
///
/// **Joining.** The server opens with @ref challenge (a nonce and an iteration count). The client
/// answers @ref hello with `user` and `proof`, the HMAC-SHA256 of the nonce under
/// PBKDF2-HMAC-SHA256(password, "telepathy:" + user, iterations) - the password itself never
/// crosses, and the server keeps only that derived key. Right or wrong, the server takes the same
/// time and says the same thing: @ref welcome, or @ref error and goodbye.
///
/// **The clock.** @ref ping carries the client's own reading; @ref pong echoes it and adds when the
/// server received and sent it, so the client can take out the server's own delay instead of
/// assuming the trip is even in both directions. Fast at first, then once a second.
///
/// **The tempo.** One peer leads (the longest-joined). It sends @ref tempo whenever anything
/// changes and once a second: the tick, the server time that tick is heard at, the tempo, and how
/// ticks make bars. Everyone else is sent it and lines up to it. A follower's @ref tempo is
/// ignored, which is how a plugin can be told to follow a DAW that will not be told anything.
///
/// **Loops.** On joining, @ref loops lists the newest loop of every peer. To send one: @ref offer
/// with its id, size and what it is; the server answers @ref want (send it, from this offset) or
/// @ref have (it already has those bytes - nothing to send); the bytes go as @ref Kind::blob
/// frames; @ref done closes it. The server then tells everyone @ref loop. To get one: @ref fetch
/// by id, answered by @ref blob, that many @ref Kind::blob frames, and @ref end.
enum class Message {
    challenge,   ///< server -> client: {nonce, iterations, server, version}
    hello,       ///< client -> server: {user, proof, client, version}
    welcome,     ///< server -> client: {you, leader, peers, version}
    peers,       ///< server -> client: {peers} whenever someone joins or goes
    error,       ///< either way: {message}; from the server before a login fails, it is the last word
    ping,        ///< client -> server: {c} the client's clock
    pong,        ///< server -> client: {c, r, s} echo, when received, when sent
    tempo,       ///< leader <-> server -> others: {playing, bpm, tick, at, ppqn, beatsPerBar}
    loops,       ///< server -> client: {loops: [Loop]} what the session holds
    offer,       ///< client -> server: {id, bytes, meta}
    want,        ///< server -> client: {id, offset} send it from there
    have,        ///< server -> client: {id} already stored, send nothing
    done,        ///< client -> server: {id} that is all of it
    loop,        ///< server -> everyone: {Loop} a loop is in the session
    fetch,       ///< client -> server: {id, offset, request}
    blob,        ///< server -> client: {id, request, bytes} then that many bytes in blob frames
    end,         ///< server -> client: {request} the blob is complete
};

/// @brief The wire string of @p m, for the "t" field.
const char* name(Message m);

/// @brief The message @p t names, or false if it names none.
bool parse(const char* t, Message& out);

/// @brief The salt PBKDF2 derives a user's key under, as a prefix: "telepathy:" + user.
constexpr const char* saltPrefix = "telepathy:";

/// @brief How many rounds a new user's key is derived with, unless the config says another.
constexpr int defaultIterations = 200000;

/// @brief What a loop is, as @ref Message::loop and @ref Message::loops describe one.
///
/// `id` is the SHA-256 of the file in lower-case hex, and the only name it has. `bars`, `bpm` and
/// `tick` are what it was recorded against, so a listener can place it on its own grid: it starts
/// at `tick` and lasts `bars` bars at `bpm`.
struct LoopInfo {
    std::string id;            ///< SHA-256 of the file, lower-case hex
    std::string user;          ///< who recorded it
    std::string codec = "flac";
    std::uint64_t bytes = 0;   ///< the file's size
    std::int64_t frames = 0;   ///< sample frames of sound in it
    unsigned rate = audioRate;
    double bpm = 120.0;
    int bars = 4;
    int beatsPerBar = 4;
    double tick = 0.0;         ///< the transport tick it starts on
    double at = 0.0;           ///< server time it was stored
};

}  // namespace telepathy
