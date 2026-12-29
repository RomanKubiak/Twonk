#include "ExternalInserts.hpp"

#include "ChannelMixer.hpp"
#include "AUDIO/Effects.hpp"
#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

/// @file ExternalInserts.cpp
/// @brief The parameters of the EXTERNAL inserts: see ExternalInserts.hpp.

static_assert(external::deviceInputs == ChannelMixer::inputTracks && external::mixerInputs == ChannelMixer::mxrTracks);

void ExternalInserts::poll()
{
    for (const Slot& s : slots) {
        const bool wanted = !s.type->retired() && s.type->intValue() == fx::external;
        const auto it = items.find(s.slot);
        if (!wanted) {
            if (it == items.end()) continue;
            for (const Parameter* p : it->second.values) params.retire(p->id());
            items.erase(it);
            continue;
        }
        if (it == items.end()) {
            Item& item = items[s.slot];
            item.prefix = s.prefix;
            for (int f = 0; f < external::fieldCount; ++f) {
                const external::FieldInfo& g = external::info(f);
                std::vector<std::string> names;
                if (f == external::sendTo)
                    for (int c = 0; c < ChannelMixer::outCodes; ++c) names.emplace_back(c == 0 ? "OFF" : ChannelMixer::outName(c));
                if (f == external::backFrom)
                    for (int c = 0; c < external::backCodes; ++c) names.emplace_back(external::backName(c));
                const ParamKind kind = !names.empty() ? ParamKind::option : f == external::device ? ParamKind::integer : f == external::on || f == external::early ? ParamKind::boolean : ParamKind::real;
                item.values[static_cast<std::size_t>(f)] = &params.add(s.prefix + ".ext." + g.key, g.label, kind, g.min, g.max, g.step, g.def, ParamRole::externalParam,
                                                                       s.slot * external::fieldCount + f, names);
            }
        }
        Item& item = items[s.slot];
        if (!item.running) {   // new, or there was no loop free: take one, and give it every value
            engine.setInsertType(s.slot, fx::external);
            item.running = engine.externalLoop(s.slot) != nullptr;
            if (item.running)
                for (int f = 0; f < external::fieldCount; ++f) apply(s.slot * external::fieldCount + f, item.values[static_cast<std::size_t>(f)]->value());
        }
        if (external::Loop* loop = engine.externalLoop(s.slot); loop && item.measuring && !loop->measuring()) {
            item.measuring = false;
            const int found = loop->measured();
            if (found >= 0) {
                const float ms = static_cast<float>(found) * 1000.0f / static_cast<float>(std::max(1u, engine.sampleRate()));
                item.values[external::latency]->set(ms);
                char text[64];
                std::snprintf(text, sizeof text, "ROUND TRIP %.1f ms (%d SAMPLES)", static_cast<double>(ms), found);
                item.said = text;
            } else {
                item.said = found == external::tooNoisy ? "TOO LOUD TO MEASURE: QUIET THE RETURN FIRST" : "NOTHING CAME BACK: CHECK THE CABLES, THE EFFECT AND ITS LEVEL";
            }
        }
    }
}

void ExternalInserts::apply(int index, float value)
{
    if (external::Loop* loop = engine.externalLoop(index / external::fieldCount)) loop->set(index % external::fieldCount, value);
}

std::uint64_t ExternalInserts::earlyFrames(int track) const
{
    double ms = 0.0;
    for (auto it = items.lower_bound(ChannelMixer::trackSlot(track, 0)); it != items.end() && it->first < ChannelMixer::trackSlot(track + 1, 0); ++it) {
        const auto& v = it->second.values;
        if (it->second.running && v[external::on]->boolValue() && v[external::early]->boolValue() && v[external::sendTo]->intValue() > 0 && v[external::backFrom]->intValue() > 0)
            ms += static_cast<double>(v[external::latency]->value());
    }
    return static_cast<std::uint64_t>(std::min(ms * 0.001, maxEarlySeconds) * engine.sampleRate() + 0.5);
}

const ExternalInserts::Item* ExternalInserts::find(const std::string& prefix) const
{
    for (const auto& [slot, item] : items)
        if (item.prefix == prefix) return &item;
    return nullptr;
}

void ExternalInserts::measure(const std::string& prefix)
{
    for (auto& [slot, item] : items) {
        external::Loop* loop = engine.externalLoop(slot);
        if (item.prefix != prefix || !loop || item.measuring) continue;
        if (!engine.isRunning() || item.values[external::sendTo]->intValue() == 0 || item.values[external::backFrom]->intValue() == 0) {
            item.said = "PATCH ITS SEND AND RETURN ON THE ROUTING PAGE FIRST";
            return;
        }
        item.said = "MEASURING";
        item.measuring = true;
        loop->measure();
    }
}

std::string ExternalInserts::clash(const Item& item) const
{
    // the channels a code covers, as bits: outputs by ChannelMixer's codes, inputs by backChannels
    const auto outs = [](int code) -> std::uint32_t {
        if (code <= 0) return 0;
        if (code <= ChannelMixer::maxOutputs) return 1u << (code - 1);
        if (code < ChannelMixer::mxrCode) return 3u << ((code - ChannelMixer::maxOutputs - 1) * 2);
        if (code < ChannelMixer::mxrPairCode) return 1u << (8 + code - ChannelMixer::mxrCode);
        return 3u << (8 + (code - ChannelMixer::mxrPairCode) * 2);
    };
    const auto ins = [](int code) -> std::uint32_t {
        const external::Channels c = external::backChannels(code);
        return c.left < 0 ? 0u : (1u << c.left) | (1u << c.right);
    };
    for (const auto& [slot, other] : items) {
        if (other.prefix == item.prefix || !other.values[external::on]->boolValue()) continue;
        if (outs(item.values[external::sendTo]->intValue()) & outs(other.values[external::sendTo]->intValue())) return other.prefix;
        if (ins(item.values[external::backFrom]->intValue()) & ins(other.values[external::backFrom]->intValue())) return other.prefix;
    }
    return {};
}

void ExternalInserts::insert(const std::string& prefix, int id)
{
    const ExternalDevices::Device* d = library.find(id);
    if (!d) return;
    ExternalDevices::Values values = d->values;
    values[external::on] = 1.0f;
    values[external::device] = static_cast<float>(id);
    for (auto& [slot, item] : items)
        if (item.prefix == prefix) {
            for (std::size_t f = 0; f < values.size(); ++f) item.values[f]->set(values[f]);
            item.said.clear();
            return;
        }
    // something else is in the slot: the settings are there when poll registers them
    for (const Slot& s : slots)
        if (s.prefix == prefix) {
            for (int f = 0; f < external::fieldCount; ++f) params.stash(prefix + ".ext." + external::info(f).key, values[static_cast<std::size_t>(f)]);
            s.type->set(static_cast<float>(fx::external));
        }
}

const ExternalDevices::Device* ExternalInserts::deviceIn(const std::string& prefix) const
{
    const Item* item = find(prefix);
    return item ? library.find(item->values[external::device]->intValue()) : nullptr;
}

ExternalDevices::Values ExternalInserts::valuesOf(const Item& item)
{
    ExternalDevices::Values out{};
    for (std::size_t f = 0; f < out.size(); ++f) out[f] = item.values[f]->value();
    return out;
}
