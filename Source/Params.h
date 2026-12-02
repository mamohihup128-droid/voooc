#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace VF
{
struct Param  { const char* id; const char* name; float lo, hi, def, skewCentre; const char* unit; };
struct Module { const char* title; const char* onId; bool onDef; std::vector<Param> params; };

// Modules are listed in signal-flow order (also the order shown in the UI).
inline const std::vector<Module>& modules()
{
    static const std::vector<Module> m = {
        { "TUNE", "tune_on", false, {
            { "tune_speed", "Speed",  1.f,   200.f, 25.f, 0.f, " ms" },
            { "tune_amt",   "Amount", 0.f,   1.f,   1.f,  0.f, "" } } },

        { "GATE", "gate_on", false, {
            { "gate_thr", "Thresh",  -80.f, -10.f, -55.f, 0.f, " dB" },
            { "gate_rel", "Release", 20.f,  500.f, 150.f, 0.f, " ms" } } },

        { "EQ", "eq_on", true, {
            { "eq_lc",  "Low Cut",  20.f,  300.f, 80.f, 100.f, " Hz" },
            { "eq_low", "Low",     -12.f,  12.f,  0.f,  0.f,   " dB" },
            { "eq_mid", "Presence",-12.f,  12.f,  0.f,  0.f,   " dB" },
            { "eq_air", "Air",     -12.f,  12.f,  0.f,  0.f,   " dB" } } },

        { "COMP", "cmp_on", true, {
            { "cmp_thr",  "Thresh",  -50.f, 0.f,   -18.f, 0.f,   " dB" },
            { "cmp_ratio","Ratio",   1.f,   20.f,  3.f,   4.f,   ":1" },
            { "cmp_att",  "Attack",  0.1f,  80.f,  8.f,   10.f,  " ms" },
            { "cmp_rel",  "Release", 20.f,  600.f, 120.f, 120.f, " ms" },
            { "cmp_gain", "Makeup",  0.f,   18.f,  3.f,   0.f,   " dB" } } },

        { "DE-ESS", "des_on", true, {
            { "des_thr",  "Thresh", -50.f,  0.f,     -22.f, 0.f,    " dB" },
            { "des_freq", "Freq",   3000.f, 10000.f, 6500.f, 6000.f, " Hz" },
            { "des_amt",  "Amount", 0.f,    1.f,     0.6f,  0.f,    "" } } },

        { "DRIVE", "drv_on", false, {
            { "drv_amt", "Drive", 0.f, 1.f, 0.2f, 0.f, "" },
            { "drv_mix", "Mix",   0.f, 1.f, 0.5f, 0.f, "" } } },

        { "DOUBLE", "dbl_on", false, {
            { "dbl_mix",   "Mix",   0.f, 1.f, 0.3f, 0.f, "" },
            { "dbl_width", "Width", 0.f, 1.f, 0.7f, 0.f, "" } } },

        { "CHORUS", "cho_on", false, {
            { "cho_rate",  "Rate",  0.1f, 5.f, 0.8f, 0.f, " Hz" },
            { "cho_depth", "Depth", 0.f,  1.f, 0.3f, 0.f, "" },
            { "cho_mix",   "Mix",   0.f,  1.f, 0.2f, 0.f, "" } } },

        { "DELAY", "dly_on", false, {
            { "dly_time", "Time",     20.f, 1000.f, 300.f, 250.f, " ms" },
            { "dly_fb",   "Feedback", 0.f,  0.9f,   0.3f,  0.f,   "" },
            { "dly_mix",  "Mix",      0.f,  1.f,    0.15f, 0.f,   "" } } },

        { "REVERB", "rev_on", true, {
            { "rev_size", "Size", 0.f, 1.f, 0.5f,  0.f, "" },
            { "rev_damp", "Damp", 0.f, 1.f, 0.5f,  0.f, "" },
            { "rev_mix",  "Mix",  0.f, 1.f, 0.15f, 0.f, "" } } },

        { "GHOST", "gho_on", false, {
            { "gho_time", "Length", 100.f, 800.f, 400.f, 0.f, " ms" },
            { "gho_mix",  "Mix",    0.f,   1.f,   0.25f, 0.f, "" } } },

        { "LIMIT", "lim_on", true, {
            { "lim_ceil", "Ceiling", -12.f, 0.f,  -1.f, 0.f, " dB" },
            { "out_gain", "Output",  -12.f, 12.f, 0.f,  0.f, " dB" } } },
    };
    return m;
}

inline juce::StringArray keyNames()   { return { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }; }
inline juce::StringArray scaleNames() { return { "Chromatic","Major","Minor" }; }
} // namespace VF
