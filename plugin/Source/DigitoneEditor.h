#pragma once

// The Digitone edition's editor: one screen, sized for a tablet, for sequencing an
// Elektron Digitone (or any MIDI instrument with a track per channel) from Gristo's
// grooves, arps and chords. No sounds of its own: everything goes out as MIDI.

#include "PluginProcessor.h"
#include "Widgets.h"

#include <juce_audio_utils/juce_audio_utils.h>

class DigitoneView : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    static constexpr int kWidth = 1200;
    static constexpr int kHeight = 750;

    explicit DigitoneView(GristoProcessor&);
    ~DigitoneView() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

    std::function<void()> onSetupRequested;

private:
    struct Knob
    {
        ModSlider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    // One part as one Digitone track: its switches, one knob and the channel it plays on.
    struct TrackRow
    {
        juce::TextButton on { "On" }, follow { "Follow" }, mute { "M" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment, followAttachment, muteAttachment;
        juce::ComboBox clock; // arps: what steps them, the drums or a note value
        std::unique_ptr<ComboIdAttachment> clockAttachment;
        Knob amount;
        Stepper track { {} }; // the panel's header names it
        juce::String channelId;
    };

    void timerCallback() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool sceneMenuPress_ = false; // a right-click or long press on a scene: its menu, not a recall
    void setupKnob(Knob&, const juce::String& paramId, const juce::String& text, bool small = false);
    void setupSwitch(juce::TextButton&, std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>&, const juce::String& paramId);
    void stepParameter(const juce::String& id, int delta);
    void setParameter(const juce::String& id, float value);
    int intParameter(const juce::String& id) const;
    void selectLane(int lane);
    void showPresetMenu();
    void showSceneMenu(int scene);
    void updateMidiStatus();
    juce::Rectangle<int> trackRowArea(int part) const;

    GristoProcessor& processor_;
    juce::SharedResourcePointer<GristoLookAndFeel> lookAndFeel_;
    gristo::Engine previewEngine_;

    // Top bar
    juce::TextButton playButton_ { "Play" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> playAttachment_;
    juce::Slider tempo_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tempoAttachment_;
    juce::TextButton presetPrev_ { "<" }, presetName_ { "Init" }, presetNext_ { ">" };
    juce::TextButton undo_ { "Undo" }, mutate_ { "Mutate" }, dice_ { "Dice" };
    juce::TextButton clock_ { "Clock" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> clockAttachment_;
    juce::TextButton setup_ { "Setup" };
    juce::String midiStatus_;
    juce::Colour midiStatusColour_;
    std::array<juce::TextButton, GristoProcessor::kNumScenes> scenes_;

    // Groove
    MapPad mapPad_;
    Knob chaos_, variation_, shuffle_;
    juce::String nearestGroove_;

    // Tracks
    std::array<TrackRow, gristo::kNumParts> rows_;
    std::array<float, gristo::kNumParts> activity_ {};

    // Chords
    HarmonyPad harmonyPad_;
    juce::ComboBox chordKey_, chordScale_, chordBy_, chordLength_, chordPlay_;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 5> chordAttachments_;
    Knob wander_;
    juce::String chordName_;

    // Pattern and lanes
    PatternView patternView_;
    LaneEditor laneEditor_;
    std::array<juce::TextButton, gristo::kNumModLanes> laneTabs_;
    juce::TextButton shapes_ { "Shapes" };
    juce::ComboBox laneBars_;
    std::unique_ptr<ComboIdAttachment> laneBarsAttachment_;
    Stepper laneCc_ { "CC" }, laneChannel_ { "Ch" };
    juce::TextButton laneTarget_; // what the lane moves on the Digitone: a menu of its parameters
    void showLaneTargetMenu();
    int selectedLane_ = 0;

    int presetRefresh_ = 0, statusRefresh_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DigitoneView)
};

// Scales the view to whatever it is given (a tablet's screen, a resizable window).
class DigitoneEditor : public juce::AudioProcessorEditor
{
public:
    explicit DigitoneEditor(GristoProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void showSetup();
    GristoProcessor& processor_;
    DigitoneView view_;
    std::unique_ptr<juce::Component> setup_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DigitoneEditor)
};
