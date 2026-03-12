#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>

struct MidiTrail { int note; float y; float height; bool active; };

class InteractiveCanvas : public juce::Component, public juce::Timer
{
public:
    InteractiveCanvas(VisualEQAudioProcessor& p);
    ~InteractiveCanvas() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void timerCallback() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    VisualEQAudioProcessor& processor;
    int draggingBand = -1;
    int hoveredBand = -1;
    int selectedBand = -1; 

    float eqHeight = 400.0f;
    float topMargin = 60.0f; 

    int scaleModeIndex = 1; 
    const float scaleModes[3] = { 6.0f, 12.0f, 30.0f }; 
    const float analyzerFloorModes[3] = { -60.0f, -90.0f, -120.0f }; 
    int speedModeIndex = 1; 
    const float smoothFactors[3] = { 0.20f, 0.65f, 0.90f }; 
    const float peakDecays[3]    = { 1.00f, 0.20f, 0.02f }; 
    int routingModeIndex = 2; 

    bool isStateA = true;
    bool showPianoRoll = false; 
    bool showMidi = false; 
    bool isDrawingMode = false;
    
    juce::Path userDrawnPath;
    std::vector<juce::Point<float>> userDrawnPoints;
    void matchCurveToDrawnPoints();

    float stateA_F[8], stateA_G[8], stateA_Q[8], stateA_T[8], stateA_ON[8];
    float stateB_F[8], stateB_G[8], stateB_Q[8], stateB_T[8], stateB_ON[8];
    std::vector<MidiTrail> midiTrails;

    juce::Rectangle<int> btn6dB, btn12dB, btn30dB;
    juce::Rectangle<int> btnFast, btnNorm, btnSmooth;
    juce::Rectangle<int> btnIn, btnOut, btnBoth;
    juce::Rectangle<int> btnA, btnB; 
    juce::Rectangle<int> btnAxis, btnAutoGain, btnMidi, btnDraw; 

    enum DragMode { DragNone, DragFreq, DragGain, DragQ, DragThr, DragDyn, DragAtt, DragRel };
    DragMode currentDragMode = DragNone;
    float dragStartValue = 0.0f;
    juce::Rectangle<int> rectFreq, rectGain, rectQ, rectThr, rectDyn, rectAtt, rectRel;

    float freqToX(float freq);
    float xToFreq(float x);
    float gainToY(float gain);
    float yToGain(float y);
    void setParameter(const juce::String& paramID, float newValue);
    void saveCurrentStateTo(bool savingToA);
    void loadStateFrom(bool loadingFromA);

    void showContextMenu(int band); 
    int getBandAtPosition(juce::Point<float> pos); 
    juce::String getNoteName(float freq);

    juce::dsp::FFT forwardFFT { VisualEQAudioProcessor::fftOrder };
    juce::dsp::WindowingFunction<float> window { VisualEQAudioProcessor::fftSize, juce::dsp::WindowingFunction<float>::hann };
    
    std::array<float, VisualEQAudioProcessor::fftSize / 2> smoothedPre;
    std::array<float, VisualEQAudioProcessor::fftSize / 2> smoothedPost;
    std::array<float, VisualEQAudioProcessor::fftSize / 2> peakDataPost;
};

class VisualEQAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    VisualEQAudioProcessorEditor (VisualEQAudioProcessor&);
    ~VisualEQAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    VisualEQAudioProcessor& audioProcessor;
    InteractiveCanvas canvas;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VisualEQAudioProcessorEditor)
};