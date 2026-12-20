#include "NoiseLibrary.h"

#include <algorithm>
#include <map>

namespace noise
{

juce::File appSupportDir()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile ("Library/Application Support/com.nails808.noise/noise");
   #elif JUCE_WINDOWS
    auto appData = juce::SystemStats::getEnvironmentVariable ("APPDATA", {});
    if (appData.isEmpty())
        appData = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                      .getChildFile ("AppData/Roaming").getFullPathName();
    return juce::File (appData).getChildFile ("com.nails808/noise/noise");
   #else
    // Linux is a dev/CI compile target only; noise desktop ships Win/Mac.
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile (".local/share/com.nails808.noise/noise");
   #endif
}

juce::File libraryFile() { return appSupportDir().getChildFile ("library.json"); }
juce::File licenceFile() { return appSupportDir().getChildFile ("licence.json"); }

//==============================================================================
const Pack* LibraryData::packById (const juce::String& id) const
{
    if (id.isEmpty())
        return nullptr;
    for (auto& p : packs)
        if (p.id == id)
            return &p;
    return nullptr;
}

juce::String LibraryData::packName (const Sample& s) const
{
    if (auto* p = packById (s.packId))
        return p->name;
    return {};
}

//==============================================================================
Library::Library() : juce::Thread ("noise library loader")
{
    reloadIfChanged (true);
}

Library::~Library()
{
    stopThread (2000);
}

std::shared_ptr<const LibraryData> Library::data() const
{
    const juce::ScopedLock sl (lock);
    return current;
}

void Library::reloadIfChanged (bool force)
{
    auto file = libraryFile();
    if (! file.existsAsFile())
        return;

    auto mtime = file.getLastModificationTime();
    {
        const juce::ScopedLock sl (lock);
        if (! force && haveMtime && mtime == lastMtime)
            return;
        lastMtime = mtime;
        haveMtime = true;
    }

    reloadQueued = true;
    if (! isThreadRunning())
        startThread();
    else
        notify();
}

void Library::run()
{
    while (! threadShouldExit())
    {
        if (reloadQueued.exchange (false))
        {
            LibraryData parsed;
            if (parseFile (parsed))
            {
                {
                    const juce::ScopedLock sl (lock);
                    current = std::make_shared<const LibraryData> (
                        std::move (parsed));
                }
                loaded = true;
                // Listeners (the editor) expect the message thread.
                juce::MessageManager::callAsync (
                    [this] { sendChangeMessage(); });
            }
            // Parse failure: keep the last good copy, say nothing.
        }
        wait (500);
    }
}

bool Library::parseFile (LibraryData& out) const
{
    auto text = libraryFile().loadFileAsString();
    if (text.isEmpty())
        return false;

    auto root = juce::JSON::parse (text);
    auto* obj = root.getDynamicObject();
    if (obj == nullptr)
        return false;

    auto* samples = obj->getProperty ("samples").getArray();
    if (samples == nullptr)
        return false;

    LibraryData lib;
    lib.samples.reserve ((size_t) samples->size());

    for (auto& entry : *samples)
    {
        auto* s = entry.getDynamicObject();
        if (s == nullptr)
            continue;

        Sample sample;
        sample.id = s->getProperty ("id").toString();
        sample.path = s->getProperty ("path").toString();
        sample.name = s->getProperty ("name").toString();
        if (sample.id.isEmpty() || sample.path.isEmpty())
            continue;
        if (sample.name.isEmpty())
            sample.name = juce::File (sample.path).getFileName();

        sample.type = s->getProperty ("type").toString();
        if (sample.type.isEmpty())
            sample.type = "unknown";
        sample.musicalKey = s->getProperty ("musicalKey").toString();
        sample.packId = s->getProperty ("packId").toString();

        auto bpm = s->getProperty ("bpm");
        sample.bpm = (bpm.isDouble() || bpm.isInt())
                         ? (double) bpm : -1.0;
        sample.durationSec = (double) s->getProperty ("durationSec");
        auto loud = s->getProperty ("loudnessDb");
        sample.loudnessDb = (loud.isDouble() || loud.isInt())
                                ? (double) loud : -14.0;
        sample.rating = (int) s->getProperty ("rating");
        sample.favourite = (bool) s->getProperty ("favourite");
        sample.missing = (bool) s->getProperty ("missing")
                         || ! juce::File (sample.path).existsAsFile();
        sample.addedAt = juce::Time::fromISO8601 (
            s->getProperty ("addedAt").toString());

        if (auto* tags = s->getProperty ("tags").getArray())
            for (auto& t : *tags)
                sample.tags.add (t.toString());

        if (auto* peaks = s->getProperty ("peaks").getArray())
        {
            sample.peaks.reserve ((size_t) peaks->size());
            for (auto& p : *peaks)
                sample.peaks.push_back (
                    juce::jlimit (0.0f, 1.0f, (float) (double) p));
        }

        lib.samples.push_back (std::move (sample));
    }

    if (auto* packs = obj->getProperty ("packs").getArray())
        for (auto& entry : *packs)
            if (auto* p = entry.getDynamicObject())
                lib.packs.push_back ({ p->getProperty ("id").toString(),
                                       p->getProperty ("name").toString() });

    if (auto* collections = obj->getProperty ("collections").getArray())
        for (auto& entry : *collections)
            if (auto* c = entry.getDynamicObject())
            {
                Collection col;
                col.id = c->getProperty ("id").toString();
                col.name = c->getProperty ("name").toString();
                if (auto* ids = c->getProperty ("sampleIds").getArray())
                    for (auto& id : *ids)
                        col.sampleIds.add (id.toString());
                col.smartRules = c->getProperty ("smartRules");
                lib.collections.push_back (std::move (col));
            }

    out = std::move (lib);
    return true;
}

//==============================================================================
// Curated synonym expansion, ported from noise-app/lib/store.dart
// (semanticMap). Honest scope: keyword mapping, not an ML embedding.
namespace
{
const std::map<juce::String, juce::StringArray>& semanticMap()
{
    static const std::map<juce::String, juce::StringArray> map = {
        { "dark",        { "bass", "pad", "texture", "ambience" } },
        { "bright",      { "hihat", "lead", "arp" } },
        { "punchy",      { "kick", "snare", "clap" } },
        { "deep",        { "bass", "pad", "ambience" } },
        { "driving",     { "loop", "groove", "bass" } },
        { "percussive",  { "percussion", "kick", "snare", "hihat", "tom" } },
        { "melodic",     { "synth", "lead", "pad", "chords", "arp", "piano" } },
        { "atmospheric", { "ambience", "pad", "texture" } },
        { "aggressive",  { "bass", "stab", "glitch", "fx" } },
        { "soft",        { "pad", "piano", "ambience" } },
        { "vocal",       { "vocal" } },
        { "drums",       { "kick", "snare", "hihat", "percussion", "drums", "top-loop" } },
        { "tops",        { "top-loop", "hihat", "percussion" } },
    };
    return map;
}

bool smartMatches (const Collection& col, const Sample& s)
{
    auto* r = col.smartRules.getDynamicObject();
    if (r == nullptr)
        return false;

    auto tag = r->getProperty ("tag");
    if (! tag.isVoid() && ! tag.isUndefined()
        && ! s.tags.contains (tag.toString()))
        return false;

    auto type = r->getProperty ("type");
    if (! type.isVoid() && ! type.isUndefined()
        && s.type != type.toString())
        return false;

    if ((bool) r->getProperty ("favourite") && ! s.favourite)
        return false;

    auto minBpm = r->getProperty ("minBpm");
    if ((minBpm.isDouble() || minBpm.isInt())
        && (s.bpm < 0 || s.bpm < (double) minBpm))
        return false;

    auto maxBpm = r->getProperty ("maxBpm");
    if ((maxBpm.isDouble() || maxBpm.isInt())
        && (s.bpm < 0 || s.bpm > (double) maxBpm))
        return false;

    return true;
}
} // namespace

bool Library::matchesSearch (const LibraryData& lib, const Sample& s,
                             const juce::String& query)
{
    if (query.trim().isEmpty())
        return true;

    juce::StringArray parts { s.name, s.type, s.musicalKey,
                              s.bpm > 0 ? juce::String (juce::roundToInt (s.bpm))
                                        : juce::String(),
                              lib.packName (s) };
    parts.addArray (s.tags);
    auto haystack = parts.joinIntoString (" ").toLowerCase();

    for (auto term : juce::StringArray::fromTokens (
             query.toLowerCase(), " \t", {}))
    {
        if (term.isEmpty() || haystack.contains (term))
            continue;

        bool expandedHit = false;
        auto it = semanticMap().find (term);
        if (it != semanticMap().end())
            for (auto& synonym : it->second)
                if (s.tags.contains (synonym))
                    expandedHit = true;

        if (! expandedHit)
            return false;
    }
    return true;
}

std::vector<int> Library::applyFilters (const LibraryData& lib,
                                        const Filters& f)
{
    const Collection* collection = nullptr;
    juce::String packId;
    if (f.rail.startsWith ("collection:"))
    {
        auto id = f.rail.substring (11);
        for (auto& c : lib.collections)
            if (c.id == id)
                collection = &c;
    }
    else if (f.rail.startsWith ("pack:"))
    {
        packId = f.rail.substring (5);
    }

    std::vector<int> result;
    result.reserve (lib.samples.size());

    for (int i = 0; i < (int) lib.samples.size(); ++i)
    {
        const auto& s = lib.samples[(size_t) i];

        if (f.rail == "favourites" && ! s.favourite)
            continue;
        if (collection != nullptr)
        {
            if (collection->isSmart())
            {
                if (! smartMatches (*collection, s))
                    continue;
            }
            else if (! collection->sampleIds.contains (s.id))
            {
                continue;
            }
        }
        if (packId.isNotEmpty() && s.packId != packId)
            continue;

        if (f.type != "all" && s.type != f.type)
            continue;
        if (s.rating < f.minRating)
            continue;
        if (f.favouritesOnly && ! s.favourite)
            continue;
        if (f.minBpm >= 0 && (s.bpm < 0 || s.bpm < f.minBpm))
            continue;
        if (f.maxBpm >= 0 && (s.bpm < 0 || s.bpm > f.maxBpm))
            continue;
        if (f.key.isNotEmpty()
            && ! s.musicalKey.equalsIgnoreCase (f.key))
            continue;
        if (f.tag.isNotEmpty() && ! s.tags.contains (f.tag))
            continue;
        if (! matchesSearch (lib, s, f.search))
            continue;

        result.push_back (i);
    }

    if (f.rail == "recent")
        std::sort (result.begin(), result.end(), [&lib] (int a, int b) {
            return lib.samples[(size_t) a].addedAt
                   > lib.samples[(size_t) b].addedAt;
        });
    else
        std::sort (result.begin(), result.end(), [&lib] (int a, int b) {
            return lib.samples[(size_t) a].name.compareIgnoreCase (
                       lib.samples[(size_t) b].name) < 0;
        });

    return result;
}

} // namespace noise
