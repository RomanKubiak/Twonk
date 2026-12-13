#include "PolyChain.hpp"

namespace evolver {

void PolyChain::configure(int unitsAhead, int localVoices) {
    ahead = unitsAhead < 0 ? 0 : unitsAhead;
    local = localVoices < 1 ? 1 : (localVoices > maxVoices ? maxVoices : localVoices);
    reset();
}

void PolyChain::reset() {
    for (int i = 0; i < maxVoices; i++) held[i] = 0;
    nextVoice = 0;
    counted = 0;
}

int PolyChain::assign(std::uint8_t note, std::uint8_t velocity) {
    if (velocity == 0) return release(note);

    // The units upstream take the first notes of a chord, exactly as a chain of
    // hardware Evolvers does: each plays one and passes the rest on.
    if (counted < ahead) {
        counted++;
        return -1;
    }
    counted++;

    for (int i = 0; i < local; i++) {
        const int at = (nextVoice + i) % local;
        if (held[at] == 0) {
            held[at] = note;
            nextVoice = (at + 1) % local;
            return at;
        }
    }
    // Everything is busy, so steal the oldest slot the cursor points at.
    const int at = nextVoice;
    held[at] = note;
    nextVoice = (at + 1) % local;
    return at;
}

int PolyChain::release(std::uint8_t note) {
    if (counted > 0) counted--;
    for (int i = 0; i < local; i++) {
        if (held[i] == note) {
            held[i] = 0;
            return i;
        }
    }
    return -1;
}

bool PolyChain::echoes(std::uint8_t status, ChainMode mode) {
    switch (mode) {
        case ChainMode::normal:
            return false;
        case ChainMode::echoAll:
            return true;
        case ChainMode::echoNotes: {
            const std::uint8_t kind = static_cast<std::uint8_t>(status & 0xF0);
            return kind == 0x80 || kind == 0x90;
        }
    }
    return false;
}

}  // namespace evolver
