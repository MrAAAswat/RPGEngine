#include "SafeFile.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace SafeFile {

bool Read(const std::string& path, std::string& bytes) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) return false;
    bytes.assign(std::istreambuf_iterator<char>(in), {});
    return !in.bad();
}

Result Replace(const std::string& path, const std::string& expected, const std::string& bytes, std::string& error) {
    const std::string name = fs::u8path(path).filename().u8string();
    const fs::path tmp = fs::u8path(path + ".tmp");
    std::error_code ec;
    {
        std::ofstream out(tmp, std::ios::binary);
        out << bytes;
        out.close();
        if (!out) {
            error = "can't write " + name + ".tmp";
            fs::remove(tmp, ec);
            return Result::FAILED;
        }
    }
    // Compared last, right before the file is replaced.
    std::string now;
    const bool there = fs::exists(fs::u8path(path), ec);
    if (there && !Read(path, now)) {
        error = "can't read " + name;
        fs::remove(tmp, ec);
        return Result::FAILED;
    }
    if (now != expected) {
        fs::remove(tmp, ec);
        return Result::CHANGED;
    }
    fs::rename(tmp, fs::u8path(path), ec);
    if (!ec) return Result::DONE;
    error = "can't replace " + name + ": " + ec.message();
    fs::remove(tmp, ec);
    return Result::FAILED;
}

Result Remove(const std::string& path, const std::string& expected, std::string& error) {
    const std::string name = fs::u8path(path).filename().u8string();
    std::error_code ec;
    if (!fs::exists(fs::u8path(path), ec)) return expected.empty() ? Result::DONE : Result::CHANGED;
    std::string now;
    if (!Read(path, now)) {
        error = "can't read " + name;
        return Result::FAILED;
    }
    if (now != expected) return Result::CHANGED;
    if (fs::remove(fs::u8path(path), ec)) return Result::DONE;
    error = "can't remove " + name + ": " + ec.message();
    return Result::FAILED;
}

}  // namespace SafeFile
