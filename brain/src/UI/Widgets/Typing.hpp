#pragma once

#include <string>
#include <vector>

/// @file Typing.hpp
/// @brief A computer keyboard's keys, on their way to whatever takes text on the screen.
///
/// A field that is open calls @ref widgets::typing::take every frame it shows; the App gives the keys here while one does
/// (@ref widgets::typing::wanted) and plays with them otherwise. The screen's thread, only.
namespace widgets::typing {

/// @brief What was typed: letters, or a key that is none.
struct Key {
    enum Kind { text, back, del, left, right, home, end, enter, escape } kind = text;
    std::string letters;   ///< of @c text: UTF-8
};

/// @brief The keys since it last asked, and: one is open. Only the first to ask in a frame gets them.
std::vector<Key> take();
/// @brief Whether a field asked in this frame or the one before.
bool wanted();
/// @brief A key from the keyboard, for the field that asks next.
void give(Key key);
/// @brief Once a frame, before anything is drawn: what nobody took is dropped.
void frame();

/// @brief @p text written at its end by what was typed: the fields without a cursor. @p longest letters at most.
/// @param allowed the only characters it may have, or null for any; a small letter counts as its capital when only that is there.
/// @return the ENTER or ESCAPE that was hit, or @c Key::text.
Key::Kind append(std::string& text, std::size_t longest = 200, const char* allowed = nullptr);

/// What the names on the mixer's and the sessions' own keys may have in them.
inline constexpr const char* capitals = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM_ ";
/// ... and those with small letters.
inline constexpr const char* letters = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM./+ qwertyuiopasdfghjklzxcvbnm";

}  // namespace widgets::typing
