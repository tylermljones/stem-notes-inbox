#pragma once

// The notes, and everything about reading and writing them, with no audio or UI.
// Mirrors src/lib/exchange.ts in notes.jnsy.studio: the same .stemnotes JSON (format "stem-notes",
// version 1) and the same share links (raw-deflate JSON, base64url, after "#notes=").

#include <juce_core/juce_core.h>
#include <optional>
#include <vector>

namespace stemnotes
{

struct Note
{
    juce::String id;
    double start = 0.0;            // seconds into the song
    std::optional<double> end;     // set for a range note
    juce::String text;
    bool resolved = false;
    juce::int64 createdAt = 0;
    juce::String stemId;           // empty means the whole mix
};

struct FileStem
{
    juce::String id, name, fileName, kind;
    double duration = 0.0;
};

struct NotesFile
{
    juce::String sessionId;
    juce::String sessionName;
    double duration = 0.0;
    std::vector<FileStem> stems;
    std::vector<Note> notes;       // kept in time order, so index + 1 is the note's number
    juce::int64 exportedAt = 0;

    bool isEmpty() const { return sessionId.isEmpty() && notes.empty(); }
    int openCount() const;
    juce::String stemName (const juce::String& stemId) const;  // "mix" for none or unknown
};

inline constexpr int formatVersion = 1;
inline constexpr const char* linkPrefix = "notes=";
inline constexpr const char* webAppUrl = "https://notes.jnsy.studio/";

/** Read a .stemnotes file's text. On failure, the Result says why in words fit to show. */
juce::Result parse (const juce::String& json, NotesFile& out);

/** Write a .stemnotes file. */
juce::String toJson (const NotesFile& file);

/** Read a share link: a whole URL, just its "#notes=..." part, or just what follows "notes=". */
juce::Result decodeLink (const juce::String& link, NotesFile& out);

/** A share link the web app can open. */
juce::String encodeLink (const NotesFile& file, const juce::String& base = webAppUrl);

struct MergeResult { int added = 0; int updated = 0; };

/**
 * Bring newer notes for the same session into what's loaded. New notes are added and text is
 * updated. A note ticked done on either side stays done, so reloading the client's file never
 * unticks your work. Nothing is deleted.
 */
MergeResult merge (NotesFile& into, const NotesFile& incoming);

/** m:ss.t, or h:mm:ss.t past an hour. Same as the web app. */
juce::String formatStamp (double seconds);

/** How long a point note counts as "now" after its time. */
inline constexpr double pointNoteHoldSeconds = 4.0;

/** The note under the song position (range contains it, or a point note just passed), or -1. */
int currentNote (const NotesFile& file, double songTime, bool skipDone);

/** The next note that starts after the song position, or -1. */
int nextNote (const NotesFile& file, double songTime, bool skipDone);

} // namespace stemnotes
