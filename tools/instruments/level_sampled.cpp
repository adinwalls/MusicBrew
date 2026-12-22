// Measures the sampled instruments for LEVELS in build_sampled.py. Not part of the app.
// usage: level_sampled <resources/instruments> <id> <events: beat length note velocity, one a line> <bpm> [wet.f32]
// Prints the loudness (root mean square) before the finishing and after it; set `level` so the first becomes 0.2.
#include "Instrument.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
using namespace musicbrew;
int main(int argc, char** argv)
{
    if (argc < 5) return 1;
    const double sr = 48000.0, beat = 60.0 / std::atof(argv[4]) * sr;
    std::string error;
    const auto inst = Instrument::load(std::string(argv[1]) + "/" + argv[2], sr, error);
    if (!inst) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    struct Ev { int64_t at, len; int note; float v; };
    std::vector<Ev> ev; std::ifstream in(argv[3]); double b, l, v; int k;
    while (in >> b >> l >> k >> v) ev.push_back({ (int64_t) (b * beat), (int64_t) (l * beat), k, (float) v });
    const int n = 256, blocks = (int) ((16 * beat + 2 * sr) / n);
    auto shared = std::make_shared<InstrumentShared>();
    double before = 0.0, after = 0.0, peak = 0.0; std::vector<float> out; float L[n], R[n]; double busy = 0.0;
    for (int q = 0; q < blocks; ++q)
    {
        std::fill(L, L + n, 0.0f); std::fill(R, R + n, 0.0f);
        const auto t0 = std::chrono::steady_clock::now();
        for (const auto& e : ev) if (e.at >= (int64_t) q * n && e.at < (int64_t) (q + 1) * n) shared->noteOn(*inst, e.note, e.v, (int) (e.at - (int64_t) q * n), e.len, false);
        shared->render(*inst, L, R, n, sr);
        for (int i = 0; i < n; ++i) before += 0.5 * (L[i] * L[i] + R[i] * R[i]);
        shared->finish.process(inst->finish, inst->id, L, R, n, sr);
        busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        for (int i = 0; i < n; ++i) { after += 0.5 * (L[i] * L[i] + R[i] * R[i]); peak = std::max(peak, (double) std::max(std::fabs(L[i]), std::fabs(R[i]))); out.push_back(L[i]); out.push_back(R[i]); }
    }
    const double total = (double) blocks * n;
    std::printf("%s %.5f %.5f %.3f %.4f\n", argv[2], std::sqrt(before / total), std::sqrt(after / total), peak, busy / (total / sr));
    if (argc > 5) if (FILE* f = std::fopen(argv[5], "wb")) { std::fwrite(out.data(), 4, out.size(), f); std::fclose(f); }
}
