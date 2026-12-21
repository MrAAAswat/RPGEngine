#pragma once
// Breaking text into lines that fit a width.
#include <functional>
#include <string>

// Puts '\n' between words so that no line is wider than `width`, as `measure`
// sees it. Line breaks in `text` stay; a word wider than `width` gets its own line.
std::string WrapText(const std::string& text, float width, const std::function<float(const std::string&)>& measure);
