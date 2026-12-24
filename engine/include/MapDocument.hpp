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

// Rows and columns added around a map.
struct Margins {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool Any() const { return left > 0 || top > 0 || right > 0 || bottom > 0; }
};

class MapDocument {
public:
    // Reads the file and forgets the undo steps. False if it can't be read.
    bool Load(const std::string& path);
    // Reads the file again if it no longer holds Text(); true if it did so.
    bool ReloadIfChanged();

    const std::string& Path() const { return m_Path; }
    const std::string& Text() const { return m_Text; }
    // The cells, as MapGrid::LoadCsvChecked reads them.
    const MapLayer& Cells() const { return m_Cells; }

    // Writes the changes as one undo step called `what`. Changes outside the
    // map and ones that change nothing are left out. Unless DONE, the document
    // is as before. With `grow`, rows and columns of -1 are added first, and the
    // changes are of the cells as they are then; the map must be a rectangle.
    SafeFile::Result Apply(const std::vector<CellChange>& changes, const std::string& what, std::string& error,
                           const Margins& grow = {});
    // `what` becomes the name of the step that was undone or redone.
    SafeFile::Result Undo(std::string& what, std::string& error);
    SafeFile::Result Redo(std::string& what, std::string& error);
    // Back to the file as it was read, in one write; Redo still works.
    SafeFile::Result UndoAll(std::string& error);
    size_t Done() const { return m_Done; }   // how many steps are applied
    void ForgetRedo() { m_Steps.resize(m_Done); }
    void ForgetSteps() { m_Steps.clear(); m_Done = 0; }
    bool CanUndo() const { return m_Done > 0; }
    bool CanRedo() const { return m_Done < m_Steps.size(); }
    size_t Steps() const { return m_Steps.size(); }   // done and undone
    // What step `i` (0 = the first) did, as given to Apply; "" if there is no such step.
    std::string What(size_t i) const { return i < m_Steps.size() ? m_Steps[i].what : ""; }

    bool backedUp = false;   // for the owner of the document; Load clears it

private:
    struct Field {
        int x, y;
        std::string before, after;
    };
    struct Step {
        std::string what;
        std::vector<Field> fields;
        // A step that made the map bigger has no fields but the whole other
        // layout: the one before it while it is applied, else the one after it.
        bool grew = false;
        std::vector<std::vector<std::string>> otherFields;
        std::vector<std::string> otherLineEnds;
    };
    void Grow(const Margins& grow);
    void Set(Step& step, bool forward);
    SafeFile::Result Write(const std::string& before, std::string& error);
    void ReadCells();
    void Join();   // m_Text from m_Fields and m_LineEnds; after every change of them

    std::string m_Path;
    std::vector<std::vector<std::string>> m_Fields;   // per line, split at the commas
    std::vector<std::string> m_LineEnds;              // "\r\n", "\n", or "" after the last line
    std::string m_Text;                               // the fields and line ends joined: the file's bytes
    MapLayer m_Cells;
    std::vector<Step> m_Steps;
    size_t m_Done = 0;                                // how many of m_Steps are applied
};
