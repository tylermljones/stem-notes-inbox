# stem-notes-inbox

VST3 plugin (JUCE 9, C++20, CMake) that shows Stem Notes (notes.jnsy.studio, repo `tylermljones/notes.jnsy.studio`) against the DAW playhead. Audio passes through untouched.

- The `.stemnotes` / share-link format is owned by `src/lib/exchange.ts` in the web repo. Keep `src/NotesModel.*` in step with it, and regenerate `tests/fixtures` with the web code when the format changes. Never break version 1 files.
- Plugins can read but not move the DAW playhead. Don't promise seeking.
- No network calls, ever.
- Local build: configure with `-DFETCHCONTENT_SOURCE_DIR_JUCE=<local JUCE 9.0.6>` to skip the download. Linux needs the libraries listed in `.github/workflows/build.yml`; run `HostCheck` under `xvfb-run`.
- Checks: `NotesTests` and `HostCheck` pass; CI green on Windows and Linux. Claude can't open a DAW: in-DAW behaviour is Tyler's check.

## Tyler
Product and design person, less familiar with code, on Windows. Plain, concise NZ English, no em-dashes, explain technical terms briefly. Keep a dated entry in `learning-journal.md` after meaningful work.
