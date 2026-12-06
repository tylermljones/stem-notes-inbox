#pragma once

// Live links, the plugin side. Mirrors src/lib/live.ts and src/lib/liveSync.ts in notes.jnsy.studio:
// the same key derivation (HKDF-SHA256), the same lock (XChaCha20-Poly1305 via Monocypher) and the
// same server API. tests/fixtures/live-vectors.json (written by the web app) proves they agree.

#include "NotesModel.h"
#include <array>
#include <atomic>
#include <functional>

namespace stemnotes::live
{

struct Keys
{
    juce::String key;          // the secret from the link, base64url
    juce::String room;         // where the server files the notes
    juce::String writeToken;   // proves we may change them
    std::array<juce::uint8, 32> encKey {};
};

/** Find a live link in pasted text. `origin` is the site it came from, e.g. https://notes.jnsy.studio. */
bool parseLink (const juce::String& text, juce::String& origin, juce::String& key);

/** Derive the room, write token and lock from a key. False if the key isn't 32 bytes of base64url. */
bool deriveKeys (const juce::String& key, Keys& out);

/** HMAC-SHA256 and HKDF-SHA256 (RFC 5869), on JUCE's SHA-256. */
juce::MemoryBlock hmacSha256 (const juce::MemoryBlock& key, const juce::MemoryBlock& message);
juce::MemoryBlock hkdfSha256 (const juce::MemoryBlock& ikm, const juce::String& salt, const juce::String& info, size_t length);

/** Lock text into a blob (base64url of nonce, ciphertext, tag). A null nonce means a fresh random one. */
juce::String encrypt (const juce::String& plainText, const Keys&, const juce::uint8* nonce24 = nullptr);
/** Unlock a blob. False if it's damaged or was locked with another key or room. */
bool decrypt (const juce::String& blob, const Keys&, juce::String& plainText);

enum class Status { connecting, synced, offline, ended };

/** What one round of syncing produced, handed to the message thread. */
struct Update
{
    Status status = Status::connecting;
    juce::String message;
    /** The local notes the round started from, and the merged copy. Empty `merged` = no change. */
    std::optional<NotesFile> usedLocal, merged;
    int version = 0;
    std::optional<NotesFile> base;
};

/**
 * Keeps notes in step with a live link on a background thread (never the audio thread): every few
 * seconds, and soon after a local change, it fetches the shared copy, merges, and sends changes back.
 * It talks to the rest of the plugin only through setLocal() and the onUpdate callback.
 */
class Client : private juce::Thread
{
public:
    /** onUpdate is called on this client's thread; post it to the message thread yourself. */
    Client (juce::String origin, Keys, int version, std::optional<NotesFile> base, std::function<void (Update)> onUpdate);
    ~Client() override;

    /** The notes as they are now on this side. Message thread. Wakes the client to send them. */
    void setLocal (const NotesFile&);

    /** Default every 5 s; tests go faster. */
    std::atomic<int> pollMs { 5000 };

private:
    void run() override;
    void syncOnce();

    /** One HTTP request. Returns the status code, 0 if the server couldn't be reached. */
    int request (const juce::String& method, const juce::String& pathAndQuery, const juce::String& body, juce::String& response);

    const juce::String origin;
    const Keys keys;
    int version;
    std::optional<NotesFile> base;
    std::function<void (Update)> onUpdate;

    juce::CriticalSection lock;
    std::optional<NotesFile> local;
    bool localChanged = false;
};

} // namespace stemnotes::live
