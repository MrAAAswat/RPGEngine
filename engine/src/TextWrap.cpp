#include "TextWrap.hpp"

#include <sstream>

std::string WrapText(const std::string& text, float width, const std::function<float(const std::string&)>& measure) {
    std::string out;
    std::istringstream paragraphs(text);
    std::string paragraph;
    for (bool first = true; std::getline(paragraphs, paragraph); first = false) {
        if (!first) out += '\n';
        std::istringstream words(paragraph);
        std::string word, line;
        while (words >> word) {
            const std::string longer = line.empty() ? word : line + ' ' + word;
            if (!line.empty() && measure(longer) > width) {
                out += line + '\n';
                line = word;
            } else {
                line = longer;
            }
        }
        out += line;
    }
    return out;
}
