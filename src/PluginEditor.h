#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace inbox
{
/** Colours from Stem Notes' waveform panel, so the two feel like one tool. */
namespace colours
{
    inline const juce::Colour bg { 0xff16140f };
    inline const juce::Colour panel { 0xff1f1c17 };
    inline const juce::Colour text { 0xffe6e0d6 };
    inline const juce::Colour muted { 0xff9a9387 };
    inline const juce::Colour faint { 0xff5a554d };
    inline const juce::Colour accent { 0xffc2a272 };
    inline const juce::Colour rule { 0x1fe6e0d6 };
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
};

/** The whole song as a strip: a mark for every note, ranges shaded, the playhead on top. */
class NoteStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit NoteStrip (InboxProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    double songTime = 0.0;
    int current = -1;
private:
    InboxProcessor& processor;
};

/** The note you're at, big enough to read from the desk, or what's coming next. */
class NowCard : public juce::Component
{
public:
    explicit NowCard (InboxProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    double songTime = 0.0;
    int current = -1, next = -1;
    bool transportKnown = false;
private:
    InboxProcessor& processor;
};
} // namespace inbox

class InboxEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer,
                    private juce::ListBoxModel
{
public:
    explicit InboxEditor (InboxProcessor&);
    ~InboxEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int row) override;

    void refresh();
    void setStatus (const juce::String&);
    void pasteLink();
    void openFile();
    void loadFile (const juce::File&);
    void saveReply();
    void copyReplyLink();
    void toggleDone (int noteIndex);

    InboxProcessor& processor;
    inbox::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 400 };

    juce::Label title, counts, offsetLabel, status, liveLabel;
    juce::TextButton pasteButton { "Paste link" }, openButton { "Open file..." },
                     saveButton { "Save reply..." }, copyButton { "Copy reply link" },
                     setStartButton { "Song starts here" }, resetStartButton { "Reset" },
                     leaveButton { "Leave live" };
    juce::ToggleButton hideDoneToggle { "Hide done" };
    inbox::NoteStrip strip;
    inbox::NowCard card;
    juce::ListBox list { "Notes", this };

    /** Note indices shown in the list (done ones left out when hidden). */
    std::vector<int> rows;
    int lastCurrent = -2;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InboxEditor)
};
