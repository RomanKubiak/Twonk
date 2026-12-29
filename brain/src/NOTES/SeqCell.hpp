#pragma once

#include "CELLS/CellHost.hpp"
#include "cell/Sequencer.hpp"

#include <cstring>
#include <memory>
#include <string>
#include <type_traits>

/// @file SeqCell.hpp
/// @brief The core's side of a note sequencer that is a cell (cell/Sequencer.hpp).

/// @brief A sequencer @p T, played by its cell a stretch at a time; everything on the UI thread.
///
/// @c seq is the sequencer: the panel reads and changes it at any time but between @ref begin and
/// @ref finish. A cell that is late or has yet to start plays nothing: the core plays the stretch
/// here, the same. One that has crashed is silent, its notes let go of, until it is up again.
template <class T> class SeqCell {
public:
    /// @brief What goes to the cell: the sequencer, its place on the transport, its keys.
    using S = Keyed<T>;
    static_assert(std::is_trivially_copyable_v<S>, "a sequencer goes to its cell and back as bytes");

    /// @brief Start the cell @p program (its name, as CellHost::defaultPath takes it); @p a goes to the sequencer.
    template <class... A> explicit SeqCell(const std::string& program, A... a) : seq(a...)
    {
        host = std::make_unique<CellHost>(program, CellHost::defaultPath(program), priority, cell::seqPortBytes<S>());
        host->setSynchronous(true);
        if (auto* p = port()) p->stateBytes = sizeof(S);
    }

    S seq;   ///< the sequencer; see above for when it may be touched

    /// @brief Hand the stretch to the cell. Never waits.
    void begin(const SeqWindow& w)
    {
        window = w;
        waiting = false;
        cell::SeqPort* p = port();
        if (!p || !host->live()) return;
        const unsigned g = host->generation();
        const bool fresh = g != generation;   // a cell that has just started knows nothing
        if (!fresh && p->done.load(std::memory_order_acquire) != asked) {   // still on an earlier one
            if (CellHost::nowNs() - askedAt > 1000000000) {
                askedAt = CellHost::nowNs();
                host->restart();
            }
            return;
        }
        generation = g;
        const unsigned revision = coldRevision();
        p->from = static_cast<std::uint32_t>(fresh || revision != sentRevision ? 0 : cell::hotOffset(seq));
        sentRevision = revision;
        std::memcpy(p->state + p->from, reinterpret_cast<const unsigned char*>(&seq) + p->from, sizeof(S) - p->from);
        p->window = w;
        p->asked.store(++asked, std::memory_order_release);
        askedAt = CellHost::nowNs();
        waiting = host->beginBlock(0, 1, {});
    }

    /// @brief Take what it played, waited for until @p deadlineNs, and give it to @p out.
    void finish(std::int64_t deadlineNs, Seq1601::NoteSink& out)
    {
        cell::SeqPort* p = port();
        if (waiting) {
            waiting = false;
            float l = 0.0f, r = 0.0f;
            host->endBlock(0, &l, &r, 1, deadlineNs);
            if (p->done.load(std::memory_order_acquire) == asked) {
                const std::size_t hot = cell::hotOffset(seq);
                std::memcpy(reinterpret_cast<unsigned char*>(&seq) + hot, p->state + hot, sizeof(S) - hot);
                cell::playEvents(p->events, static_cast<int>(p->eventCount), out);
                ++played;
                return;
            }
        }
        if (p && host->generation() > 0 && !host->live()) {   // it crashed: what crashed it stays out of the core
            LaneSink(out, seq.holding).release(~std::uint32_t{0}, 0);
            return;
        }
        ++playedHere;
        playWindow(seq, window, out);
    }

    /// @brief Every note it holds, let go of.
    void silence(Seq1601::NoteSink& out) { LaneSink(out, seq.holding).release(~std::uint32_t{0}, 0); }

    std::unique_ptr<CellHost> host;             ///< its cell; null once it has been given away, and nothing here may be called then
    std::uint64_t played = 0, playedHere = 0;   ///< stretches the cell played, and the core

private:
    static constexpr int priority = 30;   ///< under every cell that makes sound
    cell::SeqPort* port() const { return static_cast<cell::SeqPort*>(host->extra()); }
    unsigned coldRevision() const
    {
        if constexpr (cell::requires_hot<S>::value) return seq.revision();
        else return 0;
    }

    SeqWindow window;
    bool waiting = false;
    std::uint32_t asked = 0;
    unsigned generation = 0, sentRevision = 0;
    std::int64_t askedAt = 0;
};
