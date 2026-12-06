#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "NotesModel.h"
#include "LiveLink.h"

/**
 * Stem Notes Inbox. Passes audio straight through untouched; its only job is to read where the
 * DAW's playhead is, so the editor can show which note you're at.
 *
 * The notes, the song start offset and "hide done" are saved inside the DAW project.
 */
class InboxProcessor : public juce::AudioProcessor,
                       public juce::ChangeBroadcaster,
                       private juce::AsyncUpdater
{
public:
    InboxProcessor();
    ~InboxProcessor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Stem Notes Inbox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- Playhead, written on the audio thread, read by the editor ----
    struct Transport { double seconds = 0.0; bool playing = false; bool known = false; };
    Transport getTransport() const;

    /** Where the DAW playhead is in the song: DAW time minus where the song starts. */
    double songTime() const { return getTransport().seconds - startOffset; }

    // ---- Notes and settings: message thread only ----
    stemnotes::NotesFile notes;
    /** Seconds into the DAW timeline where the song (0:00 in the web app) starts. */
    double startOffset = 0.0;
    bool hideDone = false;

    /**
     * Load notes. Notes for the session already loaded are merged in (see stemnotes::merge);
     * notes for a different session replace them. Returns a message to show.
     */
    juce::String load (const stemnotes::NotesFile& incoming);

    /** Tell the editor something changed (notes, settings). Also marks the project as changed. */
    void notesChanged();

    // ---- Live link: message thread only. The link is saved in the DAW project. ----
    /** Follow a live link pasted from notes.jnsy.studio. Returns a message to show, or empty if it isn't one. */
    juce::String joinLive (const juce::String& pastedText);
    /** Stop following it here (the link keeps working for everyone else). */
    void leaveLive();
    bool isLive() const { return liveClient != nullptr; }
    stemnotes::live::Status liveStatus = stemnotes::live::Status::connecting;
    juce::String liveMessage;
    /** Polling interval, for tests. */
    void setLivePollMs (int ms);

private:
    void handleAsyncUpdate() override;
    void startLiveClient();

    juce::String liveOrigin, liveKey;
    int liveVersion = 0;
    std::optional<stemnotes::NotesFile> liveBase;
    std::unique_ptr<stemnotes::live::Client> liveClient;
    juce::CriticalSection updatesLock;
    std::vector<stemnotes::live::Update> updates;
    int livePollMs = 5000;

    std::atomic<double> hostSeconds { 0.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<bool> hostKnown { false };

    JUCE_DECLARE_WEAK_REFERENCEABLE (InboxProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InboxProcessor)
};
