#include "MapDocument.hpp"

#include <sstream>
#include <utility>

using SafeFile::Result;

namespace {

// `id` in place of the number in `field`, ending where it ended, so columns stay aligned.
std::string WithId(const std::string& field, int id) {
    const size_t last = field.find_last_not_of(" \t");
    const size_t end = last == std::string::npos ? field.size() : last + 1;
    const std::string number = std::to_string(id);
    return std::string(end > number.size() ? end - number.size() : 0, ' ') + number + field.substr(end);
}

}  // namespace

bool MapDocument::Load(const std::string& path) {
    std::string text;
    if (!SafeFile::Read(path, text)) return false;
    *this = MapDocument{};
    m_Path = path;
    for (size_t start = 0; start < text.size();) {
        const size_t newline = text.find('\n', start);
        size_t end = newline == std::string::npos ? text.size() : newline;
        const size_t next = newline == std::string::npos ? text.size() : newline + 1;
        if (end > start && text[end - 1] == '\r') --end;
        m_LineEnds.push_back(text.substr(end, next - end));
        std::vector<std::string>& fields = m_Fields.emplace_back();
        for (size_t comma; (comma = text.find(',', start)) < end; start = comma + 1)
            fields.push_back(text.substr(start, comma - start));
        fields.push_back(text.substr(start, end - start));
        start = next;
    }
    Join();
    ReadCells();
    return true;
}

bool MapDocument::ReloadIfChanged() {
    std::string now;
    if (SafeFile::Read(m_Path, now) && now == Text()) return false;
    return Load(std::string(m_Path));
}

void MapDocument::Join() {
    size_t size = 0;
    for (size_t y = 0; y < m_Fields.size(); ++y) {
        for (const auto& field : m_Fields[y]) size += field.size() + 1;
        size += m_LineEnds[y].size();
    }
    m_Text.clear();
    m_Text.reserve(size);
    for (size_t y = 0; y < m_Fields.size(); ++y) {
        for (size_t x = 0; x < m_Fields[y].size(); ++x) {
            if (x > 0) m_Text += ',';
            m_Text += m_Fields[y][x];
        }
        m_Text += m_LineEnds[y];
    }
}

void MapDocument::ReadCells() {
    std::istringstream text(m_Text);
    std::vector<MapGrid::CsvProblem> problems;   // reported by whoever draws the map
    m_Cells = MapGrid::ParseCsvChecked(text, problems);
}

void MapDocument::Set(Step& step, bool forward) {
    if (step.grew) {
        std::swap(m_Fields, step.otherFields);
        std::swap(m_LineEnds, step.otherLineEnds);
        return;
    }
    for (const Field& f : step.fields) m_Fields[f.y][f.x] = forward ? f.after : f.before;
}

void MapDocument::Grow(const Margins& grow) {
    const std::string none = " -1", newline = !m_LineEnds.empty() && !m_LineEnds[0].empty() ? m_LineEnds[0] : "\n";
    const std::string last = m_LineEnds.empty() ? "" : m_LineEnds.back();
    const size_t rows = m_Cells.size(), columns = rows == 0 ? 0 : m_Cells[0].size();
    m_Fields.resize(rows);   // without blank lines at the end
    m_LineEnds.resize(rows);
    for (auto& row : m_Fields) {
        row.resize(columns);   // without what a comma at the end leaves
        row.insert(row.begin(), static_cast<size_t>(grow.left), none);
        row.insert(row.end(), static_cast<size_t>(grow.right), none);
    }
    const std::vector<std::string> empty(columns + static_cast<size_t>(grow.left + grow.right), none);
    m_Fields.insert(m_Fields.begin(), static_cast<size_t>(grow.top), empty);
    m_Fields.insert(m_Fields.end(), static_cast<size_t>(grow.bottom), empty);
    m_LineEnds.assign(m_Fields.size(), newline);
    if (!m_LineEnds.empty()) m_LineEnds.back() = last;
}

Result MapDocument::Write(const std::string& before, std::string& error) {
    const Result result = SafeFile::Replace(m_Path, before, Text(), error);
    if (result == Result::DONE) ReadCells();
    return result;
}

Result MapDocument::Apply(const std::vector<CellChange>& changes, const std::string& what, std::string& error,
                          const Margins& grow) {
    Step step;
    step.what = what;
    if (grow.Any()) {
        step.grew = true;
        step.otherFields = m_Fields;
        step.otherLineEnds = m_LineEnds;
        Grow(grow);
        for (const CellChange& c : changes)
            if (c.y >= 0 && c.y < static_cast<int>(m_Fields.size()) && c.x >= 0 && c.x < static_cast<int>(m_Fields[c.y].size()))
                m_Fields[c.y][c.x] = WithId(m_Fields[c.y][c.x], c.id);
        Set(step, false);   // applied below, as every step is
    } else
    for (const CellChange& c : changes) {
        if (c.y < 0 || c.y >= static_cast<int>(m_Cells.size())) continue;
        if (c.x < 0 || c.x >= static_cast<int>(m_Cells[c.y].size()) || m_Cells[c.y][c.x] == c.id) continue;
        const std::string& field = m_Fields[c.y][c.x];
        step.fields.push_back({c.x, c.y, field, WithId(field, c.id)});
    }
    if (!step.grew && step.fields.empty()) return Result::DONE;
    const std::string before = Text();   // (Grow changed only the fields, which Set put back)
    Set(step, true);
    Join();
    const Result result = Write(before, error);
    if (result != Result::DONE) {
        Set(step, false);
        Join();
        return result;
    }
    m_Steps.resize(m_Done);
    m_Steps.push_back(std::move(step));
    ++m_Done;
    return result;
}

Result MapDocument::Undo(std::string& what, std::string& error) {
    if (!CanUndo()) return Result::DONE;
    Step& step = m_Steps[m_Done - 1];
    const std::string before = Text();
    Set(step, false);
    Join();
    const Result result = Write(before, error);
    if (result == Result::DONE) {
        --m_Done;
        what = step.what;
    } else {
        Set(step, true);
        Join();
    }
    return result;
}

Result MapDocument::Redo(std::string& what, std::string& error) {
    if (!CanRedo()) return Result::DONE;
    Step& step = m_Steps[m_Done];
    const std::string before = Text();
    Set(step, true);
    Join();
    const Result result = Write(before, error);
    if (result == Result::DONE) {
        ++m_Done;
        what = step.what;
    } else {
        Set(step, false);
        Join();
    }
    return result;
}

Result MapDocument::UndoAll(std::string& error) {
    const std::string before = Text();
    for (size_t i = m_Done; i-- > 0;) Set(m_Steps[i], false);
    Join();
    const Result result = Write(before, error);
    if (result == Result::DONE) {
        m_Done = 0;
    } else {
        for (size_t i = 0; i < m_Done; ++i) Set(m_Steps[i], true);
        Join();
    }
    return result;
}
