#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "imgui.h"

struct SDL_Renderer;

/// @file GlDraw.hpp
/// @brief The interface's triangles straight to OpenGL ES 2, in the context SDL's renderer has.
///
/// SDL_RenderGeometry copies every corner of every triangle, one by one, and again for the driver: with the 99€ rack on
/// the screen that was more than half of the interface's time on the brain (scripture/brain/ui-speed.md). Here each draw
/// list goes over as it is, its corners shared by the triangles, and a clip rectangle costs one call.
namespace gldraw {
/// @brief Draw @p data. Where the renderer is not "opengles2" (a desktop, a headless screenshot), or with
///        TWONK_SDL_DRAW set, ImGui's SDL renderer does it as before.
void render(ImDrawData* data, SDL_Renderer* renderer);
/// @brief Before @p renderer is destroyed: forget what was made in its context.
void forget(SDL_Renderer* renderer);

/// @brief Triangles that stay the same from frame to frame, around a place of their own: kept by the graphics chip.
class Still {
public:
    /// @brief Take over what is in @p from, all of it in the font's picture.
    explicit Still(const ImDrawList& from);
    ~Still();
    Still(const Still&) = delete;
    Still& operator=(const Still&) = delete;
    /// @brief Put them into @p list with their place at @p at: one call where GL draws, else a copy of them.
    void draw(ImDrawList* list, ImVec2 at) const;

    /// @brief One call's worth of the triangles: as many corners as 16-bit indices reach.
    struct Piece {
        /// @brief Its first corner in @ref corners and how many; its first in @ref order and how many.
        unsigned corner = 0, corners = 0, index = 0, indices = 0;
    };
    std::vector<ImDrawVert> corners;   ///< around the place, in pixels
    std::vector<ImDrawIdx> order;   ///< three a triangle, counted from the piece's first corner
    std::vector<Piece> pieces;   ///< all of it, in order
    const std::uint64_t id;   ///< its own, never used twice: what the graphics chip's copy is found by
};
}  // namespace gldraw
