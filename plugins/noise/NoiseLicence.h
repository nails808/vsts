#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>

//==============================================================================
/**
    noise licence: same serial/trial as the desktop app, verified by the
    noise Cloudflare Worker (noise-licence.bittermusic.workers.dev
    /activate /validate /deactivate), bound to one machine.

    Shared state with the desktop app:
      - licence.json in the app-support noise dir (same schema as
        noise-app/lib/licence.dart LicenceState)
      - ~/.noise-trial home marker (earliest first-launch wins)

    machineId must match Dart exactly:
      sha256("noise|" + hostname + "|" + operatingSystem + "|" + user)
    where operatingSystem is "macos"/"windows" (Dart
    Platform.operatingSystem strings) and hostname is gethostname()
    (Dart Platform.localHostname), not the friendly computer name.

    7-day trial, 7-day offline grace after last validation. This is
    deliberately NOT shared/License.cpp (direct-Gumroad FX suite class).
*/
namespace noise
{

class Licence : public juce::ChangeBroadcaster,
                public std::enable_shared_from_this<Licence>
{
public:
    Licence();
    ~Licence() override;

    enum class Status
    {
        licensed,       // serial present and validated / within grace
        trial,          // no serial (or invalid), trial running
        expired,        // trial over, no valid licence: block use
        checking        // serial present, first validation in flight,
                        // grace unknown yet — treated as usable
    };

    Status status() const;
    bool canUse() const { return status() != Status::expired; }
    bool hasSerial() const;
    int trialDaysRemaining() const;
    juce::String maskedSerial() const;
    juce::String statusText() const;

    /** Async; callback on the message thread with (ok, message). */
    void activate (const juce::String& serial,
                   std::function<void (bool, juce::String)> done);
    void deactivate (std::function<void (bool, juce::String)> done);

    static juce::String computeMachineId();

    static constexpr const char* workerUrl =
        "https://noise-licence.bittermusic.workers.dev";
    static constexpr const char* buyUrl =
        "https://djdd.gumroad.com/l/noise";

private:
    struct State
    {
        juce::String serial, machineId;
        juce::Time activatedAt, lastValidatedAt, firstLaunchAt;
        bool hasActivatedAt = false, hasLastValidatedAt = false;
    };

    void load();
    void save() const;              // atomic tmp + rename
    void validateInBackground();
    // Blocking POST; call from a background thread only.
    std::pair<bool, juce::String> post (const char* path,
                                        const juce::String& serial) const;
    void postAsync (const char* path, const juce::String& serial,
                    std::function<void (bool, juce::String)> done);

    mutable juce::CriticalSection lock;
    State state;
    std::atomic<bool> validatedThisSession { false };
    std::atomic<bool> validationFinished { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Licence)
};

} // namespace noise
