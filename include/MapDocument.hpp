#pragma once
// One CSV layer of a map while it is being edited: its exact text, changed one
// field at a time so that everything else keeps its bytes, with undo. Every
// change is written to the file at once.
#include "MapGrid.hpp"
#include "SafeFile.hpp"

#include <string>
#include <vector>

struct CellChange {
    int x = 0, y = 0, id = -1;
    bool operator==(const CellChange& o) const { return x == o.x && y == o.y && id == o.id; }
};

class MapDocument {
public:
    // Reads the file and forgets the undo steps. False if it can't be read.
    bool Load(const std::string& path);
    // Reads the file again if it no longer holds Text(); true if it did so.
    bool ReloadIfChanged();

    const std::string& Path() const { return m_Path; }
    std::string Text() const;
    // The cells, as MapGrid::LoadCsvChecked reads them.
    const MapLayer& Cells() const { return m_Cells; }

    // Writes the changes as one undo step called `what`. Changes outside the
    // map and ones that change nothing are left out. Unless DONE, the document
    // is as before.
    SafeFile::Result Apply(const std::vector<CellChange>& changes, const std::string& what, std::string& error);
    // `what` becomes the name of the step that was undone or redone.
    SafeFile::Result Undo(std::string& what, std::string& error);
    SafeFile::Result Redo(std::string& what, std::string& error);
    // Back to the file as it was read, in one write; Redo still works.
    SafeFile::Result UndoAll(std::string& error);
    size_t Done() const { return m_Done; }   // how many steps are applied
    void ForgetRedo() { m_Steps.resize(m_Done); }
    bool CanUndo() const { return m_Done > 0; }
    bool CanRedo() const { return m_Done < m_Steps.size(); }

    bool backedUp = false;   // for the owner of the document; Load clears it

private:
    struct Field {
        int x, y;
        std::string before, after;
    };
    struct Step {
        std::string what;
        std::vector<Field> fields;
    };
    void Set(const Step& step, bool forward);
    SafeFile::Result Write(const std::string& before, std::string& error);
    void ReadCells();

    std::string m_Path;
    std::vector<std::vector<std::string>> m_Fields;   // per line, split at the commas
    std::vector<std::string> m_LineEnds;              // "\r\n", "\n", or "" after the last line
    MapLayer m_Cells;
    std::vector<Step> m_Steps;
    size_t m_Done = 0;                                // how many of m_Steps are applied
};
