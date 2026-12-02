#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"

// "Talk": describe the sound you want (English or Persian keywords) and the
// whole chain gets configured. This version works offline with keyword rules.
// Later you can replace applyTalk() with a call to an AI API that returns
// parameter values for the same ids defined in Params.h.
namespace VF
{
inline void setP (juce::AudioProcessorValueTreeState& s, const char* id, float v)
{
    if (auto* p = s.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}
inline void setOn (juce::AudioProcessorValueTreeState& s, const char* id, bool b) { setP (s, id, b ? 1.f : 0.f); }

inline void resetChain (juce::AudioProcessorValueTreeState& s)
{
    for (auto& m : modules())
    {
        setOn (s, m.onId, m.onDef);
        for (auto& p : m.params) setP (s, p.id, p.def);
    }
    setP (s, "tune_key", 0.f);
    setP (s, "tune_scale", 0.f);
}

// Applies the JSON that Gemini returned (see buildSystemPrompt in GeminiClient.h).
// Unknown ids are ignored and every value is clamped to its real range.
inline juce::String applyAi (juce::AudioProcessorValueTreeState& s, const juce::var& j)
{
    resetChain (s);

    if (auto* on = j["on"].getDynamicObject())
        for (auto& nv : on->getProperties())
            for (auto& m : modules())
                if (nv.name.toString() == m.onId)
                    setOn (s, m.onId, (bool) nv.value);

    if (auto* params = j["params"].getDynamicObject())
        for (auto& nv : params->getProperties())
            for (auto& m : modules())
                for (auto& p : m.params)
                    if (nv.name.toString() == p.id)
                        setP (s, p.id, juce::jlimit (p.lo, p.hi, (float) (double) nv.value));

    if (j.hasProperty ("tune_key"))
        setP (s, "tune_key", (float) juce::jlimit (0, 11, (int) j["tune_key"]));
    if (j.hasProperty ("tune_scale"))
        setP (s, "tune_scale", (float) juce::jlimit (0, 2, (int) j["tune_scale"]));

    auto summary = j["summary"].toString();
    return summary.isNotEmpty() ? summary : juce::String ("chain updated");
}

inline juce::String applyTalk (juce::AudioProcessorValueTreeState& s, const juce::String& text)
{
    const auto t = text.toLowerCase();
    auto has = [&t] (std::initializer_list<const char*> words) -> bool
    {
        for (auto* w : words)
            if (t.contains (juce::String::fromUTF8 (w))) return true;
        return false;
    };

    // 1) start from a clean, neutral vocal chain
    resetChain (s);

    juce::StringArray notes;
    auto note = [&notes] (const char* n) { notes.add (n); };

    // 2) tone
    if (has ({ "warm", "گرم", "smooth", "نرم", "soft" }))
    {
        setP (s, "eq_low", 2.f); setP (s, "eq_mid", -1.f); setP (s, "eq_air", -1.f);
        setOn (s, "drv_on", true); setP (s, "drv_amt", 0.25f); setP (s, "drv_mix", 0.4f);
        setP (s, "cmp_ratio", 2.5f); setP (s, "des_amt", 0.8f);
        note ("warm");
    }
    if (has ({ "bright", "clear", "crisp", "air", "شفاف", "روشن", "واضح" }))
    {
        setP (s, "eq_low", -1.f); setP (s, "eq_mid", 2.f); setP (s, "eq_air", 4.f);
        setP (s, "des_amt", 0.75f); setP (s, "des_thr", -26.f);
        note ("bright");
    }
    if (has ({ "dark", "تیره", "muffled" }))
    {
        setP (s, "eq_air", -5.f); setP (s, "eq_mid", -2.f);
        note ("dark");
    }
    if (has ({ "thick", "full", "fat", "ضخیم", "پر" }))
    {
        setP (s, "eq_low", 3.f); setP (s, "cmp_ratio", 4.f);
        setOn (s, "dbl_on", true); setP (s, "dbl_mix", 0.35f);
        note ("thick");
    }
    if (has ({ "pro", "professional", "radio ready", "حرفه" }))
    {
        setP (s, "eq_air", 2.f); setP (s, "eq_mid", 1.f);
        setP (s, "cmp_ratio", 3.5f); setP (s, "rev_mix", 0.15f);
        note ("professional");
    }

    // 3) attitude
    if (has ({ "aggressive", "gritty", "dirty", "rap", "trap", "خشن", "گرانج" }))
    {
        setOn (s, "drv_on", true); setP (s, "drv_amt", 0.6f); setP (s, "drv_mix", 0.6f);
        setP (s, "cmp_ratio", 6.f); setP (s, "cmp_thr", -24.f); setP (s, "cmp_gain", 6.f);
        setP (s, "eq_mid", 3.f);
        note ("aggressive");
    }
    if (has ({ "loud", "forward", "upfront", "بلند" }))
    {
        setP (s, "cmp_thr", -24.f); setP (s, "cmp_gain", 6.f); setP (s, "cmp_ratio", 5.f);
        note ("loud");
    }
    if (has ({ "lofi", "lo-fi", "radio", "telephone", "قدیمی" }))
    {
        setP (s, "eq_lc", 300.f); setP (s, "eq_air", -8.f); setP (s, "eq_mid", 4.f);
        setOn (s, "drv_on", true); setP (s, "drv_amt", 0.45f);
        note ("lo-fi");
    }

    // 4) space and width
    if (has ({ "wide", "double", "stereo", "عریض", "پهن", "دوبل" }))
    {
        setOn (s, "dbl_on", true); setP (s, "dbl_mix", 0.5f); setP (s, "dbl_width", 1.f);
        setOn (s, "cho_on", true); setP (s, "cho_mix", 0.15f);
        note ("wide");
    }
    if (has ({ "space", "spacey", "dream", "ambient", "huge", "reverb", "فضا", "ریورب", "رویایی" }))
    {
        setP (s, "rev_mix", 0.38f); setP (s, "rev_size", 0.85f);
        note ("spacious");
    }
    if (has ({ "ghost", "reverse", "ethereal", "ghosty", "شبح", "معکوس" }))
    {
        setOn (s, "gho_on", true); setP (s, "gho_mix", 0.3f);
        note ("ghost");
    }
    if (has ({ "echo", "delay", "اکو", "دیلی" }))
    {
        setOn (s, "dly_on", true); setP (s, "dly_mix", 0.25f); setP (s, "dly_fb", 0.4f);
        note ("echo");
    }
    if (has ({ "dry", "intimate", "close", "خشک", "نزدیک" }))
    {
        setP (s, "rev_mix", 0.04f);
        setOn (s, "dly_on", false); setOn (s, "gho_on", false);
        note ("dry");
    }

    // 5) tuning and cleanup
    if (has ({ "autotune", "auto-tune", "robot", "hard tune", "t-pain", "اتوتیون", "ربات" }))
    {
        setOn (s, "tune_on", true); setP (s, "tune_speed", 2.f); setP (s, "tune_amt", 1.f);
        note ("hard tune");
    }
    else if (has ({ "tune", "pitch", "in tune", "کوک", "تیون" }))
    {
        setOn (s, "tune_on", true); setP (s, "tune_speed", 45.f); setP (s, "tune_amt", 0.9f);
        note ("natural tune");
    }
    if (has ({ "noise", "noisy", "clean up", "gate", "نویز" }))
    {
        setOn (s, "gate_on", true);
        note ("gate");
    }

    if (notes.isEmpty())
        return "No matching words. Try: warm, bright, wide, dreamy, aggressive, autotune, echo, dry, lofi...";

    return "Applied: " + notes.joinIntoString (", ");
}
} // namespace VF
