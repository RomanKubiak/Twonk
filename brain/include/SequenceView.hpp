#pragma once

#include "Arp1601View.hpp"
#include "SchaltwerkView.hpp"
#include "View.hpp"

/// @brief The SEQUENCE page: the sequencers, one at a time - ARP 1601 1, ARP 1601 2, or the
///        Doepfer Schaltwerk - chosen along its top, each with the whole page.
class SequenceView : public View {
public:
    SequenceView(Arp1601View& arp, Schaltwerk& schaltwerk);

    const char* name() const override { return "SEQUENCE"; }
    const char* alias() const override { return "seq"; }
    TabColours tabColours() const override { return {{IM_COL32(190, 156, 112, 255), IM_COL32(200, 203, 207, 255)}, 2}; }
    void draw(ImVec2 pos, ImVec2 size) override;

    enum Which { arp1601, arp1601b, schaltwerk };
    void show(Which w) { which = w; }
    /// @brief One of them on the whole area, without the choice along the top (the NOTES page's tabs choose).
    void drawOne(Which w, ImVec2 pos, ImVec2 size);

private:
    Arp1601View& arp;
    SchaltwerkView sw;
    Which which = arp1601;
};
