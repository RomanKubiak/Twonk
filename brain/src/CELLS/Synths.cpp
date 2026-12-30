#include "Synths.hpp"

#include "NOTES/KeyArp.hpp"
#include "POLY/PolySeq.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

/// @file Synths.cpp
/// @brief The synths that come and go: see Synths.hpp.

namespace synths {

bool refresh(Parameters& params)
{
    Now next;
    for (int k = 0; k < kinds; ++k)
        for (int i = 0; i < each; ++i) {
            const std::string p = owner(k, i);
            bool& is = next.here[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)];
            if (k == poly) {
                const Parameter* synth = params.find(p + ".synth");
                is = synth && synth->intValue() > 0;
                if (is) next.polyName[static_cast<std::size_t>(i)] = synth->options()[static_cast<std::size_t>(synth->intValue())];
                continue;
            }
            Parameter* there = params.find(p + ".here");
            const Parameter* on = params.find(p + ".on");
            if (there && on && on->boolValue() && !there->boolValue()) there->set(1.0f);
            is = there && there->boolValue();
        }
    for (std::size_t c = 0; c < next.chip.size(); ++c) {
        const Parameter* type = params.find("chip." + std::to_string(c + 1) + ".type");
        next.chip[c] = type && type->intValue() > 0;
    }
    if (next.here == now().here && next.polyName == now().polyName && next.chip == now().chip) return false;
    now() = next;
    return true;
}

int add(Parameters& params, int kind, int synth)
{
    for (int i = 0; i < each; ++i) {
        const std::string p = owner(kind, i);
        Parameter* there = params.find(p + (kind == poly ? ".synth" : ".here"));
        if (!there || there->intValue() > 0) continue;
        there->set(kind == poly ? static_cast<float>(synth) : 1.0f);
        if (Parameter* on = params.find(p + ".on"); on && kind != poly) on->set(1.0f);
        refresh(params);
        return i;
    }
    return -1;
}

void remove(Parameters& params, int kind, int index)
{
    const std::string p = owner(kind, index);
    rec::Recorder::get().arm(p, rec::off);
    KeyArp::of(Seq1601::synthTarget(kind, index)).reset();
    if (kind == poly) PolySeq::of(index).reset();
    for (int i = 0; i < params.count(); ++i) {
        Parameter& q = params.at(i);
        if (q.id().rfind(p + ".", 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
    }
    refresh(params);
}

}  // namespace synths
