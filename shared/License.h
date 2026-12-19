#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>

//==============================================================================
/**
    Gumroad-backed licence manager shared by every DJDD plugin.

    Activation paths, in order:
      1. Environment variable DJDD_LICENSE_BYPASS=1 (CI / headless testing).
      2. A previously cached activation on disk (see License.cpp).
      3. The per-product demo serial (exact match, case-insensitive, trimmed),
         accepted offline.
      4. A Gumroad licence key, verified against
         https://api.gumroad.com/v2/licenses/verify on a background thread.

    The callback passed to tryActivate() is always invoked on the message
    thread. isActivated() / statusText() are safe to call from any thread
    (including the audio thread).
*/
class LicenseManager
{
public:
    LicenseManager (const char* gumroadProductId,
                    const char* productName,
                    const char* demoSerial);

    ~LicenseManager();

    LicenseManager (const LicenseManager&) = delete;
    LicenseManager& operator= (const LicenseManager&) = delete;

    /** True once a demo serial, a verified Gumroad key, a cached activation
        or the DJDD_LICENSE_BYPASS env var has unlocked the plugin. */
    bool isActivated() const;

    /** Human-readable state for the UI, e.g. "Licenced", "Unlicensed". */
    juce::String statusText() const;

    /** Attempts to activate with the given serial / licence key.
        Demo serials resolve immediately; Gumroad keys are verified on a
        background thread. `done` is called on the message thread with
        (success, message). */
    void tryActivate (const juce::String& serial,
                      std::function<void (bool, juce::String)> done);

    /** Display name of the product this manager belongs to. */
    juce::String productName;

private:
    struct State;

    // Shared so an in-flight Gumroad verification can safely outlive this
    // object (e.g. the host deletes the plugin mid-request).
    std::shared_ptr<State> state;
};
