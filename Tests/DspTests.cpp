#include "../Source/CompressorCore.h"
#include <cstdio>
#include <vector>
using namespace tweespan;
static int failures = 0;
static void check (bool ok, const char* name, double got) { std::printf ("%s  %-52s %.4f\n", ok ? "PASS" : "FAIL", name, got); failures += ! ok; }
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }
constexpr double fs = 48000;
static float sine (int n, float hz, float amp) { return amp * (float) std::sin (2 * M_PI * hz * n / fs); }
static double harmonic (const std::vector<float>& x, double hz)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < x.size(); ++i) { re += x[i] * std::cos (2 * M_PI * hz * i / fs); im += x[i] * std::sin (2 * M_PI * hz * i / fs); }
    return 2 * std::sqrt (re * re + im * im) / x.size();
}
int main()
{
    StageParams p; p.thresholdDb = -20; p.ratio = 4; p.kneeDb = 0; p.attackMs = 10; p.releaseMs = 100;
    VcaStage s; s.prepare (fs); s.set (p);
    check (near (s.staticReduction (-8), 9, 1e-3), "4:1, 12 dB over -> 9 dB reduction", s.staticReduction (-8));
    check (s.staticReduction (-21) == 0, "below threshold -> none", s.staticReduction (-21));
    p.kneeDb = 6; s.set (p);
    check (near (s.staticReduction (-17), 2.25, 1e-3) && near (s.staticReduction (-23), 0, 1e-3), "knee joins both segments", s.staticReduction (-17));
    p.kneeDb = 0; s.set (p); s.reset();
    const float dc = dbToGain (-8);
    for (int i = 0; i < 480; ++i) s.process (dc, dc, 1);
    check (near (s.reductionDb(), 9 * 0.632, 0.05), "10 ms attack reaches 63% in 10 ms", s.reductionDb());
    for (int i = 0; i < 48000; ++i) s.process (dc, dc, 1);
    for (int i = 0; i < 4800; ++i) s.process (0, 0, 1);
    check (near (s.reductionDb(), 9 * 0.368, 0.05), "100 ms release falls to 37% in 100 ms", s.reductionDb());

    s.reset(); for (int i = 0; i < 48000; ++i) s.process (dc, 0, 0);
    check (s.reductionDb (1) == 0, "link 0%: silent channel untouched", s.reductionDb (1));
    s.reset(); for (int i = 0; i < 48000; ++i) s.process (dc, 0, 1);
    check (near (s.reductionDb (1), 9, 0.01), "link 100%: both channels equal", s.reductionDb (1));

    p.autoRelease = true; s.set (p);
    s.reset(); for (int i = 0; i < 480000; ++i) s.process (dc, dc, 1);
    check (near (s.reductionDb(), 9, .05), "two-stage release: same steady reduction", s.reductionDb());
    for (int i = 0; i < 14400; ++i) s.process (0, 0, 1);
    const double left = s.reductionDb() / 9;
    check (left > 0.1 && left < 0.2, "two-stage release: 80% gone within 300 ms", left);
    for (int i = 0; i < 33600; ++i) s.process (0, 0, 1);
    check (s.reductionDb() / 9 > 0.07, "two-stage release: tail lasts over a second", s.reductionDb() / 9);
    p.autoRelease = false;

    auto settle = [&] (Routing r, float ampL, float ampR, bool ext, DualCompressor& d)
    {
        d.prepare (fs); d.routing = r; d.a.set (p); d.b.set (p);
        float l = 0, rr = 0;
        for (int i = 0; i < 96000; ++i) { l = ampL; rr = ampR; d.process (l, rr, ext ? dc : ampL, ext ? dc : ampR, ext, 1); }
        return gainToDb (std::abs (l));
    };
    { DualCompressor d; settle (Routing::serial, dc, dc, false, d);
      check (near (d.a.reductionDb(), 9, .3) && near (d.b.reductionDb(), 2.25, .3), "serial: B works on A's output (2.25 dB)", d.b.reductionDb()); }
    { DualCompressor d; settle (Routing::serial, 0.001f, 0.001f, true, d);
      check (near (d.b.reductionDb(), 9, .3), "external key drives both stages", d.b.reductionDb()); }
    { DualCompressor d; settle (Routing::midSide, dc, dc, false, d);
      check (near (d.a.reductionDb(), 9, .3) && d.b.reductionDb() < 0.001, "mid/side: mono signal leaves B idle", d.b.reductionDb()); }
    { DualCompressor d; const float o = settle (Routing::parallel, dc, dc, false, d);
      check (near (o, -17, .3), "parallel: two equal stages keep level", o); }
    { DualCompressor d; auto q = p; q.on = false; d.prepare (fs); d.a.set (q); d.b.set (q); d.a.reset(); d.b.reset(); float err = 0;
      for (auto r : { Routing::serial, Routing::parallel, Routing::midSide }) { d.routing = r;
        for (int i = 0; i < 1000; ++i) { float l = sine (i, 440, .8f), rr = sine (i, 333, .5f); const float l0 = l, r0 = rr; d.process (l, rr, l, rr, false, 1); err = std::max ({ err, std::abs (l - l0), std::abs (rr - r0) }); } }
      check (err < 1e-6, "both stages off is transparent", err); }

    auto filt = [] (float hz, float hp, float tilt) { KeyFilter f; f.prepare (fs); f.set (hp, tilt); float m = 0; for (int i = 0; i < 48000; ++i) { float y = f.process (0, sine (i, hz, 1)); if (i > 24000) m = std::max (m, std::abs (y)); } return gainToDb (m); };
    check (near (filt (100, 100, 0), -3, .1), "key high-pass is -3 dB at cutoff", filt (100, 100, 0));
    check (near (filt (1000, 20, 0), 0, .02), "key filter flat when off", filt (1000, 20, 0));
    check (near (filt (30, 20, 6), -6, .2), "tilt +6 lowers bass by 6 dB", filt (30, 20, 6));

    const char* names[] = { "off", "clean", "warm", "dense" };
    for (int t = 1; t < 4; ++t) for (float drive : { 0.0f, 1.0f })
    {
        Transformer x; x.set (t, drive); x.prepare (fs);
        std::vector<float> out;
        for (int i = 0; i < 96000; ++i) { x.tick(); float y = x.process (0, sine (i, 100, 0.5f)); if (i >= 48000) out.push_back (y); }
        const double f = harmonic (out, 100); double h = 0; for (int k = 2; k < 10; ++k) h += std::pow (harmonic (out, 100 * k), 2);
        const double thd = 100 * std::sqrt (h) / f;
        char n[80]; std::snprintf (n, 80, "colour %s, drive %.0f%%: THD %% at -6 dBFS", names[t], drive * 100);
        check (std::isfinite (thd) && thd > 0 && thd < 40, n, thd);
    }
    auto colour = [] (int t, float drive, float hz, float amp, int k)
    {
        Transformer x; x.set (t, drive); x.prepare (fs); std::vector<float> o;
        for (int i = 0; i < 144000; ++i) { x.tick(); float y = x.process (0, sine (i, hz, amp)); if (i >= 96000) o.push_back (y); }
        return harmonic (o, hz * k);
    };
    auto tone = [&] (int t, float hz) { return 20 * std::log10 (colour (t, 0, hz, 0.001f, 1) / 0.001); };
    check (near (tone (1, 1000), 0, .05) && tone (1, 20000) > 0.3, "clean: flat mids, lifted air (dB at 20 kHz)", tone (1, 20000));
    check (near (tone (2, 100), 0.6, .06), "warm: lift at 100 Hz (dB)", tone (2, 100));
    check (near (tone (3, 40), 0.8, .08), "dense: lift at 40 Hz (dB)", tone (3, 40));
    for (float d : { 0.0f, 0.2f, 1.0f })
    {
        auto thd = [&] (int t) { double h = 0; for (int k = 2; k < 8; ++k) h += std::pow (colour (t, d, 100, .25f, k), 2); return 100 * std::sqrt (h) / colour (t, d, 100, .25f, 1); };
        const double c = thd (1), w = thd (2), e = thd (3);
        std::printf ("      drive %.0f%%, 100 Hz at -12 dBFS: clean %.3f%% warm %.3f%% dense %.3f%%\n", d * 100, c, w, e);
        check (c < w && w < e, "distortion rises clean < warm < dense", e);
    }
    check (colour (2, .2f, 100, .25f, 2) > 3 * colour (2, .2f, 100, .25f, 3), "warm: even harmonics dominate", colour (2, .2f, 100, .25f, 2) / colour (2, .2f, 100, .25f, 3));
    { AutoGain g; g.prepare (fs); float v = 0; for (int i = 0; i < 480000; ++i) { float x = sine (i, 200, .5f); v = g.next (true, x, x, x * .5f, x * .5f); }
      check (near (gainToDb (v), 6.02, .1), "auto gain restores a 6 dB loss", gainToDb (v)); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
