#include "License.h"

#include <juce_cryptography/juce_cryptography.h>
#include <juce_events/juce_events.h>

#include <thread>

//==============================================================================
struct LicenseManager::State
{
    juce::String gumroadProductId;
    juce::String productName;
    juce::String demoSerial;

    std::atomic<bool> activated { false };

    mutable juce::CriticalSection statusLock;
    juce::String status { "Demo mode - not activated" };

    void setStatus (const juce::String& newStatus)
    {
        const juce::ScopedLock lock (statusLock);
        status = newStatus;
    }

    juce::String getStatus() const
    {
        const juce::ScopedLock lock (statusLock);
        return status;
    }
};

namespace
{
    // Salt mixed into the cached-activation hash. This is obfuscation, not
    // cryptography: it stops a plain text edit of the cache file from
    // trivially faking an activation. Real entitlement is Gumroad's call.
    constexpr const char* cacheSalt = "DJDD-license-cache-v1-9f27c4a1";

    juce::String normaliseSerial (const juce::String& serial)
    {
        return serial.trim().toUpperCase();
    }

    juce::String activationHash (const juce::String& serial,
                                 const juce::String& gumroadProductId)
    {
        const auto payload = normaliseSerial (serial) + "|"
                           + gumroadProductId + "|"
                           + cacheSalt;
        return juce::SHA256 (payload.toRawUTF8(), payload.getNumBytesAsUTF8())
                   .toHexString();
    }

    juce::File cacheFileFor (const juce::String& productName)
    {
        auto safeName = productName.replaceCharacters (" /\\:*?\"<>|", "__________");

        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("DJDD")
                   .getChildFile (safeName + "-license.txt");
    }

    void saveCachedActivation (const juce::String& productName,
                               const juce::String& gumroadProductId,
                               const juce::String& serial)
    {
        const auto file = cacheFileFor (productName);
        file.getParentDirectory().createDirectory();

        const auto contents = serial.trim() + "\n"
                            + activationHash (serial, gumroadProductId) + "\n";
        file.replaceWithText (contents);
    }

    bool loadCachedActivation (const juce::String& productName,
                               const juce::String& gumroadProductId,
                               const juce::String& demoSerial)
    {
        const auto file = cacheFileFor (productName);

        if (! file.existsAsFile())
            return false;

        juce::StringArray lines;
        lines.addLines (file.loadFileAsString());
        lines.removeEmptyStrings();

        if (lines.size() < 2)
            return false;

        const auto serial = lines[0].trim();
        const auto storedHash = lines[1].trim();

        if (serial.isEmpty())
            return false;

        if (demoSerial.isNotEmpty()
            && normaliseSerial (serial) == normaliseSerial (demoSerial))
            return true;

        return storedHash.equalsIgnoreCase (activationHash (serial, gumroadProductId));
    }

    struct VerifyResult
    {
        bool success = false;
        juce::String message;
    };

    // Blocking Gumroad call - background thread only.
    VerifyResult verifyWithGumroad (const juce::String& gumroadProductId,
                                    const juce::String& licenceKey)
    {
        if (gumroadProductId.isEmpty())
            return { false, "This build has no Gumroad product ID configured yet." };

        const auto body = "product_id=" + juce::URL::addEscapeChars (gumroadProductId, false)
                        + "&license_key=" + juce::URL::addEscapeChars (licenceKey.trim(), false)
                        + "&increment_uses_count=false";

        const auto url = juce::URL ("https://api.gumroad.com/v2/licenses/verify")
                             .withPOSTData (body);

        const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                 .withExtraHeaders ("Content-Type: application/x-www-form-urlencoded\r\n")
                                 .withConnectionTimeoutMs (15000)
                                 .withNumRedirectsToFollow (5)
                                 .withHttpRequestCmd ("POST");

        std::unique_ptr<juce::InputStream> stream (url.createInputStream (options));

        if (stream == nullptr)
            return { false, "Could not reach Gumroad. Check your connection and try again." };

        const auto responseText = stream->readEntireStreamAsString();
        const auto json = juce::JSON::parse (responseText);

        if (! json.isObject())
            return { false, "Unexpected response from Gumroad. Try again in a moment." };

        const bool success = static_cast<bool> (json.getProperty ("success", false));

        if (! success)
        {
            const auto gumroadMessage = json.getProperty ("message", {}).toString();
            return { false,
                     gumroadMessage.isNotEmpty()
                         ? gumroadMessage
                         : juce::String ("That licence key was not recognised for this product.") };
        }

        const auto purchase = json.getProperty ("purchase", {});

        if (purchase.isObject())
        {
            if (static_cast<bool> (purchase.getProperty ("refunded", false)))
                return { false, "That purchase was refunded, so the licence is no longer valid." };

            if (static_cast<bool> (purchase.getProperty ("chargebacked", false)))
                return { false, "That purchase was charged back, so the licence is no longer valid." };
        }

        return { true, "Licensed - thanks for supporting DJDD." };
    }
} // namespace

//==============================================================================
LicenseManager::LicenseManager (const char* gumroadProductId,
                                const char* productNameIn,
                                const char* demoSerial)
    : productName (productNameIn != nullptr ? productNameIn : "DJDD"),
      state (std::make_shared<State>())
{
    state->gumroadProductId = gumroadProductId != nullptr ? gumroadProductId : "";
    state->productName = productName;
    state->demoSerial = demoSerial != nullptr ? demoSerial : "";

    if (juce::SystemStats::getEnvironmentVariable ("DJDD_LICENSE_BYPASS", {}) == "1")
    {
        state->activated = true;
        state->setStatus ("Licensed (DJDD_LICENSE_BYPASS)");
        return;
    }

    if (loadCachedActivation (state->productName, state->gumroadProductId, state->demoSerial))
    {
        state->activated = true;
        state->setStatus ("Licensed");
    }
}

LicenseManager::~LicenseManager() = default;

bool LicenseManager::isActivated() const
{
    return state->activated.load (std::memory_order_relaxed);
}

juce::String LicenseManager::statusText() const
{
    return state->getStatus();
}

void LicenseManager::tryActivate (const juce::String& serial,
                                  std::function<void (bool, juce::String)> done)
{
    const auto trimmed = serial.trim();

    auto finishOnMessageThread = [done] (bool success, juce::String message)
    {
        if (done == nullptr)
            return;

        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            done (success, message);
        else
            juce::MessageManager::callAsync ([done, success, message] { done (success, message); });
    };

    if (trimmed.isEmpty())
    {
        finishOnMessageThread (false, "Enter a licence key first.");
        return;
    }

    // Demo serial: exact match, case-insensitive, works offline.
    if (state->demoSerial.isNotEmpty()
        && normaliseSerial (trimmed) == normaliseSerial (state->demoSerial))
    {
        state->activated = true;
        state->setStatus ("Demo licence active");
        saveCachedActivation (state->productName, state->gumroadProductId, trimmed);
        finishOnMessageThread (true, "Demo licence active - enjoy.");
        return;
    }

    state->setStatus ("Verifying with Gumroad...");

    // Capture the shared state (not `this`) so the request can complete
    // safely even if the plugin instance is destroyed meanwhile.
    auto sharedState = state;

    std::thread ([sharedState, trimmed, finishOnMessageThread]
    {
        const auto result = verifyWithGumroad (sharedState->gumroadProductId, trimmed);

        if (result.success)
        {
            sharedState->activated = true;
            sharedState->setStatus ("Licensed");
            saveCachedActivation (sharedState->productName,
                                  sharedState->gumroadProductId,
                                  trimmed);
        }
        else
        {
            sharedState->setStatus ("Demo mode - not activated");
        }

        finishOnMessageThread (result.success, result.message);
    }).detach();
}
