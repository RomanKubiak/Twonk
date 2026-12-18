#include "telepathy/Auth.hpp"
#include "telepathy/Frame.hpp"
#include "telepathy/LoopStore.hpp"
#include "telepathy/Protocol.hpp"

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

/// @file TestProtocol.cpp
/// @brief What the framing, the login's arithmetic and the loop store must do.

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::cout << "FAIL " << what << '\n';
        ++failures;
    }
}

using namespace telepathy;

/// Frames come back out as they went in, whole and in order.
void framesRoundTrip()
{
    std::vector<std::uint8_t> wire;
    appendJson(wire, R"({"t":"ping","c":1.5})");
    const std::int16_t samples[4] = {0, -1, 32767, -32768};
    appendAudio(wire, 12.25, samples, 4);
    const char bytes[3] = {'a', 'b', 'c'};
    appendBlob(wire, 7, bytes, sizeof bytes);

    Frame f;
    std::string why;
    check(take(wire, f, why) && f.kind == Kind::json, "a json frame comes back");
    check(f.text() == R"({"t":"ping","c":1.5})", "with its text");

    check(take(wire, f, why) && f.kind == Kind::audio, "an audio frame comes back");
    Audio a;
    check(readAudio(f.payload, a), "an audio payload reads");
    check(a.when == 12.25 && a.count == 4 && a.samples[2] == 32767, "with its time and samples");

    check(take(wire, f, why) && f.kind == Kind::blob, "a blob frame comes back");
    Blob b;
    check(readBlob(f.payload, b), "a blob payload reads");
    check(b.request == 7 && b.bytes == 3 && b.data[0] == 'a', "with its request and bytes");

    check(wire.empty(), "nothing is left over");
    check(!take(wire, f, why) && why.empty(), "an empty stream asks for more");
}

/// A frame that arrives in pieces is read only once all of it is there.
void framesWaitForTheRest()
{
    std::vector<std::uint8_t> whole;
    appendJson(whole, R"({"t":"pong"})");
    Frame f;
    std::string why;
    for (std::size_t n = 0; n < whole.size(); ++n) {
        std::vector<std::uint8_t> part(whole.begin(), whole.begin() + n);
        check(!take(part, f, why) && why.empty(), "a part of a frame asks for more");
    }
    check(take(whole, f, why), "the whole frame reads");
}

/// A length or a kind that cannot be right is called out rather than acted on.
void framesRefuseNonsense()
{
    Frame f;
    std::string why;
    std::vector<std::uint8_t> bad = {static_cast<std::uint8_t>(Kind::json), 0xff, 0xff, 0xff, 0xff};
    check(!take(bad, f, why) && !why.empty(), "a huge length is refused");
    why.clear();
    std::vector<std::uint8_t> strange = {'Z', 0, 0, 0, 0};
    check(!take(strange, f, why) && !why.empty(), "an unknown kind is refused");
}

/// Every message's name survives the trip through its string.
void messageNames()
{
    for (int i = 0; i <= static_cast<int>(Message::end); ++i) {
        const auto m = static_cast<Message>(i);
        Message back{};
        check(parse(name(m), back) && back == m, "a message name parses back");
    }
    Message any{};
    check(!parse("not-a-message", any), "a name that is not one is refused");
}

/// The login proves a password without carrying it, and a wrong one does not pass.
void loginProves()
{
    const std::string key = auth::deriveKey("hunter2", "atom", 1000);
    check(key.size() == 64, "a derived key is 32 bytes of hex");
    check(auth::deriveKey("hunter2", "someone", 1000) != key, "the name is part of the salt");
    const std::string nonce = auth::randomBytes(16);
    check(nonce.size() == 16, "a nonce is as long as asked");
    const std::string good = auth::proof(key, nonce);
    check(auth::sameSecret(good, auth::proof(key, nonce)), "the same password proves the same");
    check(!auth::sameSecret(good, auth::proof(auth::deriveKey("hunter3", "atom", 1000), nonce)),
          "another password does not");
    check(!auth::sameSecret(good, auth::proof(key, auth::randomBytes(16))), "another nonce does not");
}

/// Hex goes both ways, and refuses what is not hex.
void hexRoundTrips()
{
    const std::string bytes("\x00\x01\xfe\xff", 4);
    check(auth::hex(bytes) == "0001feff", "bytes become hex");
    check(auth::unhex("0001feff") == bytes, "and hex becomes bytes");
    check(auth::unhex("0001feffa").empty(), "an odd length is not hex");
    check(auth::unhex("zz").empty(), "a bad digit is not hex");
}

/// A loop is stored under the hash of its bytes, resumes where it stopped, and reads back whole.
void storeKeepsLoops()
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "telepathy-test-loops";
    std::error_code ec;
    fs::remove_all(root, ec);
    LoopStore store(root);

    std::string bytes;
    for (int i = 0; i < 5000; ++i) bytes += static_cast<char>(i * 7 + 3);
    const std::string id = auth::contentId(bytes);

    check(!store.has(id), "a loop it has never seen is not there");
    check(store.progress(id) == 0, "and none of it has arrived");

    check(store.write(id, 0, bytes.data(), 2000), "the first piece is taken");
    check(store.progress(id) == 2000, "and counted");
    check(!store.write(id, 0, bytes.data(), 10), "a piece that does not follow on is refused");
    check(store.write(id, 2000, bytes.data() + 2000, bytes.size() - 2000), "the rest is taken");

    LoopInfo info;
    info.id = id;
    info.user = "atom";
    info.bytes = bytes.size();
    info.bars = 4;
    info.bpm = 125.0;
    std::string why;
    check(store.finish(info, why), "it is stored once all of it is there");
    check(store.has(id), "and found by its id");

    LoopInfo back;
    check(store.get(id, back) && back.bpm == 125.0 && back.user == "atom", "with what it is");
    check(store.list().size() == 1, "and listed");

    const std::vector<std::uint8_t> part = store.read(id, 100, 50);
    check(part.size() == 50 && part[0] == static_cast<std::uint8_t>(bytes[100]), "it reads back from an offset");
    check(store.read(id, bytes.size(), 10).empty(), "and is empty past its end");

    // bytes that are not the ones the id names are not stored under it
    const std::string lie = auth::contentId("something else");
    LoopInfo wrong = info;
    wrong.id = lie;
    check(store.write(lie, 0, bytes.data(), bytes.size()), "another id takes the bytes");
    check(!store.finish(wrong, why) && !why.empty(), "but they are refused as not being that loop");
    check(!store.has(lie), "so nothing is stored under it");

    fs::remove_all(root, ec);
}

}  // namespace

int main()
{
    framesRoundTrip();
    framesWaitForTheRest();
    framesRefuseNonsense();
    messageNames();
    loginProves();
    hexRoundTrips();
    storeKeepsLoops();
    if (failures == 0) std::cout << "all good\n";
    return failures == 0 ? 0 : 1;
}
