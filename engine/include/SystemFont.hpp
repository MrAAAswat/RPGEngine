#pragma once
// ImGui text in letters of any kind, with the system's own fonts: titles and folders are written in
// whatever language their owner speaks. ImGui draws letters from a picture made beforehand, so it
// is made again when a letter turns up that isn't in it.
#include <set>
#include <string>
#include <vector>

struct ImFont;

class SystemFont {
public:
    // Before a frame: makes the fonts (`text` and `heading` pixels high) if they aren't made, or if
    // `shown` has letters they lack. ImGui's own font where the system has none that is known.
    void Prepare(const std::string& shown, float text, float heading);
    // For a window that keeps its own fonts (the editor): each gets the letters of `shown` that it lacks, from
    // the first of the system's fonts that has them, and stays as it is for all others. Before a frame. True if
    // a font has more letters now. A window uses this or Prepare, not both.
    bool Add(const std::string& shown);

    ImFont* Text() const { return m_Text; }
    ImFont* Heading() const { return m_Heading; }

private:
    ImFont* Make(float size, const unsigned short* ranges);   // ImWchar

    std::set<unsigned int> m_Letters;   // beyond Latin, Greek and Cyrillic, that were asked for
    ImFont* m_Text = nullptr;
    ImFont* m_Heading = nullptr;
    float m_TextSize = 0, m_HeadingSize = 0;
    // Add's:
    std::vector<unsigned short> m_Ranges;   // of m_Letters; ImGui reads it whenever it makes the picture
    size_t m_Used = 0;                      // how many of the system's fonts are open
};
