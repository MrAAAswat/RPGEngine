#pragma once
// ImGui text in letters of any kind, with the system's own fonts: titles and folders are written in
// whatever language their owner speaks. ImGui draws letters from a picture made beforehand, so it
// is made again when a letter turns up that isn't in it.
#include <set>
#include <string>

struct ImFont;

class SystemFont {
public:
    // Before a frame: makes the fonts (`text` and `heading` pixels high) if they aren't made, or if
    // `shown` has letters they lack. ImGui's own font where the system has none that is known.
    void Prepare(const std::string& shown, float text, float heading);
    ImFont* Text() const { return m_Text; }
    ImFont* Heading() const { return m_Heading; }

private:
    ImFont* Make(float size, const unsigned short* ranges);   // ImWchar

    std::set<unsigned int> m_Letters;   // beyond Latin, Greek and Cyrillic, that were asked for
    ImFont* m_Text = nullptr;
    ImFont* m_Heading = nullptr;
};
