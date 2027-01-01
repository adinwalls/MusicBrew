#pragma once
#include <cstddef>
#include <cstdint>
// Takes the bytes a MIDI keyboard sends apart. They may come in pieces of any size, with the status left out when it is the
// same as before, and with clock bytes in between. note(0..127, 0..127), velocity 0 lets go; note(255, 1 or 0) is the pedal.
struct MidiBytes
{
    template <class Note> void take(const uint8_t* b, size_t n, Note&& note)
    {
        for (size_t i = 0; i < n; ++i)
        {
            const uint8_t x = b[i];
            if (x >= 0xf8) continue;                                       // clock and the like, allowed anywhere
            if (x >= 0x80) { status = x >= 0xf0 ? 0 : x; have = 0; continue; }      // the start of a message; a long one (SysEx) is passed over
            if (status == 0) continue;
            const int kind = status & 0xf0;
            if (kind == 0xc0 || kind == 0xd0) continue;                    // one byte, and nothing for us
            if (have == 0) { first = x; have = 1; continue; }
            have = 0;
            if (kind == 0x90) note((int) first, (int) x);
            else if (kind == 0x80) note((int) first, 0);
            else if (kind == 0xb0 && first == 64) note(255, x >= 64 ? 1 : 0);
            else if (kind == 0xb0 && (first == 120 || first == 123)) for (int k = 0; k < 128; ++k) note(k, 0);      // all notes off
        }
    }
    uint8_t status = 0, first = 0;
    int have = 0;
};
