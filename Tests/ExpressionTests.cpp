#include <cmath>

#include "PluginProcessor.h"

namespace padomatic
{

class ExpressionTests : public juce::UnitTest
{
public:
    ExpressionTests() : juce::UnitTest ("Expression", "PadOMatic") {}

    static void set (PadOMaticAudioProcessor& p, const char* id, float real)
    {
        auto* parameter = p.apvts.getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (real));
    }

    // Runs a second of silence so the wheel has time to settle.
    static void settle (PadOMaticAudioProcessor& p, juce::MidiBuffer midi = {})
    {
        juce::AudioBuffer<float> buffer (2, 512);
        for (int i = 0; i < 100; ++i)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
            midi.clear();
        }
    }

    void runTest() override
    {
        beginTest ("Knobs without a lit lamp ignore the wheel");
        {
            PadOMaticAudioProcessor p;
            p.prepareToPlay (44100.0, 512);
            set (p, "expression", 1.0f);
            settle (p);
            expectWithinAbsoluteError (p.getEffectiveValue ("density"), 20.0f, 0.01f);
        }

        beginTest ("A lit knob sweeps from its setting to its maximum");
        {
            PadOMaticAudioProcessor p;
            p.prepareToPlay (44100.0, 512);
            set (p, "densityWheel", 1.0f);
            set (p, "sustainWheel", 1.0f);

            settle (p);
            expectWithinAbsoluteError (p.getEffectiveValue ("density"), 20.0f, 0.01f);

            set (p, "expression", 0.5f);
            settle (p);
            const float half = p.getEffectiveValue ("density");
            expectGreaterThan (half, 20.5f);
            expectLessThan (half, 39.5f);

            set (p, "expression", 1.0f);
            settle (p);
            expectWithinAbsoluteError (p.getEffectiveValue ("density"), 40.0f, 0.05f);
            expectWithinAbsoluteError (p.getEffectiveValue ("sustain"), 30.0f, 0.05f);   // a curved knob too
            expectWithinAbsoluteError (p.getEffectiveValue ("space"), 0.5f, 0.001f);     // not lit
        }

        beginTest ("The wheel eases rather than stepping");
        {
            PadOMaticAudioProcessor p;
            p.prepareToPlay (44100.0, 512);
            set (p, "densityWheel", 1.0f);
            set (p, "expression", 1.0f);

            juce::AudioBuffer<float> buffer (2, 512);
            buffer.clear();
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            expectLessThan (p.getEffectiveValue ("density"), 39.0f);
        }

        beginTest ("A mod wheel or expression pedal moves the Expression knob");
        {
            PadOMaticAudioProcessor p;
            p.prepareToPlay (44100.0, 512);

            juce::MidiBuffer wheel;
            wheel.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0);
            settle (p, wheel);
            expectWithinAbsoluteError (p.apvts.getParameter ("expression")->getValue(), 1.0f, 0.001f);

            juce::MidiBuffer pedal;
            pedal.addEvent (juce::MidiMessage::controllerEvent (1, 11, 0), 0);
            settle (p, pedal);
            expectWithinAbsoluteError (p.apvts.getParameter ("expression")->getValue(), 0.0f, 0.001f);

            juce::MidiBuffer other;   // some other controller is none of our business
            other.addEvent (juce::MidiMessage::controllerEvent (1, 7, 127), 0);
            settle (p, other);
            expectWithinAbsoluteError (p.apvts.getParameter ("expression")->getValue(), 0.0f, 0.001f);
        }

        beginTest ("The lamps are saved with the session");
        {
            juce::MemoryBlock saved;
            {
                PadOMaticAudioProcessor p;
                set (p, "toneWheel", 1.0f);
                p.getStateInformation (saved);
            }

            PadOMaticAudioProcessor p;
            p.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (p.apvts.getRawParameterValue ("toneWheel")->load(), 1.0f);
            expectEquals (p.apvts.getRawParameterValue ("spaceWheel")->load(), 0.0f);
        }

        beginTest ("Lamps are not offered to the host for automation");
        {
            PadOMaticAudioProcessor p;
            expect (! p.apvts.getParameter ("densityWheel")->isAutomatable());
            expect (p.apvts.getParameter ("expression")->isAutomatable());
        }

        beginTest ("Sound stays finite with everything on the wheel");
        {
            PadOMaticAudioProcessor p;
            p.prepareToPlay (44100.0, 512);
            for (const char* id : PadOMaticAudioProcessor::wheelKnobIds)
                set (p, PadOMaticAudioProcessor::wheelLampId (id).toRawUTF8(), 1.0f);

            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            bool finite = true;
            for (int block = 0; block < 200; ++block)
            {
                set (p, "expression", (block / 20) % 2 == 0 ? 1.0f : 0.0f);
                for (int i = 0; i < 512; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.setSample (ch, i, 0.3f * std::sin (0.05f * (float) (block * 512 + i)));
                p.processBlock (buffer, midi);

                for (int i = 0; i < 512; ++i)
                    finite = finite && std::isfinite (buffer.getSample (0, i)) && std::abs (buffer.getSample (0, i)) < 8.0f;
            }
            expect (finite);
        }
    }
};

static ExpressionTests expressionTests;

} // namespace padomatic
