#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include "Params.h"
#include "GeminiClient.h"

class VocalForgeProcessor : public juce::AudioProcessor
{
public:
    VocalForgeProcessor();
    ~VocalForgeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VocalForge"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    VF::GeminiClient gemini;   // background AI requests for the Talk box

private:
    using Duplicator = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                      juce::dsp::IIR::Coefficients<float>>;
    using Delay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear>;

    float get (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    bool  on  (const char* id) const { return get (id) > 0.5f; }

    void runTune   (float* L, float* R, int n);
    void analysePitch (int key, int scale, float amount);
    void runGate   (float* L, float* R, int n);
    void runEQ     (juce::AudioBuffer<float>&);
    void runDeEss  (float* L, float* R, int n);
    void runComp   (juce::AudioBuffer<float>&);
    void runDrive  (float* L, float* R, int n);
    void runDouble (float* L, float* R, int n);
    void runChorus (juce::AudioBuffer<float>&);
    void runGhost  (float* L, float* R, int n);
    void runDelay  (float* L, float* R, int n);
    void runReverb (float* L, float* R, int n);
    void runLimit  (juce::AudioBuffer<float>&);

    float fs = 44100.f;

    // ---- Tune (YIN pitch detection + two-tap delay-line pitch shifter) ----
    static constexpr int tuneWin = 1024;   // shifter window (latency = tuneWin/2)
    static constexpr int tuneBuf = 8192;   // power of two
    static constexpr int detSize = 8192;   // power of two
    static constexpr int yinW    = 1024;
    std::array<std::vector<float>, 2> tBuf;
    std::vector<float> detBuf, yinBuf, cmnd;
    int   tW = 0, detW = 0, detCount = 0, yinMinTau = 2, yinMaxTau = 600;
    float tPhase = 0.f, tRatio = 1.f, tRatioTarget = 1.f, tWet = 0.f, tWetTarget = 0.f;

    // ---- Gate ----
    float gEnv = 0.f, gGain = 0.f;

    // ---- EQ ----
    Duplicator eqLC, eqLow, eqMid, eqAir;
    float lastLc = -1000.f, lastLow = -1000.f, lastMid = -1000.f, lastAir = -1000.f;

    // ---- De-esser ----
    std::array<juce::dsp::IIR::Filter<float>, 2> desHP;
    float lastDesF = -1000.f, dsEnv = 0.f;

    // ---- Comp / Chorus / Limiter ----
    juce::dsp::Compressor<float> comp;
    juce::dsp::Chorus<float>     chorus;
    juce::dsp::Limiter<float>    limiter;

    // ---- Double ----
    Delay dbl;
    float dblPh0 = 0.f, dblPh1 = 0.37f;

    // ---- Ghost (reverse grains) ----
    std::array<std::vector<float>, 2> ghostBuf;
    int ghostSize = 1, ghostW = 0, ghostLen = 0, gPhA = 0, gPhB = 0, gStartA = 0, gStartB = 0;

    // ---- Delay ----
    Delay dly;
    juce::SmoothedValue<float> dlyTime;
    float dlyPrev[2] = { 0.f, 0.f }, dlyLp[2] = { 0.f, 0.f };

    // ---- Reverb ----
    juce::Reverb reverb;

    JUCE_DECLARE_WEAK_REFERENCEABLE (VocalForgeProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalForgeProcessor)
};
