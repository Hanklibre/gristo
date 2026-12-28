#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

#include <functional>
#include <optional>

// One modulation assignment drawn on a target: an arc from the knob's value to
// where the lane can push it, in the lane's colour.
struct ModRing
{
    juce::Colour colour;
    float from = 0.0f;
    float to = 0.0f;
};

// One shared instance (juce::SharedResourcePointer) while any Gristo window is open:
// it is also the default look-and-feel then, so every font in Gristo is Inter.
class GristoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GristoLookAndFeel();
    ~GristoLookAndFeel() override;
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& background, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool down, int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    juce::Font getPopupMenuFont() override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;

private:
    juce::Typeface::Ptr regular_, semibold_;
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                          float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                          float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

// Accepts a modulation lane dragged from a LaneHandle (Massive-style assignment).
// Like APVTS::ComboBoxAttachment, but matched by item id (id = choice index + 1)
// instead of position, so the menu can be ordered and grouped freely.
class ComboIdAttachment
{
public:
    ComboIdAttachment(juce::RangedAudioParameter& param, juce::ComboBox& box)
        : box_(box), attachment_(param, [this](float value) { box_.setSelectedId(juce::roundToInt(value) + 1, juce::dontSendNotification); })
    {
        box_.onChange = [this] {
            if (const int id = box_.getSelectedId(); id > 0)
                attachment_.setValueAsCompleteGesture(static_cast<float>(id - 1));
        };
        attachment_.sendInitialUpdate();
    }
    ~ComboIdAttachment() { box_.onChange = nullptr; }

private:
    juce::ComboBox& box_;
    juce::ParameterAttachment attachment_;
};

// The app's plain keys (Space, M, 1-8) need the focus inside the view, but a window that
// opens or comes back to the front keeps it on its own frame. Never in a DAW: its own
// keys would stop working. Call from the view's timer.
inline void keepAppKeyFocus(juce::Component& view)
{
    if (!juce::JUCEApplicationBase::isStandaloneApp() || !view.isShowing())
        return;
    if (auto* peer = view.getPeer(); peer == nullptr || !peer->isFocused())
        return;
    const auto* focused = juce::Component::getCurrentlyFocusedComponent();
    if (focused == nullptr || focused->isParentOf(&view))
        view.grabKeyboardFocus();
}

class ModDropTarget : public juce::DragAndDropTarget
{
public:
    static constexpr const char* kDragPrefix = "gristo-lane:";

    std::function<void(int lane)> onLaneDropped;

    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDragEnter(const SourceDetails&) override { setDropHover(true); }
    void itemDragExit(const SourceDetails&) override { setDropHover(false); }
    void itemDropped(const SourceDetails& details) override;

protected:
    virtual void setDropHover(bool hover) = 0;
};

// Rotary knob that can show modulation rings and a live-value dot, and accepts lanes.
class ModSlider : public juce::Slider, public ModDropTarget, private juce::Timer
{
public:
    std::vector<ModRing> rings;
    float live = -1.0f; // proportion of the current modulated value, -1 = hidden
    bool dropHover = false;
    std::function<void()> onContextMenu; // right-click: "Modulate with lane..."

    void paint(juce::Graphics&) override;
    // Right-click, or press and hold without moving (touch), opens the menu.
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onContextMenu)
        {
            onContextMenu();
            return;
        }
        if (onContextMenu)
            startTimer(600);
        // Shift: fine adjustment (four times the travel for the same change).
        setMouseDragSensitivity(e.mods.isShiftDown() ? 1000 : 250);
        juce::Slider::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 5)
            stopTimer();
        juce::Slider::mouseDrag(e);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        stopTimer();
        juce::Slider::mouseUp(e);
    }

protected:
    void setDropHover(bool hover) override;

private:
    void timerCallback() override
    {
        stopTimer();
        if (onContextMenu && isMouseButtonDown())
            onContextMenu();
    }
};

// An on-screen drum pad: hit nearer its top for a harder hit; it lights up with every
// hit of its drum (from the pattern, a MIDI pad or a click).
class DrumPad : public juce::Component
{
public:
    std::function<void(float)> onPress; // velocity 0..1
    std::function<void()> onRelease;
    void setPadColour(juce::Colour c) { colour_ = c; }
    void flash(float level); // from the editor's timer
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    juce::Colour colour_ { juce::Colours::grey };
    float glow_ = 0.0f;
    bool down_ = false;
};

// Per-voice MIDI note: click for a menu (octaves, GM drum names), scroll to step.
class NoteSelector : public juce::Component
{
public:
    explicit NoteSelector(juce::RangedAudioParameter& parameter);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void setNote(int note);

    juce::ParameterAttachment attachment_;
    int note_ = 36;
};

// Small integer selector shown as "<prefix><value>" (e.g. MIDI channel): click for a
// menu, scroll to step.
class NumberSelector : public juce::Component
{
public:
    NumberSelector(juce::RangedAudioParameter& parameter, juce::String prefix, int minValue, int maxValue,
                   juce::String suffix = {}, int menuStep = 1, bool showSign = false);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    // The values most used, listed first; the rest under "Other".
    void setPreferred(std::vector<int> values) { preferred_ = std::move(values); }

private:
    void setValue(int value);
    juce::String text(int value) const;
    std::vector<int> preferred_;

    juce::ParameterAttachment attachment_;
    juce::String prefix_, suffix_;
    int min_, max_, value_ = 1;
    int menuStep_;
    bool showSign_;
};

// Shows an arp's notes: the generated pattern (steps, rests, accents, slides) or the
// held chord, with the current position while playing.
class ArpView : public juce::Component, public ModDropTarget
{
public:
    explicit ArpView(GristoProcessor& processor) : processor_(processor) {}
    void setArp(int arp) { arp_ = arp; repaint(); }
    void update(const gristo::ArpParams& params) { params_ = params; repaint(); }
    void paint(juce::Graphics&) override;

    std::vector<juce::Colour> transposeLanes; // lanes routed to this arp's Transpose
    int liveTranspose = 0;
    bool showLive = false;

protected:
    void setDropHover(bool hover) override { dropHover_ = hover; repaint(); }

private:
    bool dropHover_ = false;
    GristoProcessor& processor_;
    int arp_ = 0;
    gristo::ArpParams params_;
};

// The harmony map: columns are a chain of thirds around the tonic (neighbours share
// two notes; darker to the left, brighter to the right), rows add colour towards the
// top. Drag to move home; the cell sounding now glows and leaves a short trail.
class HarmonyPad : public juce::Component
{
public:
    explicit HarmonyPad(juce::AudioProcessorValueTreeState& state);
    // playing: (column + 5) * 8 + row of the cell sounding now, -1 = none.
    void update(const gristo::ChordParams& params, int playing);
    std::function<void()> onTouched; // a press on the pad (to switch the chords on)
    // A press on a cell; return true to take it (the home cell then stays where it is).
    // A taken press can be dragged onto the progression (see kChordDragPrefix).
    std::function<bool(gristo::HarmonyCell)> onCellPressed;
    std::function<void()> onCellReleased;
    std::function<void(gristo::HarmonyCell)> onCellDoubleClicked;
    int rows() const; // of the map as shown
    void setCandidate(int cellCode); // the chord last heard, marked on the map (-1 none)
    // Where a style tends to go next, per cell code (0..1): a soft ring on those chords.
    void setSuggestions(const std::vector<float>& weights);
    void setBold(const std::vector<int>& cells); // the adventurous options: a spark and a dashed outline
    void mouseDoubleClick(const juce::MouseEvent&) override;
    static constexpr const char* kChordDragPrefix = "gristo-chord:";
    juce::String playingName() const; // "Am9", or the home chord while nothing sounds
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cellArea(gristo::HarmonyCell cell) const;
    void setFromMouse(juce::Point<float> pos);
    juce::AudioProcessorValueTreeState& state_;
    gristo::ChordParams params_;
    int playing_ = -1;
    std::array<int, 3> trail_ { -1, -1, -1 }; // the cells before the current one
    bool taken_ = false; // this press was taken by onCellPressed
    bool dragged_ = false;
    int pressedCode_ = -1, candidate_ = -1;
    std::vector<float> suggestions_;
    std::vector<int> bold_;
    gristo::HarmonyCell cellAt(juce::Point<float> pos) const;
};

// The chord progression as a little timeline: up to sixteen slots, each as wide as it
// lasts (in quarter notes), the one playing lit with a playhead. In Progression mode
// they are the chords you picked: click one to select it (and hear it), drag its right
// edge to make it longer or shorter in quarter notes, right-click for its length,
// Duplicate and Remove. In Wander mode they show, dimmed, the walk being played.
class ProgressionStrip : public juce::Component, public juce::DragAndDropTarget
{
public:
    using Slots = std::array<int, gristo::kMaxProgression>;
    // A chord dragged from the map onto a slot (the slot after the last chord: appended).
    std::function<void(int slot, int cellCode)> onDrop;
    bool isInterestedInDragSource(const SourceDetails&) override;
    void itemDragMove(const SourceDetails&) override;
    void itemDragExit(const SourceDetails&) override;
    void itemDropped(const SourceDetails&) override;
    // beats: each slot's length in quarter notes (already resolved, never 0).
    // holdBeats: how long the last chord is held to the bar line (drawn after it).
    void update(const gristo::ChordParams& params, const Slots& slots, const Slots& beats, bool editable, int playing, float playFraction,
                int holdBeats = 0);
    int selected() const { return selected_; }
    void clearSelection();
    std::function<void(int slot)> onRemove;
    std::function<void(int slot)> onDuplicate;
    std::function<void(int slot, int beats)> onLength;
    std::function<void(int from, int to)> onMove; // a slot dragged to another place
    std::function<void(int slot)> onFit;          // fit the chords either side to this one
    std::function<void(int slot)> onSelect; // -1: none
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    static juce::String lengthName(int beats); // "1/4", "3/4", "1 bar", "2 bars"...

private:
    int count() const;                         // the slots that play
    float beatWidth() const;                   // pixels per quarter note
    juce::Rectangle<float> slotArea(int slot) const; // slot == count(): the "+" slot
    int slotAt(float x) const;
    int edgeAt(float x) const; // the slot whose right edge is under x, or -1
    gristo::ChordParams params_;
    Slots slots_ {}, beats_ {};
    bool editable_ = false;
    int playing_ = -1, selected_ = -1, dropSlot_ = -1;
    float playFraction_ = 0.0f;
    int resizing_ = -1, resizeStartBeats_ = 0, holdBeats_ = 0;
    int pressedSlot_ = -1, moveTo_ = -1; // dragging a slot: where it would go (an index between slots)
    bool moving_ = false;
    int insertionAt(float x) const;
    void showSlotMenu(int slot); // its length, Duplicate, Fit, Remove
    float resizeScale_ = 1.0f;
    static constexpr float kMinSlot = 30.0f, kPlusSlot = 36.0f;
};

// Dice's alternatives: four takes to audition (1-4), how far they go from what you had
// (Near .. Far), Keep and Back. Floats by the Dice that opened it.
class VariationBar : public juce::Component
{
public:
    VariationBar();
    void setPicked(int index);
    void setTitle(const juce::String& title);
    float distance() const { return static_cast<float>(distance_.getValue()); }
    void setDistance(float d) { distance_.setValue(d, juce::dontSendNotification); }
    std::function<void(int index)> onPick;
    std::function<void(float distance)> onDistance; // on letting go of the slider: new takes
    std::function<void()> onMore, onKeep, onBack;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::String title_;
    juce::TextButton takes_[4], more_ { "New" }, keep_ { "Use" }, back_ { "Back" };
    juce::Slider distance_;
};

// A small padlock (closed: locked).
void drawPadlock(juce::Graphics& g, juce::Rectangle<float> area, bool closed, juce::Colour colour);

// A drum's Lock: a padlock that shows its Lock parameter; a click asks to toggle it
// (the editor first captures the groove the drum plays, then locks it).
class LockToggle : public juce::Component
{
public:
    LockToggle(juce::RangedAudioParameter& parameter, juce::Colour colour);
    std::function<void(bool lock)> onToggle;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    bool locked() const { return locked_; }

private:
    juce::ParameterAttachment attachment_;
    juce::Colour colour_;
    bool locked_ = false;
};

// A row of choices as chips (Steps 5 6 8 12 16 24 32, Rate /1 /2 /3 /4): the one in
// effect lit; a value between them lights none.
class ChipRow : public juce::Component
{
public:
    ChipRow(std::vector<int> values, std::function<juce::String(int)> label) : values_(std::move(values)), label_(std::move(label)) {}
    void setCurrent(int value);
    std::function<void(int)> onPick;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    std::vector<int> values_;
    std::function<juce::String(int)> label_;
    int current_ = -1;
};

// "-  Hits 5  +": a small stepper (the halves step down and up).
class Stepper : public juce::Component
{
public:
    explicit Stepper(juce::String name) : name_(std::move(name)) {}
    void setValue(int value);
    std::function<void(int delta)> onStep;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::String name_;
    int value_ = 0;
};

// Circles (after Patterning): one ring of steps per drum, the kick outermost, each
// as many steps as the drum's Length, the step playing lit. Click a step to set or
// clear it; drag up / down on a set step to change what the edit mode shows (its
// velocity, chance, nudge or repeats), drawn as how far the step is filled.
class CircleView : public juce::Component
{
public:
    enum class Edit { Velocity = 0, Chance, Nudge, Repeat };
    struct Ring
    {
        int length = 16;
        std::array<int, gristo::kPatternSteps> steps {}; // encodeCircleStep codes
        bool muted = false;
        bool operator==(const Ring& o) const { return length == o.length && steps == o.steps && muted == o.muted; }
    };
    using Rings = std::array<Ring, gristo::kNumVoices>;
    void update(const Rings& rings, const std::array<int, gristo::kNumVoices>& playing, int selected);
    void setDragEdits(bool drag) { dragEdits_ = drag; } // drag on a step edits its value (off: a click only toggles)
    void setEdit(Edit edit);
    Edit edit() const { return edit_; }
    std::function<void(int voice, int step, int code)> onStep;
    std::function<void(int voice)> onSelect;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    static float editValue(const gristo::CircleStep& s, Edit edit); // 0..1, as drawn

private:
    struct Hit
    {
        int voice = -1, step = -1;
    };
    Hit hitAt(juce::Point<float> p) const;
    void ringRadii(int voice, float& inner, float& outer) const;
    Rings rings_ {};
    std::array<int, gristo::kNumVoices> playing_ {};
    int selected_ = 0;
    Edit edit_ = Edit::Velocity;
    Hit pressed_;
    gristo::CircleStep pressedStep_;
    bool dragged_ = false, wasOn_ = false, dragEdits_ = true;
};

// The Circles page's list of rings: each drum with its ring unrolled (the steps, how
// hard, the one playing). Click a row to pick that ring.
class RingList : public juce::Component
{
public:
    void update(const CircleView::Rings& rings, const std::array<int, gristo::kNumVoices>& playing, int selected);
    std::function<void(int voice)> onSelect;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    CircleView::Rings rings_ {};
    std::array<int, gristo::kNumVoices> playing_ {};
    int selected_ = 0;
};

// One loop: its waveform with the playhead; a press records, plays or overdubs (on the
// way down: what a finger means happens when it lands). Under it the layers, one block
// each: a tap goes back or forward to that one.
class LoopPad : public juce::Component
{
public:
    static constexpr int kLayerRow = 24;
    struct State
    {
        gristo::sound::LoopState state = gristo::sound::LoopState::Empty;
        int bars = 0, layers = 0, kept = 0, aim = 0; // aim: the bars being recorded, 0 = until pressed
        float position = 0.0f;
        bool last = false, playing = false, muted = false;
        std::array<float, gristo::sound::kLoopWaveBins> wave {};
    };
    void update(const State& state);
    std::function<void()> onPress;
    std::function<void(int layers)> onLayer;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> layerArea(int layer) const;
    State s_;
};

// A switch for playing: it acts on the way down, and one that is held springs back when
// let go (an effect punched in or out for a moment).
class HoldToggle : public juce::ToggleButton
{
public:
    HoldToggle()
    {
        setClickingTogglesState(true);
        setTriggeredOnMouseDown(true);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        held_ = !e.mods.isPopupMenu();
        if (held_)
            juce::ToggleButton::mouseDown(e);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        juce::ToggleButton::mouseUp(e);
        if (held_ && e.getLengthOfMousePress() > 350)
            setToggleState(!getToggleState(), juce::sendNotification);
        held_ = false;
    }

private:
    bool held_ = false;
};

// One ring's steps in a line, to edit them: the top row sets and clears steps (drag to
// paint), the bars below draw the edit mode's value (velocity, chance, nudge, repeats).
class StepLane : public juce::Component
{
public:
    void update(const CircleView::Ring& ring, int playing, CircleView::Edit edit, juce::Colour colour);
    std::function<void(int step, int code)> onStep;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;

private:
    void apply(juce::Point<float> p, bool first);
    int stepAt(float x) const;
    CircleView::Ring ring_;
    int playing_ = -1;
    CircleView::Edit edit_ = CircleView::Edit::Velocity;
    juce::Colour colour_;
    bool toggleRow_ = false, paintOn_ = true;
    static constexpr float kToggleH = 20.0f;
};

// A list of chord progressions to start from (the chart's style browser): each row
// its name and its chords. Click one to hear it and use it.
class StyleList : public juce::Component
{
public:
    struct Item
    {
        juce::String name, chords;
    };
    void setItems(std::vector<Item> items);
    std::function<void(int index)> onPick;
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void setPicked(int index);

private:
    int rowAt(float y) const;
    void scrollTo(float offset);
    std::vector<Item> items_;
    int hover_ = -1, picked_ = -1, pressed_ = -1;
    float scroll_ = 0.0f, dragStartScroll_ = 0.0f; // the list scrolls (wheel, or drag on touch)
    bool dragged_ = false;
    static constexpr float kRowH = 44.0f;
};

// Two-handle MIDI velocity range (1..127) for one voice. Accepts lanes (Velocity target).
class VelocityRange : public juce::Component, public ModDropTarget
{
public:
    VelocityRange(juce::RangedAudioParameter& minParam, juce::RangedAudioParameter& maxParam, juce::Colour colour);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

    std::vector<ModRing> rings; // only the colours are used: one dot per routed lane
    float liveOffset = 0.0f;    // current modulation offset (normalized), shown as a marker
    bool showLive = false;

protected:
    void setDropHover(bool hover) override;

private:
    juce::Rectangle<float> barArea() const;
    int velocityAt(float x) const;

    juce::Colour colour_;
    juce::ParameterAttachment minAttachment_, maxAttachment_;
    int min_ = 1, max_ = 127;
    int dragging_ = -1; // 0 = min, 1 = max
    bool dropHover_ = false;
};

// XY pad over the drum map. Brightness shows how busy the pattern is at the
// current Fill settings; dots mark the corpus nodes.
class MapPad : public juce::Component, public ModDropTarget
{
public:
    MapPad(juce::AudioProcessorValueTreeState& state, const gristo::DrumMap& map);
    // Map Random range (radius in map units) and the position used right now.
    void setRandomDisplay(float radius, std::optional<juce::Point<float>> livePosition);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;

    void refreshHeat(const gristo::EngineParams& params);
    static juce::String grooveName(const char* nodeName); // "boombap_a" -> "Boom bap"
    juce::String nearestNodeName() const;

    // Called with (lane, mod::kMapX or mod::kMapY) after the user picks an axis.
    std::function<void(int lane, int target)> onLaneAxisChosen;

protected:
    void setDropHover(bool hover) override;

private:
    void setFromMouse(juce::Point<float> pos);
    juce::Rectangle<float> field() const; // the map itself, between the direction labels

    juce::AudioProcessorValueTreeState& state_;
    const gristo::DrumMap& map_;
    juce::Image heat_;
    gristo::PatternParams pattern_; // for the hover preview
    std::optional<juce::Point<float>> hover_;
    juce::String heatKey_;
    juce::uint32 heatTime_ = 0;
    float randomRadius_ = 0.0f;
    std::optional<juce::Point<float>> livePosition_;
    bool dropHover_ = false;
};

// Six lanes x 32 steps. Each hit is drawn where it will actually sound (groove,
// feeling and humanize applied); the faint tick shows its straight position.
class PatternView : public juce::Component
{
public:
    explicit PatternView(const gristo::Engine& engine) : engine_(engine) {}
    void paint(juce::Graphics&) override;
    void setPlayhead(double ppq, double bpm, bool playing);

private:
    const gristo::Engine& engine_;
    double ppq_ = 0.0;
    double bpm_ = 120.0;
    bool playing_ = false;
};

// All ten parts over the bars the selected lane spans, each note where it will
// sound, with the playhead. Sits right above the lane editor, on the same time axis.
class TimelineView : public juce::Component
{
public:
    static constexpr int kLabelWidth = 64;
    explicit TimelineView(GristoProcessor& processor) : processor_(processor) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    // Called from the editor's timer.
    void update(double ppq, bool playing, int bars, int selectedPart);
    std::function<void(int part)> onSelect;

private:
    int loopStepOf(int voice, std::int64_t step) const; // -1: off the drum's clock
    bool ringEdits(int voice) const; // locked, or Circles: clicks edit the drum's ring
    GristoProcessor& processor_;
    std::vector<GristoProcessor::NoteSpan> spans_;
    // Drum step editing: the cell under the mouse, and what a drag paints.
    bool cellAt(juce::Point<float> pos, int& voice, std::int64_t& step) const;
    bool hitAt(int voice, std::int64_t step) const;
    int dragEdit_ = -1, dragVoice_ = -1;
    std::int64_t dragStep_ = -1;
    double ppq_ = 0.0, windowStart_ = 0.0;
    bool playing_ = false;
    int bars_ = 1, selectedPart_ = 0;
    std::uint32_t generation_ = 0;
    std::int64_t inputKey_ = -1;
    juce::uint32 renderedAt_ = 0;
    bool stale_ = true;
};

// Massive-style performer lane: draw one value per 16th with the mouse.
class LaneEditor : public juce::Component
{
public:
    explicit LaneEditor(GristoProcessor& processor);
    void setLane(int lane);
    int lane() const { return lane_; }
    void applyShape(gristo::ModShape shape);
    // The shapes, one submenu per group; item ids are the shape + 1.
    static juce::PopupMenu shapeMenu();

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    int numPoints() const;
    bool drawn() const; // false while the lane runs as an LFO
    juce::Rectangle<float> drawArea() const;
    void paintAt(juce::Point<float> pos, bool connectToLast);

    GristoProcessor& processor_;
    int lane_ = 0;
    int lastIndex_ = -1;
    float lastValue_ = 0.0f;
};

// A modulation source's colour: the lanes', the macros' (the accent), the LFOs'.
juce::Colour modSourceColour(int source);

// An LFO's wave over a few bars, with the playhead: what it will do, before routing it.
class LfoView : public juce::Component
{
public:
    explicit LfoView(GristoProcessor& processor) : processor_(processor) {}
    void setLfo(int lfo) { lfo_ = lfo; repaint(); }
    void paint(juce::Graphics&) override;

private:
    GristoProcessor& processor_;
    int lfo_ = 0;
};

// Drag source for a lane or an LFO: drop it on a knob to route it there.
class LaneHandle : public juce::Component
{
public:
    void setLane(int lane);
    void setCompact(bool compact) { compact_ = compact; repaint(); } // small "L1" chip
    void setArmed(bool armed) { if (armed_ != armed) { armed_ = armed; repaint(); } }
    int lane() const { return lane_; }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    // A tap (no drag): route by tapping a target next instead of dragging.
    std::function<void(int lane)> onTap;

private:
    int lane_ = 0;
    bool compact_ = false;
    bool armed_ = false;
};

// A grip that starts a drag out of the plugin (MIDI to the DAW).
class DragOutHandle : public juce::Component
{
public:
    juce::String text;
    std::function<void()> onDrag;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override { dragging_ = false; }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragging_ && e.getDistanceFromDragStart() > 6 && onDrag)
        {
            dragging_ = true;
            onDrag();
        }
    }

private:
    bool dragging_ = false;
};
