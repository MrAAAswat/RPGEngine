#pragma once
// The editor's undo for whole files (data files, connections.txt): one step
// is one action of the user and may change several files, all or none.
// Nothing is written over a file that changed outside since it was read, and
// each file is copied to the backup folder before its first change.
#include "SafeFile.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class EditJournal {
public:
    explicit EditJournal(std::string backupDir);

    struct Write {
        Write(std::string path_, std::string after_, std::optional<std::string> before_ = std::nullopt)
            : path(std::move(path_)), after(std::move(after_)), before(std::move(before_)) {}
        std::string path, after;   // the whole new text of a file ("": no file)
        // The text the change was made from, if the caller read it itself:
        // nothing is written if the file holds something else by now.
        std::optional<std::string> before;
    };
    // Writes the files in order, as one step. If one can't be written, those
    // already written go back. `status` says what happened, for people.
    // Returns the step's id in `id` (0 if nothing was done).
    SafeFile::Result Do(const std::vector<Write>& writes, const std::string& what, std::string& status, int* id = nullptr);
    SafeFile::Result Undo(std::string& status);
    SafeFile::Result Redo(std::string& status);
    bool CanUndo() const { return m_Done > 0; }
    bool CanRedo() const { return m_Done < m_Steps.size(); }
    int NextUndo() const { return CanUndo() ? m_Steps[m_Done - 1].id : 0; }   // the step Undo would take back
    int NextRedo() const { return CanRedo() ? m_Steps[m_Done].id : 0; }
    // What the step with this id did, as given to Do; "" if it isn't kept (any more).
    std::string What(int id) const {
        for (const auto& s : m_Steps)
            if (s.id == id) return s.what;
        return "";
    }
    bool Has(int id) const;
    void ForgetRedo() { m_Steps.resize(m_Done); }
    // Drops a step from the history without writing anything (its files stay as they are).
    void Forget(int id);
    // What each step did, oldest first; the ones after Done() are undone.
    std::vector<std::string> History() const;
    size_t Done() const { return m_Done; }

    // The file as last read or written ("" if it can't be read).
    const std::string& Text(const std::string& path);
    // Reads again the files that changed outside: their steps, and only
    // theirs, end. Returns the names of those files.
    std::vector<std::string> Sync();

    // Copies `text` to <dir>/<name>_<date>_<time><ending>; `where` is the copy's path.
    static bool KeepCopy(const std::string& dir, const std::string& name, const std::string& ending, const std::string& text,
                         std::string& where);

private:
    struct FileStep {
        std::string path, before, after;
        bool made = false;   // the step made the file: undoing it takes the file away
    };
    // Writes one file of a step forwards, or back.
    static SafeFile::Result Put(const FileStep& f, bool back, std::string& error);
    struct Step {
        int id = 0;
        std::string what;
        std::vector<FileStep> files;
    };
    // Writes each file's `to` over its `from`, all or none.
    SafeFile::Result WriteAll(const std::vector<FileStep>& files, bool undo, std::string& status);

    std::string m_Backups;
    std::map<std::string, std::string> m_Known;   // path -> text as last read or written
    std::set<std::string> m_BackedUp;
    std::vector<Step> m_Steps;
    size_t m_Done = 0;
    int m_NextId = 1;
};
