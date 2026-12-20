#include "NoiseLicence.h"
#include "NoiseLibrary.h"

#include <juce_cryptography/juce_cryptography.h>

#if JUCE_WINDOWS
 #include <winsock2.h>
#elif JUCE_MAC || JUCE_LINUX
 #include <unistd.h>
#endif

namespace noise
{

namespace
{
constexpr int trialDays = 7;
constexpr int graceDays = 7;

juce::String hostname()
{
    char buffer[256] = {};
   #if JUCE_WINDOWS
    // Dart Platform.localHostname on Windows is gethostname() (Winsock).
    WSADATA wsa {};
    if (WSAStartup (MAKEWORD (2, 2), &wsa) == 0)
    {
        if (::gethostname (buffer, (int) sizeof (buffer)) != 0)
            buffer[0] = '\0';
        WSACleanup();
    }
   #elif JUCE_MAC || JUCE_LINUX
    if (::gethostname (buffer, sizeof (buffer)) != 0)
        buffer[0] = '\0';
   #endif
    buffer[sizeof (buffer) - 1] = '\0';
    return juce::String::fromUTF8 (buffer);
}

juce::String operatingSystem()
{
   #if JUCE_MAC
    return "macos";
   #elif JUCE_WINDOWS
    return "windows";
   #else
    return "linux";
   #endif
}

juce::String userName()
{
    auto user = juce::SystemStats::getEnvironmentVariable ("USER", {});
    if (user.isEmpty())
        user = juce::SystemStats::getEnvironmentVariable ("USERNAME", {});
    return user.isEmpty() ? "user" : user;
}

juce::File trialMarker()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile (".noise-trial");
}

juce::String isoOrNull (juce::Time t, bool present)
{
    return present ? t.toISO8601 (true) : juce::String();
}
} // namespace

//==============================================================================
Licence::Licence()
{
    load();
    if (hasSerial())
        validateInBackground();
    else
        validationFinished = true;
}

Licence::~Licence() = default;

juce::String Licence::computeMachineId()
{
    auto parts = "noise|" + hostname() + "|" + operatingSystem()
                 + "|" + userName();
    return juce::SHA256 (parts.toUTF8()).toHexString();
}

void Licence::load()
{
    auto file = licenceFile();
    if (file.existsAsFile())
    {
        auto parsed = juce::JSON::parse (file.loadFileAsString());
        if (auto* obj = parsed.getDynamicObject())
        {
            const juce::ScopedLock sl (lock);
            state.serial = obj->getProperty ("serial").toString();
            state.machineId = obj->getProperty ("machineId").toString();

            auto readTime = [obj] (const char* key, juce::Time& out) {
                auto text = obj->getProperty (key).toString();
                if (text.isEmpty())
                    return false;
                out = juce::Time::fromISO8601 (text);
                return out.toMilliseconds() > 0;
            };
            state.hasActivatedAt =
                readTime ("activatedAt", state.activatedAt);
            state.hasLastValidatedAt =
                readTime ("lastValidatedAt", state.lastValidatedAt);
            juce::Time firstLaunch;
            if (readTime ("firstLaunchAt", firstLaunch))
                state.firstLaunchAt = firstLaunch;
        }
    }

    {
        const juce::ScopedLock sl (lock);
        if (state.machineId.isEmpty())
            state.machineId = computeMachineId();

        // Trial marker: earliest of licence.json / ~/.noise-trial wins,
        // exactly like the desktop app, so deleting app data (or opening
        // the plugin first) does not reset the 7 days.
        auto marker = trialMarker();
        juce::Time markerDate;
        if (marker.existsAsFile())
            markerDate = juce::Time::fromISO8601 (
                marker.loadFileAsString().trim());

        auto earliest = state.firstLaunchAt;
        if (markerDate.toMilliseconds() > 0
            && (earliest.toMilliseconds() == 0 || markerDate < earliest))
            earliest = markerDate;
        if (earliest.toMilliseconds() == 0)
            earliest = juce::Time::getCurrentTime();
        state.firstLaunchAt = earliest;

        marker.replaceWithText (earliest.toISO8601 (true));
    }
    save();
}

void Licence::save() const
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    {
        const juce::ScopedLock sl (lock);
        obj->setProperty ("serial", state.serial);
        obj->setProperty ("machineId", state.machineId);
        auto setTime = [&obj] (const char* key, juce::Time t, bool present) {
            if (present)
                obj->setProperty (key, isoOrNull (t, true));
            else
                obj->setProperty (key, juce::var());
        };
        setTime ("activatedAt", state.activatedAt, state.hasActivatedAt);
        setTime ("lastValidatedAt", state.lastValidatedAt,
                 state.hasLastValidatedAt);
        obj->setProperty ("firstLaunchAt",
                          state.firstLaunchAt.toISO8601 (true));
    }

    auto file = licenceFile();
    file.getParentDirectory().createDirectory();

    // Atomic: write temp in the same directory, then rename over.
    auto tmp = file.getSiblingFile ("licence.json.tmp");
    if (tmp.replaceWithText (juce::JSON::toString (juce::var (obj.get()))))
        tmp.moveFileTo (file);
}

//==============================================================================
bool Licence::hasSerial() const
{
    const juce::ScopedLock sl (lock);
    return state.serial.isNotEmpty();
}

int Licence::trialDaysRemaining() const
{
    const juce::ScopedLock sl (lock);
    auto end = state.firstLaunchAt + juce::RelativeTime::days (trialDays);
    auto remaining = end - juce::Time::getCurrentTime();
    if (remaining <= juce::RelativeTime())
        return 0;
    return juce::jmax (1, (int) std::ceil (remaining.inDays()));
}

Licence::Status Licence::status() const
{
    bool serial = false, withinGrace = false, inTrial = false;
    {
        const juce::ScopedLock sl (lock);
        serial = state.serial.isNotEmpty();
        withinGrace = serial && state.hasLastValidatedAt
                      && (juce::Time::getCurrentTime()
                              - state.lastValidatedAt
                          <= juce::RelativeTime::days (graceDays));
        inTrial = juce::Time::getCurrentTime()
                  < state.firstLaunchAt
                        + juce::RelativeTime::days (trialDays);
    }

    if (serial && (validatedThisSession.load() || withinGrace))
        return Status::licensed;
    if (serial && ! validationFinished.load())
        return Status::checking;
    if (inTrial)
        return Status::trial;
    return Status::expired;
}

juce::String Licence::maskedSerial() const
{
    const juce::ScopedLock sl (lock);
    if (state.serial.isEmpty())
        return {};
    auto parts = juce::StringArray::fromTokens (state.serial, "-", {});
    return parts.size() > 1 ? "....-" + parts[parts.size() - 1] : "....";
}

juce::String Licence::statusText() const
{
    switch (status())
    {
        case Status::licensed: return "Licensed";
        case Status::checking: return "Checking licence...";
        case Status::trial:
        {
            auto days = trialDaysRemaining();
            return "Trial - " + juce::String (days)
                   + (days == 1 ? " day left" : " days left");
        }
        case Status::expired: return "Trial expired";
    }
    return {};
}

//==============================================================================
std::pair<bool, juce::String> Licence::post (const char* path,
                                             const juce::String& serial) const
{
    juce::String machineId;
    {
        const juce::ScopedLock sl (lock);
        machineId = state.machineId;
    }

    juce::DynamicObject::Ptr body = new juce::DynamicObject();
    body->setProperty ("serial", serial.trim().toUpperCase());
    body->setProperty ("machineId", machineId);

    auto url = juce::URL (workerUrl + juce::String (path))
                   .withPOSTData (juce::JSON::toString (juce::var (body.get())));

    int statusCode = 0;
    auto options = juce::URL::InputStreamOptions (
                       juce::URL::ParameterHandling::inPostData)
                       .withExtraHeaders ("Content-Type: application/json")
                       .withConnectionTimeoutMs (15000)
                       .withStatusCode (&statusCode);

    if (auto stream = url.createInputStream (options))
    {
        auto response = juce::JSON::parse (stream->readEntireStreamAsString());
        if (auto* obj = response.getDynamicObject())
        {
            if (statusCode == 200 && (bool) obj->getProperty ("ok"))
                return { true, "ok" };
            auto message = obj->getProperty ("message").toString();
            return { false, message.isNotEmpty()
                                ? message : "Licence check failed." };
        }
    }
    return { false,
             "Could not reach the licence server. Check your connection." };
}

void Licence::postAsync (const char* path, const juce::String& serial,
                         std::function<void (bool, juce::String)> done)
{
    // Keep the licence alive for the blocking POST even if the DAW
    // deletes the plugin mid-request; only run the callback if it is
    // still owned by a live processor when the reply lands.
    auto self = shared_from_this();
    juce::Thread::launch ([self, path = juce::String (path), serial, done] {
        auto result = self->post (path.toRawUTF8(), serial);
        std::weak_ptr<Licence> weak = self;
        juce::MessageManager::callAsync ([weak, done, result] {
            if (weak.lock() != nullptr && done)
                done (result.first, result.second);
        });
    });
}

void Licence::validateInBackground()
{
    juce::String serial;
    {
        const juce::ScopedLock sl (lock);
        serial = state.serial;
    }
    postAsync ("/validate", serial, [this] (bool ok, juce::String) {
        if (ok)
        {
            {
                const juce::ScopedLock sl (lock);
                state.lastValidatedAt = juce::Time::getCurrentTime();
                state.hasLastValidatedAt = true;
            }
            validatedThisSession = true;
            save();
        }
        // On failure the 7-day offline grace in status() decides,
        // mirroring LicenceService.validate() in the desktop app.
        validationFinished = true;
        sendChangeMessage();
    });
}

void Licence::activate (const juce::String& serial,
                        std::function<void (bool, juce::String)> done)
{
    postAsync ("/activate", serial,
               [this, serial, done] (bool ok, juce::String message) {
        if (ok)
        {
            {
                const juce::ScopedLock sl (lock);
                state.serial = serial.trim().toUpperCase();
                state.activatedAt = juce::Time::getCurrentTime();
                state.hasActivatedAt = true;
                state.lastValidatedAt = state.activatedAt;
                state.hasLastValidatedAt = true;
            }
            validatedThisSession = true;
            validationFinished = true;
            save();
            sendChangeMessage();
        }
        if (done)
            done (ok, message);
    });
}

void Licence::deactivate (std::function<void (bool, juce::String)> done)
{
    juce::String serial;
    {
        const juce::ScopedLock sl (lock);
        serial = state.serial;
    }
    if (serial.isEmpty())
    {
        if (done)
            done (true, "ok");
        return;
    }
    postAsync ("/deactivate", serial,
               [this, done] (bool ok, juce::String message) {
        if (ok)
        {
            {
                const juce::ScopedLock sl (lock);
                state.serial = {};
                state.hasActivatedAt = false;
                state.hasLastValidatedAt = false;
            }
            validatedThisSession = false;
            save();
            sendChangeMessage();
        }
        if (done)
            done (ok, message);
    });
}

} // namespace noise
