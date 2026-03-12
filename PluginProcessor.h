#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

class VisualEQAudioProcessor  : public juce::AudioProcessor
{
public:
    VisualEQAudioProcessor();
    ~VisualEQAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int index) override {}
    const juce::String getProgramName (int index) override { return "Default"; }
    void changeProgramName (int index, const juce::String& newName) override {}
    void getStateInformation (juce::MemoryBlock& destData) override {}
    void setStateInformation (const void* data, int sizeInBytes) override {}

    juce::AudioProcessorValueTreeState apvts;
    double getMagnitudeForFrequency(double frequency);

    static constexpr auto fftOrder = 11; 
    static constexpr auto fftSize  = 1 << fftOrder;
    
    std::array<float, fftSize * 2> fftDataPre;
    std::array<float, fftSize * 2> fftDataPost;
    std::atomic<bool> nextFFTBlockReady { false };

    std::atomic<bool> isSoloing { false };
    std::atomic<float> soloFreq { 1000.0f };
    std::atomic<float> soloQ { 8.0f }; 

    std::array<std::atomic<bool>, 128> isNoteOn; 
    std::atomic<bool> forceGainSnap { false };

    // --- NEW: V1.0 GHOST CURVE BRIDGE ---
    // The UI reads this to draw the live compression/expansion pumping!
    std::atomic<float> currentDynGain[8]; 

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void updateFilters();
    void pushNextSampleIntoFifo(float samplePre, float samplePost) noexcept;

    std::atomic<float>* fParam[8];
    std::atomic<float>* gParam[8];
    std::atomic<float>* qParam[8];
    std::atomic<float>* tParam[8];
    std::atomic<float>* onParam[8];
    
    std::atomic<float>* thrParam[8]; 
    std::atomic<float>* dynParam[8]; 
    std::atomic<float>* attParam[8]; 
    std::atomic<float>* relParam[8]; 
    std::atomic<float>* autoGainParam; 

    std::array<juce::dsp::IIR::Filter<float>, 8> leftFilters;
    std::array<juce::dsp::IIR::Filter<float>, 8> rightFilters;
    std::array<juce::dsp::IIR::Filter<float>, 8> sidechainFilters; 
    juce::dsp::IIR::Filter<float> soloFilterLeft, soloFilterRight; 

    juce::AudioBuffer<float> preEQBuffer;
    std::array<float, fftSize> fifoPre;
    std::array<float, fftSize> fifoPost;
    int fifoIndex = 0;

    float currentAutoGain = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualEQAudioProcessor)
};