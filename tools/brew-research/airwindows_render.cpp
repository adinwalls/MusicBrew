// Offline renderer for one Airwindows effect (LinuxVST source + Plugsalot's VST2 shim).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
int main(int argc, char** argv)
{
    PLUG fx(nullptr);
    fx.setSampleRate(48000.0f);
    if (argc > 1 && !std::strcmp(argv[1], "--names")) {
        for (int i = 0; i < kNumParameters; ++i) { char n[256] = {0}, d[256] = {0}; fx.getParameterName(i, n); fx.getParameterDisplay(i, d); std::printf("%d\t%s\t%.3f\t%s\n", i, n, fx.getParameter(i), d); }
        return 0;
    }
    for (int a = 3; a < argc; ++a) { int i; float v; if (std::sscanf(argv[a], "%d=%f", &i, &v) == 2) fx.setParameter(i, v); }
    FILE* f = std::fopen(argv[1], "rb"); std::fseek(f, 0, SEEK_END); long n = std::ftell(f) / 8; std::fseek(f, 0, SEEK_SET);
    std::vector<float> io(n * 2); std::fread(io.data(), 4, n * 2, f); std::fclose(f);
    std::vector<float> L(n), R(n), oL(n), oR(n);
    for (long k = 0; k < n; ++k) { L[k] = io[2 * k]; R[k] = io[2 * k + 1]; }
    const int B = 256;
    for (long p = 0; p < n; p += B) {
        int m = (int) std::min<long>(B, n - p);
        float* in[2] = { L.data() + p, R.data() + p }; float* out[2] = { oL.data() + p, oR.data() + p };
        fx.processReplacing(in, out, m);
    }
    for (long k = 0; k < n; ++k) { io[2 * k] = oL[k]; io[2 * k + 1] = oR[k]; }
    FILE* o = std::fopen(argv[2], "wb"); std::fwrite(io.data(), 4, n * 2, o); std::fclose(o);
}
