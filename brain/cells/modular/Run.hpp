#pragma once

#include <bitset>
#include <memory>
#include <type_traits>

#include "Rack.hpp"

/// @file Run.hpp
/// @brief How the rack's modules are computed: the order, in steps, and each step a stretch of samples at a time.
///
/// A module whose inputs come from modules that do not hear it in turn is computed for a whole stretch at once, its
/// outputs kept for those after it: the processor stays in one module's code and memory, 32 samples long. Modules in a
/// ring of cables (feedback) are one step together and take turns every sample, so that the ring is one sample late in
/// one place and nowhere else. Either way each input has its cable's value of the same sample.
/// See scripture/brain/cells/modular.md.
namespace rack {

constexpr int stretch = 32;

/// @brief Where an input's volts are: a kept stretch (step 1), or another's jack as it stands (step 0, in a ring).
struct Feed {
    const double* from = nullptr;
    int step = 0, to = 0;
};
struct Stretch {
    const cell::MidiEvent* midi = nullptr;
    unsigned midiCount = 0;
    int first = 0, frames = 0;   ///< Of the block.
};
struct Node;
using Go = void (*)(Node&, const Stretch&, int from, int to);
using Kept = std::array<std::array<double, stretch>, outsEach>;

struct Node {
    Module* module = nullptr;
    Go go = nullptr;
    Kept* kept = nullptr;
    std::array<Feed, 16> feeds{};
    std::array<std::uint8_t, outsEach> goes{};   ///< The outputs that go somewhere.
    int feedCount = 0, goesCount = 0;
};

/// @brief @p T's samples @p from to @p to of the stretch. A half: AUDIO I/O's, whose two sides know nothing of each other.
template <class T, void (T::*Sample)(int) = nullptr>
void go(Node& n, const Stretch& s, int from, int to)
{
    T& m = static_cast<T&>(*n.module);
    constexpr bool hears = !std::is_same_v<decltype(&T::midi), decltype(&Module::midi)>;
    unsigned e = 0;
    if constexpr (hears)
        while (e < s.midiCount && static_cast<int>(s.midi[e].frame) < s.first + from) ++e;
    for (int f = from; f < to; ++f) {
        if constexpr (hears)
            for (; e < s.midiCount && static_cast<int>(s.midi[e].frame) <= s.first + f; ++e) m.T::midi(s.midi[e]);
        for (int i = 0; i < n.feedCount; ++i) m.in[static_cast<std::size_t>(n.feeds[static_cast<std::size_t>(i)].to)] = n.feeds[static_cast<std::size_t>(i)].from[n.feeds[static_cast<std::size_t>(i)].step * f];
        if constexpr (Sample != nullptr) (m.*Sample)(s.first + f);
        else m.T::sample(s.first + f);
        for (int o = 0; o < n.goesCount; ++o) (*n.kept)[n.goes[static_cast<std::size_t>(o)]][static_cast<std::size_t>(f)] = m.out[n.goes[static_cast<std::size_t>(o)]];
    }
}

/// @brief The steps: a node, or the nodes of a ring, one after the other in @ref nodes.
struct Plan {
    static constexpr int room = modules + 1;   ///< AUDIO I/O is two.
    struct Step {
        int first = 0, count = 0;
    };
    std::array<Node, static_cast<std::size_t>(room)> nodes{};
    std::array<Step, static_cast<std::size_t>(room)> steps{};
    int nodeCount = 0, stepCount = 0;

    void run(const Stretch& s)
    {
        for (int k = 0; k < stepCount; ++k) {
            const Step& step = steps[static_cast<std::size_t>(k)];
            Node* n = &nodes[static_cast<std::size_t>(step.first)];
            if (step.count == 1) n->go(*n, s, 0, s.frames);
            else
                for (int f = 0; f < s.frames; ++f)
                    for (int i = 0; i < step.count; ++i) n[i].go(n[i], s, f, f + 1);
        }
    }
};

/// @brief A way through @p here of the cables @p after (bit j of after[i]: i hears j): each with, or after, all it
///        hears, and where it is free as @p order has them. @p to gets the numbers, ring[k] true where to[k] goes on with the ring before it.
template <std::size_t N>
int sort(const std::array<std::bitset<N>, N>& after, const std::array<bool, N>& here, const std::array<int, N>& order, std::array<int, N>& to, std::array<bool, N>& ring)
{
    std::array<std::bitset<N>, N> all = after;   // all it hears, over any number of cables
    for (std::size_t via = 0; via < N; ++via)
        for (std::size_t i = 0; i < N; ++i)
            if (all[i][via]) all[i] |= all[via];
    std::bitset<N> done;
    int count = 0;
    for (bool more = true; more;) {
        more = false;
        for (const int o : order) {
            const std::size_t i = static_cast<std::size_t>(o);
            if (!here[i] || done[i]) continue;
            std::bitset<N> with;   // the ring it is in
            with[i] = true;
            for (std::size_t j = 0; j < N; ++j)
                if (all[i][j] && all[j][i]) with[j] = true;
            if ((all[i] & ~done & ~with).any()) continue;
            bool first = true;
            for (const int p : order)
                if (with[static_cast<std::size_t>(p)]) to[static_cast<std::size_t>(count)] = p, ring[static_cast<std::size_t>(count++)] = !first, first = false;
            done |= with, more = true;
            break;
        }
    }
    return count;
}

}  // namespace rack
