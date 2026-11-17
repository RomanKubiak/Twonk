#include "X0xView.hpp"

X0xView::X0xView(Sequencer& sequencer, Parameters& params, SamplePacks& packs)
    : SequencerView(sequencer, params)
    , sampler(sequencer, params, packs)
    , drums(sequencer, params)
    , midi(sequencer, params)
{
}

SequencerView& X0xView::kindView(int index) const
{
    switch (Sequencer::kindOf(index)) {
    case Sequencer::Kind::drumSynth: return drums;
    case Sequencer::Kind::midi: return midi;
    default: return sampler;
    }
}

void X0xView::drawProperties(int index, ImVec2 pos, ImVec2 size)
{
    SequencerView& view = kindView(index);
    view.drawProperties(index, pos, size);
    // a picker its panel opened is shown by this screen, over the whole view, and answered by it
    if (view.pickerOpen) {
        view.pickerOpen = false;
        pickerOpen = true;
        pickerHost = &view;
    }
}
