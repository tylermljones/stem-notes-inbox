#include "PluginProcessor.h"
#include "PluginEditor.h"

InboxProcessor::InboxProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool InboxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void InboxProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&)
{
    // Audio passes through untouched: input and output are the same buffer.
    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (const auto t = pos->getTimeInSeconds())
            {
                hostSeconds.store (*t, std::memory_order_relaxed);
                hostKnown.store (true, std::memory_order_relaxed);
            }
            hostPlaying.store (pos->getIsPlaying(), std::memory_order_relaxed);
        }
    }
}

InboxProcessor::Transport InboxProcessor::getTransport() const
{
    return { hostSeconds.load (std::memory_order_relaxed), hostPlaying.load (std::memory_order_relaxed), hostKnown.load (std::memory_order_relaxed) };
}

juce::String InboxProcessor::load (const stemnotes::NotesFile& incoming)
{
    juce::String message;
    if (! notes.isEmpty() && notes.sessionId == incoming.sessionId)
    {
        const auto r = stemnotes::merge (notes, incoming);
        if (r.added == 0 && r.updated == 0)
            message = "Nothing new: every note was already here.";
        else
            message = "Added " + juce::String (r.added) + (r.added == 1 ? " note" : " notes")
                    + (r.updated > 0 ? ", updated " + juce::String (r.updated) : juce::String()) + ".";
    }
    else
    {
        const auto replacing = ! notes.isEmpty();
        notes = incoming;
        message = juce::String ((int) notes.notes.size()) + (notes.notes.size() == 1 ? " note" : " notes")
                + " for \"" + notes.sessionName + "\"" + (replacing ? " (replaced the previous session's notes)." : ".");
    }
    notesChanged();
    return message;
}

void InboxProcessor::notesChanged()
{
    sendChangeMessage();
    // Lets the host know the project has unsaved changes.
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void InboxProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("stateVersion", 1);
    o->setProperty ("notes", notes.isEmpty() ? juce::String() : stemnotes::toJson (notes));
    o->setProperty ("startOffset", startOffset);
    o->setProperty ("hideDone", hideDone);
    const auto text = juce::JSON::toString (juce::var (o), true);
    dest.replaceAll (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void InboxProcessor::setStateInformation (const void* data, int size)
{
    const auto state = juce::JSON::parse (juce::String::fromUTF8 ((const char*) data, size));
    if (! state.isObject())
        return;
    stemnotes::NotesFile restored;
    const auto text = state["notes"].toString();
    if (text.isNotEmpty() && stemnotes::parse (text, restored).wasOk())
        notes = restored;
    else
        notes = {};
    startOffset = (double) state.getProperty ("startOffset", 0.0);
    hideDone = (bool) state.getProperty ("hideDone", false);
    // Restoring can happen off the message thread in some hosts; this is delivered on it.
    sendChangeMessage();
}

juce::AudioProcessorEditor* InboxProcessor::createEditor()
{
    return new InboxEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new InboxProcessor();
}
