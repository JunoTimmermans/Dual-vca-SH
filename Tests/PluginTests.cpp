#include "PluginEditor.h"
using namespace juce;
static int failures = 0;
static void check (bool ok, const String& name, double got) { std::printf ("%s  %-56s %.6f\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), got); failures += ! ok; }
static void set (TweespanProcessor& p, const char* id, float v) { auto* q = p.state.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
constexpr double fs = 48000;

// Runs a two-tone stereo signal through the plug-in and returns input and output.
static std::pair<AudioBuffer<float>, AudioBuffer<float>> run (TweespanProcessor& p, int total, int block, std::function<void (int)> each = {})
{
    AudioBuffer<float> in (2, total), out (2, total);
    for (int i = 0; i < total; ++i)
    {
        in.setSample (0, i, 0.4f * (float) std::sin (0.031 * i) + 0.2f * (float) std::sin (0.21 * i));
        in.setSample (1, i, 0.35f * (float) std::sin (0.027 * i));
    }
    MidiBuffer midi;
    const int channels = p.getTotalNumInputChannels();
    for (int s = 0; s < total; s += block)
    {
        const int n = jmin (block, total - s);
        if (each) each (s);
        AudioBuffer<float> b (jmax (2, channels), n); b.clear();
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, s, n);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, s, b, c, 0, n);
    }
    return { std::move (in), std::move (out) };
}
static float nullError (const std::pair<AudioBuffer<float>, AudioBuffer<float>>& r, int latency, int from)
{
    float e = 0;
    for (int c = 0; c < 2; ++c) for (int i = from; i < r.second.getNumSamples(); ++i)
        e = jmax (e, std::abs (r.second.getSample (c, i) - r.first.getSample (c, i - latency)));
    return e;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    {
        TweespanProcessor p; set (p, "mix", 0); p.prepareToPlay (fs, 256);
        check (p.getLatencySamples() > 0, "reported latency in samples", p.getLatencySamples());
        const auto e = nullError (run (p, 20000, 256), p.getLatencySamples(), 1000);
        check (e < 1e-6f, "mix 0% equals the latency-aligned input", e);
    }
    { TweespanProcessor p; set (p, "bypass", 1); p.prepareToPlay (fs, 256);
      const auto e = nullError (run (p, 20000, 256), p.getLatencySamples(), 1000); check (e < 1e-6f, "bypass equals the latency-aligned input", e); }
    for (int os = 0; os < 4; ++os)
    {
        TweespanProcessor p; set (p, "aOn", 0); set (p, "bOn", 0); set (p, "colour", 0); set (p, "oversampling", (float) os); p.prepareToPlay (fs, 256);
        const auto e = nullError (run (p, 20000, 256), p.getLatencySamples(), 1000);
        check (e < 2e-3f, "wet path aligned with dry at " + String (1 << os) + "x", e);
    }
    {
        TweespanProcessor p; p.prepareToPlay (fs, 512); const auto x = run (p, 30000, 512);
        TweespanProcessor q; q.prepareToPlay (fs, 512); const auto y = run (q, 30000, 37);
        float e = 0; for (int i = 0; i < 30000; ++i) e = jmax (e, std::abs (x.second.getSample (0, i) - y.second.getSample (0, i)));
        check (e < 1e-4f, "result does not depend on block size", e);
        check (p.reductionA > 1 && p.reductionB > 0, "both compressors reduce gain (A shown)", p.reductionA);
    }
    {
        TweespanProcessor p; p.prepareToPlay (fs, 128); Random rng (1); float worst = 0; bool finite = true;
        const auto r = run (p, 960000, 128, [&] (int s) { if (s % 4096 == 0) for (auto* q : p.getParameters()) q->setValueNotifyingHost (rng.nextFloat()); });
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 960000; ++i) { const float v = r.second.getSample (c, i); finite &= std::isfinite (v); worst = jmax (worst, std::abs (v)); }
        check (finite, "random automation stays finite (peak shown)", worst);
    }
    {
        // Switching routing, colour and quality mid-stream must not click.
        TweespanProcessor p; p.prepareToPlay (fs, 128); int k = 0;
        const auto r = run (p, 96000, 128, [&] (int s) { if (s > 0 && s % 9600 == 0) { ++k; set (p, "routing", (float) (k % 3)); set (p, "colour", (float) (k % 4)); set (p, "oversampling", (float) (k % 4)); } });
        float jump = 0; for (int i = 1000; i < 96000; ++i) jump = jmax (jump, std::abs (r.second.getSample (0, i) - r.second.getSample (0, i - 1)));
        check (jump < 0.056f, "switching modes causes no sample jump", jump);
    }
    {
        TweespanProcessor p; p.applyPreset (4); MemoryBlock m; p.getStateInformation (m);
        TweespanProcessor q; q.setStateInformation (m.getData(), (int) m.getSize()); float e = 0;
        for (int i = 0; i < p.getParameters().size(); ++i) e = jmax (e, std::abs (p.getParameters()[i]->getValue() - q.getParameters()[i]->getValue()));
        check (e < 1e-5f, "saved state restores every parameter", e);
    }
    {
        // External key: silence on the sidechain must mean no reduction.
        TweespanProcessor p; auto layout = p.getBusesLayout(); layout.inputBuses.getReference (1) = AudioChannelSet::stereo();
        const bool ok = p.setBusesLayout (layout); set (p, "keyExt", 1); p.prepareToPlay (fs, 256); run (p, 20000, 256);
        check (ok && p.reductionA < 1e-6f, "silent external sidechain gives no reduction", p.reductionA);
    }
    {
        TweespanProcessor p; auto layout = p.getBusesLayout(); layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = AudioChannelSet::mono();
        check (p.setBusesLayout (layout), "mono layout accepted", p.getMainBusNumInputChannels());
    }
    {
        TweespanProcessor p; set (p, "oversampling", 3); p.prepareToPlay (fs, 256);
        const auto t = Time::getMillisecondCounterHiRes(); run (p, 480000, 256);
        const double load = (Time::getMillisecondCounterHiRes() - t) / 10000 * 100;
        check (load < 10, "CPU % of one core at 8x, 48 kHz", load);
    }
    if (argc > 1)
        for (const int preset : { 3, 2 })
        {
            TweespanProcessor p; p.applyPreset (preset); p.prepareToPlay (fs, 256); run (p, 48000, 256);
            std::unique_ptr<AudioProcessorEditor> e (p.createEditor());
            const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
            const File f (File (String (argv[1])).getChildFile ("ui-" + String (preset) + ".png")); f.deleteFile();
            FileOutputStream s (f); PNGImageFormat().writeImageToStream (image, s);
        }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
