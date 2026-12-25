#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Tune.h"

using APVTS = juce::AudioProcessorValueTreeState;

class TrapTune : public juce::AudioProcessor
{
public:
    TrapTune() : AudioProcessor (BusesProperties()
                    .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                    .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
                 params (*this, nullptr, "PARAMS", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        auto choice = [&l] (const char* id, const char* name, juce::StringArray items, int def)
        { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };
        auto slider = [&l] (const char* id, const char* name, float lo, float hi, float def)
        { l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                 juce::NormalisableRange<float> (lo, hi, 1.0f), def)); };

        choice ("key",   "Tono",   { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" }, 9);
        choice ("scale", "Escala", { "Mayor", "Menor", "Cromatica" }, 1);
        slider ("speed",  "Velocidad (ms, 0 = robot)", 0, 200, 0);
        slider ("amount", "Correccion (%)",   0, 100, 100);
        slider ("trans",  "Transponer (semitonos)", -12, 12, 0);
        slider ("mix",    "Autotune (%)",     0, 100, 100);
        slider ("reverb", "Reverb (%)",       0, 100, 18);
        slider ("delay",  "Delay (%)",        0, 100, 10);
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        rate = sr;
        tune.prepare ((float) sr);
        reverb.setSampleRate (sr);
        reverb.reset();
        echo.assign ((size_t) (sr * 2) + 1, 0.f);
        pos = 0;
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        return b.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
            && b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto get = [this] (const char* id) { return params.getRawParameterValue (id)->load(); };

        const int key = (int) get ("key"), scale = (int) get ("scale");
        const float speed = get ("speed"), amount = get ("amount") / 100, trans = get ("trans");
        const float mix = get ("mix") / 100, rev = get ("reverb") / 100, del = get ("delay") / 100;

        double bpm = 140;
        if (auto* head = getPlayHead())
            if (auto info = head->getPosition())
                if (auto t = info->getBpm()) bpm = *t;
        const size_t len = juce::jlimit ((size_t) 1, echo.size() - 1, (size_t) (rate * 60.0 / juce::jmax (20.0, bpm)));

        juce::Reverb::Parameters p;
        p.roomSize = 0.75f; p.damping = 0.6f; p.wetLevel = 0.33f * rev; p.dryLevel = 1.0f; p.width = 1.0f;
        reverb.setParameters (p);

        auto* left  = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float in = 0.5f * (left[i] + right[i]);
            const float tuned = tune.process (in, key, scale, speed, amount, trans);
            const float out = in + mix * (tuned - in);
            const float repeat = echo[(pos + echo.size() - len) % echo.size()];
            echo[pos] = out + 0.35f * repeat;
            pos = (pos + 1) % echo.size();
            left[i] = right[i] = out + 0.7f * del * repeat;
        }
        reverb.processStereo (left, right, buffer.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "TrapTune"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 6.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, dest);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) params.replaceState (juce::ValueTree::fromXml (*xml));
    }

private:
    APVTS params;
    Tune tune;
    juce::Reverb reverb;
    std::vector<float> echo;
    size_t pos = 0;
    double rate = 44100;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TrapTune(); }
