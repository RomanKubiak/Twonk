#include "LoopCell.hpp"

#include "CellRack.hpp"
#include "Effects.hpp"
#include "Realtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

/// @file LoopCell.cpp
/// @brief A cell as the loop editor's effect; see LoopCell.hpp.

namespace {
constexpr int cellPriority = realtime::audioPriority - 2;   ///< as the mixer's cells (CellRack)
constexpr unsigned int renderBlock = 256;
}  // namespace

LoopCell::LoopCell(int type, unsigned int rate) : type_(type), rate(rate)
{
    const char* program = CellRack::program(type);
    const std::string name = program ? program : "none";
    host = std::make_unique<CellHost>(name + " looper", CellHost::defaultPath(name), cellPriority);
    host->setSampleRate(rate);
    host->setSynchronous(true);
}

LoopCell::~LoopCell() = default;

// not the Stardust (its units are hardware) and not the Pro-One (an instrument: nothing plays it here)
bool LoopCell::supports(int type) { return type != fx::stardust && type != fx::proone && CellRack::program(type) != nullptr; }

float LoopCell::actual(int i) const
{
    const cell::ParamInfo& p = desc.params[i];
    const float v = std::clamp(values[static_cast<std::size_t>(i)], 0.0f, 1.0f);
    if (p.kind == cell::option)
        return std::round(v * static_cast<float>(std::max<std::uint32_t>(p.options, 1) - 1));
    return p.min + v * (p.max - p.min);
}

bool LoopCell::ready()
{
    if (!host->live())
        return false;
    const unsigned int g = host->generation();
    if (g == boundGeneration)
        return true;
    cell::Descriptor d;
    if (!host->descriptor(d))
        return false;
    if (values.empty() || d.paramCount != desc.paramCount) {   // the first time: every value at its default
        values.assign(d.paramCount, 0.0f);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) {
            const cell::ParamInfo& p = d.params[i];
            if (p.kind == cell::option)
                values[i] = p.options > 1 ? p.def / static_cast<float>(p.options - 1) : 0.0f;
            else
                values[i] = p.max > p.min ? (p.def - p.min) / (p.max - p.min) : 0.0f;
        }
    }
    desc = d;
    bound.assign(d.paramCount, -1);
    for (std::uint32_t i = 0; i < d.paramCount; ++i) {
        bound[i] = host->paramIndex(d.params[i].id);
        if (bound[i] >= 0)
            host->setParam(0, bound[i], actual(static_cast<int>(i)));
    }
    boundGeneration = g;
    return true;
}

void LoopCell::setValue(int i, float v)
{
    if (i < 0 || i >= static_cast<int>(values.size()))
        return;
    values[static_cast<std::size_t>(i)] = std::clamp(v, 0.0f, 1.0f);
    if (bound[static_cast<std::size_t>(i)] >= 0)
        host->setParam(0, bound[static_cast<std::size_t>(i)], actual(i));
}

std::string LoopCell::text(int i) const
{
    char buf[cell::textSize];
    if (i >= 0 && i < static_cast<int>(bound.size()) && bound[static_cast<std::size_t>(i)] >= 0 &&
        host->paramText(0, bound[static_cast<std::size_t>(i)], buf, sizeof buf))
        return buf;
    std::snprintf(buf, sizeof buf, "%.2f", static_cast<double>(actual(i)));
    return buf;
}

void LoopCell::process(float* left, float* right, unsigned int frames)
{
    CellHost::BlockOptions options;
    options.deadlineNs = CellHost::nowNs() + static_cast<std::int64_t>(0.5e9 * frames / std::max(rate, 1u));
    for (unsigned int done = 0; done < frames;) {   // the looper's block may be longer than a cell's
        const unsigned int n = std::min<unsigned int>(frames - done, static_cast<unsigned int>(cell::maxFrames));
        host->process(0, left + done, right + done, n, {}, options);
        done += n;
    }
}

bool LoopCell::render(int type, unsigned int rate, const std::vector<float>& values, float* left, float* right,
                      std::size_t frames, std::string& error)
{
    LoopCell c(type, rate);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!c.ready()) {
        if (std::chrono::steady_clock::now() > until) {
            error = "the cell did not start: " + c.host->lastEvent();
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (std::size_t i = 0; i < values.size() && i < c.values.size(); ++i) c.setValue(static_cast<int>(i), values[i]);
    for (std::size_t i = 0; i < frames; i += renderBlock) {
        const unsigned int n = static_cast<unsigned int>(std::min<std::size_t>(renderBlock, frames - i));
        CellHost::BlockOptions options;
        options.deadlineNs = CellHost::nowNs() + 2000000000;   // nothing waits on it but this thread
        if (!c.host->process(0, left + i, right + i, n, {}, options)) {
            error = "the cell stopped: " + c.host->lastEvent();
            return false;
        }
    }
    if (c.host->lateBlocks() > 0) {
        error = "the cell missed " + std::to_string(c.host->lateBlocks()) + " blocks";
        return false;
    }
    return true;
}
