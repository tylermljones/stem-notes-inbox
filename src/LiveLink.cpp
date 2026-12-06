#include "LiveLink.h"
#include <juce_cryptography/juce_cryptography.h>

extern "C"
{
#include "../third_party/monocypher/monocypher.h"
}

namespace stemnotes::live
{
using juce::MemoryBlock;
using juce::String;

static constexpr size_t nonceBytes = 24, macBytes = 16;
static constexpr const char* salt = "stem-notes-live-v1";

static MemoryBlock utf8 (const String& s) { return { s.toRawUTF8(), s.getNumBytesAsUTF8() }; }

bool parseLink (const String& text, String& origin, String& key)
{
    const auto at = text.indexOf ("live=");
    if (at < 0)
        return false;
    const auto candidate = text.substring (at + 5).initialSectionContainingOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_");
    if (candidate.length() != 43)
        return false;
    // The site the link came from, so a test server works too. Bare "#live=..." means the real site.
    const auto before = text.substring (0, at);
    const auto scheme = before.lastIndexOf ("://");
    origin = {};
    if (scheme > 0)
    {
        const auto start = before.substring (0, scheme).lastIndexOfAnyOf (" \t\r\n") + 1;
        const auto host = before.substring (scheme + 3).upToFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf ("#", false, false);
        origin = before.substring (start, scheme) + "://" + host;
    }
    if (origin.isEmpty())
        origin = String (webAppUrl).trimCharactersAtEnd ("/");
    key = candidate;
    return true;
}

MemoryBlock hmacSha256 (const MemoryBlock& keyIn, const MemoryBlock& message)
{
    constexpr size_t block = 64;
    MemoryBlock key = keyIn;
    if (key.getSize() > block)
        key = juce::SHA256 (keyIn).getRawData();
    key.ensureSize (block, true);
    MemoryBlock inner (block), outer (block);
    for (size_t i = 0; i < block; ++i)
    {
        inner[i] = (char) ((juce::uint8) key[i] ^ 0x36);
        outer[i] = (char) ((juce::uint8) key[i] ^ 0x5c);
    }
    inner.append (message.getData(), message.getSize());
    outer.append (juce::SHA256 (inner).getRawData().getData(), 32);
    return juce::SHA256 (outer).getRawData();
}

MemoryBlock hkdfSha256 (const MemoryBlock& ikm, const String& saltText, const String& info, size_t length)
{
    const auto prk = hmacSha256 (utf8 (saltText), ikm);
    MemoryBlock out, previous;
    for (juce::uint8 counter = 1; out.getSize() < length; ++counter)
    {
        MemoryBlock m (previous);
        m.append (info.toRawUTF8(), info.getNumBytesAsUTF8());
        m.append (&counter, 1);
        previous = hmacSha256 (prk, m);
        out.append (previous.getData(), previous.getSize());
    }
    out.setSize (length);
    return out;
}

bool deriveKeys (const String& key, Keys& out)
{
    MemoryBlock raw;
    if (key.length() != 43 || ! fromBase64Url (key, raw) || raw.getSize() != 32)
        return false;
    out.key = key;
    const auto room = hkdfSha256 (raw, salt, "room", 16);
    const auto write = hkdfSha256 (raw, salt, "write", 32);
    const auto enc = hkdfSha256 (raw, salt, "encrypt", 32);
    out.room = toBase64Url (room.getData(), room.getSize());
    out.writeToken = toBase64Url (write.getData(), write.getSize());
    std::memcpy (out.encKey.data(), enc.getData(), 32);
    return true;
}

String encrypt (const String& plainText, const Keys& k, const juce::uint8* nonceIn)
{
    std::array<juce::uint8, nonceBytes> nonce {};
    if (nonceIn != nullptr)
        std::memcpy (nonce.data(), nonceIn, nonceBytes);
    else
        // juce::Random isn't meant for secrets; the OS generator is.
        for (auto& b : nonce)
            b = (juce::uint8) juce::Random::getSystemRandom().nextInt (256);

    const auto plain = utf8 (plainText);
    const auto ad = utf8 (k.room);
    MemoryBlock out (nonceBytes + plain.getSize() + macBytes);
    auto* bytes = static_cast<juce::uint8*> (out.getData());
    std::memcpy (bytes, nonce.data(), nonceBytes);
    crypto_aead_lock (bytes + nonceBytes, bytes + nonceBytes + plain.getSize(), k.encKey.data(), nonce.data(),
                      static_cast<const juce::uint8*> (ad.getData()), ad.getSize(),
                      static_cast<const juce::uint8*> (plain.getData()), plain.getSize());
    return toBase64Url (out.getData(), out.getSize());
}

bool decrypt (const String& blob, const Keys& k, String& plainText)
{
    MemoryBlock bytes;
    if (! fromBase64Url (blob, bytes) || bytes.getSize() < nonceBytes + macBytes)
        return false;
    const auto* b = static_cast<const juce::uint8*> (bytes.getData());
    const auto textSize = bytes.getSize() - nonceBytes - macBytes;
    const auto ad = utf8 (k.room);
    MemoryBlock plain (textSize + 1);
    if (crypto_aead_unlock (static_cast<juce::uint8*> (plain.getData()), b + nonceBytes + textSize, k.encKey.data(), b,
                            static_cast<const juce::uint8*> (ad.getData()), ad.getSize(), b + nonceBytes, textSize) != 0)
        return false;
    plainText = String::fromUTF8 (static_cast<const char*> (plain.getData()), (int) textSize);
    return true;
}

// ---- The client ----

Client::Client (String o, Keys k, int v, std::optional<NotesFile> b, std::function<void (Update)> cb)
    : juce::Thread ("Stem Notes live link"), origin (std::move (o)), keys (std::move (k)), version (v), base (std::move (b)), onUpdate (std::move (cb))
{
}

Client::~Client()
{
    signalThreadShouldExit();
    notify();
    // Requests time out after a few seconds, so this doesn't hang the host for long.
    stopThread (12000);
}

void Client::setLocal (const NotesFile& f)
{
    {
        const juce::ScopedLock sl (lock);
        local = f;
        localChanged = true;
    }
    if (! isThreadRunning())
        startThread();
    notify();
}

void Client::run()
{
    while (! threadShouldExit())
    {
        {
            const juce::ScopedLock sl (lock);
            localChanged = false;
        }
        syncOnce();
        if (threadShouldExit())
            return;
        bool changedMeanwhile;
        {
            const juce::ScopedLock sl (lock);
            changedMeanwhile = localChanged;
        }
        if (! changedMeanwhile)
            wait (pollMs.load());
        else
            wait (300); // let a burst of edits settle
    }
}

int Client::request (const String& method, const String& pathAndQuery, const String& body, String& response)
{
    juce::URL url (origin + pathAndQuery);
    if (body.isNotEmpty())
        url = url.withPOSTData (body);
    int status = 0;
    juce::StringPairArray headers;
    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                       .withHttpRequestCmd (method)
                       .withConnectionTimeoutMs (8000)
                       .withStatusCode (&status)
                       .withResponseHeaders (&headers)
                       .withExtraHeaders ("Cache-Control: no-store\r\n"
                                          + (method == "GET" ? String() : "Authorization: Bearer " + keys.writeToken + "\r\n")
                                          + (body.isNotEmpty() ? "Content-Type: application/json\r\n" : ""));
    auto stream = url.createInputStream (options);
    if (stream == nullptr)
        return 0;
    response = stream->readEntireStreamAsString();
    return status;
}

void Client::syncOnce()
{
    std::optional<NotesFile> mine;
    {
        const juce::ScopedLock sl (lock);
        mine = local;
    }
    if (! mine)
        return;

    Update u;
    for (int attempt = 0; attempt < 4 && ! threadShouldExit(); ++attempt)
    {
        // 1. What's the shared copy now?
        String response;
        const auto path = "/api/live/" + keys.room;
        const auto status = request ("GET", version > 0 ? path + "?v=" + String (version) : path, {}, response);
        std::optional<NotesFile> remote = base;
        if (status == 0)
        {
            onUpdate ({ Status::offline, "Can't reach the server, retrying", {}, {}, version, base });
            return;
        }
        if (status == 200)
        {
            const auto json = juce::JSON::parse (response);
            const auto blob = json["blob"].toString();
            // The plugin only joins links: an empty room means it was stopped or expired.
            if (blob.isEmpty())
            {
                onUpdate ({ Status::ended, "This live link has ended. Your notes are still here.", {}, {}, 0, {} });
                signalThreadShouldExit();
                return;
            }
            String plain;
            NotesFile parsed;
            if (! decrypt (blob, keys, plain) || parse (plain, parsed).failed())
            {
                onUpdate ({ Status::offline, "These notes couldn't be unlocked. Check the link is complete.", {}, {}, version, base });
                return;
            }
            remote = std::move (parsed);
            version = (int) json["version"];
        }
        else if (status != 304)
        {
            const auto error = juce::JSON::parse (response)["error"].toString();
            onUpdate ({ Status::offline, error.isNotEmpty() ? error : "Server error " + String (status) + ", retrying", {}, {}, version, base });
            return;
        }

        // 2. Merge. Joining with notes for a different session: those aren't shared, the room's notes replace them.
        auto ours = *mine;
        if (! base && remote && ours.sessionId != remote->sessionId)
            ours = {};
        // The shared copy keeps its session and stems; we add any stems only we know.
        NotesFile merged = remote ? *remote : ours;
        for (auto& s : ours.stems)
            if (std::none_of (merged.stems.begin(), merged.stems.end(), [&] (const FileStem& x) { return x.id == s.id; }))
                merged.stems.push_back (s);
        merged.notes = merge3 (base ? base->notes : std::vector<Note> {}, ours.notes, remote ? remote->notes : std::vector<Note> {});

        const bool localDiffers = ! sameNotes (merged.notes, mine->notes) || merged.stems.size() != mine->stems.size()
                                  || merged.sessionId != mine->sessionId;
        const bool remoteDiffers = ! remote || ! sameNotes (merged.notes, remote->notes) || merged.stems.size() != remote->stems.size();

        // 3. Send ours if the shared copy is missing anything.
        if (remoteDiffers)
        {
            auto body = juce::var (new juce::DynamicObject());
            body.getDynamicObject()->setProperty ("blob", encrypt (juce::JSON::toString (juce::JSON::parse (toJson (merged)), true), keys));
            body.getDynamicObject()->setProperty ("baseVersion", version);
            String reply;
            const auto put = request ("PUT", path, juce::JSON::toString (body, true), reply);
            if (put == 409)
                continue; // someone else got in first: fetch theirs and merge again
            if (put == 410)
            {
                onUpdate ({ Status::ended, "This live link has ended. Your notes are still here.", {}, {}, 0, {} });
                signalThreadShouldExit();
                return;
            }
            if (put != 200)
            {
                onUpdate ({ Status::offline, put == 0 ? "Can't reach the server, retrying" : "Couldn't send changes (" + String (put) + "), retrying", {}, {}, version, base });
                return;
            }
            version = (int) juce::JSON::parse (reply)["version"];
        }
        base = merged;
        u.status = Status::synced;
        u.version = version;
        u.base = base;
        if (localDiffers)
        {
            u.usedLocal = mine;
            u.merged = merged;
        }
        onUpdate (std::move (u));
        return;
    }
    onUpdate ({ Status::offline, "Busy, retrying", {}, {}, version, base });
}

} // namespace stemnotes::live
