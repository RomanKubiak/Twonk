#include "Synths.hpp"

#include "NOTES/KeyArp.hpp"
#include "POLY/PolySeq.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

/// @file Synths.cpp
/// @brief The synths that come and go: see Synths.hpp.

namespace synths {

namespace {
constexpr const char* mc202Owner = "mc202.1";

/// @brief Whether @p p ("wasp.2") is there; one that is on is.
bool there(Parameters& params, const std::string& p)
{
    Parameter* here = params.find(p + ".here");
    const Parameter* on = params.find(p + ".on");
    if (here && on && on->boolValue() && !here->boolValue()) here->set(1.0f);
    return here && here->boolValue();
}

/// @brief Nothing plays or records @p p (target @p target) any more, and its values are where they started.
void forget(Parameters& params, const std::string& p, int target)
{
    rec::Recorder::get().arm(p, rec::off);
    KeyArp::of(target).reset();
    for (int i = 0; i < params.count(); ++i) {
        Parameter& q = params.at(i);
        if (q.id().rfind(p + ".", 0) == 0 && !q.retired() && q.value() != q.defaultValue()) q.set(q.defaultValue());
    }
}
}  // namespace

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
            is = there(params, p);
        }
    next.mc202 = there(params, mc202Owner);
    for (std::size_t c = 0; c < next.chip.size(); ++c) {
        const Parameter* type = params.find("chip." + std::to_string(c + 1) + ".type");
        next.chip[c] = type && type->intValue() > 0;
    }
    if (next.here == now().here && next.polyName == now().polyName && next.chip == now().chip && next.mc202 == now().mc202) return false;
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
    if (kind == poly) PolySeq::of(index).reset();
    forget(params, owner(kind, index), Seq1601::synthTarget(kind, index));
    refresh(params);
}

void addMc202(Parameters& params)
{
    for (const char* tail : {".here", ".on"})
        if (Parameter* p = params.find(std::string(mc202Owner) + tail)) p->set(1.0f);
    refresh(params);
}

void removeMc202(Parameters& params)
{
    forget(params, mc202Owner, Seq1601::mc202);
    refresh(params);
}

}  // namespace synths
