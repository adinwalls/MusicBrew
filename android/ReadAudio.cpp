// Reads WAV, AIFF, FLAC, MP3 and Ogg Vorbis for AudioClip::load on Android, where there is no libsndfile.
// android/song_test.cpp checks that every kind comes out as it does on the desktop, sample for sample in time.
#include "ReadAudio.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../vendor/dr/dr_flac.h"
#include "../vendor/dr/dr_mp3.h"
#include "../vendor/dr/dr_wav.h"
#define STB_VORBIS_HEADER_ONLY
#include "../vendor/stb/stb_vorbis.c"

namespace musicbrew
{

static constexpr uint64_t kMost = 48000ull * 60 * 30;        // half an hour, as on the desktop

template <class Read> static bool gather(AudioData& d, uint64_t frames, int channels, int rate, std::string& error, Read read)
{
    if (channels <= 0 || rate <= 0) { error = "The file has no audio in it."; return false; }
    if (frames > kMost) { error = "The file is longer than 30 minutes."; return false; }
    d.channels = channels; d.rate = rate;
    d.samples.resize((size_t) frames * (size_t) channels);
    size_t got = 0;
    while (got < frames) { const uint64_t n = read(d.samples.data() + got * (size_t) channels, frames - got); if (n == 0) break; got += (size_t) n; }
    d.samples.resize(got * (size_t) channels);
    if (got == 0) error = "The file could not be decoded.";
    return got > 0;
}

bool readAudio(const std::string& path, AudioData& d, std::string& error)
{
    unsigned char head[12] {};
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { error = "The file could not be opened."; return false; }
    const size_t n = std::fread(head, 1, sizeof head, f);
    std::fclose(f);
    auto is = [&](const char* what) { return n >= 4 && std::memcmp(head, what, 4) == 0; };

    if (is("fLaC"))
    {
        drflac* x = drflac_open_file(path.c_str(), nullptr);
        if (!x) { error = "The FLAC file is damaged."; return false; }
        const bool ok = gather(d, x->totalPCMFrameCount, x->channels, (int) x->sampleRate, error, [&](float* to, uint64_t want) { return drflac_read_pcm_frames_f32(x, want, to); });
        drflac_close(x);
        return ok;
    }
    if (is("OggS"))
    {
        int problem = 0;
        stb_vorbis* x = stb_vorbis_open_filename(path.c_str(), &problem, nullptr);
        if (!x) { error = "This kind of Ogg file cannot be read."; return false; }
        const stb_vorbis_info info = stb_vorbis_get_info(x);
        const bool ok = gather(d, stb_vorbis_stream_length_in_samples(x), info.channels, (int) info.sample_rate, error, [&](float* to, uint64_t want) {
            return (uint64_t) std::max(0, stb_vorbis_get_samples_float_interleaved(x, info.channels, to, (int) std::min<uint64_t>(want * (uint64_t) info.channels, 1 << 20))); });
        stb_vorbis_close(x);
        return ok;
    }
    if (is("RIFF") || is("RF64") || is("RIFX") || is("FORM") || is("riff"))
    {
        drwav x;
        if (!drwav_init_file(&x, path.c_str(), nullptr)) { error = "This kind of WAV file cannot be read."; return false; }
        const bool ok = gather(d, x.totalPCMFrameCount, x.channels, (int) x.sampleRate, error, [&](float* to, uint64_t want) { return drwav_read_pcm_frames_f32(&x, want, to); });
        drwav_uninit(&x);
        return ok;
    }
    // M4A, WebM, AAC and AMR: the MP3 reader would look for something to play in them, and may find noise.
    if ((n >= 8 && std::memcmp(head + 4, "ftyp", 4) == 0) || is("\x1a\x45\xdf\xa3") || is("#!AM") || (n >= 2 && head[0] == 0xff && (head[1] & 0xf6) == 0xf0)) { error = "This kind of file cannot be read."; return false; }
    drmp3 x;
    if (!drmp3_init_file(&x, path.c_str(), nullptr)) { error = "This kind of file cannot be read."; return false; }
    const uint64_t frames = drmp3_get_pcm_frame_count(&x);
    const bool ok = gather(d, frames, (int) x.channels, (int) x.sampleRate, error, [&](float* to, uint64_t want) { return drmp3_read_pcm_frames_f32(&x, want, to); });
    drmp3_uninit(&x);
    return ok;
}

} // namespace musicbrew
