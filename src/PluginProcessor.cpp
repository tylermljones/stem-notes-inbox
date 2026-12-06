#include "PluginProcessor.h"
#include "PluginEditor.h"

InboxProcessor::InboxProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

InboxProcessor::~InboxProcessor()
{
    cancelPendingUpdate();
    liveClient.reset();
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
    if (liveClient != nullptr)
        liveClient->setLocal (notes);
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
    if (liveKey.isNotEmpty())
    {
        auto* live = new juce::DynamicObject();
        live->setProperty ("origin", liveOrigin);
        live->setProperty ("key", liveKey);
        live->setProperty ("version", liveVersion);
        live->setProperty ("base", liveBase ? stemnotes::toJson (*liveBase) : juce::String());
        o->setProperty ("live", juce::var (live));
    }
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

    const auto live = state["live"];
    const auto key = live["key"].toString();
    if (key.isNotEmpty() && key != liveKey)
    {
        liveOrigin = live["origin"].toString();
        liveKey = key;
        liveVersion = (int) live.getProperty ("version", 0);
        stemnotes::NotesFile base;
        liveBase.reset();
        if (stemnotes::parse (live["base"].toString(), base).wasOk())
            liveBase = base;
        // Start syncing from the message thread, whichever thread the host restored on.
        juce::MessageManager::callAsync ([safe = juce::WeakReference<InboxProcessor> (this)] {
            if (auto* p = safe.get(); p != nullptr && p->liveClient == nullptr && p->liveKey.isNotEmpty())
                p->startLiveClient();
        });
    }
    // Restoring can happen off the message thread in some hosts; this is delivered on it.
    sendChangeMessage();
}

// ---- Live link ----

juce::String InboxProcessor::joinLive (const juce::String& text)
{
    juce::String origin, key;
    stemnotes::live::Keys keys;
    if (! stemnotes::live::parseLink (text, origin, key) || ! stemnotes::live::deriveKeys (key, keys))
        return {};
    if (key == liveKey && liveClient != nullptr)
        return "Already following this live link.";
    liveClient.reset();
    liveOrigin = origin;
    liveKey = key;
    liveVersion = 0;
    liveBase.reset();
    startLiveClient();
    return "Following the live link. Changes sync both ways.";
}

void InboxProcessor::leaveLive()
{
    liveClient.reset();
    liveKey = {};
    liveOrigin = {};
    liveVersion = 0;
    liveBase.reset();
    liveMessage = {};
    sendChangeMessage();
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void InboxProcessor::setLivePollMs (int ms)
{
    livePollMs = ms;
    if (liveClient != nullptr)
        liveClient->pollMs = ms;
}

void InboxProcessor::startLiveClient()
{
    stemnotes::live::Keys keys;
    if (! stemnotes::live::deriveKeys (liveKey, keys))
        return;
    liveStatus = stemnotes::live::Status::connecting;
    liveMessage = "Connecting...";
    liveClient = std::make_unique<stemnotes::live::Client> (liveOrigin, keys, liveVersion, liveBase, [this] (stemnotes::live::Update u) {
        // Called on the sync thread: queue it for the message thread.
        {
            const juce::ScopedLock sl (updatesLock);
            updates.push_back (std::move (u));
        }
        triggerAsyncUpdate();
    });
    liveClient->pollMs = livePollMs;
    liveClient->setLocal (notes);
    sendChangeMessage();
}

void InboxProcessor::handleAsyncUpdate()
{
    std::vector<stemnotes::live::Update> pending;
    {
        const juce::ScopedLock sl (updatesLock);
        pending.swap (updates);
    }
    for (auto& u : pending)
    {
        if (liveClient == nullptr)
            return;
        liveStatus = u.status;
        liveMessage = u.status == stemnotes::live::Status::synced ? "Live: synced " + juce::Time::getCurrentTime().toString (false, true, true, true) : u.message;
        if (u.status == stemnotes::live::Status::ended)
        {
            leaveLive();
            liveMessage = u.message;
            liveStatus = stemnotes::live::Status::ended;
            sendChangeMessage();
            return;
        }
        if (u.status != stemnotes::live::Status::synced)
            continue;
        liveVersion = u.version;
        liveBase = u.base;
        if (u.merged)
        {
            // Keep any edit made here while that round was in flight.
            auto merged = *u.merged;
            merged.notes = stemnotes::merge3 (u.usedLocal->notes, notes.notes, u.merged->notes);
            notes = std::move (merged);
            notesChanged();
        }
        else
            sendChangeMessage();
    }
}

juce::AudioProcessorEditor* InboxProcessor::createEditor()
{
    return new InboxEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new InboxProcessor();
}
