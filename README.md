# VocalForge

An all-in-one vocal chain VST3 (JUCE / C++), inspired by the "all-in-one vocal plugin" idea.

Chain order: Tune → Gate → EQ → De-Esser → Compressor → Drive → Double → Chorus → Ghost → Delay → Reverb → Output → Limiter

"Talk" box at the bottom: type a description of the sound you want (any language, e.g. `warm, bright, like a pro pop singer` or `گرم و شفاف با فضای رویایی`) and the whole chain is configured for you.

## Gemini AI for Talk (free tier)

1. Get a free API key at https://aistudio.google.com (Get API key).
2. In the plugin click **API**, paste the key and Save. The model defaults to `gemini-flash-latest`; if you get a "model not found" message, type the Flash model name that AI Studio shows.
3. Type a description and press **TALK**.

Without a key, or when the free quota is used up (or there is no internet), Talk automatically falls back to the built-in offline keyword rules in `Source/TalkEngine.h`.

Privacy: your text description and the parameter list are sent to Google. No audio is ever sent. The key is stored in a settings file in your user app-data folder (`%APPDATA%\VocalForge`), in plain text, not inside FL Studio projects or presets. Free-tier requests may be used by Google to improve their products, see their terms.

## Build on Windows

1. Install **Visual Studio 2022** (workload: *Desktop development with C++*), **CMake** and **Git**.
2. Open *x64 Native Tools Command Prompt for VS 2022*, then:

```
cd path\to\VocalForge
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The first run downloads JUCE automatically (internet needed, takes a few minutes).

3. Copy the plugin to the VST3 folder (needs admin rights):

```
build\VocalForge_artefacts\Release\VST3\VocalForge.vst3
-> C:\Program Files\Common Files\VST3\
```

4. FL Studio: *Options → Manage plugins → Find installed plugins*, then add VocalForge from the plugin list (Fx).

A standalone version is also built in `build\VocalForge_artefacts\Release\Standalone`.

## Notes

- Tune uses YIN pitch detection and a simple delay-line pitch shifter. Latency is about 512 samples (FL Studio compensates automatically). It works best on monophonic, clean vocals.
- Parameters are defined in one place (`Source/Params.h`), so adding a knob or module is easy.
- Talk rules live in `Source/TalkEngine.h`.
