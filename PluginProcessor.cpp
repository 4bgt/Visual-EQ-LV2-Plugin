#include "PluginProcessor.h"
#include "PluginEditor.h"

VisualEQAudioProcessor::VisualEQAudioProcessor()
    : AudioProcessor (BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    for (int i = 0; i < 8; ++i) {
        juce::String id = juce::String(i + 1);
        fParam[i]   = apvts.getRawParameterValue("F" + id);
        gParam[i]   = apvts.getRawParameterValue("G" + id);
        qParam[i]   = apvts.getRawParameterValue("Q" + id);
        tParam[i]   = apvts.getRawParameterValue("T" + id);
        onParam[i]  = apvts.getRawParameterValue("ON" + id);
        thrParam[i] = apvts.getRawParameterValue("THR" + id);
        dynParam[i] = apvts.getRawParameterValue("DYN" + id);
        attParam[i] = apvts.getRawParameterValue("ATT" + id);
        relParam[i] = apvts.getRawParameterValue("REL" + id);
        currentDynGain[i].store(0.0f);
    }
    autoGainParam = apvts.getRawParameterValue("AUTOGAIN");
    for (int i = 0; i < 128; ++i) isNoteOn[i].store(false);
}

VisualEQAudioProcessor::~VisualEQAudioProcessor() {}

void VisualEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32)samplesPerBlock, 1 };
    for (int i = 0; i < 8; ++i) { 
        leftFilters[i].prepare(spec); 
        rightFilters[i].prepare(spec); 
        sidechainFilters[i].prepare(spec);
    }
    soloFilterLeft.prepare(spec); soloFilterRight.prepare(spec);
    
    std::fill(fifoPre.begin(), fifoPre.end(), 0.0f);
    std::fill(fifoPost.begin(), fifoPost.end(), 0.0f);
    currentAutoGain = 1.0f;
}

void VisualEQAudioProcessor::releaseResources() {}
bool VisualEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const { return true; }

void VisualEQAudioProcessor::updateFilters()
{
    double sr = getSampleRate();
    if (sr <= 0) return;

    if (isSoloing.load()) {
        auto soloCoeffs = juce::dsp::IIR::Coefficients<float>::makeBandPass(sr, soloFreq.load(), soloQ.load()); 
        soloFilterLeft.coefficients = soloCoeffs; soloFilterRight.coefficients = soloCoeffs;
    }
}

double VisualEQAudioProcessor::getMagnitudeForFrequency(double frequency)
{
    double sr = getSampleRate();
    if (sr <= 0) return 1.0;
    double mag = 1.0;
    for (int i = 0; i < 8; ++i) {
        if (onParam[i]->load() > 0.5f && leftFilters[i].coefficients != nullptr) mag *= leftFilters[i].coefficients->getMagnitudeForFrequency(frequency, sr);
    }
    return mag;
}

void VisualEQAudioProcessor::pushNextSampleIntoFifo(float samplePre, float samplePost) noexcept
{
    if (fifoIndex == fftSize) {
        if (!nextFFTBlockReady.load()) {
            std::fill(fftDataPre.begin(), fftDataPre.end(), 0.0f);
            std::fill(fftDataPost.begin(), fftDataPost.end(), 0.0f);
            std::copy(fifoPre.begin(), fifoPre.end(), fftDataPre.begin());
            std::copy(fifoPost.begin(), fifoPost.end(), fftDataPost.begin());
            nextFFTBlockReady.store(true);
        }
        fifoIndex = 0;
    }
    fifoPre[(size_t)fifoIndex] = samplePre;
    fifoPost[(size_t)fifoIndex] = samplePost;
    fifoIndex++;
}

void VisualEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    double sr = getSampleRate();
    
    for (const auto metadata : midiMessages) {
        auto msg = metadata.getMessage();
        if (msg.isNoteOn()) isNoteOn[msg.getNoteNumber()].store(true);
        else if (msg.isNoteOff()) isNoteOn[msg.getNoteNumber()].store(false);
        else if (msg.isAllNotesOff()) for (int i=0; i<128; ++i) isNoteOn[i].store(false);
    }

    updateFilters(); 
    int numChannels = buffer.getNumChannels();
    int numSamples = buffer.getNumSamples();

    preEQBuffer.setSize(numChannels, numSamples, false, false, true);
    preEQBuffer.copyFrom(0, 0, buffer.getReadPointer(0), numSamples);

    auto getCoefficients = [sr](float f, float q, float g, int type) -> juce::dsp::IIR::Coefficients<float>::Ptr {
        float gain = juce::Decibels::decibelsToGain(g);
        switch(type) {
            case 0: return juce::dsp::IIR::Coefficients<float>::makeHighPass(sr, f, q);
            case 1: return juce::dsp::IIR::Coefficients<float>::makeLowShelf(sr, f, q, gain);
            case 2: return juce::dsp::IIR::Coefficients<float>::makePeakFilter(sr, f, q, gain);
            case 3: return juce::dsp::IIR::Coefficients<float>::makeHighShelf(sr, f, q, gain);
            case 4: return juce::dsp::IIR::Coefficients<float>::makeLowPass(sr, f, q);
            default: return juce::dsp::IIR::Coefficients<float>::makePeakFilter(sr, f, q, gain);
        }
    };

    auto* readL = preEQBuffer.getReadPointer(0);
    for (int i = 0; i < 8; ++i) {
        if (onParam[i]->load() > 0.5f) {
            float f = fParam[i]->load();
            float baseGain = gParam[i]->load();
            float dynRange = dynParam[i]->load();
            
            float targetDynGain = 0.0f;
            float currentDyn = currentDynGain[i].load();

            if (std::abs(dynRange) > 0.1f) {
                sidechainFilters[i].coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass(sr, f, 1.0f);
                float blockPeak = 0.0f;
                for (int s = 0; s < numSamples; ++s) {
                    float scSample = sidechainFilters[i].processSample(readL[s]);
                    if (std::abs(scSample) > blockPeak) blockPeak = std::abs(scSample);
                }
                
                float peakDb = juce::Decibels::gainToDecibels(blockPeak, -120.0f);
                float thr = thrParam[i]->load();
                
                if (peakDb > thr) {
                    float over = peakDb - thr;
                    float ratio = 0.5f; 
                    if (dynRange < 0) targetDynGain = juce::jmax(- (over * ratio), dynRange); 
                    else targetDynGain = juce::jmin((over * ratio), dynRange);
                }
                
                float timeConst = (std::abs(targetDynGain) > std::abs(currentDyn)) ? attParam[i]->load() : relParam[i]->load();
                float alpha = std::exp(-1000.0f / (timeConst * sr)); 
                currentDyn = currentDyn * alpha + targetDynGain * (1.0f - alpha);
            } else {
                currentDyn = 0.0f; 
            }

            currentDynGain[i].store(currentDyn); // Push to UI!
            auto coeffs = getCoefficients(f, qParam[i]->load(), baseGain + currentDyn, (int)tParam[i]->load());
            leftFilters[i].coefficients = coeffs; rightFilters[i].coefficients = coeffs;
        }
    }

    auto* leftWrite = buffer.getWritePointer(0);
    auto* rightWrite = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;
    bool solo = isSoloing.load();

    for (int s = 0; s < numSamples; ++s) {
        float l = leftWrite[s];
        float r = rightWrite ? rightWrite[s] : l;

        if (solo) {
            l = soloFilterLeft.processSample(l);
            if (rightWrite) r = soloFilterRight.processSample(r);
        } else {
            for (int i = 0; i < 8; ++i) {
                if (onParam[i]->load() > 0.5f) {
                    l = leftFilters[i].processSample(l);
                    if (rightWrite) r = rightFilters[i].processSample(r);
                }
            }
        }
        leftWrite[s] = l;
        if (rightWrite) rightWrite[s] = r;
    }

    float rmsIn = preEQBuffer.getRMSLevel(0, 0, numSamples);
    float rmsOut = buffer.getRMSLevel(0, 0, numSamples);
    if (autoGainParam->load() > 0.5f && rmsOut > 0.0001f && rmsIn > 0.0001f) {
        float targetGain = juce::jlimit(0.1f, 10.0f, rmsIn / rmsOut); 
        if (forceGainSnap.load()) { currentAutoGain = targetGain; forceGainSnap.store(false); } 
        else currentAutoGain += (targetGain - currentAutoGain) * 0.02f;
    } else {
        if (forceGainSnap.load()) forceGainSnap.store(false);
        currentAutoGain += (1.0f - currentAutoGain) * 0.02f;
    }
    buffer.applyGain(currentAutoGain); 

    auto* preReader = preEQBuffer.getReadPointer(0);
    auto* postReader = buffer.getReadPointer(0);
    for (int i = 0; i < numSamples; ++i) pushNextSampleIntoFifo(preReader[i], postReader[i]);
}

juce::AudioProcessorValueTreeState::ParameterLayout VisualEQAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::NormalisableRange<float> freqRange(20.0f, 20000.0f, 1.0f, 0.3f);
    juce::NormalisableRange<float> qRange(0.1f, 10.0f, 0.01f, 0.3f); 
    juce::StringArray types = {"High Pass", "Low Shelf", "Bell", "High Shelf", "Low Pass"};

    for (int i = 1; i <= 8; ++i) {
        juce::String id = juce::String(i);
        bool isDefaultOn = (i <= 3);
        int defaultType = (i == 1) ? 1 : ((i == 2) ? 2 : 3); 
        float defaultFreq = (i == 1) ? 100.0f : ((i == 2) ? 1000.0f : 8000.0f);

        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"F"+id, 1}, "Freq "+id, freqRange, defaultFreq));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"G"+id, 1}, "Gain "+id, -24.0f, 24.0f, 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"Q"+id, 1}, "Q "+id, qRange, 0.707f));
        layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"T"+id, 1}, "Type "+id, types, defaultType));
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"ON"+id, 1}, "On "+id, isDefaultOn)); 
        
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"THR"+id, 1}, "Thr "+id, -60.0f, 0.0f, -24.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"DYN"+id, 1}, "Dyn "+id, -18.0f, 18.0f, 0.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"ATT"+id, 1}, "Att "+id, 1.0f, 100.0f, 20.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"REL"+id, 1}, "Rel "+id, 10.0f, 500.0f, 100.0f));
    }
    
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"AUTOGAIN", 1}, "Auto Gain", false)); 
    return layout;
}

juce::AudioProcessorEditor* VisualEQAudioProcessor::createEditor() { return new VisualEQAudioProcessorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VisualEQAudioProcessor(); }