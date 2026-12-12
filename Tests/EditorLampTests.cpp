#include "PluginEditor.h"

namespace padomatic
{

// Clicking a knob lights the lamp in its centre; dragging it only turns it.
class EditorLampTests : public juce::UnitTest
{
public:
    EditorLampTests() : juce::UnitTest ("EditorLamps", "PadOMatic") {}

    static juce::Slider* findKnob (juce::Component& editor, const juce::String& tipStart)
    {
        for (auto* child : editor.getChildren())
            if (auto* slider = dynamic_cast<juce::Slider*> (child))
                if (slider->getTooltip().startsWith (tipStart))
                    return slider;
        return nullptr;
    }

    static void press (juce::Component& c, bool dragged)
    {
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto where = c.getLocalBounds().toFloat().getCentre();
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e (source, where, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  &c, &c, now, where, now, 1, dragged);
        c.mouseUp (e);
    }

    void runTest() override
    {
        PadOMaticAudioProcessor processor;
        PadOMaticAudioProcessorEditor editor (processor);
        auto* density = findKnob (editor, "How many grains");
        auto* expression = findKnob (editor, "The Expression wheel");
        auto* lamp = processor.apvts.getRawParameterValue ("densityWheel");

        beginTest ("The knobs with lamps are found, and the Expression knob has none");
        expect (density != nullptr && expression != nullptr);
        if (density == nullptr || expression == nullptr)
            return;
        expect (density->getProperties().contains (VintageLookAndFeel::lampProperty));
        expect (! expression->getProperties().contains (VintageLookAndFeel::lampProperty));

        beginTest ("A click lights the lamp, and another puts it out");
        expectEquals (lamp->load(), 0.0f);
        press (*density, false);
        expectEquals (lamp->load(), 1.0f);
        expect ((bool) density->getProperties()[VintageLookAndFeel::lampProperty]);
        press (*density, false);
        expectEquals (lamp->load(), 0.0f);
        expect (! (bool) density->getProperties()[VintageLookAndFeel::lampProperty]);

        beginTest ("Turning the knob does not touch the lamp");
        press (*density, true);
        expectEquals (lamp->load(), 0.0f);

        beginTest ("Clicking the Expression knob does nothing odd");
        press (*expression, false);
        for (const char* id : PadOMaticAudioProcessor::wheelKnobIds)
            expectEquals (processor.apvts.getRawParameterValue (PadOMaticAudioProcessor::wheelLampId (id))->load(), 0.0f);

        beginTest ("A session with a lit lamp shows it lit");
        {
            processor.apvts.getParameter ("tone")->setValueNotifyingHost (0.4f);
            processor.apvts.getParameter ("toneWheel")->setValueNotifyingHost (1.0f);
            auto* tone = findKnob (editor, "Brightness");
            expect (tone != nullptr && (bool) tone->getProperties()[VintageLookAndFeel::lampProperty]);
        }
    }
};

static EditorLampTests editorLampTests;

} // namespace padomatic
