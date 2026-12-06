#include "PluginEditor.h"

using namespace inbox;
using stemnotes::formatStamp;

namespace
{
juce::Font mono (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
}

constexpr int pad = 14;
}

// ---- Look and feel ----

inbox::LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::bg);
    setColour (juce::TextButton::buttonColourId, colours::bg);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, colours::bg);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::ToggleButton::textColourId, colours::muted);
    setColour (juce::ToggleButton::tickColourId, colours::accent);
    setColour (juce::ToggleButton::tickDisabledColourId, colours::faint);
    setColour (juce::ListBox::backgroundColourId, colours::bg);
    setColour (juce::ListBox::outlineColourId, colours::rule);
    setColour (juce::ScrollBar::thumbColourId, colours::faint);
    setColour (juce::TooltipWindow::backgroundColourId, colours::panel);
    setColour (juce::TooltipWindow::textColourId, colours::text);
    setColour (juce::TooltipWindow::outlineColourId, colours::rule);
    // One monospaced face throughout, like the web app.
    setDefaultSansSerifTypefaceName (juce::Font::getDefaultMonospacedFontName());
}

juce::Font inbox::LookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return mono (12.5f);
}

void inbox::LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? colours::accent.withAlpha (0.2f) : over ? colours::text.withAlpha (0.06f) : juce::Colours::transparentBlack);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (b.isEnabled() ? (over ? colours::text.withAlpha (0.6f) : colours::text.withAlpha (0.3f)) : colours::text.withAlpha (0.12f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
}

// ---- Strip ----

void NoteStrip::paint (juce::Graphics& g)
{
    const auto& f = processor.notes;
    auto r = getLocalBounds().toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 2.0f);
    if (f.notes.empty())
        return;

    const auto length = std::max ({ f.duration, f.notes.back().end.value_or (f.notes.back().start) + 1.0, 1.0 });
    const auto x = [&] (double t) { return r.getX() + (float) (juce::jlimit (0.0, length, t) / length) * r.getWidth(); };

    for (int i = 0; i < (int) f.notes.size(); ++i)
    {
        const auto& n = f.notes[(size_t) i];
        if (processor.hideDone && n.resolved)
            continue;
        const auto colour = n.resolved ? colours::faint : (i == current ? colours::accent : colours::text.withAlpha (0.7f));
        if (n.end)
        {
            g.setColour (colour.withAlpha (0.18f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (n.start), r.getY(), x (*n.end), r.getBottom()));
        }
        g.setColour (colour);
        g.fillRect (x (n.start) - 0.5f, r.getY(), i == current ? 2.0f : 1.0f, r.getHeight());
        g.setFont (mono (10.0f));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (x (n.start) + 2.0f, r.getY() + 1.0f, 24.0f, 12.0f), juce::Justification::topLeft);
    }

    if (songTime >= 0.0)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (x (songTime) - 0.5f, r.getY() - 2.0f, 1.0f, r.getHeight() + 4.0f);
    }
}

// ---- Now card ----

void NowCard::paint (juce::Graphics& g)
{
    const auto& f = processor.notes;
    auto r = getLocalBounds().reduced (pad, 10);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 2.0f);

    if (f.notes.empty())
    {
        g.setColour (colours::muted);
        g.setFont (mono (13.0f));
        g.drawFittedText ("Copy a notes link from notes.jnsy.studio and press Paste link, or open or drop a .stemnotes file here.",
                          r, juce::Justification::centredLeft, 3);
        return;
    }

    const auto noteLine = [&] (int i) {
        const auto& n = f.notes[(size_t) i];
        return "#" + juce::String (i + 1) + "  " + formatStamp (n.start) + (n.end ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\x93 ")) + formatStamp (*n.end) : juce::String())
             + "  " + f.stemName (n.stemId);
    };

    auto top = r.removeFromTop (18);
    g.setFont (mono (12.0f));
    if (! transportKnown)
    {
        g.setColour (colours::muted);
        g.drawText ("Press play in your DAW", top, juce::Justification::centredLeft);
    }
    else if (songTime < 0.0)
    {
        g.setColour (colours::muted);
        g.drawText ("Song starts in " + formatStamp (-songTime), top, juce::Justification::centredLeft);
    }

    if (current >= 0)
    {
        const auto& n = f.notes[(size_t) current];
        g.setColour (colours::accent);
        g.drawText ("NOW   " + noteLine (current) + (n.resolved ? "   (done)" : ""), top, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.setFont (mono (17.0f));
        g.drawFittedText (n.text.isEmpty() ? "(no text)" : n.text, r.reduced (0, 4), juce::Justification::topLeft, 4, 0.9f);
    }
    else if (next >= 0)
    {
        const auto& n = f.notes[(size_t) next];
        if (transportKnown && songTime >= 0.0)
        {
            g.setColour (colours::muted);
            g.drawText ("NEXT in " + juce::String (n.start - songTime, 1) + " s   " + noteLine (next), top, juce::Justification::centredLeft);
        }
        g.setColour (colours::text.withAlpha (0.6f));
        g.setFont (mono (15.0f));
        g.drawFittedText (n.text.isEmpty() ? "(no text)" : n.text, r.reduced (0, 4), juce::Justification::topLeft, 3, 0.9f);
    }
    else if (transportKnown && songTime >= 0.0)
    {
        g.setColour (colours::muted);
        g.drawText ("No more notes after here", top, juce::Justification::centredLeft);
    }
}

// ---- Editor ----

InboxEditor::InboxEditor (InboxProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p), strip (p), card (p)
{
    setLookAndFeel (&lnf);

    title.setFont (mono (16.0f));
    counts.setFont (mono (12.0f));
    counts.setColour (juce::Label::textColourId, colours::muted);
    offsetLabel.setFont (mono (12.0f));
    offsetLabel.setColour (juce::Label::textColourId, colours::muted);
    status.setFont (mono (12.0f));
    status.setColour (juce::Label::textColourId, colours::accent);
    liveLabel.setFont (mono (12.0f));
    liveLabel.setJustificationType (juce::Justification::centredRight);
    liveLabel.setColour (juce::Label::textColourId, colours::muted);

    pasteButton.setTooltip ("Paste a link copied from notes.jnsy.studio (Share & export): a notes link, or a live link to stay in step");
    leaveButton.setTooltip ("Stop following the live link here. It keeps working for everyone else, and your notes stay.");
    leaveButton.onClick = [this] {
        processor.leaveLive();
        setStatus ("Left the live link. Your notes are still here.");
    };
    openButton.setTooltip ("Open a .stemnotes file. You can also drag one onto this window.");
    saveButton.setTooltip ("Save a .stemnotes file with your ticks, to send back");
    copyButton.setTooltip ("Copy a link with your ticks, to send back");
    setStartButton.setTooltip ("Put the DAW playhead where the song starts (0:00 in Stem Notes), then press this");
    resetStartButton.setTooltip ("The song starts at the very beginning of the project");
    hideDoneToggle.setTooltip ("Leave notes marked done out of the list and the strip");

    pasteButton.onClick = [this] { pasteLink(); };
    openButton.onClick = [this] { openFile(); };
    saveButton.onClick = [this] { saveReply(); };
    copyButton.onClick = [this] { copyReplyLink(); };
    setStartButton.onClick = [this] {
        const auto t = processor.getTransport();
        processor.startOffset = t.known ? t.seconds : 0.0;
        processor.notesChanged();
        setStatus ("The song now starts at " + formatStamp (processor.startOffset) + " in your project.");
    };
    resetStartButton.onClick = [this] {
        processor.startOffset = 0.0;
        processor.notesChanged();
    };
    hideDoneToggle.onClick = [this] {
        processor.hideDone = hideDoneToggle.getToggleState();
        processor.notesChanged();
    };

    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, colours::bg);
    list.setOutlineThickness (0);

    for (auto* c : std::initializer_list<juce::Component*> { &title, &counts, &offsetLabel, &status, &pasteButton, &openButton, &saveButton,
                                                             &copyButton, &setStartButton, &resetStartButton, &hideDoneToggle, &strip, &card, &list,
                                                             &liveLabel, &leaveButton })
        addAndMakeVisible (c);

    processor.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (520, 380, 1600, 1200);
    setSize (680, 520);
    refresh();
    startTimerHz (30);
}

InboxEditor::~InboxEditor()
{
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void InboxEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);
}

void InboxEditor::resized()
{
    auto r = getLocalBounds().reduced (pad);

    auto head = r.removeFromTop (28);
    copyButton.setBounds (head.removeFromRight (128));
    head.removeFromRight (6);
    saveButton.setBounds (head.removeFromRight (112));
    head.removeFromRight (6);
    openButton.setBounds (head.removeFromRight (104));
    head.removeFromRight (6);
    pasteButton.setBounds (head.removeFromRight (96));
    title.setBounds (head);

    r.removeFromTop (4);
    counts.setBounds (r.removeFromTop (18));
    r.removeFromTop (8);

    auto offsetRow = r.removeFromTop (26);
    hideDoneToggle.setBounds (offsetRow.removeFromRight (100));
    resetStartButton.setBounds (offsetRow.removeFromRight (56));
    offsetRow.removeFromRight (6);
    setStartButton.setBounds (offsetRow.removeFromRight (136));
    offsetRow.removeFromRight (6);
    offsetLabel.setBounds (offsetRow);

    r.removeFromTop (10);
    strip.setBounds (r.removeFromTop (30));
    r.removeFromTop (10);
    card.setBounds (r.removeFromTop (110));
    auto bottom = r.removeFromBottom (24);
    leaveButton.setBounds (bottom.removeFromRight (leaveButton.isVisible() ? 100 : 0).withTrimmedTop (2));
    liveLabel.setBounds (bottom.removeFromRight (bottom.getWidth() / 2));
    status.setBounds (bottom);
    r.removeFromTop (8);
    list.setBounds (r);
}

void InboxEditor::refresh()
{
    const auto& f = processor.notes;
    title.setText (f.isEmpty() ? "Stem Notes Inbox" : f.sessionName, juce::dontSendNotification);
    counts.setText (f.isEmpty() ? "No notes loaded"
                                : juce::String (f.openCount()) + " open of " + juce::String ((int) f.notes.size())
                                      + (f.duration > 0 ? juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + formatStamp (f.duration).dropLastCharacters (2) : juce::String()),
                    juce::dontSendNotification);
    offsetLabel.setText ("Song starts at " + formatStamp (processor.startOffset) + " in your project", juce::dontSendNotification);
    hideDoneToggle.setToggleState (processor.hideDone, juce::dontSendNotification);
    saveButton.setEnabled (! f.isEmpty());
    copyButton.setEnabled (! f.isEmpty());
    const auto live = processor.isLive();
    if (leaveButton.isVisible() != live)
    {
        leaveButton.setVisible (live);
        resized();
    }
    liveLabel.setText (processor.liveMessage, juce::dontSendNotification);
    liveLabel.setColour (juce::Label::textColourId, processor.liveStatus == stemnotes::live::Status::synced ? colours::accent : colours::muted);

    rows.clear();
    for (int i = 0; i < (int) f.notes.size(); ++i)
        if (! (processor.hideDone && f.notes[(size_t) i].resolved))
            rows.push_back (i);
    list.updateContent();
    list.repaint();
    lastCurrent = -2;
    timerCallback();
}

void InboxEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
}

void InboxEditor::timerCallback()
{
    const auto transport = processor.getTransport();
    const auto t = processor.songTime();
    const auto current = stemnotes::currentNote (processor.notes, t, processor.hideDone);
    const auto next = stemnotes::nextNote (processor.notes, t, processor.hideDone);

    strip.songTime = transport.known ? t : -1.0;
    strip.current = current;
    strip.repaint();
    card.songTime = t;
    card.transportKnown = transport.known;
    card.current = current;
    card.next = next;
    card.repaint();

    if (current != lastCurrent)
    {
        lastCurrent = current;
        const auto it = std::find (rows.begin(), rows.end(), current);
        if (it != rows.end())
        {
            const auto row = (int) std::distance (rows.begin(), it);
            if (transport.playing)
                list.scrollToEnsureRowIsOnscreen (row);
        }
        list.repaint();
    }
}

// ---- List ----

int InboxEditor::getNumRows()
{
    return (int) rows.size();
}

void InboxEditor::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool)
{
    if (row < 0 || row >= (int) rows.size())
        return;
    const auto index = rows[(size_t) row];
    const auto& n = processor.notes.notes[(size_t) index];
    const auto isCurrent = index == lastCurrent;

    if (isCurrent)
    {
        g.setColour (colours::accent.withAlpha (0.12f));
        g.fillRect (0, 0, width, height);
        g.setColour (colours::accent);
        g.fillRect (0, 0, 2, height);
    }
    g.setColour (colours::rule);
    g.fillRect (0, height - 1, width, 1);

    // Tick box.
    auto box = juce::Rectangle<float> (10.0f, (float) height / 2.0f - 7.0f, 14.0f, 14.0f);
    g.setColour (n.resolved ? colours::accent : colours::text.withAlpha (0.4f));
    g.drawRoundedRectangle (box, 2.0f, 1.0f);
    if (n.resolved)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
        tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.5f);
        tick.lineTo (box.getRight() - 3.0f, box.getY() + 3.5f);
        g.strokePath (tick, juce::PathStrokeType (1.6f));
    }

    const auto alpha = n.resolved ? 0.4f : 1.0f;
    g.setFont (mono (12.0f));
    int x = 34;
    g.setColour (colours::muted.withMultipliedAlpha (alpha));
    g.drawText (juce::String (index + 1), x, 0, 26, height, juce::Justification::centredLeft);
    x += 28;
    g.setColour ((isCurrent ? colours::accent : colours::text).withMultipliedAlpha (alpha));
    const auto time = formatStamp (n.start) + (n.end ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")) + formatStamp (*n.end) : juce::String());
    g.drawText (time, x, 0, 130, height, juce::Justification::centredLeft);
    x += 136;
    g.setColour (colours::muted.withMultipliedAlpha (alpha));
    g.drawText (processor.notes.stemName (n.stemId), x, 0, 70, height, juce::Justification::centredLeft, true);
    x += 76;
    g.setColour (colours::text.withMultipliedAlpha (alpha));
    const auto firstLine = n.text.isEmpty() ? juce::String ("(no text)") : n.text.upToFirstOccurrenceOf ("\n", false, false);
    g.drawText (firstLine, x, 0, width - x - 8, height, juce::Justification::centredLeft, true);
}

void InboxEditor::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    // The whole row ticks or unticks: it's a big target to hit between takes.
    if (row >= 0 && row < (int) rows.size())
        toggleDone (rows[(size_t) row]);
}

juce::String InboxEditor::getTooltipForRow (int row)
{
    if (row < 0 || row >= (int) rows.size())
        return {};
    return processor.notes.notes[(size_t) rows[(size_t) row]].text + "\n\nClick to mark done or not done.";
}

void InboxEditor::toggleDone (int index)
{
    auto& n = processor.notes.notes[(size_t) index];
    n.resolved = ! n.resolved;
    n.updatedAt = juce::Time::currentTimeMillis();
    processor.notesChanged();
}

// ---- Loading and replying ----

void InboxEditor::setStatus (const juce::String& message)
{
    status.setText (message, juce::dontSendNotification);
}

void InboxEditor::pasteLink()
{
    const auto text = juce::SystemClipboard::getTextFromClipboard();
    if (const auto live = processor.joinLive (text); live.isNotEmpty())
    {
        setStatus (live);
        return;
    }
    stemnotes::NotesFile incoming;
    const auto result = stemnotes::decodeLink (text, incoming);
    setStatus (result.wasOk() ? processor.load (incoming) : result.getErrorMessage());
}

void InboxEditor::loadFile (const juce::File& file)
{
    stemnotes::NotesFile incoming;
    const auto result = stemnotes::parse (file.loadFileAsString(), incoming);
    setStatus (result.wasOk() ? processor.load (incoming) : result.getErrorMessage());
}

void InboxEditor::openFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Open notes", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.stemnotes");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) {
                              if (fc.getResult() != juce::File())
                                  loadFile (fc.getResult());
                          });
}

void InboxEditor::saveReply()
{
    const auto name = juce::File::createLegalFileName (processor.notes.sessionName + " reply.stemnotes");
    chooser = std::make_unique<juce::FileChooser> ("Save reply", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name), "*.stemnotes");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
                              auto file = fc.getResult();
                              if (file == juce::File())
                                  return;
                              if (! file.hasFileExtension ("stemnotes"))
                                  file = file.withFileExtension ("stemnotes");
                              setStatus (file.replaceWithText (stemnotes::toJson (processor.notes)) ? "Saved " + file.getFileName() + ". Send it back, or open it in Stem Notes."
                                                                                                      : "Couldn't save there. Try another folder.");
                          });
}

void InboxEditor::copyReplyLink()
{
    const auto link = stemnotes::encodeLink (processor.notes);
    if (link.length() > 8000)
    {
        setStatus ("Too many notes to fit in a link. Use Save reply instead.");
        return;
    }
    juce::SystemClipboard::copyTextToClipboard (link);
    setStatus ("Reply link copied. Paste it in an email or message.");
}

bool InboxEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".stemnotes"))
            return true;
    return false;
}

void InboxEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".stemnotes"))
        {
            loadFile (juce::File (f));
            return;
        }
}
