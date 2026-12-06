# stem-notes-inbox

VST3 plugin (JUCE 9, C++20, CMake) that shows Stem Notes (notes.jnsy.studio, repo `tylermljones/notes.jnsy.studio`) against the DAW playhead. Audio passes through untouched.

- The `.stemnotes` / share-link format is owned by `src/lib/exchange.ts` in the web repo. Keep `src/NotesModel.*` in step with it, and regenerate `tests/fixtures` with the web code when the format changes. Never break version 1 files.
- Plugins can read but not move the DAW playhead. Don't promise seeking.
- Network: only for live links, only to the site the pasted link came from (notes.jnsy.studio), and only encrypted notes. `src/LiveLink.*` mirrors `src/lib/live.ts` and `liveSync.ts` in the web repo; `tests/fixtures/live-vectors.json` is written by the web repo's `tests/make-live-vectors.ts` and must match byte for byte. Syncing runs on a background thread, never the audio thread; results reach the processor through an AsyncUpdater. Monocypher in `third_party/` is vendored unmodified.
- Releases: Tyler runs the Build workflow by hand (Actions, Build, Run workflow) with `release` set, e.g. `v0.3.0`. Pushing a `v*` tag also works from his machine, but tag pushes are blocked from Claude's cloud sessions, and Claude doesn't trigger releases; CI attaches `Stem-Notes-Inbox-Windows.zip`, which notes.jnsy.studio links to via `releases/latest/download/`. Keep that file name.
- Local build: configure with `-DFETCHCONTENT_SOURCE_DIR_JUCE=<local JUCE 9.0.6>` to skip the download. Linux needs the libraries listed in `.github/workflows/build.yml`; run `HostCheck` under `xvfb-run`.
- Checks: `NotesTests` and `HostCheck` pass; `NotesTests --live <link> <out.json>` follows a real live link (run the web app with `LIVE_STORE=memory npx next start`); CI green on Windows and Linux. Claude can't open a DAW: in-DAW behaviour is Tyler's check.

## Tyler
Product and design person, less familiar with code, on Windows. Plain, concise NZ English, no em-dashes, explain technical terms briefly. Keep a dated entry in `learning-journal.md` after meaningful work.
