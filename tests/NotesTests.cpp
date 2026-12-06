// Unit tests for the notes model. Fixtures in tests/fixtures were made by the web app's own code
// (src/lib/exchange.ts in notes.jnsy.studio), so these check the plugin reads exactly what it writes.
// Run: NotesTests [path]   (with a path, also writes a plugin-made link there, for checking in the web app)
//      NotesTests --live <live link> <out.json>   follows a live link: ticks the first note, adds one,
//      and writes what it ends up with (used to check the plugin against the real web app)

#include "../src/NotesModel.h"
#include "../src/LiveLink.h"
#include <condition_variable>
#include <iostream>
#include <mutex>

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

static Note mk (const char* id, double start, const char* text, bool resolved = false, std::optional<juce::int64> updatedAt = {})
{
    Note n;
    n.id = id;
    n.start = start;
    n.text = text;
    n.resolved = resolved;
    n.updatedAt = updatedAt;
    return n;
}

struct LiveTests : juce::UnitTest
{
    LiveTests() : juce::UnitTest ("Live links") {}

    void runTest() override
    {
        beginTest ("matches the web app's test vectors byte for byte");
        {
            const auto v = juce::JSON::parse (fixture ("live-vectors.json").loadFileAsString());
            live::Keys k;
            expect (live::deriveKeys (v["key"].toString(), k));
            expectEquals (k.room, v["room"].toString());
            expectEquals (k.writeToken, v["writeToken"].toString());
            expectEquals (String::toHexString (k.encKey.data(), 32, 0), v["encKeyHex"].toString());
            juce::MemoryBlock nonce;
            nonce.loadFromHexString (v["nonceHex"].toString());
            const auto plain = v["plaintext"].toString();
            expectEquals (live::encrypt (plain, k, static_cast<const juce::uint8*> (nonce.getData())), v["blob"].toString());
            String back;
            expect (live::decrypt (v["blob"].toString(), k, back));
            expectEquals (back, plain);
            NotesFile f;
            expect (parse (back, f).wasOk());
            expect (f.notes[0].updatedAt.has_value() && *f.notes[0].updatedAt == 2, "updatedAt read");
            expect (toJson (f).contains ("\"updatedAt\""), "updatedAt written");
        }

        beginTest ("HMAC-SHA256 matches RFC 4231 test case 2");
        {
            const auto mac = live::hmacSha256 (juce::MemoryBlock ("Jefe", 4), juce::MemoryBlock ("what do ya want for nothing?", 28));
            expectEquals (String::toHexString (mac.getData(), (int) mac.getSize(), 0),
                          String ("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
        }

        beginTest ("wrong key, wrong room or tampering won't unlock");
        {
            live::Keys k, other;
            live::deriveKeys ("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8", k);
            live::deriveKeys ("AQECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8", other);
            const auto blob = live::encrypt ("hello", k);
            expect (blob != live::encrypt ("hello", k), "fresh nonce each time");
            String out;
            expect (live::decrypt (blob, k, out) && out == "hello");
            expect (! live::decrypt (blob, other, out));
            auto movedRoom = k;
            movedRoom.room = other.room;
            expect (! live::decrypt (blob, movedRoom, out));
            auto tampered = blob;
            tampered = tampered.substring (0, 40) + (tampered[40] == 'A' ? "B" : "A") + tampered.substring (41);
            expect (! live::decrypt (tampered, k, out));
            expect (! live::deriveKeys ("short", k));
        }

        beginTest ("finds live links and where they're from");
        {
            const String key ("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8");
            String origin, found;
            expect (live::parseLink ("https://notes.jnsy.studio/#live=" + key, origin, found));
            expectEquals (origin, String ("https://notes.jnsy.studio"));
            expectEquals (found, key);
            expect (live::parseLink ("  see http://localhost:4173/#live=" + key + " thanks", origin, found));
            expectEquals (origin, String ("http://localhost:4173"));
            expect (live::parseLink ("#live=" + key, origin, found));
            expectEquals (origin, String ("https://notes.jnsy.studio"));
            expect (! live::parseLink ("https://notes.jnsy.studio/#notes=abc", origin, found));
            expect (! live::parseLink ("#live=" + key.dropLastCharacters (3), origin, found));
        }

        beginTest ("three-way merge follows the web app's rules");
        {
            const std::vector<Note> base { mk ("a", 1, "a"), mk ("b", 2, "b"), mk ("c", 3, "c"), mk ("d", 4, "d") };
            const std::vector<Note> local { mk ("a", 1, "a edited", false, 5), mk ("c", 3, "c"), mk ("d", 4, "d mine", false, 9), mk ("l", 6, "new here") };
            const std::vector<Note> remote { mk ("a", 1, "a"), mk ("b", 2, "b", true), mk ("d", 4, "d theirs", false, 7), mk ("r", 5, "new there") };
            const auto out = merge3 (base, local, remote);
            juce::StringArray ids;
            for (auto& n : out)
                ids.add (n.id);
            expectEquals (ids.joinIntoString (","), String ("a,b,d,r,l"));
            expectEquals (out[0].text, String ("a edited"));   // changed here only
            expect (out[1].resolved);                           // deleted here, ticked there: the edit wins
            expectEquals (out[2].text, String ("d mine"));     // both edited: later wins
            const auto tie = merge3 ({ mk ("x", 1, "x") }, { mk ("x", 1, "here") }, { mk ("x", 1, "there") });
            expectEquals (tie[0].text, String ("there"));      // no times: the shared copy wins
            expect (merge3 ({ mk ("x", 1, "x") }, {}, {}).empty());
            expect (sameNotes (out, merge3 (out, out, out)));
        }
    }
};

static LiveTests liveTests;

/** Follow a live link from the command line, as the plugin would. See the comment at the top. */
static int followLive (const String& link, const juce::File& out)
{
    String origin, key;
    live::Keys keys;
    if (! live::parseLink (link, origin, key) || ! live::deriveKeys (key, keys))
    {
        std::cerr << "not a live link" << std::endl;
        return 2;
    }
    std::mutex m;
    std::condition_variable cv;
    std::vector<live::Update> updates;
    live::Client client (origin, keys, 0, {}, [&] (live::Update u) {
        const std::lock_guard<std::mutex> g (m);
        updates.push_back (std::move (u));
        cv.notify_all();
    });
    client.pollMs = 300;

    NotesFile local;
    // Waits for a synced round, applying it the way the processor does.
    auto waitSynced = [&]() -> bool {
        std::unique_lock<std::mutex> lk (m);
        for (;;)
        {
            if (! cv.wait_for (lk, std::chrono::seconds (15), [&] { return ! updates.empty(); }))
                return false;
            auto u = std::move (updates.front());
            updates.erase (updates.begin());
            std::cout << "  live: " << (u.status == live::Status::synced ? "synced" : u.message.toStdString()) << std::endl;
            if (u.status == live::Status::ended)
                return false;
            if (u.status != live::Status::synced)
                continue;
            if (u.merged)
            {
                auto merged = *u.merged;
                merged.notes = merge3 (u.usedLocal->notes, local.notes, u.merged->notes);
                local = merged;
            }
            return true;
        }
    };

    client.setLocal (local);
    if (! waitSynced() || local.notes.empty())
    {
        std::cerr << "couldn't join, or the link has no notes" << std::endl;
        return 3;
    }
    std::cout << "  joined: " << local.notes.size() << " notes for " << local.sessionName << std::endl;

    local.notes[0].resolved = true;
    local.notes[0].updatedAt = juce::Time::currentTimeMillis();
    Note added = mk ("plugin-note", 30, "added in the plugin", false, juce::Time::currentTimeMillis());
    local.notes.push_back (added);
    client.setLocal (local);
    if (! waitSynced())
        return 4;
    // One more round, so the next check sees a settled copy.
    client.setLocal (local);
    if (! waitSynced())
        return 4;
    out.replaceWithText (toJson (local));
    std::cout << "  wrote " << out.getFullPathName() << std::endl;
    return 0;
}

int main (int argc, char** argv)
{
    if (argc == 4 && String (argv[1]) == "--live")
        return followLive (String (juce::CharPointer_UTF8 (argv[2])), juce::File (juce::CharPointer_UTF8 (argv[3])));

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
