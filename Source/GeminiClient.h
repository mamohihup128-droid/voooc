#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <functional>
#include "Params.h"

namespace VF
{
// Model names change over time. "gemini-flash-latest" is Google's alias for the newest Flash model.
// If it ever stops working, type the Flash model name shown in Google AI Studio into the API dialog.
constexpr const char* defaultModel = "gemini-flash-latest";

// API key and model are stored in a small settings file in the user's app-data folder
// (NOT inside FL Studio presets/projects, so the key is never shared with a saved project).
struct AiSettings
{
    static juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = "VocalForge";
        o.filenameSuffix      = ".settings";
        o.folderName          = "VocalForge";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }
    static juce::String load (const juce::String& key, const juce::String& def)
    {
        juce::PropertiesFile f (options());
        return f.getValue (key, def);
    }
    static void save (const juce::String& key, const juce::String& value)
    {
        juce::PropertiesFile f (options());
        f.setValue (key, value.trim());
        f.saveIfNeeded();
    }
};

// Builds the instructions for Gemini from the real parameter table, so the AI always knows
// every parameter id and range, even after you add new modules to Params.h.
inline juce::String buildSystemPrompt()
{
    juce::String s;
    s << "You configure a vocal-processing plugin chain. The user describes the vocal sound they want "
         "(in any language). Reply with ONLY one JSON object of this shape:\n"
         "{\"summary\": string (max 12 words, English), "
         "\"on\": {module_on_id: boolean, ...}, "
         "\"params\": {param_id: number, ...}, "
         "\"tune_key\": integer 0-11 (0=C, 1=C#, ... 11=B), "
         "\"tune_scale\": integer 0-2 (0=chromatic, 1=major, 2=minor)}\n"
         "Everything starts from the defaults listed below. Only include ids you want to change. "
         "Always stay inside each range. Be tasteful: typical vocals need subtle settings, "
         "and only turn on modules that serve the described sound. "
         "tune_key/tune_scale only matter if the tune module is on.\n\n"
         "Modules in signal order (on-id, then parameters as id (label): min to max, default):\n";

    for (auto& m : modules())
    {
        s << m.title << "  on-id=" << m.onId << "  default " << (m.onDef ? "on" : "off") << "\n";
        for (auto& p : m.params)
            s << "  - " << p.id << " (" << p.name << "): " << juce::String (p.lo) << " to "
              << juce::String (p.hi) << ", default " << juce::String (p.def) << p.unit << "\n";
    }
    return s;
}

class GeminiClient : private juce::Thread
{
public:
    struct Result
    {
        bool ok = false;
        juce::String error;
        juce::var json;
    };

    GeminiClient() : juce::Thread ("VocalForge Gemini") {}
    ~GeminiClient() override { stopThread (15000); }

    bool isBusy() const { return isThreadRunning(); }

    // The callback runs on the message (UI) thread.
    bool ask (const juce::String& key, const juce::String& model, const juce::String& text,
              std::function<void (Result)> cb)
    {
        if (isThreadRunning()) return false;
        apiKey = key; modelName = model.isEmpty() ? juce::String (defaultModel) : model;
        userText = text; callback = std::move (cb);
        startThread();
        return true;
    }

private:
    static juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> items)
    {
        auto* o = new juce::DynamicObject();
        for (auto& it : items) o->setProperty (it.first, it.second);
        return juce::var (o);
    }

    void run() override
    {
        auto r = doRequest();
        auto cb = callback;
        juce::MessageManager::callAsync ([cb, r] { if (cb) cb (r); });
    }

    Result doRequest()
    {
        Result r;

        juce::Array<juce::var> sysParts, userParts, contents;
        sysParts.add (obj ({ { "text", buildSystemPrompt() } }));
        userParts.add (obj ({ { "text", userText } }));
        contents.add (obj ({ { "role", "user" }, { "parts", userParts } }));

        auto body = juce::JSON::toString (obj ({
            { "systemInstruction", obj ({ { "parts", sysParts } }) },
            { "contents", contents },
            { "generationConfig", obj ({ { "responseMimeType", "application/json" },
                                         { "temperature", 0.3 } }) } }), true);

        int status = 0;
        auto url = juce::URL ("https://generativelanguage.googleapis.com/v1beta/models/"
                              + modelName + ":generateContent").withPOSTData (body);

        auto stream = url.createInputStream (
            juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                .withExtraHeaders ("Content-Type: application/json\r\nx-goog-api-key: " + apiKey + "\r\n")
                .withConnectionTimeoutMs (12000)
                .withNumRedirectsToFollow (2)
                .withHttpRequestCmd ("POST")
                .withStatusCode (&status));

        if (stream == nullptr)
        {
            r.error = "No connection to Gemini (check internet/firewall)";
            return r;
        }

        const auto response = stream->readEntireStreamAsString();
        const auto parsed = juce::JSON::parse (response);

        if (status != 200)
        {
            if (status == 429)                    r.error = "Gemini free quota reached for now";
            else if (status == 400 || status == 403) r.error = "Gemini rejected the request (check API key and model name)";
            else if (status == 404)               r.error = "Model name not found (change it in the API dialog)";
            else                                  r.error = "Gemini error " + juce::String (status);
            auto msg = parsed["error"]["message"].toString();
            if (msg.isNotEmpty()) r.error += ": " + msg.substring (0, 90);
            return r;
        }

        juce::String text;
        if (auto* parts = parsed["candidates"][0]["content"]["parts"].getArray())
            for (auto& part : *parts)
                if (part["text"].toString().isNotEmpty() && ! (bool) part["thought"])
                    text += part["text"].toString();

        const int a = text.indexOfChar ('{'), b = text.lastIndexOfChar ('}');
        if (a >= 0 && b > a)
        {
            auto j = juce::JSON::parse (text.substring (a, b + 1));
            if (j.getDynamicObject() != nullptr)
            {
                r.ok = true;
                r.json = j;
                return r;
            }
        }

        r.error = "Gemini answered in an unexpected format";
        return r;
    }

    juce::String apiKey, modelName, userText;
    std::function<void (Result)> callback;
};
} // namespace VF
