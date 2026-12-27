#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace juce;

namespace
{
AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto knob = [] (const String& id, const String& name, float lo, float hi, float centre, float def, const String& unit, int decimals)
    {
        NormalisableRange<float> range (lo, hi);
        range.setSkewForCentre (centre);
        return std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, range, def,
            AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction (
                [unit, decimals] (float v, int)
                {
                    const auto text = String (v, v >= 100.0f ? 0 : decimals);
                    return unit == ":1" ? text + unit : text + " " + unit;
                }));
    };
    auto toggle = [] (const String& id, const String& name, bool def)
    { return std::make_unique<AudioParameterBool> (ParameterID (id, 1), name, def); };
    auto choice = [] (const String& id, const String& name, StringArray items, int def)
    { return std::make_unique<AudioParameterChoice> (ParameterID (id, 1), name, items, def); };

    for (const bool second : { false, true })
    {
        const String id = second ? "b" : "a", name = second ? "B " : "A ";
        layout.add (std::make_unique<AudioProcessorParameterGroup> (id, "Compressor " + name.trim(), " | ",
            toggle (id + "On", name + "In", true),
            knob (id + "Threshold", name + "Threshold", -50, 0, -25, second ? -14.0f : -18.0f, "dB", 1),
            knob (id + "Ratio", name + "Ratio", 1, 20, 4, second ? 3.0f : 2.0f, ":1", 1),
            knob (id + "Attack", name + "Attack", 0.1f, 100, 10, second ? 10.0f : 30.0f, "ms", 1),
            knob (id + "Release", name + "Release", 20, 1500, 250, second ? 100.0f : 500.0f, "ms", 0),
            toggle (id + "Auto", name + "Two-stage Release", ! second),
            knob (id + "Knee", name + "Knee", 0, 18, 9, second ? 3.0f : 8.0f, "dB", 1),
            knob (id + "Makeup", name + "Make-up", 0, 20, 10, 0, "dB", 1)));
    }
    layout.add (choice ("routing", "Routing", { "Serial: A > B", "Parallel: A + B", "A Mid / B Side" }, 0),
                knob ("keyHp", "Key Low Cut", 20, 500, 100, 90, "Hz", 0),
                knob ("keyTilt", "Key Tilt", -6, 6, 0, 0, "dB", 1),
                knob ("link", "Stereo Link", 0, 100, 50, 100, "%", 0),
                toggle ("keyExt", "External Key", false),
                toggle ("keyListen", "Key Listen", false),
                choice ("colour", "Colour", { "Off", "Clean", "Warm", "Dense" }, 1),
                knob ("drive", "Drive", 0, 100, 50, 20, "%", 0),
                choice ("oversampling", "Oversampling", { "1x", "2x", "4x", "8x" }, 2),
                knob ("mix", "Mix", 0, 100, 50, 100, "%", 0),
                knob ("output", "Output", -18, 18, 0, 0, "dB", 1),
                toggle ("autoGain", "Auto Gain", false),
                toggle ("bypass", "Bypass", false));
    return layout;
}

struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list {
        { "Default", {} },
        { "Master - two-stage glue", { { "aThreshold", -20 }, { "aRatio", 2 }, { "aAttack", 30 }, { "aKnee", 12 },
                                       { "bThreshold", -14 }, { "bRatio", 1.2f }, { "bAttack", 30 }, { "bRelease", 100 }, { "bKnee", 6 },
                                       { "colour", 1 }, { "drive", 20 } } },
        { "Master - mid/side", { { "routing", 2 }, { "aThreshold", -18 }, { "aRatio", 2 }, { "aAttack", 30 }, { "aKnee", 10 },
                                 { "bThreshold", -26 }, { "bRatio", 1.2f }, { "bAttack", 10 }, { "bRelease", 250 }, { "bKnee", 10 },
                                 { "drive", 15 } } },
        { "Mix bus - glue", { { "aThreshold", -20 }, { "aRatio", 2 }, { "aAttack", 30 },
                              { "bThreshold", -14 }, { "bRatio", 4 }, { "bAttack", 10 }, { "bRelease", 100 },
                              { "colour", 2 }, { "drive", 30 } } },
        { "Drums - parallel smash", { { "routing", 1 }, { "aThreshold", -16 }, { "aRatio", 3 }, { "aAttack", 30 }, { "aRelease", 100 }, { "aAuto", 0 },
                                      { "bThreshold", -34 }, { "bRatio", 20 }, { "bAttack", 0.5f }, { "bRelease", 100 }, { "bMakeup", 8 },
                                      { "colour", 3 }, { "drive", 50 }, { "mix", 60 } } },
        { "Bass - steady", { { "aThreshold", -24 }, { "aRatio", 4 }, { "aAttack", 30 },
                             { "bThreshold", -16 }, { "bRatio", 6 }, { "bAttack", 5 }, { "bRelease", 100 }, { "keyHp", 20 }, { "colour", 3 }, { "drive", 35 } } },
        { "Vocal - peak then level", { { "aThreshold", -16 }, { "aRatio", 6 }, { "aAttack", 1 }, { "aRelease", 100 }, { "aAuto", 0 }, { "aKnee", 3 },
                                       { "bThreshold", -26 }, { "bRatio", 2 }, { "bAttack", 10 }, { "bAuto", 1 }, { "bKnee", 10 },
                                       { "colour", 2 }, { "drive", 25 } } } };
    return list;
}
} // namespace

TweespanProcessor::TweespanProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "TWEESPAN", createLayout())
{
}

bool TweespanProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto main = l.getMainOutputChannelSet();
    if (main != l.getMainInputChannelSet() || (main != AudioChannelSet::mono() && main != AudioChannelSet::stereo()))
        return false;
    if (l.inputBuses.size() < 2) return true;
    const auto key = l.getChannelSet (true, 1);
    return key.isDisabled() || key == AudioChannelSet::mono() || key == AudioChannelSet::stereo();
}

tweespan::StageParams TweespanProcessor::stageParams (bool second) const
{
    if (second)
        return { get ("bThreshold"), get ("bRatio"), get ("bAttack"), get ("bRelease"), get ("bKnee"), get ("bMakeup"), get ("bOn") > 0.5f, get ("bAuto") > 0.5f };
    return { get ("aThreshold"), get ("aRatio"), get ("aAttack"), get ("aRelease"), get ("aKnee"), get ("aMakeup"), get ("aOn") > 0.5f, get ("aAuto") > 0.5f };
}

TweespanProcessor::Config TweespanProcessor::readConfig() const
{
    return { roundToInt (get ("routing")), roundToInt (get ("colour")), roundToInt (get ("oversampling")) };
}

void TweespanProcessor::applyConfig (Config c)
{
    if (c.oversampling != config.oversampling && oversamplers[(size_t) c.oversampling] != nullptr)
        oversamplers[(size_t) c.oversampling]->reset();
    config = c;
    core.routing = static_cast<tweespan::Routing> (c.routing);
    colour.set (c.colour, get ("drive") * 0.01f);
    colour.prepare (sampleRate * (1 << c.oversampling));
}

void TweespanProcessor::prepareToPlay (double fs, int blockSize)
{
    sampleRate = fs;
    maxBlock = jmax (1, blockSize);
    maxLatency = 0;
    for (size_t i = 1; i < oversamplers.size(); ++i)
    {
        oversamplers[i] = std::make_unique<dsp::Oversampling<float>> (2, i, dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversamplers[i]->initProcessing ((size_t) maxBlock);
        latency[i] = roundToInt (oversamplers[i]->getLatencyInSamples());
        maxLatency = jmax (maxLatency, latency[i]);
    }
    // Every setting is padded to the same latency, so switching quality never shifts the track.
    setLatencySamples (maxLatency);
    for (auto* set : { &dryDelay, &wetDelay })
        for (auto& d : *set) d.prepare (maxLatency);
    for (auto* b : { &wet, &dry, &listen }) b->setSize (2, maxBlock);

    core.a.set (stageParams (false));
    core.b.set (stageParams (true));
    core.filter.set (jmin (get ("keyHp"), (float) fs * 0.45f), get ("keyTilt"));
    core.prepare (fs);
    autoGain.prepare (fs);
    for (auto* s : { &mix, &output, &active, &link }) s->prepare (fs, 20);
    applyConfig (readConfig());
    reset();
}

void TweespanProcessor::reset()
{
    core.reset();
    colour.reset();
    autoGain.reset();
    for (auto& o : oversamplers) if (o != nullptr) o->reset();
    for (auto* set : { &dryDelay, &wetDelay })
        for (auto& d : *set) d.clear();
    mix.snap (get ("mix") * 0.01f);
    output.snap (tweespan::dbToGain (get ("output")));
    active.snap (get ("bypass") > 0.5f ? 0.0f : 1.0f);
    link.snap (get ("link") * 0.01f);
    duck = 1;
    hold = 0;
}

void TweespanProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    if (maxBlock == 0) return;
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlock)
        processChunk (buffer, start, jmin (maxBlock, buffer.getNumSamples() - start));
}

void TweespanProcessor::processChunk (AudioBuffer<float>& buffer, int start, int n)
{
    auto main = getBusBuffer (buffer, true, 0);
    auto key = getBusBuffer (buffer, true, 1);
    auto out = getBusBuffer (buffer, false, 0);
    const int channels = main.getNumChannels();
    if (channels == 0) return;

    const bool external = get ("keyExt") > 0.5f && key.getNumChannels() > 0;
    const bool listening = get ("keyListen") > 0.5f;
    core.a.set (stageParams (false));
    core.b.set (stageParams (true));
    core.filter.set (jmin (get ("keyHp"), (float) sampleRate * 0.45f), get ("keyTilt"));
    colour.set (config.colour, get ("drive") * 0.01f);

    const float* inL = main.getReadPointer (0, start);
    const float* inR = main.getReadPointer (channels > 1 ? 1 : 0, start);
    const float* keyL = external ? key.getReadPointer (0, start) : inL;
    const float* keyR = external ? key.getReadPointer (key.getNumChannels() > 1 ? 1 : 0, start) : inR;
    float* const w[] = { wet.getWritePointer (0), wet.getWritePointer (1) };
    float* const d[] = { dry.getWritePointer (0), dry.getWritePointer (1) };
    float peakIn = 0;

    for (int i = 0; i < n; ++i)
    {
        float l = inL[i], r = inR[i];
        peakIn = jmax (peakIn, std::abs (l), std::abs (r));
        d[0][i] = dryDelay[0].process (l, maxLatency);
        d[1][i] = dryDelay[1].process (r, maxLatency);
        core.process (l, r, keyL[i], keyR[i], external, link.next (get ("link") * 0.01f));
        w[0][i] = l; w[1][i] = r;
        listen.setSample (0, i, core.listenL);
        listen.setSample (1, i, core.listenR);
    }

    auto shape = [this] (float* l, float* r, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            colour.tick();
            l[i] = colour.process (0, l[i]);
            r[i] = colour.process (1, r[i]);
        }
    };
    if (config.oversampling == 0)
        shape (w[0], w[1], (size_t) n);
    else
    {
        auto& os = *oversamplers[(size_t) config.oversampling];
        auto block = dsp::AudioBlock<float> (wet).getSubBlock (0, (size_t) n);
        auto up = os.processSamplesUp (block);
        shape (up.getChannelPointer (0), up.getChannelPointer (1), up.getNumSamples());
        os.processSamplesDown (block);
    }

    const auto wanted = readConfig();
    const bool changing = ! (wanted == config);
    const float duckStep = 1.0f / (float) (sampleRate * 0.005);
    const int pad = maxLatency - latency[(size_t) config.oversampling];
    const bool useAutoGain = get ("autoGain") > 0.5f;
    const float mixTarget = get ("mix") * 0.01f, outTarget = tweespan::dbToGain (get ("output"));
    const float activeTarget = get ("bypass") > 0.5f ? 0.0f : 1.0f;
    float peakOut = 0;

    for (int i = 0; i < n; ++i)
    {
        const float wl = wetDelay[0].process (w[0][i], pad), wr = wetDelay[1].process (w[1][i], pad);
        // After a switch the wet path stays silent until its delay lines hold fresh audio.
        if (hold > 0 && ! changing) --hold;
        else duck = jlimit (0.0f, 1.0f, duck + (changing ? -duckStep : duckStep));
        const float g = autoGain.next (useAutoGain, d[0][i], d[1][i], wl, wr) * duck;
        const float m = mix.next (mixTarget), o = output.next (outTarget), on = active.next (activeTarget);
        const float wetSample[] = { wl, wr };
        for (int c = 0; c < channels; ++c)
        {
            float y = listening ? listen.getSample (c, i) : (d[c][i] + m * (wetSample[c] * g - d[c][i])) * o;
            y = d[c][i] + on * (y - d[c][i]);
            out.setSample (c, start + i, y);
            peakOut = jmax (peakOut, std::abs (y));
        }
    }

    if (changing && duck <= 0.0f)
    {
        applyConfig (wanted);
        hold = 2 * maxLatency;
    }

    reductionA.store (core.a.reductionDb());
    reductionB.store (core.b.reductionDb());
    inputPeak.store (jmax (peakIn, inputPeak.load()));
    outputPeak.store (jmax (peakOut, outputPeak.load()));
}

AudioProcessorEditor* TweespanProcessor::createEditor() { return new TweespanEditor (*this); }

void TweespanProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TweespanProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType())) state.replaceState (ValueTree::fromXml (*xml));
}

StringArray TweespanProcessor::presetNames()
{
    StringArray names;
    for (const auto& p : presets()) names.add (p.name);
    return names;
}

void TweespanProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    const auto& preset = presets()[(size_t) index];
    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<RangedAudioParameter*> (p); param != nullptr && param->paramID != "bypass")
        {
            float value = param->getDefaultValue();
            for (const auto& [id, v] : preset.values)
                if (param->paramID == id) value = param->convertTo0to1 (v);
            param->beginChangeGesture();
            param->setValueNotifyingHost (value);
            param->endChangeGesture();
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TweespanProcessor(); }
