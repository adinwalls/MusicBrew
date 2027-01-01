#include "ConvertAudio.hpp"
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

static const QString kNotAudio = QStringLiteral("it is not an audio or MIDI file MusicBrew can read");

#if defined(__ANDROID__)
#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaMuxer.h>
#include <memory>
#include "ReadAudio.hpp"
#include <sndfile.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

bool convertToWav(const QString& from, const QString& to, QString& error)
{
    const int fd = open(QFile::encodeName(from).constData(), O_RDONLY | O_CLOEXEC);
    struct stat st {};
    if (fd < 0 || fstat(fd, &st) != 0) { if (fd >= 0) close(fd); error = QStringLiteral("it could not be opened"); return false; }
    std::unique_ptr<AMediaExtractor, decltype(&AMediaExtractor_delete)> in(AMediaExtractor_new(), AMediaExtractor_delete);
    const bool known = in && AMediaExtractor_setDataSourceFd(in.get(), fd, 0, st.st_size) == AMEDIA_OK;
    close(fd);
    std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)> codec(nullptr, AMediaCodec_delete);
    int32_t rate = 0, channels = 0;
    for (size_t t = 0; known && !codec && t < AMediaExtractor_getTrackCount(in.get()); ++t)
    {
        std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> f(AMediaExtractor_getTrackFormat(in.get(), t), AMediaFormat_delete);
        const char* mime = nullptr;
        if (!f || !AMediaFormat_getString(f.get(), AMEDIAFORMAT_KEY_MIME, &mime) || QByteArray(mime).left(6) != "audio/") continue;
        codec.reset(AMediaCodec_createDecoderByType(mime));
        AMediaFormat_getInt32(f.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
        AMediaFormat_getInt32(f.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
        AMediaExtractor_selectTrack(in.get(), t);
        if (codec && (AMediaCodec_configure(codec.get(), f.get(), nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(codec.get()) != AMEDIA_OK)) codec.reset();
    }
    if (!codec) { error = kNotAudio; return false; }

    SNDFILE* out = nullptr;
    std::vector<float> x;
    bool fed = false, ended = false, real = false, ok = true;
    int64_t frames = 0;
    for (int idle = 0; ok && !ended && idle < 1000; )       // ten seconds with nothing going in or out: given up
    {
        ++idle;
        if (!fed)
            if (const ssize_t i = AMediaCodec_dequeueInputBuffer(codec.get(), 0); i >= 0)
            {
                size_t room = 0;
                uint8_t* b = AMediaCodec_getInputBuffer(codec.get(), (size_t) i, &room);
                const ssize_t n = b ? AMediaExtractor_readSampleData(in.get(), b, room) : -1;
                fed = n < 0;
                ok = AMediaCodec_queueInputBuffer(codec.get(), (size_t) i, 0, fed ? 0 : (size_t) n, fed ? 0 : (uint64_t) std::max<int64_t>(0, AMediaExtractor_getSampleTime(in.get())), fed ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) == AMEDIA_OK;
                if (!fed) AMediaExtractor_advance(in.get());
                idle = 0;
            }
        AMediaCodecBufferInfo info {};
        const ssize_t o = AMediaCodec_dequeueOutputBuffer(codec.get(), &info, 10000);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED)
        {
            std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> f(AMediaCodec_getOutputFormat(codec.get()), AMediaFormat_delete);
            const int32_t r = rate, c = channels; int32_t kind = 2;
            AMediaFormat_getInt32(f.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
            AMediaFormat_getInt32(f.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
            AMediaFormat_getInt32(f.get(), "pcm-encoding", &kind);
            ok = (kind == 2 || kind == 4) && (!out || (r == rate && c == channels));        // 16-bit or float; never changing halfway
            real = kind == 4; idle = 0;
        }
        else if (o >= 0)
        {
            size_t size = 0;
            const uint8_t* b = AMediaCodec_getOutputBuffer(codec.get(), (size_t) o, &size);
            if (b && info.size > 0 && rate > 0 && channels > 0)
            {
                if (!out)
                {
                    SF_INFO i {}; i.samplerate = rate; i.channels = channels; i.format = SF_FORMAT_WAV | SF_FORMAT_PCM_24;
                    out = sf_open(QFile::encodeName(to).constData(), SFM_WRITE, &i);
                }
                const size_t each = real ? 4 : 2, n = (size_t) info.size / each / (size_t) channels;
                x.resize(n * (size_t) channels);
                if (real) std::memcpy(x.data(), b + info.offset, x.size() * 4);
                else for (size_t k = 0; k < x.size(); ++k) { int16_t v; std::memcpy(&v, b + info.offset + 2 * k, 2); x[k] = (float) v / 32768.0f; }
                ok = out && (n == 0 || sf_writef_float(out, x.data(), (sf_count_t) n) == (sf_count_t) n);
                if (!ok) error = QStringLiteral("there is not enough free space to convert it");
                frames += (int64_t) n;
                if (frames > (int64_t) rate * 60 * 30) { ok = false; error = QStringLiteral("it is longer than 30 minutes"); }
            }
            ended = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            AMediaCodec_releaseOutputBuffer(codec.get(), (size_t) o, false);
            idle = 0;
        }
        else if (o != AMEDIACODEC_INFO_TRY_AGAIN_LATER && o != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) ok = false;
    }
    AMediaCodec_stop(codec.get());
    if (out) ok = sf_close(out) == 0 && ok;
    if (ok && ended && frames > 0) return true;
    if (error.isEmpty()) error = QStringLiteral("the file is damaged, or of a kind this tablet cannot read");
    return false;
}

bool convertToM4a(const QString& wav, const QString& to, QString& error)
{
    error = QStringLiteral("this tablet could not make the small file");
    musicbrew::AudioData d;
    std::string why;
    if (!musicbrew::readAudio(wav.toStdString(), d, why)) { error = QString::fromStdString(why); return false; }
    std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> f(AMediaFormat_new(), AMediaFormat_delete);
    AMediaFormat_setString(f.get(), AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
    AMediaFormat_setInt32(f.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, d.rate);
    AMediaFormat_setInt32(f.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, d.channels);
    AMediaFormat_setInt32(f.get(), AMEDIAFORMAT_KEY_BIT_RATE, 256000);
    AMediaFormat_setInt32(f.get(), AMEDIAFORMAT_KEY_AAC_PROFILE, 2);        // plain AAC (LC), which everything plays
    std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)> codec(AMediaCodec_createEncoderByType("audio/mp4a-latm"), AMediaCodec_delete);
    if (!codec || AMediaCodec_configure(codec.get(), f.get(), nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) != AMEDIA_OK || AMediaCodec_start(codec.get()) != AMEDIA_OK) return false;
    const int fd = open(QFile::encodeName(to).constData(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) { error = QStringLiteral("the small file could not be written"); return false; }
    std::unique_ptr<AMediaMuxer, decltype(&AMediaMuxer_delete)> box(AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4), AMediaMuxer_delete);
    const size_t all = d.samples.size() / (size_t) d.channels;
    size_t at = 0;
    ssize_t track = -1;
    bool fed = false, ended = false, ok = box != nullptr;
    for (int idle = 0; ok && !ended && idle < 1000; )
    {
        ++idle;
        if (!fed)
            if (const ssize_t i = AMediaCodec_dequeueInputBuffer(codec.get(), 0); i >= 0)
            {
                size_t room = 0;
                uint8_t* b = AMediaCodec_getInputBuffer(codec.get(), (size_t) i, &room);
                const size_t n = b ? std::min(all - at, room / 2 / (size_t) d.channels) : 0;
                for (size_t k = 0; k < n * (size_t) d.channels; ++k)
                {
                    const int16_t v = (int16_t) std::clamp(std::lrintf(d.samples[at * (size_t) d.channels + k] * 32767.0f), -32768L, 32767L);
                    std::memcpy(b + 2 * k, &v, 2);
                }
                const uint64_t when = (uint64_t) at * 1000000u / (uint64_t) d.rate;
                at += n; fed = at >= all;
                ok = b && AMediaCodec_queueInputBuffer(codec.get(), (size_t) i, 0, n * 2 * (size_t) d.channels, when, fed ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) == AMEDIA_OK;
                idle = 0;
            }
        AMediaCodecBufferInfo info {};
        const ssize_t o = AMediaCodec_dequeueOutputBuffer(codec.get(), &info, 10000);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED)
        {
            std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> made(AMediaCodec_getOutputFormat(codec.get()), AMediaFormat_delete);
            track = AMediaMuxer_addTrack(box.get(), made.get());
            ok = track >= 0 && AMediaMuxer_start(box.get()) == AMEDIA_OK;
            idle = 0;
        }
        else if (o >= 0)
        {
            size_t size = 0;
            const uint8_t* b = AMediaCodec_getOutputBuffer(codec.get(), (size_t) o, &size);
            if (b && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) ok = track >= 0 && AMediaMuxer_writeSampleData(box.get(), (size_t) track, b, &info) == AMEDIA_OK;
            ended = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            AMediaCodec_releaseOutputBuffer(codec.get(), (size_t) o, false);
            idle = 0;
        }
        else if (o != AMEDIACODEC_INFO_TRY_AGAIN_LATER && o != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) ok = false;
    }
    AMediaCodec_stop(codec.get());
    if (track >= 0) ok = AMediaMuxer_stop(box.get()) == AMEDIA_OK && ok;
    box.reset();
    close(fd);
    if (ok && ended && track >= 0) { error.clear(); return true; }
    QFile::remove(to);
    return false;
}

#else

bool convertToM4a(const QString& wav, const QString& to, QString& error)
{
    QProcess p;
    p.start(QStringLiteral("ffmpeg"), { "-nostdin", "-v", "error", "-i", "file:" + wav, "-c:a", "aac", "-b:a", "256k", "-f", "ipod", "-y", "file:" + to });
    if (p.waitForStarted() && p.waitForFinished(300000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true;
    error = QStringLiteral("the small file could not be made");
    QFile::remove(to);
    return false;
}

bool convertToWav(const QString& from, const QString& to, QString& error)
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
    {
        const QString ext = QFileInfo(from).suffix().toLower();
        const bool sound = QStringList { "m4a", "aac", "mp4", "wma", "opus", "webm", "amr", "3gp", "caf", "mka", "alac" }.contains(ext);
        error = sound ? QStringLiteral("reading .%1 files needs ffmpeg. Install it with “sudo apt install ffmpeg”, then import again").arg(ext) : kNotAudio;
        return false;
    }
    QProcess p;
    // Only the file itself is opened: a playlist in disguise must not make it fetch anything else.
    p.start(ffmpeg, { "-nostdin", "-v", "error", "-protocol_whitelist", "file", "-i", "file:" + QFileInfo(from).absoluteFilePath(), "-map", "0:a:0", "-vn", "-t", "1801", "-c:a", "pcm_s24le", "-f", "wav", "-y", "file:" + to });
    if (!p.waitForStarted() || !p.waitForFinished(300000)) { p.kill(); p.waitForFinished(); error = QStringLiteral("converting it took too long"); return false; }
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && QFileInfo(to).size() > 100) return true;
    error = kNotAudio;
    return false;
}
#endif
