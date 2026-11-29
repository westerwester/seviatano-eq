/*
  ==============================================================================
    SEVIATANO EQ - StateManager.h
    Parameter snapshots (capture / apply), A/B comparison and undo grouping.
  ==============================================================================
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sevp
{
class StateManager
{
public:
    StateManager (juce::AudioProcessor& proc, juce::UndoManager& um);

    /** All parameters as plain values: a "PARAMS" tree with one property per parameter ID. */
    juce::ValueTree captureParams() const;

    /** Snapshot with every parameter at its default value. */
    juce::ValueTree defaultParams() const;

    /** Applies a snapshot through the parameters (host notified, undoable).
        Parameters missing from the tree are reset to default when resetMissing is true.
        The global bypass is never touched. */
    void applyParams (const juce::ValueTree& snapshot, const juce::String& undoName, bool resetMissing = true);

    //== A/B ===================================================================
    int  getActiveSlot() const noexcept { return active; }
    void switchTo (int slot);            // 0 = A, 1 = B
    void copyActiveToOther();
    bool otherSlotHasData() const noexcept { return slots[1 - active].isValid(); }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& t);

private:
    juce::AudioProcessor& processor;
    juce::UndoManager& undo;
    juce::ValueTree slots[2];
    int active = 0;
};

} // namespace sevp
