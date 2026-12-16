// The drums' Pads tab: finger drumming. Pads to click (or tap), the note each drum
// answers on a pad controller, what has been played in, and Record / Repeat / Quantize.
// (A part of GristoView.)

#include "EditorLayout.h"

namespace {
constexpr int kPadY = kPageY + 44, kPadSize = 62;
constexpr int kPadNoteY = kPageY + 124, kPlayedY = kPageY + 160, kPadControlsY = kPageY + 206;
} // namespace

void GristoView::setupPads()
{
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const juce::String name(gristo::voiceName(v));
        auto& pad = drumPads_[static_cast<size_t>(v)];
        pad.setPadColour(voiceColours[v]);
        pad.onPress = [this, v](float velocity) { processor_.pressPad(v, velocity); };
        pad.onRelease = [this, v] { processor_.releasePad(v); };
        addAndMakeVisible(pad);
        setHelp(pad, name + " pad", "Plays the " + name + ": nearer the top is harder. With Rec on while the song plays, it is recorded.");
        padNotes_[static_cast<size_t>(v)] = std::make_unique<NoteSelector>(*processor_.state.getParameter(p::voiceId(p::padNote, v)));
        addAndMakeVisible(*padNotes_[static_cast<size_t>(v)]);
        setHelp(*padNotes_[static_cast<size_t>(v)], name + " pad note",
                "The note a pad controller sends for this drum (on the Pads channel). C1 upwards by default, as most pad controllers and drum racks start.");
        auto& clear = padClear_[static_cast<size_t>(v)];
        clear.onClick = [this, v] { processor_.clearPlayed(v); };
        addAndMakeVisible(clear);
        setHelp(clear, name + " played hits", "How many hits have been played into this drum's loop. Click to clear them (Undo brings them back).");
    }
    setupToggle(padRecord_, p::padRecord, "Rec");
    padRecord_.button.setColour(juce::TextButton::buttonOnColourId, colours::hot);
    setHelp(padRecord_.button, "Record",
            "While the song plays, every pad hit is added to its drum's loop, at its velocity and with its timing. A take is one Undo step.");
    setupToggle(padRepeat_, p::padRepeat, "Repeat");
    setHelp(padRepeat_.button, "Note repeat",
            "A held pad rolls at the rate, on the grid while the song plays. Press harder (aftertouch) for louder hits. Faster than 1/16 records as a roll.");
    setupChoice(padRate_, p::padRate, "Rate");
    setHelp(padRate_.box, "Repeat rate", "How fast a held pad repeats: 1/8 to 1/32, straight or triplet.");
    setupSmallKnob(padQuantize_, p::padQuantize, "Quantize");
    setHelp(padQuantize_, "Quantize",
            "How far the played-in hits are pulled onto the grid when they play back: 0 % as you played them, 100 % exactly on the step. "
            "Change it any time; what you played is kept.");
    setupChoice(padChannel_, p::padChannel, "Pads on");
    setHelp(padChannel_.box, "Pad channel",
            "The MIDI channel your pads send on. Those notes play the drums instead of the arps; other notes still go to the arps. Off: no pads.");
    padClearAll_.setButtonText("Clear all");
    padClearAll_.onClick = [this] { processor_.clearPlayed(-1); };
    addAndMakeVisible(padClearAll_);
    setHelp(padClearAll_, "Clear all played hits", "Removes everything played in, on every drum (Undo brings it back).");
}

std::vector<juce::Component*> GristoView::padComponents()
{
    std::vector<juce::Component*> list { &padRecord_.button, &padRepeat_.button, &padRate_.box, &padRate_.label, &padQuantize_.slider,
                                         &padQuantize_.label, &padChannel_.box, &padChannel_.label, &padClearAll_ };
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        list.push_back(&drumPads_[static_cast<size_t>(v)]);
        list.push_back(padNotes_[static_cast<size_t>(v)].get());
        list.push_back(&padClear_[static_cast<size_t>(v)]);
    }
    return list;
}

void GristoView::layoutPads()
{
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const int x = kVoiceX0 + v * kVoiceColW;
        drumPads_[static_cast<size_t>(v)].setBounds(x + (kVoiceColW - kPadSize) / 2, kPadY, kPadSize, kPadSize);
        padNotes_[static_cast<size_t>(v)]->setBounds(x + 3, kPadNoteY, kVoiceColW - 6, 22);
        padClear_[static_cast<size_t>(v)].setBounds(x + 3, kPlayedY, kVoiceColW - 6, 22);
    }
    const int x0 = kPageX + 326;
    padRecord_.button.setBounds(x0, kPadControlsY + 14, 56, 28);
    padRepeat_.button.setBounds(x0 + 64, kPadControlsY + 14, 70, 28);
    padRate_.label.setBounds(x0 + 142, kPadControlsY - 2, 80, 14);
    padRate_.box.setBounds(x0 + 142, kPadControlsY + 14, 76, 28);
    placeSmallKnob(padQuantize_, x0 + 238, kPadControlsY + 6);
    padChannel_.label.setBounds(x0 + 306, kPadControlsY - 2, 80, 14);
    padChannel_.box.setBounds(x0 + 306, kPadControlsY + 14, 84, 28);
    padClearAll_.setBounds(x0 + 398, kPadControlsY + 14, 74, 28);
}

void GristoView::paintPads(juce::Graphics& g)
{
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.5f));
    const int lx = kPageX + 318;
    g.drawText("Pads", lx, kPadY + kPadSize / 2 - 8, 66, 16, juce::Justification::centredLeft);
    g.drawText("Pad note", lx, kPadNoteY + 3, 66, 16, juce::Justification::centredLeft);
    g.drawText("Played", lx, kPlayedY + 3, 66, 16, juce::Justification::centredLeft);
    g.setColour(colours::outline.withAlpha(0.35f));
    for (int y : { kPadNoteY - 8, kPlayedY - 7, kPadControlsY - 10 })
        g.drawHorizontalLine(y, static_cast<float>(lx), static_cast<float>(kPageX + 804));
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.0f));
    g.drawFittedText("Play the drums from a pad controller (on the channel above; each drum's note is under its pad) or click the pads, "
                     "higher for harder. With Rec on while the song plays, what you play joins each drum's loop as you played it; "
                     "Quantize pulls it onto the grid. Repeat rolls a held pad at the rate.",
                     { lx + 8, kPadControlsY + 62, 476, 64 }, juce::Justification::topLeft, 4);
}

void GristoView::updatePads()
{
    if (page_ != 0 || voiceTab_ != 3)
        return;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        int count = 0;
        for (int k = 0; k < gristo::kPatternSteps; ++k)
            count += gristo::decodeCircleStep(processor_.playedStep(v, k)).on ? 1 : 0;
        auto& clear = padClear_[static_cast<size_t>(v)];
        if (count != padCounts_[static_cast<size_t>(v)] || clear.getButtonText().isEmpty())
        {
            padCounts_[static_cast<size_t>(v)] = count;
            clear.setButtonText(count == 0 ? juce::String("none") : "Clear " + juce::String(count));
            clear.setEnabled(count > 0);
        }
    }
}
