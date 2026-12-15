#include <string>
#include <vector>

std::vector<float> capture_audio(int, double)
{
    return {};
}

std::string recognize_google_local(const std::vector<float>&)
{
    return "";
}

std::string merge_transcripts(
    const std::string& whisper_text,
    const std::string& google_text)
{
    return whisper_text.empty() ? google_text : whisper_text;
}
