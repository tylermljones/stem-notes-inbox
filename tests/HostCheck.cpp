// A tiny stand-in for a DAW, to check the built plugin without one.
//   HostCheck <path to Stem Notes Inbox.vst3> [snapshot.png]
// 1. Loads the .vst3 the way a host does and checks it: audio passes through untouched, it reads the
//    playhead, and its saved state survives a save and restore. Opens its editor.
// 2. With a snapshot path, also draws the plugin window (built in, not hosted) to a PNG.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "../src/PluginEditor.h"
#include "../src/PluginProcessor.h"

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok)
        ++failures;
}

struct FakePlayHead : juce::AudioPlayHead
{
    double seconds = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setTimeInSeconds (seconds);
        info.setIsPlaying (playing);
        return info;
    }
};

juce::MemoryBlock stateWithNotes (double startOffset)
{
    const auto notes = juce::File (FIXTURES_DIR).getChildFile ("web-file.stemnotes").loadFileAsString();
    auto* o = new juce::DynamicObject();
    o->setProperty ("stateVersion", 1);
    o->setProperty ("notes", notes);
    o->setProperty ("startOffset", startOffset);
    o->setProperty ("hideDone", false);
    // A live link to a closed local port: it fails fast and quietly, which is what we want here.
    auto* live = new juce::DynamicObject();
    live->setProperty ("origin", "http://127.0.0.1:9");
    live->setProperty ("key", "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8");
    live->setProperty ("version", 4);
    live->setProperty ("base", notes);
    o->setProperty ("live", juce::var (live));
    const auto text = juce::JSON::toString (juce::var (o), true);
    return { text.toRawUTF8(), text.getNumBytesAsUTF8() };
}

void checkHosted (const juce::String& path)
{
    std::cout << "Hosting " << path << std::endl;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, path);
    check (found.size() == 1, "the .vst3 holds one plugin");
    if (found.isEmpty())
        return;
    check (found[0]->name == "Stem Notes Inbox", "it's called Stem Notes Inbox (" + found[0]->name + ")");
    check (! found[0]->isInstrument, "it's an effect, not an instrument");

    juce::String error;
    auto plugin = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
    check (plugin != nullptr, "it loads" + (error.isEmpty() ? juce::String() : ": " + error));
    if (plugin == nullptr)
        return;

    FakePlayHead head;
    head.seconds = 66.0;
    plugin->setPlayHead (&head);
    plugin->setPlayConfigDetails (2, 2, 48000.0, 512);
    plugin->prepareToPlay (48000.0, 512);

    // Audio in = audio out, sample for sample.
    juce::AudioBuffer<float> buffer (2, 512);
    juce::Random random (1);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 512; ++i)
            buffer.setSample (c, i, random.nextFloat() * 2.0f - 1.0f);
    juce::AudioBuffer<float> original (buffer);
    juce::MidiBuffer midi;
    for (int block = 0; block < 20; ++block)
        plugin->processBlock (buffer, midi);
    bool same = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 512; ++i)
            same = same && juce::exactlyEqual (buffer.getSample (c, i), original.getSample (c, i));
    check (same, "audio passes through untouched");

    // State: restore notes and an offset, save, and read them back. A VST3 host wraps the plugin's
    // own bytes in an XML envelope (<VST3PluginState><IComponent>...), so wrap and unwrap the same way.
    const auto state = stateWithNotes (1.5);
    juce::XmlElement envelope ("VST3PluginState");
    envelope.createNewChildElement ("IComponent")->addTextElement (state.toBase64Encoding());
    juce::MemoryBlock wrapped;
    juce::AudioProcessor::copyXmlToBinary (envelope, wrapped);
    plugin->setStateInformation (wrapped.getData(), (int) wrapped.getSize());

    juce::MemoryBlock saved;
    plugin->getStateInformation (saved);
    juce::MemoryBlock inner;
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize()))
        if (auto* component = xml->getChildByName ("IComponent"))
            inner.fromBase64Encoding (component->getAllSubText());
    const auto text = inner.toString();
    const auto parsed = juce::JSON::parse (text.substring (text.indexOfChar ('{')));
    check (juce::approximatelyEqual ((double) parsed["startOffset"], 1.5), "the song start offset is saved with the project");
    stemnotes::NotesFile notes;
    check (stemnotes::parse (parsed["notes"].toString(), notes).wasOk() && notes.notes.size() == 3, "the notes are saved with the project");
    check (parsed["live"]["key"].toString() == "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8" && (int) parsed["live"]["version"] == 4
               && parsed["live"]["base"].toString().contains ("stem-notes"),
           "the live link is saved with the project");

    auto* editor = plugin->createEditorAndMakeActive();
    check (editor != nullptr && editor->getWidth() >= 520 && editor->getHeight() >= 380, "its window opens at a usable size");
    if (editor != nullptr)
        plugin->editorBeingDeleted (editor), delete editor;

    plugin->releaseResources();
}

void snapshot (const juce::File& png)
{
    std::cout << "Drawing the window to " << png.getFullPathName() << std::endl;
    InboxProcessor processor;
    const auto state = stateWithNotes (2.0);
    processor.setStateInformation (state.getData(), (int) state.getSize());

    // Song position 67 s: inside the bass range note (65 to 72.4 s), with the song starting at 2 s.
    FakePlayHead head;
    head.seconds = 69.0;
    processor.setPlayHead (&head);
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
    check (std::abs (processor.songTime() - 67.0) < 1e-9, "song time is the DAW time minus the song start");

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setSize (680, 520);
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    juce::FileOutputStream out (png);
    out.setPosition (0);
    out.truncate();
    check (out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out), "window drawn");
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2)
    {
        std::cout << "Usage: HostCheck <plugin.vst3> [snapshot.png]" << std::endl;
        return 2;
    }
    checkHosted (juce::CharPointer_UTF8 (argv[1]));
    if (argc > 2)
        snapshot (juce::File (juce::CharPointer_UTF8 (argv[2])));
    std::cout << (failures == 0 ? "ALL CHECKS PASSED" : "CHECKS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
