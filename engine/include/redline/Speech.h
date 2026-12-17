#pragma once
// Text to speech, for reading menus aloud (an accessibility option). Uses
// the voice built into Windows (SAPI). On other systems it says nothing,
// and available() is false.

#include <memory>
#include <string>

namespace redline {

class Speech {
public:
    Speech();
    ~Speech();
    Speech(const Speech&) = delete;
    Speech& operator=(const Speech&) = delete;

    bool available() const;
    // Says `text`, cutting off whatever was being said (menus move fast).
    void say(const std::string& text);
    void stop();
    // -10 (slow) .. 10 (fast), 0 = normal.
    void setRate(int rate);
    // 0 .. 1.
    void setVolume(float volume);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace redline
