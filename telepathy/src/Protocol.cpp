#include "telepathy/Protocol.hpp"

#include <cstring>

namespace telepathy {
namespace {

/// The wire string of every message, in the order of @ref Message.
constexpr const char* names[] = {"challenge", "hello", "welcome", "peers", "error", "ping", "pong", "tempo",
                                 "loops", "offer", "want", "have", "done", "loop", "fetch", "blob", "end"};
constexpr int count = static_cast<int>(sizeof names / sizeof names[0]);

}  // namespace

const char* name(Message m)
{
    const int i = static_cast<int>(m);
    return i >= 0 && i < count ? names[i] : "";
}

bool parse(const char* t, Message& out)
{
    if (!t) return false;
    for (int i = 0; i < count; ++i)
        if (std::strcmp(t, names[i]) == 0) {
            out = static_cast<Message>(i);
            return true;
        }
    return false;
}

}  // namespace telepathy
