#pragma once
#include <QString>
// Makes a WAV of an audio file MusicBrew does not read itself (M4A and the like), with what the system has for it:
// Android's own decoders on a tablet, the ffmpeg program on a computer. At most half an hour. Slow: never on the screen's thread.
bool convertToWav(const QString& from, const QString& to, QString& error);
// The other way: a small file to send to somebody, AAC at 256 kbit/s, from a stereo WAV that MusicBrew exported.
bool convertToM4a(const QString& wav, const QString& to, QString& error);
