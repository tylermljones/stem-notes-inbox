#include "NotesModel.h"
#include <algorithm>

namespace stemnotes
{
using juce::String;
using juce::var;

int NotesFile::openCount() const
{
    return (int) std::count_if (notes.begin(), notes.end(), [] (const Note& n) { return ! n.resolved; });
}

String NotesFile::stemName (const String& stemId) const
{
    if (stemId.isEmpty())
        return "mix";
    for (auto& s : stems)
        if (s.id == stemId)
            return s.name;
    return "mix";
}

static void sortNotes (std::vector<Note>& notes)
{
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
}

static double num (const var& v, double fallback)
{
    if (v.isDouble() || v.isInt() || v.isInt64())
    {
        const auto d = (double) v;
        return std::isfinite (d) ? d : fallback;
    }
    return fallback;
}

static String str (const var& v, const String& fallback = {})
{
    return v.isString() ? v.toString() : fallback;
}

juce::Result parse (const String& json, NotesFile& out)
{
    var root;
    if (juce::JSON::parse (json, root).failed())
        return juce::Result::fail ("That file couldn't be read. Is it a .stemnotes file?");

    auto* obj = root.getDynamicObject();
    if (obj == nullptr || root["format"].toString() != "stem-notes")
        return juce::Result::fail ("That isn't a Stem Notes file.");

    const auto version = num (root["version"], 0);
    if (version > formatVersion)
        return juce::Result::fail ("Those notes were made by a newer Stem Notes. Update the plugin.");
    if (version < 1)
        return juce::Result::fail ("That Stem Notes file is damaged.");

    NotesFile f;
    f.exportedAt = (juce::int64) num (root["exportedAt"], 0);
    const auto& session = root["session"];
    f.sessionId = str (session["id"]);
    f.sessionName = str (session["name"], "untitled");
    f.duration = num (session["duration"], 0);

    if (auto* stems = session["stems"].getArray())
        for (auto& s : *stems)
            if (s.isObject())
                f.stems.push_back ({ str (s["id"]), str (s["name"], "stem"), str (s["fileName"]), str (s["kind"], "other"), num (s["duration"], 0) });

    if (auto* notes = root["notes"].getArray())
        for (auto& n : *notes)
        {
            if (! n.isObject() || ! n["id"].isString() || ! (n["start"].isDouble() || n["start"].isInt() || n["start"].isInt64()))
                continue;
            Note note;
            note.id = n["id"].toString();
            note.start = std::max (0.0, num (n["start"], 0));
            const auto end = num (n["end"], -1);
            if (end > note.start)
                note.end = end;
            note.text = str (n["text"]);
            note.resolved = n["resolved"].isBool() && (bool) n["resolved"];
            note.createdAt = (juce::int64) num (n["createdAt"], 0);
            note.stemId = str (n["stemId"]);
            if (n["updatedAt"].isDouble() || n["updatedAt"].isInt() || n["updatedAt"].isInt64())
                note.updatedAt = (juce::int64) num (n["updatedAt"], 0);
            f.notes.push_back (note);
        }

    sortNotes (f.notes);
    out = std::move (f);
    return juce::Result::ok();
}

String toJson (const NotesFile& f)
{
    auto make = [] { return var (new juce::DynamicObject()); };

    var stems = juce::Array<var>();
    for (auto& s : f.stems)
    {
        auto o = make();
        o.getDynamicObject()->setProperty ("id", s.id);
        o.getDynamicObject()->setProperty ("name", s.name);
        o.getDynamicObject()->setProperty ("fileName", s.fileName);
        o.getDynamicObject()->setProperty ("kind", s.kind);
        o.getDynamicObject()->setProperty ("duration", s.duration);
        stems.append (o);
    }
    var notes = juce::Array<var>();
    for (auto& n : f.notes)
    {
        auto o = make();
        auto* d = o.getDynamicObject();
        d->setProperty ("id", n.id);
        d->setProperty ("start", n.start);
        d->setProperty ("end", n.end ? var (*n.end) : var());
        d->setProperty ("text", n.text);
        d->setProperty ("resolved", n.resolved);
        d->setProperty ("createdAt", n.createdAt);
        d->setProperty ("stemId", n.stemId.isEmpty() ? var() : var (n.stemId));
        if (n.updatedAt)
            d->setProperty ("updatedAt", *n.updatedAt);
        notes.append (o);
    }

    auto session = make();
    session.getDynamicObject()->setProperty ("id", f.sessionId);
    session.getDynamicObject()->setProperty ("name", f.sessionName);
    session.getDynamicObject()->setProperty ("duration", f.duration);
    session.getDynamicObject()->setProperty ("stems", stems);

    auto root = make();
    auto* r = root.getDynamicObject();
    r->setProperty ("format", "stem-notes");
    r->setProperty ("version", formatVersion);
    r->setProperty ("exportedAt", juce::Time::currentTimeMillis());
    r->setProperty ("session", session);
    r->setProperty ("notes", notes);
    return juce::JSON::toString (root, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::multiLine));
}

// ---- Share links ----

bool fromBase64Url (const String& text, juce::MemoryBlock& out)
{
    auto b64 = text.replaceCharacter ('-', '+').replaceCharacter ('_', '/');
    while (b64.length() % 4 != 0)
        b64 << "=";
    juce::MemoryOutputStream decoded (out, false);
    return juce::Base64::convertFromBase64 (decoded, b64);
}

String toBase64Url (const void* data, size_t size)
{
    return juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-').replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
}

juce::Result decodeLink (const String& link, NotesFile& out)
{
    auto text = link.trim();
    if (text.contains (linkPrefix))
        text = text.fromFirstOccurrenceOf (linkPrefix, false, false);
    text = text.upToFirstOccurrenceOf ("&", false, false).trim();
    if (text.isEmpty() || ! text.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"))
        return juce::Result::fail ("That isn't a Stem Notes link. Copy it again from notes.jnsy.studio.");

    juce::MemoryBlock compressed;
    if (! fromBase64Url (text, compressed))
        return juce::Result::fail ("That notes link is incomplete. Copy it again, or use the .stemnotes file.");

    juce::MemoryInputStream in (compressed, false);
    juce::GZIPDecompressorInputStream inflate (&in, false, juce::GZIPDecompressorInputStream::deflateFormat);
    juce::MemoryBlock json;
    inflate.readIntoMemoryBlock (json);
    if (json.isEmpty() || ! inflate.isExhausted())
        return juce::Result::fail ("That notes link is incomplete. Copy it again, or use the .stemnotes file.");

    const auto result = parse (String::fromUTF8 ((const char*) json.getData(), (int) json.getSize()), out);
    if (result.failed() && result.getErrorMessage().startsWith ("That file couldn't"))
        return juce::Result::fail ("That notes link is incomplete. Copy it again, or use the .stemnotes file.");
    return result;
}

String encodeLink (const NotesFile& file, const String& base)
{
    // Compact JSON keeps the link short.
    auto json = toJson (file);
    juce::var parsed;
    juce::JSON::parse (json, parsed);
    json = juce::JSON::toString (parsed, true);

    juce::MemoryOutputStream compressed;
    {
        juce::GZIPCompressorOutputStream deflate (compressed, 9, juce::GZIPCompressorOutputStream::windowBitsRaw);
        deflate.write (json.toRawUTF8(), json.getNumBytesAsUTF8());
        deflate.flush();
    }
    return base + "#" + linkPrefix + toBase64Url (compressed.getData(), compressed.getDataSize());
}

// ---- Merging ----

MergeResult merge (NotesFile& into, const NotesFile& incoming)
{
    MergeResult r;
    for (auto& n : incoming.notes)
    {
        auto it = std::find_if (into.notes.begin(), into.notes.end(), [&] (const Note& x) { return x.id == n.id; });
        if (it == into.notes.end())
        {
            into.notes.push_back (n);
            ++r.added;
        }
        else if (it->text != n.text || (n.resolved && ! it->resolved))
        {
            it->text = n.text;
            it->resolved = it->resolved || n.resolved;
            ++r.updated;
        }
    }
    // Stems the incoming file knows about that we don't, so their names show.
    for (auto& s : incoming.stems)
        if (std::none_of (into.stems.begin(), into.stems.end(), [&] (const FileStem& x) { return x.id == s.id; }))
            into.stems.push_back (s);
    into.duration = std::max (into.duration, incoming.duration);
    sortNotes (into.notes);
    return r;
}

// ---- Live link merging ----

bool Note::sameAs (const Note& o) const
{
    return juce::exactlyEqual (start, o.start) && end.has_value() == o.end.has_value() && (! end || juce::exactlyEqual (*end, *o.end)) && text == o.text && resolved == o.resolved && stemId == o.stemId;
}

static const Note* findNote (const std::vector<Note>& notes, const String& id)
{
    for (auto& n : notes)
        if (n.id == id)
            return &n;
    return nullptr;
}

std::vector<Note> merge3 (const std::vector<Note>& base, const std::vector<Note>& local, const std::vector<Note>& remote)
{
    juce::StringArray ids;
    for (auto* list : { &local, &remote, &base })
        for (auto& n : *list)
            ids.addIfNotAlreadyThere (n.id);

    std::vector<Note> out;
    for (auto& id : ids)
    {
        const auto* b = findNote (base, id);
        const auto* l = findNote (local, id);
        const auto* r = findNote (remote, id);
        const bool lChanged = b == nullptr ? l != nullptr : (l == nullptr || ! l->sameAs (*b));
        const bool rChanged = b == nullptr ? r != nullptr : (r == nullptr || ! r->sameAs (*b));
        const Note* pick = nullptr;
        if (! lChanged)       pick = r;
        else if (! rChanged)  pick = l;
        else if (l == nullptr) pick = r;   // deleted here, edited there: keep the edit
        else if (r == nullptr) pick = l;   // edited here, deleted there: keep the edit
        else pick = l->updatedAt.value_or (0) > r->updatedAt.value_or (0) ? l : r;
        if (pick != nullptr)
            out.push_back (*pick);
    }
    sortNotes (out);
    return out;
}

bool sameNotes (const std::vector<Note>& a, const std::vector<Note>& b)
{
    if (a.size() != b.size())
        return false;
    for (auto& n : a)
    {
        const auto* m = findNote (b, n.id);
        if (m == nullptr || ! m->sameAs (n))
            return false;
    }
    return true;
}

// ---- Time ----

String formatStamp (double t)
{
    const auto tenths = (juce::int64) std::floor (std::max (0.0, t) * 10.0 + 1e-6);
    const auto s = tenths / 10;
    const auto h = s / 3600, m = (s % 3600) / 60, sec = s % 60;
    const auto ss = String (sec).paddedLeft ('0', 2);
    const auto mm = h > 0 ? String (h) + ":" + String (m).paddedLeft ('0', 2) : String (m);
    return mm + ":" + ss + "." + String (tenths % 10);
}

int currentNote (const NotesFile& f, double t, bool skipDone)
{
    // The latest-starting note that covers t wins, so a point note inside a long range shows.
    int best = -1;
    for (int i = 0; i < (int) f.notes.size(); ++i)
    {
        const auto& n = f.notes[(size_t) i];
        if (skipDone && n.resolved)
            continue;
        const auto end = n.end ? *n.end : n.start + pointNoteHoldSeconds;
        if (t >= n.start && t < end)
            best = i;
    }
    return best;
}

int nextNote (const NotesFile& f, double t, bool skipDone)
{
    for (int i = 0; i < (int) f.notes.size(); ++i)
    {
        const auto& n = f.notes[(size_t) i];
        if ((! skipDone || ! n.resolved) && n.start > t)
            return i;
    }
    return -1;
}

} // namespace stemnotes
