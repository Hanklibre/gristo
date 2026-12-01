#pragma once

// Shared by the editor's files: the layout grid and the names they all use.

#include "PluginEditor.h"

namespace p = gristo::params;
namespace mod = gristo::mod;
using namespace theme;

namespace {

// Layout (design size 1280 x 760): top bar, part strip on the left, the selected
// part's page, and the timeline (pattern, lanes, routing) along the bottom.
#if JUCE_ANDROID || JUCE_IOS || GRISTO_SIMULATE_MOBILE
constexpr bool kIsMobile = true;
#else
constexpr bool kIsMobile = false;
#endif
constexpr int kTopBar = 78; // two rows: transport, then scenes and the help line
constexpr int kPageX = 200, kPageY = 82, kPageW = 1072, kPageH = 500;
constexpr int kTimelineY = 588;
constexpr int kMixX0 = 72, kMixColW = 108; // mixer strips
constexpr int partRowY(int part) { return 88 + part * 36 + (part >= 6 ? 6 : 0) + (part >= 9 ? 6 : 0) + (part >= 10 ? 6 : 0); }
constexpr int kMacroY = 506; // two rows of four macro knobs under the parts

// Voices matrix geometry
constexpr int kVoiceX0 = kPageX + 384;
constexpr int kVoiceColW = 70;
constexpr int kVoiceRowY[] = { 124, 180, 236, 292, 348, 404 }; // Pattern tab
constexpr int kPlayRowY[] = { 124, 172, 220, 268, 316, 364, 412 }; // Play tab
constexpr int kVoiceRowH = 44;
// Play screen
constexpr int kPadPanelH = 404, kKnobPanelH = 140, kKnobSlotW = 178;
constexpr int kPlayTimelineY = kPageY + kPadPanelH + 8 + kKnobPanelH + 8;

// The arp and chord blocks keep their own 952-wide layout (from x = 24), moved into the page.
constexpr int kBlockDx = kPageX - 24 + (kPageW - 952) / 2;
constexpr int kModY = 60;
constexpr int kSlotX = 972;
constexpr int kModRowY = kModY + 34;      // the block's first row
constexpr int kSlotRowY[] = { kTimelineY + 34, kTimelineY + 72, kTimelineY + 110, kTimelineY + 148 };
constexpr int kModBottomY = kModY + 234;  // the bottom row of the arp / chord blocks
const char* const kTriggerNames[] = { "BD", "SD", "H1", "H2", "P1", "P2" };

const float kScales[] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.25f };

} // namespace
