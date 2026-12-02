#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
constexpr float twoPi = 6.28318530718f;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (auto& m : VF::modules())
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { m.onId, 1 },
                                                          String (m.title) + " On", m.onDef));
        for (auto& p : m.params)
        {
            NormalisableRange<float> range (p.lo, p.hi);
            if (p.skewCentre > 0.f)
                range.setSkewForCentre (p.skewCentre);

            layout.add (std::make_unique<AudioParameterFloat> (
                ParameterID { p.id, 1 }, String (m.title) + " " + p.name, range, p.def));
        }
    }

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "tune_key", 1 },   "Tune Key",   VF::keyNames(),   0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "tune_scale", 1 }, "Tune Scale", VF::scaleNames(), 0));
    return layout;
}

int scaleMask (int scale)
{
    switch (scale)
    {
        case 1:  return 0xAB5;   // major
        case 2:  return 0x5AD;   // natural minor
        default: return 0xFFF;   // chromatic
    }
}
} // namespace

VocalForgeProcessor::VocalForgeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool VocalForgeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void VocalForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = (float) sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };

    eqLC.prepare (spec); eqLow.prepare (spec); eqMid.prepare (spec); eqAir.prepare (spec);
    eqLC.reset(); eqLow.reset(); eqMid.reset(); eqAir.reset();
    lastLc = lastLow = lastMid = lastAir = -1000.f;

    comp.prepare (spec);     comp.reset();
    chorus.prepare (spec);   chorus.reset();
    limiter.prepare (spec);  limiter.reset();

    dbl.setMaximumDelayInSamples ((int) (fs * 0.1f));
    dbl.prepare (spec);  dbl.reset();
    dly.setMaximumDelayInSamples ((int) (fs * 1.1f));
    dly.prepare (spec);  dly.reset();

    reverb.setSampleRate (sampleRate);
    reverb.reset();

    // Tune
    for (auto& b : tBuf) b.assign ((size_t) tuneBuf, 0.f);
    detBuf.assign ((size_t) detSize, 0.f);
    yinMaxTau = juce::jmin ((int) (fs / 70.f), detSize - yinW - 8);
    yinMinTau = juce::jmax (2, (int) (fs / 800.f));
    yinBuf.assign ((size_t) (yinW + yinMaxTau + 1), 0.f);
    cmnd.assign ((size_t) (yinMaxTau + 2), 1.f);
    tW = detW = detCount = 0;
    tPhase = 0.f; tRatio = tRatioTarget = 1.f; tWet = tWetTarget = 0.f;

    // Gate / de-esser
    gEnv = gGain = 0.f;
    for (auto& f : desHP) f.reset();
    lastDesF = -1000.f; dsEnv = 0.f;

    // Ghost
    ghostSize = (int) (fs * 1.0f);
    for (auto& b : ghostBuf) b.assign ((size_t) ghostSize, 0.f);
    ghostW = 0; ghostLen = 0; gPhA = gPhB = gStartA = gStartB = 0;

    // Delay
    dlyTime.reset (sampleRate, 0.15);
    dlyTime.setCurrentAndTargetValue (get ("dly_time"));
    dlyPrev[0] = dlyPrev[1] = dlyLp[0] = dlyLp[1] = 0.f;

    setLatencySamples (tuneWin / 2);
}

// ============================================================================
void VocalForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;

    const int n = buffer.getNumSamples();
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    runTune (L, R, n);                         // always runs (keeps latency constant)
    if (on ("gate_on")) runGate (L, R, n);
    if (on ("eq_on"))   runEQ (buffer);
    if (on ("des_on"))  runDeEss (L, R, n);
    if (on ("cmp_on"))  runComp (buffer);
    if (on ("drv_on"))  runDrive (L, R, n);
    if (on ("dbl_on"))  runDouble (L, R, n);
    if (on ("cho_on"))  runChorus (buffer);
    if (on ("gho_on"))  runGhost (L, R, n);
    if (on ("dly_on"))  runDelay (L, R, n);
    if (on ("rev_on"))  runReverb (L, R, n);

    buffer.applyGain (juce::Decibels::decibelsToGain (get ("out_gain")));
    if (on ("lim_on"))  runLimit (buffer);
}

// ============================================================================
// TUNE
void VocalForgeProcessor::analysePitch (int key, int scale, float amount)
{
    const int total = yinW + yinMaxTau;
    for (int i = 0; i < total; ++i)
        yinBuf[(size_t) i] = detBuf[(size_t) (((detW - total + i) + detSize) & (detSize - 1))];

    float e = 0.f;
    for (int j = 0; j < yinW; ++j)
    {
        const float v = yinBuf[(size_t) (total - yinW + j)];
        e += v * v;
    }
    if (std::sqrt (e / (float) yinW) < 0.004f)      // silence -> unvoiced
    {
        tRatioTarget = 1.f; tWetTarget = 0.f; return;
    }

    float running = 0.f;
    cmnd[0] = 1.f;
    for (int tau = 1; tau <= yinMaxTau; ++tau)
    {
        float d = 0.f;
        for (int j = 0; j < yinW; ++j)
        {
            const float diff = yinBuf[(size_t) j] - yinBuf[(size_t) (j + tau)];
            d += diff * diff;
        }
        running += d;
        cmnd[(size_t) tau] = d * (float) tau / (running + 1e-12f);
    }

    int est = -1;
    for (int tau = yinMinTau; tau < yinMaxTau; ++tau)
    {
        if (cmnd[(size_t) tau] < 0.15f)
        {
            while (tau + 1 < yinMaxTau && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
            est = tau;
            break;
        }
    }
    if (est < 0) { tRatioTarget = 1.f; tWetTarget = 0.f; return; }   // unvoiced

    float better = (float) est;
    if (est > 1 && est < yinMaxTau - 1)
    {
        const float s0 = cmnd[(size_t) est - 1], s1 = cmnd[(size_t) est], s2 = cmnd[(size_t) est + 1];
        const float den = 2.f * (2.f * s1 - s2 - s0);
        if (std::abs (den) > 1e-9f) better += (s2 - s0) / den;
    }

    const float f0   = fs / better;
    const float midi = 69.f + 12.f * std::log2 (f0 / 440.f);

    const int mask = scaleMask (scale);
    const int base = (int) std::lround (midi);
    float bestDist = 1e9f; int best = base;
    for (int c = base - 2; c <= base + 2; ++c)
    {
        const int pc  = ((c % 12) + 12) % 12;
        const int rel = ((pc - key) % 12 + 12) % 12;
        if (mask & (1 << rel))
        {
            const float dist = std::abs (midi - (float) c);
            if (dist < bestDist) { bestDist = dist; best = c; }
        }
    }

    const float shift = ((float) best - midi) * amount;      // semitones
    tRatioTarget = std::pow (2.f, shift / 12.f);
    tWetTarget   = juce::jlimit (0.f, 1.f, std::abs (shift) / 0.25f);
}

void VocalForgeProcessor::runTune (float* L, float* R, int n)
{
    const bool  active = on ("tune_on");
    const float amount = get ("tune_amt");
    const float speed  = juce::jmax (1.f, get ("tune_speed"));
    const int   key    = (int) get ("tune_key");
    const int   scale  = (int) get ("tune_scale");

    const float retuneCoef = std::exp (-1.f / (speed * 0.001f * fs));
    const float wetCoef    = std::exp (-1.f / (0.005f * fs));
    float* io[2] = { L, R };

    if (! active) { tWetTarget = 0.f; tRatioTarget = 1.f; }

    auto readTap = [this] (int ch, float delay)
    {
        float rp = (float) tW - delay;
        if (rp < 0.f) rp += (float) tuneBuf;
        int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const int i1 = (i0 + 1) & (tuneBuf - 1);
        i0 &= (tuneBuf - 1);
        const auto& b = tBuf[(size_t) ch];
        return b[(size_t) i0] * (1.f - fr) + b[(size_t) i1] * fr;
    };

    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) tBuf[(size_t) ch][(size_t) tW] = io[ch][i];

        detBuf[(size_t) detW] = 0.5f * (L[i] + R[i]);
        detW = (detW + 1) & (detSize - 1);
        if (active && ++detCount >= 512) { detCount = 0; analysePitch (key, scale, amount); }

        tRatio = retuneCoef * tRatio + (1.f - retuneCoef) * tRatioTarget;
        tWet   = wetCoef    * tWet   + (1.f - wetCoef)    * tWetTarget;

        tPhase -= (tRatio - 1.f) / (float) tuneWin;
        while (tPhase < 0.f)  tPhase += 1.f;
        while (tPhase >= 1.f) tPhase -= 1.f;

        float p2 = tPhase + 0.5f;
        if (p2 >= 1.f) p2 -= 1.f;
        const float s1 = std::sin (juce::MathConstants<float>::pi * tPhase);
        const float s2 = std::sin (juce::MathConstants<float>::pi * p2);
        const float g1 = s1 * s1, g2 = s2 * s2;
        const float d1 = tPhase * (float) tuneWin, d2 = p2 * (float) tuneWin;

        for (int ch = 0; ch < 2; ++ch)
        {
            const float shifted = g1 * readTap (ch, d1) + g2 * readTap (ch, d2);
            const float dry     = readTap (ch, (float) tuneWin * 0.5f);
            io[ch][i] = dry * (1.f - tWet) + shifted * tWet;
        }
        tW = (tW + 1) & (tuneBuf - 1);
    }
}

// ============================================================================
void VocalForgeProcessor::runGate (float* L, float* R, int n)
{
    const float thr = juce::Decibels::decibelsToGain (get ("gate_thr"));
    const float rel = get ("gate_rel");
    const float envRel = std::exp (-1.f / (0.03f * fs));
    const float gAtt   = std::exp (-1.f / (0.002f * fs));
    const float gRel   = std::exp (-1.f / (rel * 0.001f * fs));

    for (int i = 0; i < n; ++i)
    {
        const float lvl = juce::jmax (std::abs (L[i]), std::abs (R[i]));
        gEnv = lvl > gEnv ? lvl : gEnv * envRel;
        const float target = gEnv > thr ? 1.f : 0.f;
        const float c = target > gGain ? gAtt : gRel;
        gGain = c * gGain + (1.f - c) * target;
        L[i] *= gGain; R[i] *= gGain;
    }
}

void VocalForgeProcessor::runEQ (juce::AudioBuffer<float>& buffer)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const float lc = get ("eq_lc"), lo = get ("eq_low"), mi = get ("eq_mid"), ai = get ("eq_air");

    if (lc != lastLc)  { *eqLC.state  = *C::makeHighPass (fs, lc, 0.707f); lastLc = lc; }
    if (lo != lastLow) { *eqLow.state = *C::makeLowShelf (fs, 150.f, 0.707f, juce::Decibels::decibelsToGain (lo)); lastLow = lo; }
    if (mi != lastMid) { *eqMid.state = *C::makePeakFilter (fs, 3500.f, 0.9f, juce::Decibels::decibelsToGain (mi)); lastMid = mi; }
    if (ai != lastAir) { *eqAir.state = *C::makeHighShelf (fs, 10000.f, 0.707f, juce::Decibels::decibelsToGain (ai)); lastAir = ai; }

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    eqLC.process (ctx); eqLow.process (ctx); eqMid.process (ctx); eqAir.process (ctx);
}

void VocalForgeProcessor::runDeEss (float* L, float* R, int n)
{
    const float thr = get ("des_thr"), amt = get ("des_amt"), f = get ("des_freq");
    if (f != lastDesF)
    {
        for (auto& filt : desHP)
            filt.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, f, 0.707f);
        lastDesF = f;
    }
    const float att = std::exp (-1.f / (0.0005f * fs));
    const float rel = std::exp (-1.f / (0.05f * fs));

    for (int i = 0; i < n; ++i)
    {
        const float hL = desHP[0].processSample (L[i]);
        const float hR = desHP[1].processSample (R[i]);
        const float det = juce::jmax (std::abs (hL), std::abs (hR));
        const float c = det > dsEnv ? att : rel;
        dsEnv = c * dsEnv + (1.f - c) * det;

        const float dB = 20.f * std::log10 (dsEnv + 1e-9f);
        const float over = dB - thr;
        const float gdB = over > 0.f ? -juce::jmin (over * amt * 1.5f, 15.f) : 0.f;
        const float g = std::pow (10.f, gdB / 20.f);

        L[i] = (L[i] - hL) + hL * g;
        R[i] = (R[i] - hR) + hR * g;
    }
}

void VocalForgeProcessor::runComp (juce::AudioBuffer<float>& buffer)
{
    comp.setThreshold (get ("cmp_thr"));
    comp.setRatio (get ("cmp_ratio"));
    comp.setAttack (get ("cmp_att"));
    comp.setRelease (get ("cmp_rel"));

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    comp.process (ctx);
    buffer.applyGain (juce::Decibels::decibelsToGain (get ("cmp_gain")));
}

void VocalForgeProcessor::runDrive (float* L, float* R, int n)
{
    const float amt = get ("drv_amt"), mix = get ("drv_mix");
    const float k = 1.f + amt * 18.f;
    const float bias = 0.12f * amt;
    const float tb = std::tanh (bias);
    const float norm = 1.f / std::pow (k, 0.4f);

    float* io[2] = { L, R };
    for (auto* p : io)
        for (int i = 0; i < n; ++i)
        {
            const float x = p[i];
            const float w = (std::tanh (k * x + bias) - tb) * norm;
            p[i] = x * (1.f - mix) + w * mix;
        }
}

void VocalForgeProcessor::runDouble (float* L, float* R, int n)
{
    const float mix = get ("dbl_mix"), width = get ("dbl_width");
    const float a = 0.5f + 0.5f * width, b = 0.5f - 0.5f * width;

    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        dbl.pushSample (0, m);
        dbl.pushSample (1, m);

        const float t0 = (22.f + 1.5f * std::sin (twoPi * dblPh0)) * 0.001f * fs;
        const float t1 = (31.f + 1.5f * std::sin (twoPi * dblPh1)) * 0.001f * fs;
        const float d0 = dbl.popSample (0, t0);
        const float d1 = dbl.popSample (1, t1);

        dblPh0 += 0.37f / fs; if (dblPh0 >= 1.f) dblPh0 -= 1.f;
        dblPh1 += 0.51f / fs; if (dblPh1 >= 1.f) dblPh1 -= 1.f;

        L[i] += mix * 0.8f * (d0 * a + d1 * b);
        R[i] += mix * 0.8f * (d1 * a + d0 * b);
    }
}

void VocalForgeProcessor::runChorus (juce::AudioBuffer<float>& buffer)
{
    chorus.setRate (get ("cho_rate"));
    chorus.setDepth (get ("cho_depth"));
    chorus.setCentreDelay (8.f);
    chorus.setFeedback (0.f);
    chorus.setMix (get ("cho_mix"));

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    chorus.process (ctx);
}

void VocalForgeProcessor::runGhost (float* L, float* R, int n)
{
    const float mix = get ("gho_mix");
    const int len = juce::jlimit (64, ghostSize - 4, (int) (get ("gho_time") * 0.001f * fs));
    if (len != ghostLen) { ghostLen = len; gPhA = 0; gPhB = len / 2; }

    float* io[2] = { L, R };
    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) ghostBuf[(size_t) ch][(size_t) ghostW] = io[ch][i];

        if (gPhA == 0) gStartA = ghostW;
        if (gPhB == 0) gStartB = ghostW;

        const float wA = 0.5f - 0.5f * std::cos (twoPi * (float) gPhA / (float) ghostLen);
        const float wB = 0.5f - 0.5f * std::cos (twoPi * (float) gPhB / (float) ghostLen);
        const int iA = ((gStartA - gPhA) % ghostSize + ghostSize) % ghostSize;
        const int iB = ((gStartB - gPhB) % ghostSize + ghostSize) % ghostSize;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& b = ghostBuf[(size_t) ch];
            io[ch][i] += mix * (b[(size_t) iA] * wA + b[(size_t) iB] * wB);
        }

        gPhA = (gPhA + 1) % ghostLen;
        gPhB = (gPhB + 1) % ghostLen;
        ghostW = (ghostW + 1) % ghostSize;
    }
}

void VocalForgeProcessor::runDelay (float* L, float* R, int n)
{
    dlyTime.setTargetValue (get ("dly_time"));
    const float fb = get ("dly_fb"), mix = get ("dly_mix");
    const float lpC = 1.f - std::exp (-twoPi * 4000.f / fs);

    for (int i = 0; i < n; ++i)
    {
        const float t = dlyTime.getNextValue() * 0.001f * fs;
        const float mono = 0.5f * (L[i] + R[i]);

        dlyLp[0] += lpC * (dlyPrev[1] - dlyLp[0]);
        dlyLp[1] += lpC * (dlyPrev[0] - dlyLp[1]);

        dly.pushSample (0, mono + dlyLp[0] * fb);   // ping-pong
        dly.pushSample (1, dlyLp[1] * fb);
        const float y0 = dly.popSample (0, t);
        const float y1 = dly.popSample (1, t);
        dlyPrev[0] = y0; dlyPrev[1] = y1;

        L[i] += mix * y0;
        R[i] += mix * y1;
    }
}

void VocalForgeProcessor::runReverb (float* L, float* R, int n)
{
    juce::Reverb::Parameters p;
    p.roomSize   = get ("rev_size");
    p.damping    = get ("rev_damp");
    p.wetLevel   = get ("rev_mix") * 0.3f;
    p.dryLevel   = 0.5f;          // juce::Reverb doubles the dry level internally
    p.width      = 1.f;
    p.freezeMode = 0.f;
    reverb.setParameters (p);
    reverb.processStereo (L, R, n);
}

void VocalForgeProcessor::runLimit (juce::AudioBuffer<float>& buffer)
{
    limiter.setThreshold (get ("lim_ceil"));
    limiter.setRelease (60.f);
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    limiter.process (ctx);
}

// ============================================================================
juce::AudioProcessorEditor* VocalForgeProcessor::createEditor() { return new VocalForgeEditor (*this); }

void VocalForgeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void VocalForgeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalForgeProcessor(); }
