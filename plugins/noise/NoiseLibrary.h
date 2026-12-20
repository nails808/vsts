#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
/**
    Read-only view of the noise desktop app's library.json.

    Schema (noise-app/lib/models.dart, version 1): samples / packs /
    collections / projects / roots. The plugin never writes this file;
    the desktop app owns it (atomic tmp+rename writes). Reload happens
    on editor focus and when the file mtime changes; parsing runs on a
    background thread and a failed parse keeps the last good copy.
*/
namespace noise
{

/** App-support directory shared with the desktop app (path_provider
    getApplicationSupportDirectory() + "/noise"):
      macOS:   ~/Library/Application Support/com.nails808.noise/noise
      Windows: %APPDATA%\com.nails808\noise\noise
*/
juce::File appSupportDir();
juce::File libraryFile();
juce::File licenceFile();

struct Sample
{
    juce::String id, path, name, type, musicalKey, packId;
    double bpm = -1.0;          // < 0 = unknown
    double durationSec = 0.0;
    double loudnessDb = -14.0;
    int rating = 0;
    bool favourite = false;
    bool missing = false;       // stored flag OR file not on disk
    juce::StringArray tags;
    std::vector<float> peaks;
    juce::Time addedAt;
};

struct Pack
{
    juce::String id, name;
};

struct Collection
{
    juce::String id, name;
    juce::StringArray sampleIds;
    juce::var smartRules;       // void = manual collection
    bool isSmart() const { return smartRules.isObject(); }
};

struct LibraryData
{
    std::vector<Sample> samples;
    std::vector<Pack> packs;
    std::vector<Collection> collections;

    const Pack* packById (const juce::String& id) const;
    juce::String packName (const Sample& s) const;
};

/** Everything the browser can filter by. Rail selection is one of
    "all" / "favourites" / "recent" / "collection:<id>" / "pack:<id>". */
struct Filters
{
    juce::String search;
    juce::String rail = "all";
    juce::String type = "all";  // all | loop | one-shot
    int minRating = 0;
    double minBpm = -1.0, maxBpm = -1.0;
    juce::String key;           // empty = any
    juce::String tag;           // empty = any
    bool favouritesOnly = false;
};

class Library : private juce::Thread,
                public juce::ChangeBroadcaster
{
public:
    Library();
    ~Library() override;

    /** Parse now if the file is new/changed (background thread).
        Safe to call often; no-ops when mtime is unchanged. */
    void reloadIfChanged (bool force = false);

    /** True once a library file has been parsed successfully. */
    bool hasLibrary() const { return loaded.load(); }

    /** Snapshot of the current data (shared, immutable). */
    std::shared_ptr<const LibraryData> data() const;

    /** Indices into data()->samples matching the filters, name-sorted
        (recent rail: newest first). */
    static std::vector<int> applyFilters (const LibraryData& lib,
                                          const Filters& f);

    static bool matchesSearch (const LibraryData& lib, const Sample& s,
                               const juce::String& query);

private:
    void run() override;
    bool parseFile (LibraryData& out) const;

    mutable juce::CriticalSection lock;
    std::shared_ptr<const LibraryData> current =
        std::make_shared<LibraryData>();
    std::atomic<bool> loaded { false };
    std::atomic<bool> reloadQueued { false };
    juce::Time lastMtime;
    bool haveMtime = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Library)
};

} // namespace noise
