# Stem Notes Inbox

A VST3 plugin that brings [Stem Notes](https://notes.jnsy.studio) into your DAW. Load the notes someone left on your mix, and as you play, the plugin shows the note you're at in big text, what's coming next, and a list you can tick off. Then send your ticks back.

Audio passes straight through untouched. Notes arrive as a link you paste or a `.stemnotes` file, or stay in step by themselves through a live link. Live links are the only thing that uses the internet, and the notes are encrypted before they leave, so the server in the middle can't read them.

## Install (Windows)

1. Download [Stem-Notes-Inbox-Windows.zip](https://github.com/tylermljones/stem-notes-inbox/releases/latest/download/Stem-Notes-Inbox-Windows.zip) (the latest [release](../../releases/latest)).
2. Unzip it. Inside is a folder called `Stem Notes Inbox.vst3`.
3. Copy that whole folder to `C:\Program Files\Common Files\VST3` (Windows asks for permission).
4. Rescan plugins in your DAW. It's an effect called **Stem Notes Inbox**, by jnsy studio.

## Use it

1. Put it on your master bus (any track works; it doesn't change the sound).
2. In Stem Notes, open **Share & export** and **Copy link**, then press **Paste link** in the plugin. Or **Open file...**, or drag a `.stemnotes` file onto the plugin.
3. If the song doesn't start at the very beginning of your project, move the DAW playhead to where it starts and press **Song starts here**.
4. Press play. The note you're at shows in big text, with the next one counting down. Click a note in the list to tick it done.
5. To reply, **Copy reply link** or **Save reply...** and send it back. Opening it in Stem Notes ticks the same notes there.

### Live links

In Stem Notes, **Share & export** then **Start live link**, and press **Paste link** in the plugin with that link copied. From then on notes added, edited, ticked or deleted on either side show up on the other within a few seconds, and the status line at the bottom says when it last synced. The link is saved in your DAW project, so it reconnects when you open it. **Leave live** stops following it here; the notes stay.

Loading newer notes for the same session merges them in: new notes are added, text is updated, and a note you've ticked stays ticked. Notes for a different session replace what's loaded. Everything is saved inside your DAW project.

## What it can't do

- **Move your DAW's playhead.** Plugins can read where the playhead is but there's no standard way for them to move it. To jump to notes, use the MIDI marker file from Stem Notes (Share & export, Markers for your DAW) as well.
- **Follow tempo changes for the song start.** The start is a fixed time in seconds, which is what the notes use too, so tempo changes don't matter for the notes themselves.

## Build it yourself

Needs CMake 3.22+ and a C++20 compiler (Visual Studio 2022 or newer on Windows). JUCE is downloaded at configure time.

```bash
cmake -S . -B build
cmake --build build --config Release --target StemNotesInbox_VST3 NotesTests HostCheck
```

- `NotesTests` checks the notes model against a link and a file made by the Stem Notes web app (`tests/fixtures`), and the live link lock against test values the web app wrote (`live-vectors.json`). `NotesTests --live <link> <out.json>` follows a real live link, ticks a note and adds one.
- `HostCheck "<path>/Stem Notes Inbox.vst3" [window.png]` loads the plugin the way a DAW does: audio passes through untouched, it reads the playhead, its state survives save and restore, its window opens. With a PNG path it also draws the window.

GitHub Actions runs all of this on Windows and Linux for every push. Running the Build workflow by hand with a version (like `v0.2.0`) also publishes a release with the Windows plugin attached.

## How it fits together

```
src/NotesModel.*       The notes: read and write .stemnotes and share links, merge, which note is now / next
src/PluginProcessor.*  The plugin: passes audio through, reads the playhead, saves notes in the DAW project
src/PluginEditor.*     The window: header, song start, strip, now card, notes list, live status
src/LiveLink.*         Live links: key derivation, the lock, the background sync thread
third_party/monocypher The encryption library (Monocypher 4.0.2, public domain or BSD), unmodified
tests/NotesTests.cpp   Unit tests for the model
tests/HostCheck.cpp    A tiny stand-in host
```

The file and link format is defined by `src/lib/exchange.ts` in notes.jnsy.studio (format `stem-notes`, version 1). Links are the JSON, raw-deflate compressed, base64url, after `#notes=`.

A live link (`#live=<key>`) carries a 32-byte secret. HKDF-SHA256 turns it into a room id, a write token and an encryption key, exactly as `src/lib/live.ts` in the web app does; notes are locked with XChaCha20-Poly1305 (Monocypher) with the room id bound in. The plugin checks for changes every 5 seconds on a background thread, never the audio thread, merges three ways (what it had, what the server has, and the last copy both agreed on), and sends its changes with the version they were based on, so nobody overwrites anyone.

## Licence

AGPL-3.0-or-later. Built with [JUCE](https://juce.com), used under its AGPLv3 option. If the plugin is shared with other people, its source has to be available to them too (or JUCE needs a commercial licence).
