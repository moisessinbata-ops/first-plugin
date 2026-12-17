#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <NAM/dsp.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

class NamRackProcessor : public juce::AudioProcessor
{
public:
    NamRackProcessor();
    ~NamRackProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NAM Rack"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- Modelo NAM ---
    void loadModel (const juce::File& file);   // asíncrono
    void clearModel();
    juce::String getModelStatus() const;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void processChunk (juce::AudioBuffer<float>&, int start, int n);
    void updateParameters();
    void setStatus (const juce::String&);

    // Parámetros (punteros cacheados)
    std::atomic<float> *pInGain, *pOutGain, *pEqOn;
    std::array<std::atomic<float>*, 4> pEqF, pEqG, pEqQ;
    std::atomic<float> *pDlyOn, *pDlyTime, *pDlyFb, *pDlyTone, *pDlyMix, *pDlyPP;
    std::atomic<float> *pRevOn, *pRevRoom, *pRevDamp, *pRevWidth, *pRevMix;

    // Estado DSP
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int> maxBlock { 512 };

    std::unique_ptr<nam::DSP> model;
    juce::SpinLock modelLock;
    std::vector<NAM_SAMPLE> monoIn, monoOut;

    std::array<juce::dsp::IIR::Filter<float>, 4> eq;
    std::array<float, 4> lastF {}, lastG {}, lastQ {};

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delay { 192000 * 3 };
    float lpState[2] { 0.f, 0.f };
    float maxDelaySamples = 1.f;
    juce::dsp::Reverb reverb;

    juce::AudioBuffer<float> dryBuf, delayBuf, reverbBuf;

    juce::SmoothedValue<float> inGain, outGain, dlyMix, revMix, dlyMs;

    // Estado/ruta (compartido con el hilo de carga y la UI)
    mutable juce::CriticalSection statusLock;
    juce::String status { "Sin modelo cargado" };
    juce::String modelPath;

    juce::ThreadPool loader { 1 };   // declarar al final: se destruye primero

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamRackProcessor)
};
