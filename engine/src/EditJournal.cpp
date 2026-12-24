#include "EditJournal.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
std::string FileName(const std::string& path) { return fs::u8path(path).filename().u8string(); }
}  // namespace

EditJournal::EditJournal(std::string backupDir) : m_Backups(std::move(backupDir)) {}

bool EditJournal::KeepCopy(const std::string& dir, const std::string& name, const std::string& ending, const std::string& text,
                           std::string& where) {
    const std::time_t now = std::time(nullptr);
    char stamp[32] = "";
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&now));
    const fs::path folder = fs::u8path(dir);
    std::error_code ec;
    fs::create_directories(folder, ec);
    fs::path copy;
    for (int n = 1; n == 1 || fs::exists(copy, ec); ++n)
        copy = folder / fs::u8path(name + "_" + stamp + (n == 1 ? "" : "_" + std::to_string(n)) + ending);
    where = copy.generic_u8string();
    std::ofstream out(copy, std::ios::binary);
    if (!out) return false;
    out << text;
    out.close();
    return static_cast<bool>(out);
}

const std::string& EditJournal::Text(const std::string& path) {
    auto it = m_Known.find(path);
    if (it == m_Known.end()) {
        std::string text;
        SafeFile::Read(path, text);
        it = m_Known.emplace(path, std::move(text)).first;
    }
    return it->second;
}

bool EditJournal::Has(int id) const {
    return std::any_of(m_Steps.begin(), m_Steps.end(), [id](const Step& s) { return s.id == id; });
}

void EditJournal::Forget(int id) {
    for (size_t i = 0; i < m_Steps.size(); ++i)
        if (m_Steps[i].id == id) {
            if (i < m_Done) --m_Done;
            m_Steps.erase(m_Steps.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}

std::vector<std::string> EditJournal::History() const {
    std::vector<std::string> what;
    for (const auto& s : m_Steps) what.push_back(s.what);
    return what;
}

SafeFile::Result EditJournal::Put(const FileStep& f, bool back, std::string& error) {
    if (back && f.made) return SafeFile::Remove(f.path, f.after, error);
    return SafeFile::Replace(f.path, back ? f.after : f.before, back ? f.before : f.after, error);
}

SafeFile::Result EditJournal::WriteAll(const std::vector<FileStep>& files, bool undo, std::string& status) {
    auto from = [undo](const FileStep& f) -> const std::string& { return undo ? f.after : f.before; };
    auto to = [undo](const FileStep& f) -> const std::string& { return undo ? f.before : f.after; };
    // Every file must still hold what it did, before any is written.
    for (const auto& f : files) {
        std::string now;   // (a file that isn't there holds "")
        std::error_code ec;
        if (fs::exists(fs::u8path(f.path), ec) && !SafeFile::Read(f.path, now)) {
            status = "nothing was changed: can't read " + FileName(f.path);
            return SafeFile::Result::FAILED;
        }
        if (now != from(f)) {
            status = FileName(f.path) + " was changed outside; nothing was written";
            return SafeFile::Result::CHANGED;
        }
    }
    std::string error;
    for (size_t i = 0; i < files.size(); ++i) {
        const auto result = Put(files[i], undo, error);
        if (result == SafeFile::Result::DONE) continue;
        std::string ignored;
        for (size_t j = i; j-- > 0;) Put(files[j], !undo, ignored);
        status = result == SafeFile::Result::CHANGED ? FileName(files[i].path) + " was changed outside; nothing was written"
                                                     : "nothing was changed: " + error;
        return result;
    }
    for (const auto& f : files) m_Known[f.path] = to(f);
    return SafeFile::Result::DONE;
}

SafeFile::Result EditJournal::Do(const std::vector<Write>& writes, const std::string& what, std::string& status, int* id) {
    if (id) *id = 0;
    Step step;
    step.what = what;
    for (const auto& w : writes) {
        const std::string& before = Text(w.path);
        if (w.before && *w.before != before) {
            status = FileName(w.path) + " was changed outside; nothing was written";
            return SafeFile::Result::CHANGED;
        }
        std::error_code ec;
        if (before != w.after) step.files.push_back({w.path, before, w.after, !fs::exists(fs::u8path(w.path), ec)});
    }
    if (step.files.empty()) {
        status = what + ": nothing to change";
        return SafeFile::Result::FAILED;
    }
    // A copy of each file before its first change, as undo ends with the window.
    std::string copies;
    for (const auto& f : step.files) {
        if (m_BackedUp.count(f.path) || f.before.empty()) continue;   // (a new file has nothing to keep)
        const fs::path p = fs::u8path(f.path);
        std::string where;
        if (!KeepCopy(m_Backups, p.stem().u8string(), p.extension().u8string(), f.before, where)) {
            status = "nothing was changed: can't keep a copy of " + FileName(f.path) + " in " + where;
            return SafeFile::Result::FAILED;
        }
        copies += (copies.empty() ? "" : ", ") + where;
    }
    const auto result = WriteAll(step.files, false, status);
    if (result != SafeFile::Result::DONE) return result;
    for (const auto& f : step.files) m_BackedUp.insert(f.path);
    step.id = m_NextId++;
    if (id) *id = step.id;
    m_Steps.resize(m_Done);
    m_Steps.push_back(std::move(step));
    ++m_Done;
    status = what + (copies.empty() ? "" : " (the file as it was: " + copies + ")");
    return result;
}

SafeFile::Result EditJournal::Undo(std::string& status) {
    if (!CanUndo()) {
        status = "nothing to undo";
        return SafeFile::Result::FAILED;
    }
    const Step& step = m_Steps[m_Done - 1];
    const auto result = WriteAll(step.files, true, status);
    if (result != SafeFile::Result::DONE) return result;
    status = "undone: " + step.what;
    --m_Done;
    return result;
}

SafeFile::Result EditJournal::Redo(std::string& status) {
    if (!CanRedo()) {
        status = "nothing to do again";
        return SafeFile::Result::FAILED;
    }
    const Step& step = m_Steps[m_Done];
    const auto result = WriteAll(step.files, false, status);
    if (result != SafeFile::Result::DONE) return result;
    status = "done again: " + step.what;
    ++m_Done;
    return result;
}

std::vector<std::string> EditJournal::Sync() {
    std::vector<std::string> changed;
    for (auto& [path, known] : m_Known) {
        std::string now;
        SafeFile::Read(path, now);
        if (now == known) continue;
        known = now;
        changed.push_back(FileName(path));
        const auto touches = [&path = path](const Step& s) {
            return std::any_of(s.files.begin(), s.files.end(), [&](const FileStep& f) { return f.path == path; });
        };
        const auto applied = m_Steps.begin() + static_cast<std::ptrdiff_t>(m_Done);
        m_Done -= static_cast<size_t>(std::count_if(m_Steps.begin(), applied, touches));
        m_Steps.erase(std::remove_if(m_Steps.begin(), m_Steps.end(), touches), m_Steps.end());
    }
    return changed;
}
