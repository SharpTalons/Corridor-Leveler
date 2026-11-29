// Corridor Leveler - plugin window.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

class CorridorContent;

// The window opens at 1120 x 630 and can be resized freely, by its corner or from the size menu (Compact,
// Small, Medium, Large). It is laid out again at every size, never scaled, so the text keeps one size:
// the graph takes the extra room. Below 460 px of height it is compact: no graph, horizontal meters under
// the dials. In Hold mode it grows by an analysis panel of drawerH under it.
class CorridorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit CorridorEditor(CorridorAudioProcessor&);
    ~CorridorEditor() override;

    void resized() override;
    void paint(juce::Graphics&) override;

    static constexpr int designW = 1120, designH = 630;
    static constexpr int drawerH = 166;  // the analysis panel that opens under the window in Hold mode
    static constexpr int minW = 760, maxW = 2560;  // every control fits from 760 px wide
    static constexpr int minH = 330, maxH = 1600;  // 330: the compact layout
    void refreshNow() { timerCallback(); }  // used by the snapshot test

private:
    void timerCallback() override;
    void applyDrawer(bool open);
    int drawerSpace() const;

    bool drawerOpen = false;
    juce::Point<int> size0{designW, designH};

    CorridorAudioProcessor& proc;
    std::unique_ptr<CorridorContent> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CorridorEditor)
};
