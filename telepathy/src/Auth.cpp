#include "telepathy/Auth.hpp"

#include "Sha256.hpp"
#include "telepathy/Protocol.hpp"

#include <random>

namespace telepathy::auth {

std::string deriveKey(const std::string& password, const std::string& user, int iterations)
{
    return sha256::hex(sha256::pbkdf2(password, std::string(saltPrefix) + user, iterations));
}

std::string proof(const std::string& keyHex, const std::string& nonce)
{
    return sha256::hex(sha256::hmac(sha256::unhex(keyHex), nonce));
}

bool sameSecret(const std::string& a, const std::string& b)
{
    // every byte of the longer one is looked at, so the time says nothing about where they differ
    unsigned diff = a.size() == b.size() ? 0u : 1u;
    const std::size_t n = a.size() < b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < n; ++i) diff |= static_cast<unsigned>(a[i] ^ b[i]);
    return diff == 0;
}

std::string randomBytes(std::size_t count)
{
    std::random_device source;   // the OS's generator on both of our platforms
    std::string out(count, '\0');
    for (std::size_t i = 0; i < count; ++i) out[i] = static_cast<char>(source() & 0xff);
    return out;
}

std::string hex(const std::string& bytes)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char c : bytes) {
        out += digits[c >> 4];
        out += digits[c & 0x0f];
    }
    return out;
}

std::string unhex(const std::string& text)
{
    if (text.size() % 2) return {};
    const auto value = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    out.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        const int hi = value(text[i]), lo = value(text[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out += static_cast<char>(hi << 4 | lo);
    }
    return out;
}

std::string contentId(const std::string& bytes) { return sha256::hex(sha256::hash(bytes)); }

}  // namespace telepathy::auth
