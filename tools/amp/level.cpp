// Measures AmpBrew on a played guitar (plucked-string chords at the level of a guitar plugged straight in):
// loudness at each Drive setting, for the level-matching table in src/engine/Amp.cpp, and where the sound sits.
//   g++ -O2 -std=c++20 -Isrc/engine tools/amp/level.cpp build/libmbdsp.a -o /tmp/amplevel && /tmp/amplevel
#include "Amp.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace musicbrew;

static std::vector<float> guitar(double sr, double seconds)
{
    const int n = (int) (sr * seconds);
    std::vector<float> out((size_t) n, 0.0f);
    const double chords[4][4] = { { 82.4, 123.5, 164.8, 207.7 }, { 110.0, 164.8, 220.0, 277.2 }, { 73.4, 110.0, 146.8, 185.0 }, { 98.0, 146.8, 196.0, 246.9 } };
    srand(7);
    for (int c = 0; c * 0.75 < seconds; ++c)
        for (int s = 0; s < 4; ++s)
        {
            const double hz = chords[c % 4][s]; const int len = (int) (sr / hz);
            std::vector<double> d((size_t) len); for (auto& v : d) v = rand() / (double) RAND_MAX * 2 - 1;
            double prev = 0; const int start = (int) ((c * 0.75 + s * 0.012) * sr);
            for (int i = 0; start + i < n && i < (int) (sr * 1.5); ++i)
            {
                const double v = d[(size_t) (i % len)]; const double nv = 0.996 * 0.5 * (v + prev); prev = v; d[(size_t) (i % len)] = nv;
                out[(size_t) (start + i)] += (float) (v * 0.09 * (c % 2 ? 0.6 : 1.0));
            }
        }
    return out;
}
static double db(double e) { return 10 * std::log10(e + 1e-20); }
static double band(const std::vector<float>& x, double sr, double lo, double hi)      // energy between two frequencies
{
    auto bq = [&](double hz, bool high) { AmpInsert::Biquad b; if (high) b.highpass(sr, hz, 0.707); else b.lowpass(sr, hz, 0.707); return b; };
    AmpInsert::Biquad h1 = bq(lo, true), h2 = bq(lo, true), l1 = bq(hi, false), l2 = bq(hi, false);
    double e = 0; for (float v : x) { const double y = l2.run(l1.run(h2.run(h1.run(v)))); e += y * y; }
    return e / x.size();
}
int main()
{
    const double sr = 48000;
    const auto dry = guitar(sr, 12);
    double e = 0, pk = 0; for (float v : dry) { e += v * v; pk = std::max(pk, (double) std::fabs(v)); }
    printf("guitar in: rms %.1f dB, peak %.1f dB\n", db(e / dry.size()), 20 * std::log10(pk));
    for (int blend : { 50, 0, 100 })
    {
        printf("blend %d\n drive   rms   peak  crest | <120  120-400 400-1.5k 1.5-4k  >4k (dB of whole)\n", blend);
        for (int d = 0; d <= 100; d += 10)
        {
            AmpInsert amp(sr);
            amp.setParam(AmpInsert::pDrive, (float) d); amp.setParam(AmpInsert::pBlend, (float) blend); amp.setParam(AmpInsert::pTension, 0); amp.setParam(AmpInsert::pWidth, 0);
            std::vector<float> l = dry, r = dry;
            for (size_t at = 0; at < l.size(); at += 256) amp.process(l.data() + at, r.data() + at, (int) std::min<size_t>(256, l.size() - at));
            double eo = 0, po = 0; for (size_t i = (size_t) sr; i < l.size(); ++i) { eo += l[i] * l[i]; po = std::max(po, (double) std::fabs(l[i])); }
            eo /= (l.size() - sr);
            const double all = band(l, sr, 20, 20000);
            printf(" %3d  %6.1f %6.1f %5.1f | %5.1f %5.1f %5.1f %5.1f %5.1f\n", d, db(eo), 20 * std::log10(po), 20 * std::log10(po) - db(eo),
                   db(band(l, sr, 20, 120) / all), db(band(l, sr, 120, 400) / all), db(band(l, sr, 400, 1500) / all), db(band(l, sr, 1500, 4000) / all), db(band(l, sr, 4000, 20000) / all));
        }
    }
    {   // aliasing: a 5 kHz tone flat out; whatever is not at a multiple of 5 kHz is folded back
        AmpInsert amp(sr); amp.setParam(AmpInsert::pDrive, 100); amp.setParam(AmpInsert::pBlend, 0); amp.setParam(AmpInsert::pTension, 0); amp.setParam(AmpInsert::pTone, 100);
        const int n = 1 << 16; std::vector<float> l((size_t) n * 2), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.2 * std::sin(2 * M_PI * 5000.0 * i / sr)); r = l;
        for (size_t at = 0; at < l.size(); at += 256) amp.process(l.data() + at, r.data() + at, 256);
        double tot = 0, harm = 0;
        for (int kHz = 0; kHz < 24000; kHz += 125)
        {
            double re = 0, im = 0; for (int i = 0; i < 48000; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / 48000.0); re += w * l[(size_t) (n + i)] * std::cos(2 * M_PI * kHz * i / sr); im += w * l[(size_t) (n + i)] * std::sin(2 * M_PI * kHz * i / sr); }
            const double p = re * re + im * im; if (kHz == 0) continue; tot += p; if (kHz % 5000 == 0) harm += p;
        }
        printf("aliasing at 5 kHz flat out: %.1f dB below the sound\n", -db((tot - harm) / tot));
    }
}
