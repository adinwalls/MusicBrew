// The tablet's one sound output. AppController drives it as it does PipeWire on the desktop (TabletAudio.cpp implements
// PipeWireOutput.hpp), with the microphone beside it, and the instrument to play is mixed in on top, so one can play along with a song.
#pragma once
#include "AudioOut.hpp"

namespace TabletAudio
{
AudioOut* out();                                         // null until AppController has started it
void look();                                             // call twice a second: takes care of headphones coming and going
void setKeysInSong(bool on);                              // the keys sound through a track of the song: keep its delay short
int dropouts();                                          // how many gaps there have been in the sound
int busy();                                              // percent of the time there is that making the sound takes
uint32_t blocks();                                       // how many times Android has asked for sound
using Extra = void (*)(void* who, float* interleaved, int frames);     // fills the buffer; called on the audio thread
void setExtra(Extra play, void* who);                    // set to null only after the output has been stopped
}
