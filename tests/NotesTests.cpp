// Unit tests for the notes model. Fixtures in tests/fixtures were made by the web app's own code
// (src/lib/exchange.ts in notes.jnsy.studio), so these check the plugin reads exactly what it writes.
// Run: NotesTests [path]   (with a path, also writes a plugin-made link there, for checking in the web app)

#include "../src/NotesModel.h"

using namespace stemnotes;
using juce::String;

static juce::File fixture (const char* name) { return juce::File (FIXTURES_DIR).getChildFile (name); }

struct NotesModelTests : juce::UnitTest
{
    NotesModelTests() : juce::UnitTest ("Notes model") {}

    void checkWebNotes (const NotesFile& f)
    {
        expectEquals (f.sessionId, String ("session-1"));
        expectEquals (f.sessionName, String (juce::CharPointer_UTF8 ("Night Drive \xe2\x80\x94 v3")));
        expectWithinAbsoluteError (f.duration, 183.4, 1e-9);
        expectEquals ((int) f.stems.size(), 2);
        expectEquals ((int) f.notes.size(), 3);
        expectEquals (f.notes[0].id, String ("n1"));
        expect (f.notes[0].resolved);
        expect (! f.notes[0].end.has_value());
        expect (f.notes[0].text.contains (juce::CharPointer_UTF8 ("\xe2\x9c\xa8")), "emoji survives");
        expectEquals (f.notes[1].id, String ("n2"));
        expect (f.notes[1].end.has_value());
        expectWithinAbsoluteError (*f.notes[1].end, 72.4, 1e-9);
        expectEquals (f.stemName (f.notes[1].stemId), String ("bass"));
        expectEquals (f.stemName (f.notes[0].stemId), String ("mix"));
        expectEquals (f.openCount(), 2);
    }

    void runTest() override
    {
        beginTest ("reads the web app's .stemnotes file");
        {
            NotesFile f;
            const auto r = parse (fixture ("web-file.stemnotes").loadFileAsString(), f);
            expect (r.wasOk(), r.getErrorMessage());
            checkWebNotes (f);
        }

        beginTest ("reads the web app's share link, whole or in part");
        {
            const auto link = fixture ("web-link.txt").loadFileAsString().trim();
            for (auto variant : { link, link.fromFirstOccurrenceOf ("#", false, false), link.fromFirstOccurrenceOf ("notes=", false, false), "  " + link + "\n" })
            {
                NotesFile f;
                const auto r = decodeLink (variant, f);
                expect (r.wasOk(), r.getErrorMessage());
                checkWebNotes (f);
            }
        }

        beginTest ("refuses bad input with a plain message");
        {
            NotesFile f;
            expect (parse ("not json", f).failed());
            expectEquals (parse ("{\"format\":\"other\"}", f).getErrorMessage(), String ("That isn't a Stem Notes file."));
            expect (parse ("{\"format\":\"stem-notes\",\"version\":99}", f).getErrorMessage().contains ("newer"));
            expect (decodeLink ("https://example.com/", f).failed());
            const auto link = fixture ("web-link.txt").loadFileAsString().trim();
            expect (decodeLink (link.dropLastCharacters (30), f).failed(), "a cut-off link fails");
        }

        beginTest ("its own file and link round trip");
        {
            NotesFile f;
            parse (fixture ("web-file.stemnotes").loadFileAsString(), f);
            f.notes[1].resolved = true;

            NotesFile again;
            expect (parse (toJson (f), again).wasOk());
            checkWebNotesExceptDone (again);
            expect (again.notes[1].resolved);

            NotesFile fromLink;
            const auto link = encodeLink (f);
            expect (link.startsWith ("https://notes.jnsy.studio/#notes="));
            expect (decodeLink (link, fromLink).wasOk());
            expect (fromLink.notes[1].resolved);
            expect (! fromLink.notes[2].end.has_value());
        }

        beginTest ("merge: adds, updates text, done is never undone");
        {
            NotesFile mine;
            parse (fixture ("web-file.stemnotes").loadFileAsString(), mine);
            mine.notes[2].resolved = true;  // I ticked "S's are harsh"

            NotesFile theirs;
            parse (fixture ("web-file.stemnotes").loadFileAsString(), theirs);
            theirs.notes[1].text = "Bass still too loud";
            Note extra;
            extra.id = "n4";
            extra.start = 30;
            extra.text = "new one";
            theirs.notes.push_back (extra);

            const auto r = merge (mine, theirs);
            expectEquals (r.added, 1);
            expectEquals (r.updated, 1);
            expectEquals ((int) mine.notes.size(), 4);
            expectEquals (mine.notes[1].id, String ("n4"), "kept in time order");
            expect (mine.notes[3].resolved, "my tick stays");
            expectEquals (merge (mine, theirs).added + merge (mine, theirs).updated, 0);
        }

        beginTest ("formatStamp matches the web app");
        {
            expectEquals (formatStamp (0), String ("0:00.0"));
            expectEquals (formatStamp (65.27), String ("1:05.2"));
            expectEquals (formatStamp (3725.5), String ("1:02:05.5"));
            expectEquals (formatStamp (-3), String ("0:00.0"));
        }

        beginTest ("current and next note");
        {
            NotesFile f;
            parse (fixture ("web-file.stemnotes").loadFileAsString(), f);
            // n1 at 12.3 (done), n2 65..72.4, n3 at 120.
            expectEquals (currentNote (f, 5, false), -1);
            expectEquals (currentNote (f, 13, false), 0);
            expectEquals (currentNote (f, 13, true), -1, "done notes can be hidden");
            expectEquals (currentNote (f, 70, false), 1);
            expectEquals (currentNote (f, 72.5, false), -1);
            expectEquals (currentNote (f, 120 + pointNoteHoldSeconds - 0.1, false), 2);
            expectEquals (nextNote (f, 0, false), 0);
            expectEquals (nextNote (f, 0, true), 1);
            expectEquals (nextNote (f, 70, false), 2);
            expectEquals (nextNote (f, 121, false), -1);
        }
    }

    void checkWebNotesExceptDone (const NotesFile& f)
    {
        expectEquals (f.sessionId, String ("session-1"));
        expectEquals ((int) f.notes.size(), 3);
        expectEquals (f.stemName (f.notes[2].stemId), String ("vox"));
    }
};

static NotesModelTests notesModelTests;

int main (int argc, char** argv)
{
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    if (argc > 1)
    {
        NotesFile f;
        parse (fixture ("web-file.stemnotes").loadFileAsString(), f);
        f.notes[1].resolved = true;
        juce::File (juce::CharPointer_UTF8 (argv[1])).replaceWithText (encodeLink (f) + "\n");
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
