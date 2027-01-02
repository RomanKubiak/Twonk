#include "Typing.hpp"

#include <cctype>
#include <cstring>
#include <utility>

/// @file Typing.cpp
/// @brief The keys waiting for a field (Typing.hpp).

namespace widgets::typing {

namespace {
std::vector<Key> waiting;
int age = 2;   ///< frames since a field asked
}  // namespace

std::vector<Key> take()
{
    age = 0;
    return std::exchange(waiting, {});
}

bool wanted() { return age < 2; }
void give(Key key) { waiting.push_back(std::move(key)); }

void frame()
{
    if (age < 2) ++age;
    if (age >= 2) waiting.clear();
}

Key::Kind append(std::string& text, std::size_t longest, const char* allowed)
{
    for (const Key& k : take()) {
        switch (k.kind) {
        case Key::text:
            if (!allowed) {
                if (text.size() + k.letters.size() <= longest) text += k.letters;
                break;
            }
            for (char c : k.letters) {
                if (!std::strchr(allowed, c)) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                if (c && std::strchr(allowed, c) && text.size() < longest) text += c;
            }
            break;
        case Key::back:
            while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();   // a letter of several bytes, whole
            if (!text.empty()) text.pop_back();
            break;
        case Key::enter:
        case Key::escape: return k.kind;
        default: break;
        }
    }
    return Key::text;
}

}  // namespace widgets::typing
