#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <NAM/get_dsp.h>
#include <filesystem>

using APVTS = juce::AudioProcessorValueTreeState;
static const char* kBands[4] = { "lo", "p1", "p2", "hi" };

//==============================================================================
APVTS::ParameterLayout NamRackProcessor::createLayout()
{
    using NR = juce::NormalisableRange<float>;
    using PF = juce::AudioParameterFloat;
    using PB = juce::AudioParameterBool;
    using PID = juce::ParameterID;

    APVTS::ParameterLayout l;
    auto addF = [&] (const juce::String& id, const juce::String& name, NR r, float def)
    { l.add (std::make_unique<PF> (PID { id, 1 }, name, r, def)); };
    auto addB = [&] (const juce::String& id, const juce::String& name, bool def)
    { l.add (std::make_unique<PB> (PID { id, 1 }, name, def)); };

    addF ("in_gain",  "Input Gain (dB)",  NR (-24.f, 24.f, 0.1f), 0.f);
    addF ("out_gain", "Output Gain (dB)", NR (-24.f, 24.f, 0.1f), 0.f);

    // EQ: low shelf, 2 peaks, high shelf
    addB ("eq_on", "EQ On", true);
    const float defF[4] = { 100.f, 400.f, 2500.f, 8000.f };
    const float defQ[4] = { 0.707f, 1.f, 1.f, 0.707f };
    const char* names[4] = { "Low Shelf", "Peak 1", "Peak 2", "High Shelf" };
    for (int b = 0; b < 4; ++b)
    {
        juce::String id = juce::String ("eq_") + kBands[b];
        addF (id + "_f", juce::String (names[b]) + " Freq", NR (20.f, 20000.f, 0.01f, 0.3f), defF[b]);
        addF (id + "_g", juce::String (names[b]) + " Gain (dB)", NR (-18.f, 18.f, 0.1f), 0.f);
        addF (id + "_q", juce::String (names[b]) + " Q", NR (0.1f, 10.f, 0.01f, 0.5f), defQ[b]);
    }

    // Delay
    addB ("dly_on", "Delay On", true);
    addF ("dly_time", "Delay Time (ms)", NR (1.f, 2000.f, 0.1f, 0.4f), 380.f);
    addF ("dly_fb",   "Delay Feedback", NR (0.f, 0.95f, 0.001f), 0.35f);
    addF ("dly_tone", "Delay Tone (Hz)", NR (500.f, 16000.f, 1.f, 0.4f), 5000.f);
    addF ("dly_mix",  "Delay Mix", NR (0.f, 1.f, 0.001f), 0.25f);
    addB ("dly_pp",   "Delay Ping-Pong", false);

    // Reverb
    addB ("rev_on", "Reverb On", true);
    addF ("rev_room",  "Reverb Room", NR (0.f, 1.f, 0.001f), 0.5f);
    addF ("rev_damp",  "Reverb Damping", NR (0.f, 1.f, 0.001f), 0.5f);
    addF ("rev_width", "Reverb Width", NR (0.f, 1.f, 0.001f), 1.f);
    addF ("rev_mix",   "Reverb Mix", NR (0.f, 1.f, 0.001f), 0.2f);
    return l;
}

//==============================================================================
NamRackProcessor::NamRackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto P = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pInGain = P ("in_gain");
    pOutGain = P ("out_gain");
    pEqOn = P ("eq_on");
    for (int b = 0; b < 4; ++b)
    {
        juce::String id = juce::String ("eq_") + kBands[b];
        pEqF[(size_t) b] = P (id + "_f");
        pEqG[(size_t) b] = P (id + "_g");
        pEqQ[(size_t) b] = P (id + "_q");
    }
    pDlyOn = P ("dly_on");     pDlyTime = P ("dly_time"); pDlyFb = P ("dly_fb");
    pDlyTone = P ("dly_tone"); pDlyMix = P ("dly_mix");   pDlyPP = P ("dly_pp");
    pRevOn = P ("rev_on");     pRevRoom = P ("rev_room"); pRevDamp = P ("rev_damp");
    pRevWidth = P ("rev_width"); pRevMix = P ("rev_mix");
}

NamRackProcessor::~NamRackProcessor()
{
    loader.removeAllJobs (true, 5000);
}

bool NamRackProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    const auto in = l.getMainInputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

//==============================================================================
void NamRackProcessor::prepareToPlay (double sr, int block)
{
    block = juce::jmax (1, block);
    sampleRate = sr;
    maxBlock = block;

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };

    monoIn.assign ((size_t) block, 0);
    monoOut.assign ((size_t) block, 0);
    dryBuf.setSize (2, block);
    delayBuf.setSize (2, block);
    reverbBuf.setSize (2, block);

    for (auto& f : eq) f.reset();
    lastF.fill (-1.f); lastG.fill (-1000.f); lastQ.fill (-1.f);

    maxDelaySamples = (float) juce::jmin (sr * 2.05, 192000.0 * 3.0 - 4.0);
    delay.setMaximumDelayInSamples ((int) maxDelaySamples + 2);
    delay.prepare (spec);
    delay.reset();
    lpState[0] = lpState[1] = 0.f;

    reverb.prepare (spec);
    reverb.reset();

    inGain.reset (sr, 0.02);  inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pInGain->load()));
    outGain.reset (sr, 0.02); outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutGain->load()));
    dlyMix.reset (sr, 0.02);  dlyMix.setCurrentAndTargetValue (0.f);
    revMix.reset (sr, 0.02);  revMix.setCurrentAndTargetValue (0.f);
    dlyMs.reset (sr, 0.08);   dlyMs.setCurrentAndTargetValue (pDlyTime->load());

    // Reajustar el modelo NAM a la nueva frecuencia / tamaño de bloque
    const juce::SpinLock::ScopedLockType sl (modelLock);
    if (model != nullptr)
        model->Reset (sr, block);
}

//==============================================================================
void NamRackProcessor::updateParameters()
{
    const double sr = sampleRate.load();

    inGain.setTargetValue (juce::Decibels::decibelsToGain (pInGain->load()));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pOutGain->load()));
    dlyMix.setTargetValue (pDlyOn->load() > 0.5f ? pDlyMix->load() : 0.f);
    revMix.setTargetValue (pRevOn->load() > 0.5f ? pRevMix->load() : 0.f);
    dlyMs.setTargetValue (pDlyTime->load());

    // EQ: solo recalcula coeficientes si cambió algo
    for (size_t b = 0; b < 4; ++b)
    {
        const float f = juce::jlimit (20.f, (float) (sr * 0.45), pEqF[b]->load());
        const float g = pEqG[b]->load();
        const float q = pEqQ[b]->load();
        if (f == lastF[b] && g == lastG[b] && q == lastQ[b])
            continue;
        lastF[b] = f; lastG[b] = g; lastQ[b] = q;
        const float gain = juce::Decibels::decibelsToGain (g);
        if (b == 0)      eq[b].coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf (sr, f, q, gain);
        else if (b == 3) eq[b].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, f, q, gain);
        else             eq[b].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, f, q, gain);
    }

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = pRevRoom->load();
    rp.damping = pRevDamp->load();
    rp.width = pRevWidth->load();
    rp.wetLevel = 1.f;     // la mezcla se controla fuera (en paralelo)
    rp.dryLevel = 0.f;
    rp.freezeMode = 0.f;
    reverb.setParameters (rp);
}

void NamRackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int maxB = maxBlock.load();

    updateParameters();
    for (int pos = 0; pos < total; pos += maxB)
        processChunk (buffer, pos, juce::jmin (maxB, total - pos));
}

void NamRackProcessor::processChunk (juce::AudioBuffer<float>& buf, int start, int n)
{
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const double sr = sampleRate.load();

    // 1) Entrada -> mono con ganancia de entrada
    for (int i = 0; i < n; ++i)
    {
        float s = 0.f;
        for (int c = 0; c < numIn; ++c)
            s += buf.getReadPointer (c)[start + i];
        s /= (float) juce::jmax (1, numIn);
        monoIn[(size_t) i] = (NAM_SAMPLE) (s * inGain.getNextValue());
    }

    // 2) Modelo NAM (si el hilo de carga está cambiando el modelo, pasa directo ese bloque)
    bool processed = false;
    {
        const juce::SpinLock::ScopedTryLockType sl (modelLock);
        if (sl.isLocked() && model != nullptr)
        {
            model->process (monoIn.data(), monoOut.data(), n);
            processed = true;
        }
    }
    if (! processed)
        std::copy (monoIn.begin(), monoIn.begin() + n, monoOut.begin());

    // 3) EQ paramétrico + ganancia de salida -> señal "dry" estéreo
    const bool eqOn = pEqOn->load() > 0.5f;
    float* dL = dryBuf.getWritePointer (0);
    float* dR = dryBuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        float x = (float) monoOut[(size_t) i];
        if (eqOn)
            for (auto& f : eq)
                x = f.processSample (x);
        x *= outGain.getNextValue();
        dL[i] = dR[i] = x;
    }

    // 4) DELAY (rama paralela, alimentado por la señal dry)
    float* wL = delayBuf.getWritePointer (0);
    float* wR = delayBuf.getWritePointer (1);
    {
        const float fb = juce::jlimit (0.f, 0.95f, pDlyFb->load());
        const bool pp = pDlyPP->load() > 0.5f;
        const float a = std::exp (-juce::MathConstants<float>::twoPi * pDlyTone->load() / (float) sr);

        for (int i = 0; i < n; ++i)
        {
            const float d = juce::jlimit (1.f, maxDelaySamples, dlyMs.getNextValue() * 0.001f * (float) sr);
            const float dl = delay.popSample (0, d, true);
            const float dr = delay.popSample (1, d, true);

            lpState[0] = (1.f - a) * dl + a * lpState[0];
            lpState[1] = (1.f - a) * dr + a * lpState[1];
            const float fl = lpState[0], fr = lpState[1];
            const float in = dL[i];

            if (pp) { delay.pushSample (0, in + fb * fr); delay.pushSample (1, fb * fl); }
            else    { delay.pushSample (0, in + fb * fl); delay.pushSample (1, in + fb * fr); }

            wL[i] = dl;
            wR[i] = dr;
        }
    }

    // 5) REVERB (rama paralela, también alimentada por la señal dry)
    for (int c = 0; c < 2; ++c)
        reverbBuf.copyFrom (c, 0, dryBuf, c, 0, n);
    {
        juce::dsp::AudioBlock<float> block (reverbBuf);
        auto sub = block.getSubBlock (0, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> ctx (sub);
        reverb.process (ctx);
    }
    const float* rL = reverbBuf.getReadPointer (0);
    const float* rR = reverbBuf.getReadPointer (1);

    // 6) Suma: dry + delay*mix + reverb*mix
    for (int c = 2; c < numOut; ++c)
        buf.clear (c, start, n);

    float* o0 = buf.getWritePointer (0) + start;
    float* o1 = numOut > 1 ? buf.getWritePointer (1) + start : nullptr;
    for (int i = 0; i < n; ++i)
    {
        const float dm = dlyMix.getNextValue();
        const float rm = revMix.getNextValue();
        const float l = dL[i] + dm * wL[i] + rm * rL[i];
        const float r = dR[i] + dm * wR[i] + rm * rR[i];
        if (o1 != nullptr) { o0[i] = l; o1[i] = r; }
        else               { o0[i] = 0.5f * (l + r); }
    }
}

//==============================================================================
void NamRackProcessor::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (statusLock);
    status = s;
}

juce::String NamRackProcessor::getModelStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

void NamRackProcessor::clearModel()
{
    std::unique_ptr<nam::DSP> old;
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        old = std::move (model);
    }
    {
        const juce::ScopedLock sl (statusLock);
        modelPath = {};
    }
    setStatus ("Sin modelo cargado");
}

void NamRackProcessor::loadModel (const juce::File& file)
{
    {
        const juce::ScopedLock sl (statusLock);
        modelPath = file.getFullPathName();
    }
    setStatus ("Cargando " + file.getFileName() + "...");

    loader.addJob ([this, file]
    {
        try
        {
            const std::string u8 = file.getFullPathName().toStdString();
            std::filesystem::path p (std::u8string (u8.begin(), u8.end()));

            std::unique_ptr<nam::DSP> m = nam::get_dsp (p);
            if (m == nullptr)
                throw std::runtime_error ("modelo vacío");

            const double sr = sampleRate.load();
            m->Reset (sr, maxBlock.load());
            const double expected = m->GetExpectedSampleRate();

            std::unique_ptr<nam::DSP> old;
            {
                const juce::SpinLock::ScopedLockType sl (modelLock);
                old = std::move (model);
                model = std::move (m);
            }   // 'old' se destruye fuera del lock

            juce::String msg = file.getFileName();
            if (expected > 0.0 && std::abs (expected - sr) > 1.0)
                msg << "  (aviso: entrenado a " << juce::String (expected, 0)
                    << " Hz, el proyecto va a " << juce::String (sr, 0) << " Hz)";
            setStatus (msg);
        }
        catch (const std::exception& e)
        {
            setStatus ("Error al cargar: " + juce::String (e.what()));
        }
        catch (...)
        {
            setStatus ("Error desconocido al cargar el modelo");
        }
    });
}

//==============================================================================
void NamRackProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock sl (statusLock);
        state.setProperty ("namPath", modelPath, nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void NamRackProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (vt);
            const juce::File f (vt.getProperty ("namPath").toString());
            if (f.existsAsFile())
                loadModel (f);
        }
    }
}

juce::AudioProcessorEditor* NamRackProcessor::createEditor()
{
    return new NamRackEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NamRackProcessor();
}
