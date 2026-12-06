# Learning journal

## 2026-12-06 · First version of the plugin

**What we built.** Stem Notes Inbox, a VST3 plugin. Paste a notes link (or open a `.stemnotes` file) and, as your DAW plays, it shows the note you're at in big text, the next one counting down, a strip of the whole song with every note marked, and a list to tick off. It saves everything inside the DAW project and can send your ticks back as a link or file.

**How a plugin knows where you are.** The DAW hands every plugin a small "playhead" report many times a second along with the audio: the time, and whether it's playing. Ours doesn't touch the audio at all; it just reads that report. The window checks it 30 times a second and redraws.

**Why it can't jump the DAW.** The plugin standard lets plugins read the playhead but gives them no button to move it. So the plugin is for working through notes as you listen, and the MIDI marker file from Stem Notes is for jumping. Together they cover both.

**How we tested without a DAW.** Two ways. Unit tests check the plugin reads a link and a file made by the web app's own code, and that the web app reads the plugin's reply link (ticks included). And a tiny stand-in "host" program loads the built plugin like a DAW would: it checks the audio comes out bit-for-bit the same, that saved settings come back, and that the window opens, then draws the window to a picture.

**What went wrong, and how we fixed it.**

- *The stand-in host said saving was broken.* It wasn't. VST3 hosts wrap a plugin's saved data in their own envelope, and my checker was reading the envelope as if it were the letter. Unwrapping it the way a host does showed the plugin was right all along.
- *A safety check stopped me running pluginval here,* a popular outside tool for testing plugins, because it was a program downloaded from the internet that I hadn't vetted. Fair enough. I deleted it and wrote the small checker instead. pluginval could run in the cloud build later if you want it.
- *A "Â·" showed up instead of "·".* The dot was read with the wrong text encoding. Fixed by saying explicitly that it's UTF-8 (the encoding that covers every language).

**New concepts.**

- *VST3:* the plugin standard most DAWs on Windows load. A plugin is a folder ending in `.vst3`.
- *JUCE:* the toolkit most audio plugins are built with. It's free for open-source projects under the AGPL, the same licence as stillness.
- *CI (continuous integration):* GitHub builds and tests the code on fresh Windows and Linux machines after every change, and keeps the finished plugin to download. It's how you get a Windows plugin without installing Visual Studio.

**Screenshot moment.** Load notes in your DAW, press play, and take one (Win + Shift + S) when a note lights up as NOW.
