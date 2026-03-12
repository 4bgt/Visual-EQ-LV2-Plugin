#include "PluginProcessor.h"
#include "PluginEditor.h"

InteractiveCanvas::InteractiveCanvas(VisualEQAudioProcessor& p) : processor(p) 
{
    setOpaque(true); 
    std::fill(smoothedPre.begin(), smoothedPre.end(), -120.0f);
    std::fill(smoothedPost.begin(), smoothedPost.end(), -120.0f);
    std::fill(peakDataPost.begin(), peakDataPost.end(), -120.0f);
    
    saveCurrentStateTo(true);
    saveCurrentStateTo(false);
    startTimerHz(60); 
}

InteractiveCanvas::~InteractiveCanvas() { stopTimer(); }

float InteractiveCanvas::freqToX(float freq) { return getWidth() * juce::mapFromLog10(freq, 20.0f, 20000.0f); }
float InteractiveCanvas::xToFreq(float x) { return juce::mapToLog10(x / getWidth(), 20.0f, 20000.0f); }
float InteractiveCanvas::gainToY(float gain) { return juce::jmap(gain, scaleModes[scaleModeIndex], -scaleModes[scaleModeIndex], topMargin, eqHeight); } 
float InteractiveCanvas::yToGain(float y) { return juce::jmap(y, topMargin, eqHeight, scaleModes[scaleModeIndex], -scaleModes[scaleModeIndex]); }

juce::String InteractiveCanvas::getNoteName(float freq) {
    if (freq < 10.0f) return "";
    int midiNote = std::round(69.0f + 12.0f * std::log2(freq / 440.0f));
    juce::StringArray notes = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int noteIdx = midiNote % 12; if (noteIdx < 0) noteIdx += 12;
    return notes[noteIdx] + juce::String((midiNote / 12) - 1);
}

void InteractiveCanvas::saveCurrentStateTo(bool savingToA) {
    for(int i=0; i<8; i++) {
        juce::String id = juce::String(i+1);
        float f = processor.apvts.getRawParameterValue("F"+id)->load();
        float g = processor.apvts.getRawParameterValue("G"+id)->load();
        float q = processor.apvts.getRawParameterValue("Q"+id)->load();
        float t = processor.apvts.getRawParameterValue("T"+id)->load();
        float on = processor.apvts.getRawParameterValue("ON"+id)->load();
        if(savingToA) { stateA_F[i]=f; stateA_G[i]=g; stateA_Q[i]=q; stateA_T[i]=t; stateA_ON[i]=on; }
        else          { stateB_F[i]=f; stateB_G[i]=g; stateB_Q[i]=q; stateB_T[i]=t; stateB_ON[i]=on; }
    }
}
void InteractiveCanvas::loadStateFrom(bool loadingFromA) {
    processor.forceGainSnap.store(true); 
    for(int i=0; i<8; i++) {
        juce::String id = juce::String(i+1);
        if(loadingFromA) {
            setParameter("F"+id, stateA_F[i]); setParameter("G"+id, stateA_G[i]); setParameter("Q"+id, stateA_Q[i]); setParameter("T"+id, stateA_T[i]); setParameter("ON"+id, stateA_ON[i]);
        } else {
            setParameter("F"+id, stateB_F[i]); setParameter("G"+id, stateB_G[i]); setParameter("Q"+id, stateB_Q[i]); setParameter("T"+id, stateB_T[i]); setParameter("ON"+id, stateB_ON[i]);
        }
    }
}

void InteractiveCanvas::matchCurveToDrawnPoints() {
    if (userDrawnPoints.size() < 10) return; 
    std::sort(userDrawnPoints.begin(), userDrawnPoints.end(), [](const juce::Point<float>& a, const juce::Point<float>& b) { return a.x < b.x; });
    
    float minX = userDrawnPoints.front().x;
    float maxX = userDrawnPoints.back().x;
    float step = (maxX - minX) / 8.0f; 

    auto getYAtX = [&](float x) -> float {
        float nearestY = userDrawnPoints.front().y; float minDist = 99999.0f;
        for (auto& p : userDrawnPoints) { if (std::abs(p.x - x) < minDist) { minDist = std::abs(p.x - x); nearestY = p.y; } }
        return nearestY;
    };

    for (int i = 0; i < 8; i++) {
        float targetX = minX + (step * i) + (step * 0.5f); 
        float targetY = getYAtX(targetX);
        
        float leftY = getYAtX(targetX - (step * 0.3f));
        float rightY = getYAtX(targetX + (step * 0.3f));
        float dbCenter = yToGain(targetY);
        float dbLeft = yToGain(leftY);
        float dbRight = yToGain(rightY);
        
        float dbDelta = std::abs(dbCenter - dbLeft) + std::abs(dbCenter - dbRight);
        float estimatedQ = juce::jlimit(0.1f, 10.0f, 0.2f + (dbDelta * 0.4f));
        
        juce::String id = juce::String(i+1);
        setParameter("ON"+id, 1.0f);
        setParameter("F"+id, juce::jlimit(20.0f, 20000.0f, xToFreq(targetX)));
        setParameter("G"+id, juce::jlimit(-scaleModes[scaleModeIndex], scaleModes[scaleModeIndex], dbCenter));
        setParameter("Q"+id, estimatedQ); 
        setParameter("T"+id, 2.0f); 
    }
}

void InteractiveCanvas::resized() {
    eqHeight = getHeight() - 35.0f; 
    int w = getWidth();
    
    btnFast   = juce::Rectangle<int>(10, 10, 50, 24);
    btnNorm   = juce::Rectangle<int>(65, 10, 50, 24);
    btnSmooth = juce::Rectangle<int>(120, 10, 60, 24);

    int cx = (w / 2) - 150;
    btnIn   = juce::Rectangle<int>(cx, 10, 40, 24);
    btnBoth = juce::Rectangle<int>(cx + 45, 10, 50, 24);
    btnOut  = juce::Rectangle<int>(cx + 100, 10, 40, 24);
    btnA = juce::Rectangle<int>(cx + 160, 10, 30, 24);
    btnB = juce::Rectangle<int>(cx + 195, 10, 30, 24);

    btnDraw     = juce::Rectangle<int>(w - 380, 10, 50, 24); 
    btnAutoGain = juce::Rectangle<int>(w - 320, 10, 75, 24);
    btnMidi     = juce::Rectangle<int>(w - 235, 10, 45, 24);
    btnAxis     = juce::Rectangle<int>(w - 180, 10, 50, 24);

    btn6dB  = juce::Rectangle<int>(w - 120, 10, 35, 24);
    btn12dB = juce::Rectangle<int>(w - 80, 10, 35, 24);
    btn30dB = juce::Rectangle<int>(w - 40,  10, 35, 24);

    int ix = (w / 2) - 245;
    int iy = eqHeight - 65; 
    rectFreq  = juce::Rectangle<int>(ix, iy, 70, 50);
    rectGain  = juce::Rectangle<int>(ix + 70, iy, 70, 50);
    rectQ     = juce::Rectangle<int>(ix + 140, iy, 70, 50);
    rectThr   = juce::Rectangle<int>(ix + 210, iy, 70, 50);
    rectDyn   = juce::Rectangle<int>(ix + 280, iy, 70, 50);
    rectAtt   = juce::Rectangle<int>(ix + 350, iy, 70, 50);
    rectRel   = juce::Rectangle<int>(ix + 420, iy, 70, 50);
}

void InteractiveCanvas::timerCallback() {
    float scrollSpeed = 3.0f; 
    for (auto& trail : midiTrails) { trail.y -= scrollSpeed; if (trail.active) trail.height += scrollSpeed; }
    for (int i = 0; i < 128; ++i) {
        bool isOn = processor.isNoteOn[i].load();
        auto it = std::find_if(midiTrails.begin(), midiTrails.end(), [i](const MidiTrail& t) { return t.note == i && t.active; });
        if (isOn) { if (it == midiTrails.end()) midiTrails.push_back({i, eqHeight, 0.0f, true}); } 
        else { if (it != midiTrails.end()) it->active = false; }
    }
    midiTrails.erase(std::remove_if(midiTrails.begin(), midiTrails.end(), [&](const MidiTrail& t) { return t.y + t.height < topMargin; }), midiTrails.end());

    if (processor.nextFFTBlockReady.load()) {
        std::array<float, processor.fftSize * 2> rawPre = processor.fftDataPre;
        std::array<float, processor.fftSize * 2> rawPost = processor.fftDataPost;
        window.multiplyWithWindowingTable(rawPre.data(), processor.fftSize); forwardFFT.performFrequencyOnlyForwardTransform(rawPre.data());
        window.multiplyWithWindowingTable(rawPost.data(), processor.fftSize); forwardFFT.performFrequencyOnlyForwardTransform(rawPost.data());

        double sr = processor.getSampleRate(); if (sr <= 0.0) sr = 44100.0;
        float smoothFactor = smoothFactors[speedModeIndex];
        float peakDecay = peakDecays[speedModeIndex];
        float fftNorm = (float)processor.fftSize * 0.25f;

        for (size_t i = 1; i < processor.fftSize / 2; ++i) {
            float freq = (float)i * (float)sr / (float)processor.fftSize;
            if (freq < 15.0f || freq > 22000.0f) continue;
            float tilt = 3.0f * std::log2(freq / 1000.0f); 
            float levelPre = rawPre[i] / fftNorm; float dbPre = juce::Decibels::gainToDecibels(levelPre, -140.0f) + tilt; dbPre = juce::jmax(-120.0f, dbPre); 
            smoothedPre[i] = smoothedPre[i] * smoothFactor + dbPre * (1.0f - smoothFactor); 
            float levelPost = rawPost[i] / fftNorm; float dbPost = juce::Decibels::gainToDecibels(levelPost, -140.0f) + tilt; dbPost = juce::jmax(-120.0f, dbPost); 
            smoothedPost[i] = smoothedPost[i] * smoothFactor + dbPost * (1.0f - smoothFactor); 
            if (smoothedPost[i] > peakDataPost[i]) peakDataPost[i] = smoothedPost[i]; else peakDataPost[i] -= peakDecay; 
        }
        processor.nextFFTBlockReady.store(false);
    }
    repaint(); 
}

void InteractiveCanvas::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    float pianoHeight = 35.0f;
    double sr = processor.getSampleRate(); if (sr <= 0.0) sr = 44100.0;
    float currentMaxDb = scaleModes[scaleModeIndex];

    juce::ColourGradient bgGrad(juce::Colour(0xff181818), 0, topMargin, juce::Colour(0xff050505), 0, eqHeight, false);
    g.setGradientFill(bgGrad); g.fillRect(0.0f, topMargin, bounds.getWidth(), eqHeight - topMargin);
    g.setColour(juce::Colour(0xff121212)); g.fillRect(0.0f, 0.0f, bounds.getWidth(), topMargin);

    g.setColour(juce::Colours::white.withAlpha(0.6f)); g.setFont(juce::FontOptions(11.0f).withStyle("Bold"));
    g.drawText("SPECTRUM (dBFS)", 5, 42, 120, 20, juce::Justification::left);
    g.drawText("EQ GAIN (dB)", (int)bounds.getWidth() - 125, 42, 120, 20, juce::Justification::right);

    float majorFreqs[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    g.setColour(juce::Colours::white.withAlpha(0.03f));
    for (float f = 20; f < 100; f += 10) g.fillRect(freqToX(f), topMargin, 1.0f, eqHeight - topMargin);
    for (float f = 100; f < 1000; f += 100) g.fillRect(freqToX(f), topMargin, 1.0f, eqHeight - topMargin);
    for (float f = 1000; f < 10000; f += 1000) g.fillRect(freqToX(f), topMargin, 1.0f, eqHeight - topMargin);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    for (float f : majorFreqs) g.fillRect(freqToX(f), topMargin, 1.0f, eqHeight - topMargin);

    std::vector<float> eqDbLines;
    if (scaleModeIndex == 0)      eqDbLines = { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f }; 
    else if (scaleModeIndex == 1) eqDbLines = { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f };            
    else                          eqDbLines = { 30.0f, 15.0f, 0.0f, -15.0f, -30.0f };          
    g.setFont(juce::FontOptions(12.0f));
    for (float db : eqDbLines) {
        float y = gainToY(db);
        g.setColour(db == 0.0f ? juce::Colours::white.withAlpha(0.25f) : juce::Colours::white.withAlpha(0.05f));
        g.fillRect(0.0f, y, bounds.getWidth(), 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.4f));
        g.drawText(juce::String(db > 0 ? "+" : "") + juce::String(db, 0), (int)bounds.getWidth() - 35, (int)y - 10, 30, 20, juce::Justification::right);
    }

    float analyzerMaxDb = currentMaxDb; 
    float analyzerMinDb = analyzerFloorModes[scaleModeIndex]; 
    auto analyzerDbToY = [&](float db) { return juce::jmap(db, analyzerMaxDb, analyzerMinDb, topMargin, eqHeight); };

    float analyzerLines[] = { 0.0f, -18.0f, -36.0f, -54.0f, -72.0f };
    for (float db : analyzerLines) {
        if (db < analyzerMinDb || db > analyzerMaxDb) continue; 
        float y = analyzerDbToY(db);
        g.setColour(juce::Colours::white.withAlpha(0.3f));
        g.drawText(juce::String(db, 0), 5, (int)y - 10, 30, 20, juce::Justification::left);
    }

    if (showMidi) {
        g.saveState();
        g.reduceClipRegion(0, (int)topMargin, (int)bounds.getWidth(), (int)(eqHeight - topMargin));
        for (const auto& trail : midiTrails) {
            float x = freqToX(440.0f * std::pow(2.0f, (trail.note - 69.0f) / 12.0f));
            if (x > 0 && x < bounds.getWidth()) {
                g.setColour(juce::Colours::white.withAlpha(trail.active ? 0.35f : 0.08f));
                g.fillRect(juce::Rectangle<float>(x - 5.0f, std::max(topMargin, trail.y), 10.0f, std::min(trail.height, eqHeight - std::max(topMargin, trail.y))));
            }
        }
        g.restoreState();
    }

    auto drawAnalyzer = [&](std::array<float, processor.fftSize / 2>& data, juce::Colour color, float fillAlpha, bool drawOutline, float strokeWidth) {
        juce::Path p; bool started = false;
        float lastX = -999.0f; float lastY = -999.0f;
        for (size_t i = 1; i < processor.fftSize / 2; ++i) {
            float freq = (float)i * (float)sr / (float)processor.fftSize;
            if (freq < 15.0f || freq > 22000.0f) continue;
            float x = freqToX(freq); float y = analyzerDbToY(juce::jlimit(analyzerMinDb, analyzerMaxDb, data[i])); 
            if (!started) { p.startNewSubPath(x, y); started = true; lastX = x; lastY = y; } 
            else { 
                if (std::abs(x - lastX) >= 3.0f || std::abs(y - lastY) >= 3.0f) { p.lineTo(x, y); lastX = x; lastY = y; }
            }
        }
        if (started) {
            if (fillAlpha > 0.0f) {
                juce::Path filledP = p; filledP.lineTo(bounds.getWidth(), eqHeight); filledP.lineTo(0.0f, eqHeight); filledP.closeSubPath();
                g.setColour(color.withAlpha(fillAlpha * 0.8f)); g.fillPath(filledP);
            }
            if (drawOutline) { g.setColour(color); g.strokePath(p, juce::PathStrokeType(strokeWidth)); }
        }
    };
    
    if (routingModeIndex == 0 || routingModeIndex == 2) drawAnalyzer(smoothedPre, juce::Colours::crimson, 0.4f, true, 1.5f);  
    if (routingModeIndex == 1 || routingModeIndex == 2) {
        drawAnalyzer(smoothedPost, juce::Colours::dodgerblue, 0.25f, true, 2.0f); 
        drawAnalyzer(peakDataPost, juce::Colours::white.withAlpha(0.6f), 0.0f, true, 1.0f);
    }

    if (isDrawingMode && userDrawnPath.isEmpty() == false) {
        g.setColour(juce::Colours::deeppink); g.strokePath(userDrawnPath, juce::PathStrokeType(4.0f));
    }

    juce::Path responseCurve; juce::Path dynamicCurve; bool started = false;
    std::array<juce::dsp::IIR::Coefficients<float>::Ptr, 8> dynCoeffs;
    for (int i = 0; i < 8; ++i) {
        if (processor.apvts.getRawParameterValue("ON" + juce::String(i+1))->load() > 0.5f) {
            float f = processor.apvts.getRawParameterValue("F" + juce::String(i+1))->load();
            float baseGain = processor.apvts.getRawParameterValue("G" + juce::String(i+1))->load();
            float q = processor.apvts.getRawParameterValue("Q" + juce::String(i+1))->load();
            int t = (int)processor.apvts.getRawParameterValue("T" + juce::String(i+1))->load();
            float activeGain = baseGain + processor.currentDynGain[i].load(); 
            float realGain = juce::Decibels::decibelsToGain(activeGain);
            switch(t) {
                case 0: dynCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makeHighPass(sr, f, q); break;
                case 1: dynCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sr, f, q, realGain); break;
                case 2: dynCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sr, f, q, realGain); break;
                case 3: dynCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sr, f, q, realGain); break;
                case 4: dynCoeffs[i] = juce::dsp::IIR::Coefficients<float>::makeLowPass(sr, f, q); break;
            }
        }
    }

    int mathStep = juce::jmax(4, (int)bounds.getWidth() / 200);
    for (int x = 0; x < bounds.getWidth(); x += mathStep) { 
        double freq = xToFreq((float)x); 
        double mag = processor.getMagnitudeForFrequency(freq);
        float y = gainToY(juce::jlimit(-currentMaxDb, currentMaxDb, (float)juce::Decibels::gainToDecibels(mag)));
        
        double dynMag = 1.0;
        for (int i=0; i<8; i++) if (dynCoeffs[i] != nullptr) dynMag *= dynCoeffs[i]->getMagnitudeForFrequency(freq, sr);
        float dy = gainToY(juce::jlimit(-currentMaxDb, currentMaxDb, (float)juce::Decibels::gainToDecibels(dynMag)));

        if (!started) { responseCurve.startNewSubPath((float)x, y); dynamicCurve.startNewSubPath((float)x, dy); started = true; } 
        else { responseCurve.lineTo((float)x, y); dynamicCurve.lineTo((float)x, dy); }
    }
    
    juce::Path filledCurve = dynamicCurve; filledCurve.lineTo(bounds.getWidth(), eqHeight); filledCurve.lineTo(0.0f, eqHeight); filledCurve.closeSubPath();
    g.setColour(juce::Colours::cyan.withAlpha(0.12f)); g.fillPath(filledCurve);
    
    g.setColour(juce::Colours::cyan.withAlpha(0.6f)); g.strokePath(dynamicCurve, juce::PathStrokeType(1.5f));
    g.setColour(juce::Colours::cyan); g.strokePath(responseCurve, juce::PathStrokeType(3.0f));

    if (processor.isSoloing.load()) {
        juce::Path soloPath; bool sStarted = false;
        auto soloCoeffs = juce::dsp::IIR::Coefficients<float>::makeBandPass(sr, processor.soloFreq.load(), processor.soloQ.load());
        for (int x = 0; x < bounds.getWidth(); x += mathStep) {
            double freq = xToFreq((float)x); double mag = soloCoeffs->getMagnitudeForFrequency(freq, sr);
            float y = gainToY(juce::jlimit(-currentMaxDb, currentMaxDb, (float)juce::Decibels::gainToDecibels(mag)));
            if (!sStarted) { soloPath.startNewSubPath((float)x, y); sStarted = true; } else { soloPath.lineTo((float)x, y); }
        }
        g.setColour(juce::Colours::yellow); g.strokePath(soloPath, juce::PathStrokeType(2.0f));
    }

    g.setColour(showPianoRoll ? juce::Colour(0xffe6e6e6) : juce::Colour(0xff121212)); g.fillRect(0.0f, eqHeight, bounds.getWidth(), pianoHeight);
    
    if (showPianoRoll) {
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i <= 135; ++i) {
                int n = i % 12; bool isBlack = (n==1 || n==3 || n==6 || n==8 || n==10);
                if (pass == 0 && !isBlack) {
                    int prevW = i - 1; while(prevW >= 0 && (prevW%12==1 || prevW%12==3 || prevW%12==6 || prevW%12==8 || prevW%12==10)) prevW--;
                    int nextW = i + 1; while(nextW <= 135 && (nextW%12==1 || nextW%12==3 || nextW%12==6 || nextW%12==8 || nextW%12==10)) nextW++;
                    float xLeft = (prevW >= 0) ? (freqToX(440.0f * std::pow(2.0f, (i - 69.0f) / 12.0f)) + freqToX(440.0f * std::pow(2.0f, (prevW - 69.0f) / 12.0f))) / 2.0f : 0.0f;
                    float xRight = (nextW <= 135) ? (freqToX(440.0f * std::pow(2.0f, (i - 69.0f) / 12.0f)) + freqToX(440.0f * std::pow(2.0f, (nextW - 69.0f) / 12.0f))) / 2.0f : bounds.getWidth();
                    if (xRight < 0 || xLeft > bounds.getWidth()) continue;
                    if (processor.isNoteOn[i].load()) g.setColour(juce::Colours::cyan.withAlpha(0.9f)); else g.setColour(juce::Colours::white);
                    g.fillRect(xLeft, eqHeight, xRight - xLeft, pianoHeight);
                    g.setColour(juce::Colours::black.withAlpha(0.5f)); g.drawRect(xLeft, eqHeight, xRight - xLeft, pianoHeight, 1.0f);
                } else if (pass == 1 && isBlack) {
                    float cx = freqToX(440.0f * std::pow(2.0f, (i - 69.0f) / 12.0f));
                    if (cx < 0 || cx > bounds.getWidth()) continue;
                    float prevX = freqToX(440.0f * std::pow(2.0f, ((i-1) - 69.0f) / 12.0f));
                    float nextX = freqToX(440.0f * std::pow(2.0f, ((i+1) - 69.0f) / 12.0f));
                    float width = juce::jlimit(3.0f, 14.0f, (nextX - prevX) * 0.6f);
                    if (processor.isNoteOn[i].load()) { g.setColour(juce::Colours::cyan); g.fillRect(cx - width/2.0f, eqHeight, width, pianoHeight * 0.65f); } 
                    else { g.setColour(juce::Colour(0xff222222)); g.fillRect(cx - width/2.0f, eqHeight, width, pianoHeight * 0.65f); }
                    g.setColour(juce::Colours::black); g.drawRect(cx - width/2.0f, eqHeight, width, pianoHeight * 0.65f, 1.0f);
                }
            }
        }
    } else {
        g.setColour(juce::Colours::white.withAlpha(0.5f)); g.setFont(juce::FontOptions(11.0f));
        for (float f : majorFreqs) {
            float x = freqToX(f); juce::String label = (f >= 1000) ? juce::String(f/1000, 0) + "k" : juce::String(f, 0);
            g.drawText(label, (int)x - 15, (int)eqHeight + 8, 30, 20, juce::Justification::centred);
        }
    }

    // ==============================================================================
    // V1.0 NODE RENDERING & VISUALIZATIONS
    // ==============================================================================
    for (int i = 0; i < 8; ++i) {
        if (processor.apvts.getRawParameterValue("ON" + juce::String(i+1))->load() < 0.5f) continue; 
        float f = processor.apvts.getRawParameterValue("F" + juce::String(i+1))->load();
        float d = processor.apvts.getRawParameterValue("G" + juce::String(i+1))->load();
        float q = processor.apvts.getRawParameterValue("Q" + juce::String(i+1))->load();
        float thr = processor.apvts.getRawParameterValue("THR" + juce::String(i+1))->load();
        float dyn = processor.apvts.getRawParameterValue("DYN" + juce::String(i+1))->load();
        float att = processor.apvts.getRawParameterValue("ATT" + juce::String(i+1))->load();
        float rel = processor.apvts.getRawParameterValue("REL" + juce::String(i+1))->load();
        
        float x = freqToX(f); float y = gainToY(d);

        // V1.0 - REAL-TIME GAIN REDUCTION METER
        if (std::abs(dyn) > 0.1f) {
            float dynY = gainToY(d + dyn);
            g.setColour(juce::Colours::crimson.withAlpha(0.2f));
            g.fillRoundedRectangle(x - 4.0f, std::min(y, dynY), 8.0f, std::abs(y - dynY), 4.0f);
            
            float liveDyn = processor.currentDynGain[i].load();
            if (std::abs(liveDyn) > 0.05f) {
                float liveGRY = gainToY(d + liveDyn);
                g.setColour(juce::Colours::cyan.withAlpha(0.9f));
                g.fillRoundedRectangle(x - 2.0f, std::min(y, liveGRY), 4.0f, std::abs(y - liveGRY), 2.0f);
            }
        }

        // V1.0 - Q WIDTH HIGHLIGHT (Now triggers on Knob Drag too!)
        if (i == hoveredBand || i == draggingBand || (i == selectedBand && currentDragMode == DragQ)) {
            float width = 100.0f / q; 
            g.setColour(juce::Colours::white.withAlpha(0.15f)); g.fillEllipse(x - (width/2.0f), y - 12.0f, width, 24.0f);
            if (i == draggingBand && showPianoRoll) { g.setColour(juce::Colours::cyan.withAlpha(0.5f)); g.fillRect(x, y, 1.0f, bounds.getHeight() - y); }
        }

        // V1.0 - THRESHOLD TRIPWIRE
        if (i == selectedBand && currentDragMode == DragThr) {
            float thrY = analyzerDbToY(thr);
            g.setColour(juce::Colours::crimson.withAlpha(0.8f));
            float dash[] = { 4.0f, 4.0f };
            g.drawDashedLine(juce::Line<float>(0.0f, thrY, bounds.getWidth(), thrY), dash, 2, 1.5f);
            g.setFont(juce::FontOptions(11.0f).withStyle("Bold"));
            g.drawText("THR " + juce::String(thr, 1) + " dB", (int)x + 15, (int)thrY - 20, 100, 20, juce::Justification::left);
        }

        // V1.0 - ADSR ENVELOPE OVERLAY
        if (i == selectedBand && (currentDragMode == DragAtt || currentDragMode == DragRel)) {
            float attPx = juce::jmap(att, 1.0f, 100.0f, 5.0f, 40.0f); 
            float relPx = juce::jmap(rel, 10.0f, 500.0f, 10.0f, 80.0f);
            
            juce::Path env;
            env.startNewSubPath(x, y - 30.0f);
            env.lineTo(x + attPx, y - 55.0f);
            env.lineTo(x + attPx + relPx, y - 30.0f);
            
            g.setColour(juce::Colours::cyan.withAlpha(0.8f)); g.strokePath(env, juce::PathStrokeType(2.0f));
            g.setColour(juce::Colours::white); g.fillEllipse(x + attPx - 3.0f, y - 58.0f, 6.0f, 6.0f);
            
            g.setFont(juce::FontOptions(11.0f).withStyle("Bold"));
            if (currentDragMode == DragAtt) g.drawText(juce::String(att, 0) + "ms", (int)x, (int)y - 75, 50, 20, juce::Justification::centred);
            if (currentDragMode == DragRel) g.drawText(juce::String(rel, 0) + "ms", (int)(x + attPx), (int)y - 75, 50, 20, juce::Justification::centred);
        }

        g.setColour(i == selectedBand ? juce::Colours::white : juce::Colours::white.withAlpha(0.8f));
        g.fillEllipse(x - 8.0f, y - 8.0f, 16.0f, 16.0f);
        
        // V1.0 - NODE NUMBERING
        g.setColour(juce::Colours::black);
        g.setFont(juce::FontOptions(10.0f).withStyle("Bold"));
        g.drawText(juce::String(i + 1), (int)(x - 8.0f), (int)(y - 8.0f), 16, 16, juce::Justification::centred);

        if (i == draggingBand) { 
            g.setColour(processor.isSoloing.load() ? juce::Colours::yellow : juce::Colours::cyan);
            g.drawEllipse(x - 12.0f, y - 12.0f, 24.0f, 24.0f, 2.0f);
        }
    }

    g.setColour(juce::Colours::black.withAlpha(0.4f));
    g.fillRoundedRectangle(btnFast.getX() - 5.0f, 5.0f, 185.0f, 34.0f, 6.0f);    
    g.fillRoundedRectangle(btnIn.getX() - 5.0f, 5.0f, 240.0f, 34.0f, 6.0f);      
    g.fillRoundedRectangle(btnDraw.getX() - 5.0f, 5.0f, 380.0f, 34.0f, 6.0f); 

    auto drawBtn = [&](juce::Rectangle<int> b, juce::String text, bool isActive) {
        g.setColour(isActive ? juce::Colours::cyan.withAlpha(0.3f) : juce::Colours::white.withAlpha(0.1f));
        g.fillRoundedRectangle(b.toFloat(), 4.0f);
        g.setColour(isActive ? juce::Colours::cyan : juce::Colours::white.withAlpha(0.3f));
        g.drawRoundedRectangle(b.toFloat(), 4.0f, 1.0f);
        g.drawText(text, b, juce::Justification::centred);
    };

    g.setFont(juce::FontOptions(12.0f));
    drawBtn(btnFast, "Fast", speedModeIndex == 0); drawBtn(btnNorm, "Norm", speedModeIndex == 1); drawBtn(btnSmooth, "Smooth", speedModeIndex == 2);
    drawBtn(btnIn, "IN", routingModeIndex == 0); drawBtn(btnBoth, "BOTH", routingModeIndex == 2); drawBtn(btnOut, "OUT", routingModeIndex == 1);
    drawBtn(btnA, "A", isStateA); drawBtn(btnB, "B", !isStateA); 
    
    g.setColour(isDrawingMode ? juce::Colours::deeppink.withAlpha(0.15f) : juce::Colours::white.withAlpha(0.05f)); g.fillRoundedRectangle(btnDraw.toFloat(), 4.0f);
    g.setColour(isDrawingMode ? juce::Colours::deeppink : juce::Colours::white.withAlpha(0.6f)); g.drawRoundedRectangle(btnDraw.toFloat(), 4.0f, 1.0f);
    g.drawText("DRAW", btnDraw, juce::Justification::centred);
    
    bool autoGainOn = processor.apvts.getRawParameterValue("AUTOGAIN")->load() > 0.5f;
    drawBtn(btnAutoGain, "AutoGain", autoGainOn); drawBtn(btnMidi, "MIDI", showMidi);
    drawBtn(btnAxis, showPianoRoll ? "FREQ" : "KEYS", false);
    drawBtn(btn6dB, "6dB", scaleModeIndex == 0); drawBtn(btn12dB, "12dB", scaleModeIndex == 1); drawBtn(btn30dB, "30dB", scaleModeIndex == 2);

    if (selectedBand >= 0 && !isDrawingMode) {
        juce::String id = juce::String(selectedBand + 1);
        float f = processor.apvts.getRawParameterValue("F"+id)->load();
        float d = processor.apvts.getRawParameterValue("G"+id)->load();
        float q = processor.apvts.getRawParameterValue("Q"+id)->load();
        float thr = processor.apvts.getRawParameterValue("THR"+id)->load();
        float dyn = processor.apvts.getRawParameterValue("DYN"+id)->load();
        float att = processor.apvts.getRawParameterValue("ATT"+id)->load();
        float rel = processor.apvts.getRawParameterValue("REL"+id)->load();

        g.setColour(juce::Colours::black.withAlpha(0.85f));
        g.fillRoundedRectangle(rectFreq.getX() - 10.0f, rectFreq.getY() - 5.0f, 510.0f, 65.0f, 8.0f);
        g.setColour(juce::Colours::white.withAlpha(0.3f));
        g.drawRoundedRectangle(rectFreq.getX() - 10.0f, rectFreq.getY() - 5.0f, 510.0f, 65.0f, 8.0f, 1.0f);

        auto drawKnob = [&](juce::Rectangle<int> r, juce::String title, juce::String val, DragMode dm, float normValue) {
            g.setColour(currentDragMode == dm ? juce::Colours::cyan : juce::Colours::white.withAlpha(0.5f));
            g.setFont(juce::FontOptions(10.0f)); g.drawText(title, r.withHeight(15), juce::Justification::centred);

            float cx = r.getCentreX(); float cy = r.getY() + 28.0f; float radius = 11.0f;
            float startAngle = -juce::MathConstants<float>::pi * 0.75f; float endAngle = juce::MathConstants<float>::pi * 0.75f;
            float currentAngle = startAngle + normValue * (endAngle - startAngle);

            juce::Path bgArc; bgArc.addCentredArc(cx, cy, radius, radius, 0.0f, startAngle, endAngle, true);
            g.setColour(juce::Colours::white.withAlpha(0.1f));
            g.strokePath(bgArc, juce::PathStrokeType(3.0f)); 

            juce::Path valArc; valArc.addCentredArc(cx, cy, radius, radius, 0.0f, startAngle, currentAngle, true);
            g.setColour(currentDragMode == dm ? juce::Colours::cyan : juce::Colours::white.withAlpha(0.8f));
            g.strokePath(valArc, juce::PathStrokeType(3.0f));

            g.setColour(currentDragMode == dm ? juce::Colours::white : juce::Colours::white.withAlpha(0.9f));
            g.setFont(juce::FontOptions(10.0f).withStyle("Bold")); 
            g.drawText(val, r.withY(r.getY() + 42).withHeight(15), juce::Justification::centred);
        };

        drawKnob(rectFreq, "FREQ", juce::String(f, 0) + " Hz", DragFreq, (std::log10(f) - 1.301f) / 3.0f);
        drawKnob(rectGain, "GAIN", juce::String(d > 0 ? "+" : "") + juce::String(d, 1) + " dB", DragGain, (d + 24.0f) / 48.0f);
        drawKnob(rectQ,    "Q",    juce::String(q, 2), DragQ, (std::log10(q) + 1.0f) / 2.0f);
        drawKnob(rectThr, "THR", juce::String(thr, 1) + " dB", DragThr, (thr + 60.0f) / 60.0f);
        drawKnob(rectDyn, "RANGE", juce::String(dyn > 0 ? "+" : "") + juce::String(dyn, 1) + " dB", DragDyn, (dyn + 18.0f) / 36.0f);
        drawKnob(rectAtt, "ATT", juce::String(att, 0) + " ms", DragAtt, (att - 1.0f) / 99.0f);
        drawKnob(rectRel, "REL", juce::String(rel, 0) + " ms", DragRel, (rel - 10.0f) / 490.0f);
    }

    if (isDrawingMode) {
        g.setColour(juce::Colours::white.withAlpha(0.8f));
        g.setFont(juce::FontOptions(14.0f).withStyle("Bold"));
        g.drawText("[Draw Mode: Click & Drag on Grid]", 0, topMargin + 10, bounds.getWidth(), 20, juce::Justification::centred);
    } else {
        int activeBand = (draggingBand >= 0) ? draggingBand : hoveredBand;
        if (activeBand >= 0 && processor.apvts.getRawParameterValue("ON" + juce::String(activeBand+1))->load() > 0.5f) {
            float f = processor.apvts.getRawParameterValue("F" + juce::String(activeBand+1))->load();
            float d = processor.apvts.getRawParameterValue("G" + juce::String(activeBand+1))->load();
            float q = processor.apvts.getRawParameterValue("Q" + juce::String(activeBand+1))->load();

            juce::String text = juce::String(f, 0) + "Hz (" + getNoteName(f) + ") | " + juce::String(d, 1) + "dB | Q:" + juce::String(q, 2);
            if (processor.isSoloing.load()) text = "SOLO: " + juce::String(processor.soloFreq.load(), 0) + " Hz (" + getNoteName(processor.soloFreq.load()) + ") | Q: " + juce::String(processor.soloQ.load(), 2);

            float tx = juce::jlimit(110.0f, bounds.getWidth() - 110.0f, freqToX(f));
            float ty = juce::jlimit(topMargin + 10.0f, eqHeight - 30.0f, gainToY(d) - 35.0f); 

            g.setColour(processor.isSoloing.load() ? juce::Colours::yellow.withAlpha(0.9f) : juce::Colours::black.withAlpha(0.9f));
            g.fillRoundedRectangle(tx - 100.0f, ty, 200.0f, 24.0f, 6.0f);
            g.setColour(processor.isSoloing.load() ? juce::Colours::black : juce::Colours::white);
            g.drawText(text, (int)tx - 100, (int)ty, 200, 24, juce::Justification::centred);
        }
    }
}

void InteractiveCanvas::setParameter(const juce::String& paramID, float newValue) {
    if (auto* param = processor.apvts.getParameter(paramID)) param->setValueNotifyingHost(param->convertTo0to1(newValue));
}

int InteractiveCanvas::getBandAtPosition(juce::Point<float> pos) {
    int closestBand = -1; float minDistance = 25.0f; 
    for (int i = 0; i < 8; ++i) {
        if (processor.apvts.getRawParameterValue("ON" + juce::String(i+1))->load() < 0.5f) continue;
        float f = processor.apvts.getRawParameterValue("F" + juce::String(i+1))->load();
        float d = processor.apvts.getRawParameterValue("G" + juce::String(i+1))->load();
        float dist = std::hypot(pos.x - freqToX(f), pos.y - gainToY(d));
        if (dist < minDistance) { minDistance = dist; closestBand = i; }
    }
    return closestBand;
}

void InteractiveCanvas::mouseMove(const juce::MouseEvent& e) {
    int newHover = getBandAtPosition(e.position);
    if (hoveredBand != newHover) { hoveredBand = newHover; repaint(); }
}

void InteractiveCanvas::showContextMenu(int band) {
    juce::PopupMenu m;
    m.addItem(1, "High Pass"); m.addItem(2, "Low Shelf"); m.addItem(3, "Bell"); m.addItem(4, "High Shelf"); m.addItem(5, "Low Pass");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), 
        [this, band](int result) { if (result > 0) { setParameter("T" + juce::String(band + 1), (float)(result - 1)); repaint(); }});
}

void InteractiveCanvas::mouseDown(const juce::MouseEvent& e) { 
    if (btn6dB.contains(e.position.toInt()))  { scaleModeIndex = 0; repaint(); return; }
    if (btn12dB.contains(e.position.toInt())) { scaleModeIndex = 1; repaint(); return; }
    if (btn30dB.contains(e.position.toInt())) { scaleModeIndex = 2; repaint(); return; }
    if (btnFast.contains(e.position.toInt()))   { speedModeIndex = 0; repaint(); return; }
    if (btnNorm.contains(e.position.toInt()))   { speedModeIndex = 1; repaint(); return; }
    if (btnSmooth.contains(e.position.toInt())) { speedModeIndex = 2; repaint(); return; }
    if (btnIn.contains(e.position.toInt()))   { routingModeIndex = 0; repaint(); return; }
    if (btnOut.contains(e.position.toInt()))  { routingModeIndex = 1; repaint(); return; }
    if (btnBoth.contains(e.position.toInt())) { routingModeIndex = 2; repaint(); return; }
    if (btnAxis.contains(e.position.toInt())) { showPianoRoll = !showPianoRoll; repaint(); return; }
    if (btnMidi.contains(e.position.toInt())) { showMidi = !showMidi; repaint(); return; }
    if (btnAutoGain.contains(e.position.toInt())) { setParameter("AUTOGAIN", processor.apvts.getRawParameterValue("AUTOGAIN")->load() > 0.5f ? 0.0f : 1.0f); repaint(); return; }
    if (btnA.contains(e.position.toInt()) && !isStateA) { saveCurrentStateTo(false); isStateA = true; loadStateFrom(true); repaint(); return; }
    if (btnB.contains(e.position.toInt()) && isStateA) { saveCurrentStateTo(true); isStateA = false; loadStateFrom(false); repaint(); return; }
    
    if (btnDraw.contains(e.position.toInt())) { 
        isDrawingMode = !isDrawingMode; 
        selectedBand = -1; 
        repaint(); return; 
    }

    if (isDrawingMode && e.position.y > topMargin && e.position.y < eqHeight) {
        userDrawnPoints.clear(); userDrawnPath.clear();
        userDrawnPoints.push_back(e.position); userDrawnPath.startNewSubPath(e.position);
        return;
    }

    if (selectedBand >= 0) {
        juce::String id = juce::String(selectedBand + 1);
        if (rectFreq.contains(e.position.toInt())) { currentDragMode = DragFreq; dragStartValue = processor.apvts.getRawParameterValue("F"+id)->load(); return; }
        if (rectGain.contains(e.position.toInt())) { currentDragMode = DragGain; dragStartValue = processor.apvts.getRawParameterValue("G"+id)->load(); return; }
        if (rectQ.contains(e.position.toInt()))    { currentDragMode = DragQ; dragStartValue = processor.apvts.getRawParameterValue("Q"+id)->load(); return; }
        if (rectThr.contains(e.position.toInt()))  { currentDragMode = DragThr; dragStartValue = processor.apvts.getRawParameterValue("THR"+id)->load(); return; }
        if (rectDyn.contains(e.position.toInt()))  { currentDragMode = DragDyn; dragStartValue = processor.apvts.getRawParameterValue("DYN"+id)->load(); return; }
        if (rectAtt.contains(e.position.toInt()))  { currentDragMode = DragAtt; dragStartValue = processor.apvts.getRawParameterValue("ATT"+id)->load(); return; }
        if (rectRel.contains(e.position.toInt()))  { currentDragMode = DragRel; dragStartValue = processor.apvts.getRawParameterValue("REL"+id)->load(); return; }
    }

    hoveredBand = getBandAtPosition(e.position);
    if (hoveredBand >= 0) {
        selectedBand = hoveredBand; 
        if (e.mods.isRightButtonDown()) {
            showContextMenu(hoveredBand);
        } else {
            draggingBand = hoveredBand; 
            processor.apvts.getParameter("F" + juce::String(draggingBand+1))->beginChangeGesture();
            processor.apvts.getParameter("G" + juce::String(draggingBand+1))->beginChangeGesture();
            if (e.mods.isShiftDown()) { processor.soloFreq.store(xToFreq((float)e.position.x)); processor.isSoloing.store(true); }
        }
    } else {
        selectedBand = -1; 
    }
    repaint();
}

void InteractiveCanvas::mouseUp(const juce::MouseEvent& e) {
    if (isDrawingMode && userDrawnPoints.size() > 5) {
        matchCurveToDrawnPoints();
        userDrawnPoints.clear(); userDrawnPath.clear(); isDrawingMode = false;
    }
    if (draggingBand >= 0) {
        processor.apvts.getParameter("F" + juce::String(draggingBand+1))->endChangeGesture();
        processor.apvts.getParameter("G" + juce::String(draggingBand+1))->endChangeGesture();
    }
    currentDragMode = DragNone; draggingBand = -1; processor.isSoloing.store(false); 
    repaint();
}

void InteractiveCanvas::mouseDoubleClick(const juce::MouseEvent& e) {
    if (isDrawingMode) return; 

    // --- DOUBLE CLICK RESET FIRST (PRIORITY HIT TARGET) ---
    if (selectedBand >= 0 && e.position.y >= eqHeight - 65) {
        juce::String id = juce::String(selectedBand + 1);
        if (rectFreq.contains(e.position.toInt())) { 
            float defF = (selectedBand == 0) ? 100.0f : ((selectedBand == 1) ? 1000.0f : 8000.0f);
            setParameter("F"+id, defF); repaint(); return; 
        }
        if (rectGain.contains(e.position.toInt())) { setParameter("G"+id, 0.0f); repaint(); return; }
        if (rectQ.contains(e.position.toInt()))    { setParameter("Q"+id, 0.707f); repaint(); return; }
        if (rectThr.contains(e.position.toInt()))  { setParameter("THR"+id, -24.0f); repaint(); return; }
        if (rectDyn.contains(e.position.toInt()))  { setParameter("DYN"+id, 0.0f); repaint(); return; }
        if (rectAtt.contains(e.position.toInt()))  { setParameter("ATT"+id, 20.0f); repaint(); return; }
        if (rectRel.contains(e.position.toInt()))  { setParameter("REL"+id, 100.0f); repaint(); return; }
    }

    if (e.position.y < topMargin || e.position.y > eqHeight) return; 

    hoveredBand = getBandAtPosition(e.position);
    if (hoveredBand >= 0) {
        setParameter("ON" + juce::String(hoveredBand + 1), 0.0f); selectedBand = -1;
    } else {
        for (int i = 0; i < 8; ++i) {
            if (processor.apvts.getRawParameterValue("ON" + juce::String(i+1))->load() < 0.5f) {
                setParameter("F" + juce::String(i + 1), juce::jlimit(20.0f, 20000.0f, xToFreq((float)e.position.x)));
                setParameter("G" + juce::String(i + 1), juce::jlimit(-scaleModes[scaleModeIndex], scaleModes[scaleModeIndex], yToGain((float)e.position.y)));
                setParameter("Q" + juce::String(i + 1), 0.707f);
                setParameter("T" + juce::String(i + 1), 2.0f); 
                setParameter("ON" + juce::String(i + 1), 1.0f);
                draggingBand = i; selectedBand = i;
                processor.apvts.getParameter("F" + juce::String(draggingBand+1))->beginChangeGesture();
                processor.apvts.getParameter("G" + juce::String(draggingBand+1))->beginChangeGesture();
                break;
            }
        }
    }
    repaint();
}

void InteractiveCanvas::mouseDrag(const juce::MouseEvent& e) {
    if (isDrawingMode) {
        if (e.position.y > topMargin && e.position.y < eqHeight) {
            userDrawnPoints.push_back(e.position); userDrawnPath.lineTo(e.position); repaint();
        }
        return;
    }

    float modSpeed = (e.mods.isCommandDown() || e.mods.isCtrlDown()) ? 0.1f : 1.0f;

    if (currentDragMode != DragNone && selectedBand >= 0) {
        juce::String id = juce::String(selectedBand + 1);
        float delta = (float)e.getDistanceFromDragStartY(); 
        
        if (currentDragMode == DragFreq) setParameter("F"+id, juce::jlimit(20.0f, 20000.0f, dragStartValue - (delta * 20.0f * modSpeed))); 
        if (currentDragMode == DragGain) setParameter("G"+id, juce::jlimit(-24.0f, 24.0f, dragStartValue - (delta * 0.2f * modSpeed)));
        if (currentDragMode == DragQ)    setParameter("Q"+id, juce::jlimit(0.1f, 10.0f, dragStartValue - (delta * 0.05f * modSpeed)));
        if (currentDragMode == DragThr)  setParameter("THR"+id, juce::jlimit(-60.0f, 0.0f, dragStartValue - (delta * 0.5f * modSpeed)));
        if (currentDragMode == DragDyn)  setParameter("DYN"+id, juce::jlimit(-18.0f, 18.0f, dragStartValue - (delta * 0.2f * modSpeed)));
        if (currentDragMode == DragAtt)  setParameter("ATT"+id, juce::jlimit(1.0f, 100.0f, dragStartValue - (delta * 0.5f * modSpeed)));
        if (currentDragMode == DragRel)  setParameter("REL"+id, juce::jlimit(10.0f, 500.0f, dragStartValue - (delta * 2.0f * modSpeed)));
        repaint(); return;
    }

    if (draggingBand >= 0 && !e.mods.isRightButtonDown()) {
        float rawFreq = xToFreq((float)e.position.x);
        if (e.position.y >= eqHeight && showPianoRoll) {
            int midiNote = std::round(69.0f + 12.0f * std::log2(rawFreq / 440.0f));
            rawFreq = 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
        }
        float newFreq = juce::jlimit(20.0f, 20000.0f, rawFreq);
        
        if (modSpeed < 1.0f) {
            float startF = processor.apvts.getRawParameterValue("F" + juce::String(draggingBand + 1))->load();
            float startG = processor.apvts.getRawParameterValue("G" + juce::String(draggingBand + 1))->load();
            setParameter("F" + juce::String(draggingBand + 1), juce::jlimit(20.0f, 20000.0f, startF + ((newFreq - startF) * modSpeed)));
            if (e.position.y < eqHeight) setParameter("G" + juce::String(draggingBand + 1), juce::jlimit(-scaleModes[scaleModeIndex], scaleModes[scaleModeIndex], startG + ((yToGain((float)e.position.y) - startG) * modSpeed)));
        } else {
            setParameter("F" + juce::String(draggingBand + 1), newFreq);
            if (e.position.y < eqHeight) setParameter("G" + juce::String(draggingBand + 1), juce::jlimit(-scaleModes[scaleModeIndex], scaleModes[scaleModeIndex], yToGain((float)e.position.y)));
        }

        if (e.mods.isShiftDown()) { processor.soloFreq.store(newFreq); processor.isSoloing.store(true); } 
        else { processor.isSoloing.store(false); }
        repaint();
    }
}

void InteractiveCanvas::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (processor.isSoloing.load() || e.mods.isShiftDown()) {
        float currentQ = processor.soloQ.load();
        processor.soloQ.store(juce::jlimit(0.5f, 30.0f, currentQ + (wheel.deltaY * 5.0f)));
        repaint();
    } 
    else if (hoveredBand >= 0) {
        juce::String qParam = "Q" + juce::String(hoveredBand + 1);
        processor.apvts.getParameter(qParam)->beginChangeGesture();
        float currentQ = processor.apvts.getRawParameterValue(qParam)->load();
        float multiplier = (wheel.deltaY > 0) ? 1.1f : 0.909f;
        setParameter(qParam, juce::jlimit(0.1f, 10.0f, currentQ * multiplier)); 
        processor.apvts.getParameter(qParam)->endChangeGesture();
        repaint();
    }
}

VisualEQAudioProcessorEditor::VisualEQAudioProcessorEditor (VisualEQAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), canvas(p) 
{ 
    addAndMakeVisible(canvas); 
    setResizable(true, true);
    setResizeLimits(1000, 500, 1440, 810); 
    setSize (1000, 500); 
}

VisualEQAudioProcessorEditor::~VisualEQAudioProcessorEditor() {}
void VisualEQAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll(juce::Colours::black); } 
void VisualEQAudioProcessorEditor::resized() { canvas.setBounds(getLocalBounds()); }