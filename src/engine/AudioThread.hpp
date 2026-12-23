// MusicBrew - puts the processor in the right state for making sound, for as long as this object lives.
#pragma once
#include <cstdint>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace musicbrew
{

struct AudioThread
{
#if defined(__SSE__)
    // Very small numbers (a reverb tail dying away) are treated as zero; left alone they slow the processor many times over.
    unsigned old = _mm_getcsr();
    AudioThread() noexcept
    {
        _mm_setcsr(old | 0x8040);
        // Code that ran before us (Qt, PipeWire) may leave the upper halves of the AVX registers in use. Every sine and
        // exponential after that waits on them: up to thirteen times slower, measured. This marks them empty.
        static const bool avx = __builtin_cpu_supports("avx");
        if (avx) __asm__ __volatile__("vzeroupper" : : : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15");
    }
    ~AudioThread() { _mm_setcsr(old); }
#elif defined(__aarch64__)
    uint64_t old = 0;
    AudioThread() noexcept
    {
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(old));
        const uint64_t flush = old | (1ull << 24);
        __asm__ __volatile__("msr fpcr, %0" : : "r"(flush));
    }
    ~AudioThread() { __asm__ __volatile__("msr fpcr, %0" : : "r"(old)); }
#endif
    AudioThread(const AudioThread&) = delete;
    AudioThread& operator=(const AudioThread&) = delete;
};

} // namespace musicbrew
