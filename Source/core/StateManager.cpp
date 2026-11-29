/*
  ==============================================================================
    SEVIATANO EQ - StateManager.cpp
  ==============================================================================
*/
#include "StateManager.h"
#include "ParameterManager.h"

namespace sevp
{
StateManager::StateManager (juce::AudioProcessor& proc, juce::UndoManager& um)
    : processor (proc), undo (um)
{
}

juce::ValueTree StateManager::captureParams() const
{
    juce::ValueTree t ("PARAMS");
    for (auto* p : processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()), nullptr);
    return t;
}

juce::ValueTree StateManager::defaultParams() const
{
    juce::ValueTree t ("PARAMS");
    for (auto* p : processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getDefaultValue()), nullptr);
    return t;
}

void StateManager::applyParams (const juce::ValueTree& snapshot, const juce::String& undoName, bool resetMissing)
{
    if (! snapshot.isValid())
        return;

    undo.beginNewTransaction (undoName);

    for (auto* p : processor.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (rp == nullptr || rp->getParameterID() == ID::bypass)
            continue;

        float norm;
        if (snapshot.hasProperty (rp->getParameterID()))
            norm = rp->convertTo0to1 ((float) snapshot.getProperty (rp->getParameterID()));
        else if (resetMissing)
            norm = rp->getDefaultValue();
        else
            continue;

        if (std::abs (norm - rp->getValue()) > 1.0e-7f)
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (norm);
            rp->endChangeGesture();
        }
    }
}

void StateManager::switchTo (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == active)
        return;

    slots[active] = captureParams();
    if (! slots[slot].isValid())
        slots[slot] = slots[active].createCopy();   // first visit of B starts as a copy of A

    active = slot;
    applyParams (slots[slot], slot == 0 ? "A/B -> A" : "A/B -> B");
}

void StateManager::copyActiveToOther()
{
    slots[1 - active] = captureParams();
}

juce::ValueTree StateManager::toValueTree() const
{
    juce::ValueTree t ("AB");
    t.setProperty ("active", active, nullptr);
    // the active slot is the live parameter state, store only the inactive one
    if (slots[1 - active].isValid())
    {
        auto other = slots[1 - active].createCopy();
        juce::ValueTree holder ("OTHER");
        holder.appendChild (other, nullptr);
        t.appendChild (holder, nullptr);
    }
    return t;
}

void StateManager::fromValueTree (const juce::ValueTree& t)
{
    slots[0] = slots[1] = juce::ValueTree();
    active = 0;
    if (! t.isValid())
        return;

    active = juce::jlimit (0, 1, (int) t.getProperty ("active", 0));
    auto holder = t.getChildWithName ("OTHER");
    if (holder.isValid() && holder.getNumChildren() > 0)
        slots[1 - active] = holder.getChild (0).createCopy();
}

} // namespace sevp
