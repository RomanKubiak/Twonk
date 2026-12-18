#pragma once

#include <string>

/// @file Auth.hpp
/// @brief The login's arithmetic: deriving a user's key, proving a password without sending it,
///        and comparing a proof without leaking how much of it matched.
namespace telepathy::auth {

/// @brief The key stored for a user: PBKDF2-HMAC-SHA256 over their password.
/// @param password what they typed.
/// @param user their name; it is part of the salt, so the same password under two names derives
///        two keys.
/// @param iterations rounds, from the config.
/// @return 32 bytes, as lower-case hex - what the config file keeps.
std::string deriveKey(const std::string& password, const std::string& user, int iterations);

/// @brief The answer to a challenge: HMAC-SHA256 of @p nonce under the user's key.
/// @param keyHex the key, as @ref deriveKey returned it.
/// @param nonce the challenge's bytes (not hex).
/// @return lower-case hex, to go in @ref telepathy::Message::hello as `proof`.
std::string proof(const std::string& keyHex, const std::string& nonce);

/// @brief Whether @p a and @p b are the same, in time that does not depend on where they differ.
bool sameSecret(const std::string& a, const std::string& b);

/// @brief @p count fresh random bytes, from the system's generator.
/// @note Used for the challenge nonce; it must not repeat.
std::string randomBytes(std::size_t count);

/// @brief Lower-case hex of @p bytes.
std::string hex(const std::string& bytes);

/// @brief The bytes of lower- or upper-case hex @p text ("" when it is not hex).
std::string unhex(const std::string& text);

/// @brief The SHA-256 of @p bytes as lower-case hex: a loop's id.
std::string contentId(const std::string& bytes);

}  // namespace telepathy::auth
