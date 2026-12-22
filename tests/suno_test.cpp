// Tests for reading Suno stem names and placing the stems (src/engine/Suno.cpp). No Qt, no audio.
#include "../src/engine/Suno.hpp"
#include <cmath>
#include <cstdio>
#include <string>

using namespace musicbrew;

static int failures = 0;
static void check(bool ok, const std::string& what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) ++failures; }
static bool near(double a, double b, double tol = 1e-6) { return std::fabs(a - b) <= tol; }

int main()
{
    {   // Suno's stems zip
        const std::vector<std::string> zip = { "0 Over Again", "1 FX", "2 Synth", "3 Percussion", "4 Bass", "5 Drums", "6 Backing_Vocals", "7 Vocals", "8 sample" };
        check(suno::songTitle(zip) == "Over Again", "the zip's song name comes from its full mix (0)");
        check(suno::looksLikeStems(zip), "Suno's zip looks like stems");
        const auto mix = suno::readName("0 Over Again", "Over Again");
        check(mix.fullMix && !mix.known, "0 is the full mix");
        check(suno::readName("0 Bass Drop").fullMix, "0 is the full mix even when the title names a part");
        const auto bv = suno::readName("6 Backing_Vocals");
        check(bv.known && bv.label == "Backing Vocals" && bv.sounds == "Vocal" && bv.order == 1, "6 Backing_Vocals is the backing vocals");
        const auto v = suno::readName("7 Vocals");
        check(v.label == "Vocals" && v.sounds == "Vocal" && v.order == 0, "7 Vocals is the lead vocal, first in the list");
        const auto d = suno::readName("5 Drums");
        check(d.label == "Drums" && d.drums && d.sounds == "Drums", "5 Drums is drums");
        check(suno::readName("3 Percussion").drums, "percussion counts as drums for finding the beat");
        check(suno::readName("8 sample").label == "Sample", "8 sample is the sample stem");
        check(suno::readName("1 FX").label == "FX" && suno::readName("1 FX").sounds.empty(), "FX has no instrument tag");
    }
    {   // stems downloaded one at a time
        const std::vector<std::string> one = { "Let Me Out (Vocals)", "Let Me Out (Drums)", "Let Me Out (Bass)", "Let Me Out (Instrumental)" };
        check(suno::songTitle(one) == "Let Me Out", "the song name is what the stems share");
        check(suno::looksLikeStems(one), "single stems look like stems");
        check(suno::readName("Let Me Out (Bass)").label == "Bass", "(Bass) is the bass");
        check(suno::readName("Let Me Out - Guitar").label == "Guitar", "- Guitar is the guitar");
        check(suno::readName("Bass Drop (Vocals)").label == "Vocals", "the part in brackets wins over a part word in the title");
        check(suno::readName("Let Me Out (Instrumental)").label == "Instrumental", "the instrumental");
        check(suno::readName("Song (Bassoon)").label == "Woodwinds", "a bassoon is not the bass");
        check(suno::readName("Song (Electric Guitar)").sounds == "Guitar", "an electric guitar is a guitar");
        check(suno::readName("Song (Harp)").label == "Harp" && !suno::readName("Song (Harp)").known, "an unknown part keeps its own name");
        check(suno::songTitle({ "Song A (Vocals)", "Song B (Drums)" }) == "Suno song", "stems from two songs get a plain name");
    }
    {   // not stems
        check(!suno::looksLikeStems({ "holiday photos" }), "an ordinary file is not stems");
        check(!suno::looksLikeStems({ "Vocals" }), "one unnumbered part alone is not enough");
        check(suno::songTitle({ "Over Again" }) == "Over Again", "a single song file is named after the song");
    }
    {   // the zip's own form, for files with no other sign of where they came from
        check(suno::inZipForm({ "5 Drums", "7 Vocals" }), "numbered stems are in the zip's form");
        check(!suno::inZipForm({ "vocals", "drums" }), "plain names are not");
        check(!suno::inZipForm({ "01 Intro", "02 Outro" }), "numbered album tracks are not");
    }
    {   // tempo in a name
        check(near(suno::tempoInName("Over Again 92 BPM"), 92.0), "92 BPM in a name");
        check(near(suno::tempoInName("beat_120bpm_final"), 120.0), "120bpm in a name");
        check(suno::tempoInName("Track 7 Vocals") == 0.0, "no tempo in a name");
        check(suno::tempoInName("999 BPM") == 0.0, "an impossible tempo is ignored");
    }
    {   // where a download came from
        check(suno::fromSuno("https://cdn1.suno.ai/abc.wav"), "Suno's file server");
        check(suno::fromSuno("https://suno.com/song/abc"), "suno.com");
        check(suno::fromSuno("https://studio-api.prod.suno.com/x?y=1"), "a part of suno.com");
        check(!suno::fromSuno("https://notsuno.com/x"), "a look-alike name is not Suno");
        check(!suno::fromSuno("https://suno.com.evil.example/x"), "suno.com in front of another site is not Suno");
        check(!suno::fromSuno("https://example.com/?r=https://suno.com"), "Suno in the query is not Suno");
        check(!suno::fromSuno(""), "no address");
    }
    {   // tempo
        check(near(suno::tidyTempo(91.93), 92.0), "rounded to a whole BPM when close");
        check(near(suno::tidyTempo(91.5), 91.5), "left alone when not close");
        check(near(suno::tidyTempo(60.0, 120.0), 120.0), "heard at half speed: doubled to match the song");
        check(near(suno::tidyTempo(184.0, 92.0), 92.0), "heard at double speed: halved to match the song");
        check(near(suno::tidyTempo(100.0, 120.0), 100.0), "a different tempo is kept");
        check(suno::tidyTempo(0.0, 120.0) == 0.0, "no beat heard: 0");
    }
    {   // placing the stems
        // 120 BPM, first downbeat 0.5 s in (1 beat): to land on bar 3 (beat 8), the files start one beat earlier.
        check(near(suno::startBeat(8.0, 0.5, 120.0), 7.0), "the first downbeat lands on the bar line");
        check(near(suno::startBeat(0.0, 0.5, 120.0), 3.0), "never before the start: a bar later");
        check(near(suno::startBeat(8.0, 2.5, 120.0), 7.0), "a downbeat in the second bar counts as the first");
        check(near(suno::startBeat(4.0, 0.0, 92.0), 4.0), "a downbeat at the very start: on the bar");
        check(near(suno::startBeat(4.0, 1.0, 0.0), 4.0), "no tempo: on the bar");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
