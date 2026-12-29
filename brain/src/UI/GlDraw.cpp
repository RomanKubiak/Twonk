#include "GlDraw.hpp"

#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>

#include <SDL.h>
#include <SDL_opengles2_khrplatform.h>
#include <SDL_opengles2_gl2platform.h>
#include <SDL_opengles2_gl2.h>

#include "imgui.h"
#include "imgui_impl_sdlrenderer2.h"

/// @file GlDraw.cpp
/// @brief ImGui's draw lists by OpenGL ES 2, in SDL's context.

namespace gldraw {
namespace {

// what is used of GL, from the library SDL has loaded
#define TWONK_GL(X)                                                                                                                                  \
    X(glActiveTexture) X(glAttachShader) X(glBindAttribLocation) X(glBindBuffer) X(glBindTexture) X(glBlendEquation) X(glBlendFuncSeparate)          \
    X(glBufferData) X(glCompileShader) X(glCreateProgram) X(glCreateShader) X(glDeleteShader) X(glDeleteBuffers) X(glDisable) X(glDisableVertexAttribArray)             \
    X(glDrawElements) X(glEnable) X(glEnableVertexAttribArray) X(glGenBuffers) X(glGetIntegerv) X(glGetProgramiv) X(glGetUniformLocation)            \
    X(glGetVertexAttribiv) X(glIsEnabled) X(glLinkProgram) X(glScissor) X(glShaderSource) X(glUniform1i) X(glUniform4f) X(glUseProgram)              \
    X(glVertexAttribPointer) X(glViewport)
struct Gl {
#define X(name) decltype(&::name) name = nullptr;
    TWONK_GL(X)
#undef X
    bool load()
    {
        bool all = true;
#define X(name) all = (name = reinterpret_cast<decltype(&::name)>(SDL_GL_GetProcAddress(#name))) != nullptr && all;
        TWONK_GL(X)
#undef X
        return all;
    }
};

// Drawings that stay, by number: a list drawn this frame may name one that has gone since.
std::map<std::uint64_t, const Still*> stills;

struct Placed {   ///< What the draw list's callback carries.
    std::uint64_t id;
    ImVec2 at;
};
void placed(const ImDrawList*, const ImDrawCmd*) {}   // known by its address; drawn by Screen::draw

struct Screen {
    struct Held {
        GLuint corners = 0, order = 0;
    };
    std::map<std::uint64_t, Held> held;   ///< The stills this context has.
    Gl gl;
    GLuint program = 0, vertices = 0, indices = 0;
    GLint toScreen = -1;
    bool works = false;

    explicit Screen(SDL_Renderer* renderer)
    {
        SDL_RendererInfo info{};
        if (std::getenv("TWONK_SDL_DRAW") || SDL_GetRendererInfo(renderer, &info) != 0 || std::strcmp(info.name, "opengles2") != 0) return;
        SDL_RenderFlush(renderer);   // makes its context the current one
        if (!gl.load()) return;
        const char* corner = "attribute vec2 p; attribute vec2 t; attribute vec4 c; uniform vec4 s; varying vec2 uv; varying vec4 col;"
                             "void main() { uv = t; col = c; gl_Position = vec4(p * s.xy + s.zw, 0.0, 1.0); }";
        const char* dot = "precision mediump float; uniform sampler2D tex; varying vec2 uv; varying vec4 col; void main() { gl_FragColor = col * texture2D(tex, uv); }";
        program = gl.glCreateProgram();
        for (const auto& [kind, text] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, corner}, {GL_FRAGMENT_SHADER, dot}}) {
            const GLuint shader = gl.glCreateShader(kind);
            gl.glShaderSource(shader, 1, &text, nullptr), gl.glCompileShader(shader), gl.glAttachShader(program, shader), gl.glDeleteShader(shader);
        }
        gl.glBindAttribLocation(program, 0, "p"), gl.glBindAttribLocation(program, 1, "t"), gl.glBindAttribLocation(program, 2, "c");
        gl.glLinkProgram(program);
        GLint linked = 0;
        gl.glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            std::fprintf(stderr, "gldraw: the shaders do not link; SDL draws\n");
            return;
        }
        toScreen = gl.glGetUniformLocation(program, "s");
        gl.glGenBuffers(1, &vertices), gl.glGenBuffers(1, &indices);
        works = true;
    }

    /// @brief GL as SDL left it: its renderer keeps in mind what it has set, and does not set it again.
    struct Before {
        const Gl& gl;
        GLint program = 0, unit = 0, texture = 0, array = 0, elements = 0, view[4]{}, clip[4]{}, blend[5]{}, attrib[3]{};
        GLboolean blending = 0, clipping = 0;
        explicit Before(const Gl& g) : gl(g)
        {
            gl.glGetIntegerv(GL_CURRENT_PROGRAM, &program), gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
            gl.glActiveTexture(GL_TEXTURE0), gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
            gl.glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array), gl.glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elements);
            gl.glGetIntegerv(GL_VIEWPORT, view), gl.glGetIntegerv(GL_SCISSOR_BOX, clip);
            const GLenum which[5] = {GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB, GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA, GL_BLEND_EQUATION_RGB};
            for (int i = 0; i < 5; ++i) gl.glGetIntegerv(which[i], &blend[i]);
            for (GLuint i = 0; i < 3; ++i) gl.glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &attrib[i]);
            blending = gl.glIsEnabled(GL_BLEND), clipping = gl.glIsEnabled(GL_SCISSOR_TEST);
        }
        ~Before()
        {
            gl.glUseProgram(static_cast<GLuint>(program)), gl.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture)), gl.glActiveTexture(static_cast<GLenum>(unit));
            gl.glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array)), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(elements));
            gl.glViewport(view[0], view[1], view[2], view[3]), gl.glScissor(clip[0], clip[1], clip[2], clip[3]);
            gl.glBlendEquation(static_cast<GLenum>(blend[4]));
            gl.glBlendFuncSeparate(static_cast<GLenum>(blend[0]), static_cast<GLenum>(blend[1]), static_cast<GLenum>(blend[2]), static_cast<GLenum>(blend[3]));
            for (GLuint i = 0; i < 3; ++i) attrib[i] ? gl.glEnableVertexAttribArray(i) : gl.glDisableVertexAttribArray(i);
            blending ? gl.glEnable(GL_BLEND) : gl.glDisable(GL_BLEND);
            clipping ? gl.glEnable(GL_SCISSOR_TEST) : gl.glDisable(GL_SCISSOR_TEST);
        }
    };

    void draw(ImDrawData* data, SDL_Renderer* renderer)
    {
        const int w = static_cast<int>(data->DisplaySize.x * data->FramebufferScale.x), h = static_cast<int>(data->DisplaySize.y * data->FramebufferScale.y);
        if (w <= 0 || h <= 0) return;
        if (data->Textures)
            for (ImTextureData* t : *data->Textures)
                if (t->Status != ImTextureStatus_OK) ImGui_ImplSDLRenderer2_UpdateTexture(t);
        SDL_RenderFlush(renderer);
        const Before before(gl);
        gl.glViewport(0, 0, w, h);
        gl.glEnable(GL_BLEND), gl.glEnable(GL_SCISSOR_TEST);
        gl.glBlendEquation(GL_FUNC_ADD), gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.glUseProgram(program);
        const float sx = 2.0f / data->DisplaySize.x, sy = -2.0f / data->DisplaySize.y;
        gl.glUniform4f(toScreen, sx, sy, -1.0f - data->DisplayPos.x * sx, 1.0f - data->DisplayPos.y * sy);
        gl.glBindBuffer(GL_ARRAY_BUFFER, vertices), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
        for (GLuint i = 0; i < 3; ++i) gl.glEnableVertexAttribArray(i);
        for (auto i = held.begin(); i != held.end();)
            if (stills.count(i->first)) ++i;
            else gl.glDeleteBuffers(1, &i->second.corners), gl.glDeleteBuffers(1, &i->second.order), i = held.erase(i);
        SDL_Texture* bound = nullptr;
        for (const ImDrawList* list : data->CmdLists) {
            if (list->CmdBuffer.Size == 0) continue;
            gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(list->VtxBuffer.Size) * static_cast<GLsizeiptr>(sizeof(ImDrawVert)), list->VtxBuffer.Data, GL_STREAM_DRAW);
            gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(list->IdxBuffer.Size) * static_cast<GLsizeiptr>(sizeof(ImDrawIdx)), list->IdxBuffer.Data, GL_STREAM_DRAW);
            const auto corners = [&](std::size_t first) {
                const auto at = [&](std::size_t field) { return reinterpret_cast<const void*>(first * sizeof(ImDrawVert) + field); };
                gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert), at(offsetof(ImDrawVert, pos)));
                gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert), at(offsetof(ImDrawVert, uv)));
                gl.glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ImDrawVert), at(offsetof(ImDrawVert, col)));
            };
            const auto clip = [&](const ImVec4& r) {
                const int x0 = std::max(0, static_cast<int>((r.x - data->DisplayPos.x) * data->FramebufferScale.x)), y0 = std::max(0, static_cast<int>((r.y - data->DisplayPos.y) * data->FramebufferScale.y));
                const int x1 = std::min(w, static_cast<int>((r.z - data->DisplayPos.x) * data->FramebufferScale.x)), y1 = std::min(h, static_cast<int>((r.w - data->DisplayPos.y) * data->FramebufferScale.y));
                if (x1 <= x0 || y1 <= y0) return false;
                gl.glScissor(x0, h - y1, x1 - x0, y1 - y0);
                return true;
            };
            const auto picture = [&](ImTextureID id) {
                float tw = 1.0f, th = 1.0f;
                if (SDL_Texture* t = reinterpret_cast<SDL_Texture*>(static_cast<std::intptr_t>(id)); t != bound && t && SDL_GL_BindTexture(t, &tw, &th) == 0) bound = t;
            };
            constexpr GLenum wide = sizeof(ImDrawIdx) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
            const auto start = [](unsigned index) { return reinterpret_cast<const void*>(static_cast<std::size_t>(index) * sizeof(ImDrawIdx)); };
            std::size_t from = ~std::size_t{0};
            for (const ImDrawCmd& c : list->CmdBuffer) {
                if (c.UserCallback == placed) {
                    const Placed& p = *static_cast<const Placed*>(c.UserCallbackData);
                    const auto s = stills.find(p.id);
                    if (s == stills.end() || !clip(c.ClipRect)) continue;
                    Held& there = held[p.id];
                    const bool made = there.corners == 0;
                    if (made) gl.glGenBuffers(1, &there.corners), gl.glGenBuffers(1, &there.order);
                    gl.glBindBuffer(GL_ARRAY_BUFFER, there.corners), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, there.order);
                    if (made) {
                        gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(s->second->corners.size() * sizeof(ImDrawVert)), s->second->corners.data(), GL_STATIC_DRAW);
                        gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(s->second->order.size() * sizeof(ImDrawIdx)), s->second->order.data(), GL_STATIC_DRAW);
                    }
                    picture(ImGui::GetIO().Fonts->TexRef.GetTexID());
                    gl.glUniform4f(toScreen, sx, sy, -1.0f + (p.at.x - data->DisplayPos.x) * sx, 1.0f + (p.at.y - data->DisplayPos.y) * sy);
                    for (const Still::Piece& q : s->second->pieces) corners(q.corner), gl.glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(q.indices), wide, start(q.index));
                    gl.glUniform4f(toScreen, sx, sy, -1.0f - data->DisplayPos.x * sx, 1.0f - data->DisplayPos.y * sy);
                    gl.glBindBuffer(GL_ARRAY_BUFFER, vertices), gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
                    from = ~std::size_t{0};
                    continue;
                }
                if (c.UserCallback) {
                    if (c.UserCallback != ImGui::GetPlatformIO().DrawCallback_ResetRenderState) c.UserCallback(list, &c);
                    continue;
                }
                if (c.ElemCount == 0 || !clip(c.ClipRect)) continue;
                picture(c.GetTexID());
                if (from != c.VtxOffset) from = c.VtxOffset, corners(from);   // ES 2 has no first corner for its indices: the lists begin there instead
                gl.glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(c.ElemCount), wide, start(c.IdxOffset));
            }
        }
    }
};

std::map<SDL_Renderer*, std::unique_ptr<Screen>> screens;

}  // namespace

void render(ImDrawData* data, SDL_Renderer* renderer)
{
    std::unique_ptr<Screen>& s = screens[renderer];
    if (!s) {
        s = std::make_unique<Screen>(renderer);
        std::printf("gldraw: %s\n", s->works ? "straight to OpenGL ES 2" : "by SDL");
    }
    if (s->works) s->draw(data, renderer);
    else ImGui_ImplSDLRenderer2_RenderDrawData(data, renderer);
}

Still::Still(const ImDrawList& from) : corners(from.VtxBuffer.begin(), from.VtxBuffer.end()), order(from.IdxBuffer.begin(), from.IdxBuffer.end()), id([] { static std::uint64_t last = 0; return ++last; }())
{
    for (const ImDrawCmd& c : from.CmdBuffer)
        if (c.ElemCount > 0 && !c.UserCallback) {
            unsigned most = 0;
            for (unsigned i = 0; i < c.ElemCount; ++i) most = std::max(most, static_cast<unsigned>(order[c.IdxOffset + i]));
            pieces.push_back({c.VtxOffset, most + 1, c.IdxOffset, c.ElemCount});
        }
    stills[id] = this;
}
Still::~Still() { stills.erase(id); }

void Still::draw(ImDrawList* list, ImVec2 at) const
{
    if (!screens.empty() && std::all_of(screens.begin(), screens.end(), [](const auto& s) { return s.second->works; })) {
        Placed p{id, at};
        list->AddCallback(placed, &p, sizeof p);
        return;
    }
    for (const Piece& q : pieces) {
        list->PrimReserve(static_cast<int>(q.indices), static_cast<int>(q.corners));
        const unsigned first = list->_VtxCurrentIdx;
        for (unsigned i = 0; i < q.corners; ++i) {
            ImDrawVert v = corners[q.corner + i];
            v.pos.x += at.x, v.pos.y += at.y;
            *list->_VtxWritePtr++ = v;
        }
        for (unsigned i = 0; i < q.indices; ++i) *list->_IdxWritePtr++ = static_cast<ImDrawIdx>(first + order[q.index + i]);
        list->_VtxCurrentIdx += q.corners;
    }
}

void forget(SDL_Renderer* renderer) { screens.erase(renderer); }   // the context, and all in it, goes with the renderer

}  // namespace gldraw
