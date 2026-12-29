#pragma once

#include <array>
#include <cstdint>
#include <string>

/// @file Sha256.hpp
/// @brief SHA-256, HMAC-SHA256 and PBKDF2-HMAC-SHA256 (FIPS 180-4, RFC 2104, RFC 8018): the
///        loop server's login, where the password itself never crosses the network.
namespace sha256 {

/// @brief A hash as bytes, the first one first (@ref hex writes it out).
using Digest = std::array<std::uint8_t, 32>;

/// @brief The hash of @p data.
Digest hash(const std::string& data);
/// @brief HMAC-SHA256 of @p message under @p key.
Digest hmac(const std::string& key, const std::string& message);
/// @brief PBKDF2-HMAC-SHA256, one 32-byte block.
Digest pbkdf2(const std::string& password, const std::string& salt, int iterations);
/// @brief Lower-case hex.
std::string hex(const Digest& d);
/// @brief The bytes of a hex string ("" if it is not one).
std::string unhex(const std::string& h);

}  // namespace sha256
