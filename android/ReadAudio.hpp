#pragma once
#include <string>
#include <vector>
namespace musicbrew
{
struct AudioData { std::vector<float> samples; int channels = 0, rate = 0; };      // interleaved, as stored in the file
bool readAudio(const std::string& path, AudioData& into, std::string& error);
}
