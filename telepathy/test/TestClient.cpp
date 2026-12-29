#include "telepathy/Auth.hpp"
#include "telepathy/Client.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

/// @file TestClient.cpp
/// @brief Drives @ref telepathy::Client against a server that is actually running, which is the
///        one thing the unit tests cannot do.
///
///     telepathy-client-test HOST PORT USER PASSWORD
///
/// It joins, uploads a loop of its own making, waits to be told about it, fetches it back and
/// checks the bytes are the ones the id names. This is the path the plugin takes, so it is the path
/// worth proving.

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << '\n';
    if (!ok) ++failures;
}

/// @brief Waits for @p until to come true, or gives up.
/// @tparam Until anything callable that answers true when the waiting is over.
template <typename Until>
bool waitFor(Until until, double seconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        if (until()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return until();
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 5) {
        std::cerr << "telepathy-client-test HOST PORT USER PASSWORD\n";
        return 2;
    }
    telepathy::Client::Settings s;
    s.host = argv[1];
    s.port = static_cast<std::uint16_t>(std::atoi(argv[2]));
    s.user = argv[3];
    s.password = argv[4];

    telepathy::Client client;
    client.connect(s);

    check(waitFor([&] { return client.online(); }, 10.0), "it joins the session");
    if (!client.online()) {
        std::cout << "  (" << client.status().message << ")\n";
        return 1;
    }
    const telepathy::Client::Status joined = client.status();
    std::cout << "  joined as " << joined.you << (joined.leader ? ", leading" : ", following") << '\n';

    check(waitFor([&] { return client.status().rttMs > 0.0; }, 5.0), "the clock settles");
    std::cout << "  roundtrip " << client.status().rttMs << " ms, offset " << client.status().offsetMs << " ms\n";
    check(client.serverNow() > 0.0, "the server's clock can be read");

    // A loop of our own: bytes that compress badly, so the sizes are what they look like, and a
    // different one every run so the sending is really exercised and not answered from the store.
    auto made = std::make_shared<std::vector<std::uint8_t>>();
    made->reserve(200000);
    auto x = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    for (int i = 0; i < 200000; ++i) {
        x = x * 1664525u + 1013904223u;
        made->push_back(static_cast<std::uint8_t>(x >> 24));
    }
    const std::string id = telepathy::auth::contentId(std::string(reinterpret_cast<const char*>(made->data()), made->size()));

    telepathy::LoopInfo what;
    what.bars = 4;
    what.bpm = 125.0;
    what.beatsPerBar = 4;
    what.rate = telepathy::audioRate;
    what.frames = telepathy::audioRate * 8;
    const auto knowsTheLoop = [&] {
        for (const telepathy::LoopInfo& i : client.loops())
            if (i.id == id) return true;
        return false;
    };
    client.upload(made, what);

    check(waitFor(knowsTheLoop, 15.0), "the session takes the loop and lists it by the hash of its bytes");
    for (const telepathy::LoopInfo& i : client.loops())
        if (i.id == id) {
            check(i.bars == 4 && i.bpm == 125.0, "with the bars and tempo it was given");
            check(i.user == joined.you, "and who recorded it");
        }

    // offered again, the session should say it already has those bytes and ask for none of them
    const telepathy::Client::Status beforeAgain = client.status();
    client.upload(made, what);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    check(knowsTheLoop(), "offering the same loop again leaves it in place");
    check(client.status().state == telepathy::Client::State::online, "and does not upset the session");
    check(client.status().uploadTotal == 0, "and sends none of it a second time");
    (void)beforeAgain;

    client.fetch(id);
    telepathy::Client::Fetched back;
    check(waitFor([&] { return client.takeFetched(back); }, 20.0), "it comes back when asked for");
    check(back.id == id, "as the loop that was asked for");
    check(back.bytes.size() == made->size(), "the whole of it");
    check(back.bytes == *made, "byte for byte");

    client.disconnect();
    check(waitFor([&] { return !client.online(); }, 5.0), "and it leaves when told to");

    std::cout << (failures == 0 ? "all good\n" : "failed\n");
    return failures == 0 ? 0 : 1;
}
