#pragma once
// The story view as a panel: story.json's situations as blocks on a timeline,
// one lane per quest, an arrow from each situation to those that come after it
// (for a game without story.json, a view derived from its data). Clicking a
// block or a name shows what it waits for and where it is set and read; each
// place opens in VS Code and, in the studio (--map-view), can be shown on the
// map. It reads the files again when one is saved (Poll). With EDIT on, the
// selected situation's fields, what it comes after, its `when` and the triggers
// waiting for it, and a flag's entry, are changed in the panel; situations and
// flags are made, a flag renamed in every file, a situation taken away. Each
// change is written at once (StoryEditor's files, through an EditJournal) as
// one step of the panel's own undo. "Play this situation" starts the game on a
// script that plays from a new game to the selected situation (StoryScript).
// A conversation (a dialogue tree of dialogues.json) opens on the same canvas
// (Select("dialogue:ID"), the toolbar's conversation list, or a use inside
// one): a box per node, arrows for its start, gotos, choices and what showing
// a thing leads to; with EDIT on its nodes are renamed (every arrow to them
// follows), their lines, effects and choices changed, things to show added,
// nodes added and taken away (DialogueEditor), each one undo step.
// "Endings..." shows story.json's endings in the blocks' place (StoryPanelEndings.cpp):
// each one's pages, what comes after it, and the places that lead to it, added and
// taken away (EndingEditor), in the same undo.
// --story-view shows it alone (StoryViewer); the logic is in StoryViewerModel,
// StoryEditor and DialogueEditor.
#include "ContentTools.hpp"
#include "DialogueEditor.hpp"
#include "EditJournal.hpp"
#include "EditorShell.hpp"
#include "EndingEditor.hpp"
#include "LookAtPage.hpp"
#include "RuleForm.hpp"
#include "StoryEditor.hpp"
#include "StoryScript.hpp"
#include "StoryViewerModel.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct ImFont;

class StoryPanel : public EditorPanel {
public:
    // Reads the files under `root` and adds the blocks' font: make it before the first frame.
    // A file is copied to `backups` before the panel first changes it.
    explicit StoryPanel(std::string root, std::string backups = "mapview/backup");
    const char* Title() const override { return "Story"; }
    Dock Home() const override { return Dock::CENTRE; }
    void Draw(EditorContext& context) override;

    // Reads the files again if one changed (looks at most every half second); true if it did.
    bool Poll(bool now = false);   // now: whenever it last looked
    // A conversation on the canvas, its first node selected, with editing on: where the person window
    // sends to. The files are read first, since it may be new. False if it isn't there.
    bool OpenConversation(const std::string& tree);
    // Selects a block or a thing (StoryViewerModel::Select) and brings it into
    // view; "dialogue:ID" opens that conversation on the canvas, and
    // "dialogue:ID#/nodes/NODE" selects one of its nodes; "ending:ID" opens the endings view.
    bool Select(const std::string& id);
    // The conversation on the canvas ("" for the story) and its selected node
    // ("" for none, DialogueGraph::START for its start).
    const std::string& OpenTree() const { return m_Tree; }
    const std::string& OpenNode() const { return m_Node; }
    // The endings view, with that ending ("": the one before, or the first). Turns editing on;
    // false, with the status line saying why, if the files can't be changed.
    bool OpenEndings(const std::string& id = "");
    bool EndingsOpen() const { return m_EndingsOpen; }
    std::string OpenEnding();                  // the ending shown there; "" if there is none
    std::vector<std::string> EndingPlaces();   // what leads to it, as the view says it
    std::string LookScript();   // what "Look at the page" plays, as its ticks are
    const std::string& GameTitle() const { return m_Title; }
    std::string About() const;   // the toolbar's line: what the blocks are
    const std::string& Status() const { return m_Status; }   // the line under the panel
    std::string Selected() const { return m_Model->Selected(); }
    bool Editing() const { return m_Editing; }
    // Turns editing on (if the folder may be changed: else the status says why) or off.
    void SetEditing(bool on);
    // Why the files can't be changed here, or "": a Resources folder a build
    // copied (it has a .copied-by-build file) isn't, unless allowed (--edit-copy).
    std::string WhyNotEditable() const;
    void AllowBuildCopy(bool allow) { m_EditCopy = allow; }
    // Opens one of the forms, as its button does: "situation", "ending", "flag", "rename"
    // (the selected flag), "remove" (the selected situation) or "node" (a new
    // node in the open conversation). False if it can't be.
    bool OpenForm(const std::string& form);

private:
    using Stamps = std::map<std::string, std::pair<std::uintmax_t, long long>>;   // file -> size, time
    static Stamps StampsOf(const std::string& root);

    void LoadFont();
    // Reads the files again. While one of them isn't whole JSON, keeps what it showed.
    // False then, with the status line saying so.
    bool Reload(bool first);
    void DrawToolbar();
    void DrawCanvas(float width, float height);
    void DrawDetails(EditorContext& context, float width, float height);
    void DrawFindings(float height);
    void Choose(const std::string& id);   // select from the panels, remembering the last for "back"
    void Open(const StoryRef& ref);        // in VS Code
    void Copy(const StoryRef& ref);        // "path:line:col" to the clipboard
    std::string NameOf(const std::string& id) const;   // a block's title and name, for lists
    void DrawUses(EditorContext& context, const std::vector<StoryViewerModel::Use>& uses);
    void DrawUse(EditorContext& context, const StoryViewerModel::Use& use);

    // ---- The dialogue canvas ----
    bool OpenDialogue(const std::string& tree, const std::string& node = "");
    void CloseDialogue();
    void RefreshTree();   // the open tree's graph and layout, as the file has it
    void DrawDialogueCanvas(float width, float height);
    void DrawDialogueDetails(EditorContext& context, float width, float height);
    void DrawStartForm();
    void DrawNodeForm(EditorContext& context, const DialogueGraph::Node& node);
    void DrawRemembered(EditorContext& context, const std::string& node, size_t choice);
    void DrawNodeText(const DialogueGraph::Node& node);   // what it says and does, in words
    // A dialogue edit, queued; `node` is selected once it is written.
    void QueueTree(const DialogueEditor::Result& result, const std::string& node = "");
    std::string DialoguesPath() const { return m_Root + "/data/dialogues.json"; }

    // ---- The endings view (StoryPanelEndings.cpp) ----
    struct Answer {
        std::string tree, node;
        size_t index = 0;
        std::string text, question;   // what it says, and the last words before it
    };
    void DrawEndings(EditorContext& context, float width, float height);
    void DrawEnding(EditorContext& context);
    void DrawEndingPages(const nlohmann::ordered_json& entry, const std::string& id, float room);
    void DrawEndingPlaces(EditorContext& context, const std::string& id, float room);
    void DrawLookAtPage(const std::string& id);
    void RefreshEndings();   // what the view shows, as the files have it
    nlohmann::ordered_json EndingEntry(const std::string& id) const;   // in story.json ("": the first); null if it isn't there
    std::string PersonName(int id) const;
    std::string TitleOf(const std::string& ending) const;
    std::string AnswerText(const Answer& a) const;
    std::string FlagText(const std::string& flag) const;   // what story.json says it means
    std::string PlaceText(const EndingEditor::Found& found) const;
    void ShowPlace(EditorContext& context, const EndingEditor::Found& found);

    // ---- Editing ----
    // An edit is written after the frame is drawn (writing reads everything again).
    void Queue(StoryEditor::Edit edit, std::string select = "");
    void WriteQueued();
    void Refresh();   // the selection's entries as the files have them
    void DrawEditTools();
    void DrawSituationForm(const std::string& id, std::string& pick);   // its fields and what it comes after
    void DrawSituationRules(const std::string& id);                      // its when, and what happens when reached
    void DrawFlagForm(const std::string& name);
    void DrawForms();
    KindCatalog Catalog() const;   // kinds and names for the rule forms

    // ---- Play this situation ----
    void PlaySituation(const std::string& id);
    // Writes the script under mapview/play/ and starts the game with it, not waited for; or why it can't.
    static std::string StartGame(const std::string& file, const std::string& script);
    std::string m_PlayWanted;   // started once the status line saying so has been drawn
    int m_PlayWait = 0;
    std::unique_ptr<StoryScript::Written> m_Plays;   // the scripts of the last search, while the files are as they were
    Stamps m_PlaysStamps;

    std::string m_Root;
    std::unique_ptr<ContentTools::GameRuleSet> m_Game;
    std::unique_ptr<StoryViewerModel> m_Model;   // (its rules and story are m_Game's)
    Stamps m_Stamps;
    std::uint32_t m_LastPoll = 0;
    std::string m_Title, m_Status;
    std::string m_HalfTyped;   // the data file that isn't whole now ("npcs.json isn't valid JSON (line 3)"), or ""
    std::vector<std::string> m_Back;   // what was selected before
    ImFont* m_Font = nullptr;          // the blocks' words; null: ImGui's own font
    char m_Find[64] = "";
    bool m_Fit = true;
    float m_Zoom = 1, m_PanX = 0, m_PanY = 0;
    bool m_Dragged = false;
    std::string m_CentreOn;   // a block to bring into view on the next frame

    // ---- Editing ----
    EditJournal m_Journal;
    bool m_Editing = false;
    bool m_Simple = false;   // the context's simple mode, this frame: plain words, no files
    bool m_BuildCopy = false, m_EditCopy = false;   // the root has a .copied-by-build file; may change it anyway
    int m_Generation = 0;   // counts the times the files were read
    struct Queued {
        StoryEditor::Edit edit;
        std::string select;   // what to select once it is written
        std::string node;     // the open conversation's node to select then ("" keeps it)
    };
    std::vector<Queued> m_Queued;
    int m_Step = 0;                              // -1 undo, 1 redo, after the frame
    std::vector<std::string> m_Flags, m_Maps;    // names for the rule forms
    nlohmann::ordered_json m_StoryFile;          // story.json as written (null without one)
    struct Written {                             // the selection, as the files have it
        std::string id;
        int generation = -1;
        nlohmann::ordered_json entry;                    // its story.json entry (null: none)
        std::vector<nlohmann::ordered_json> triggers;    // waiting for the situation
        std::vector<std::string> before;                 // what can be put in its `after`
    } m_Written;
    // The forms (one at a time).
    std::string m_Form, m_OpenForm;   // shown; to open on the next frame
    std::string m_FormError, m_FormFrom, m_FormQuest, m_FormAfter, m_FormSituation;
    char m_TypedName[96] = "", m_TypedAbout[256] = "";
    int m_FirstUse = 0;               // StoryEditor::FirstUse

    // ---- The dialogue canvas ----
    std::string m_DialogueText;          // dialogues.json as read
    std::vector<std::string> m_Trees;    // its trees, in file order
    std::string m_Tree, m_Node;          // open; selected ("" none, DialogueGraph::START)
    DialogueGraph m_TreeGraph;
    StoryLayout m_TreeLayout;
    std::string m_TreeShown;             // the tree m_TreeGraph is of,
    int m_TreeGeneration = -1;           // read then
    bool m_TreeFit = true, m_TreeDragged = false;
    float m_TreeZoom = 1, m_TreePanX = 0, m_TreePanY = 0;
    char m_TypedChoice[160] = "";
    int m_NodeLink = 0;                  // the node form: 0 after the node's lines, 1 a new choice, 2 nothing yet
    std::string m_FormNode;              // the node form: the node it is reached from

    // ---- The endings view ----
    bool m_EndingsOpen = false;
    std::string m_Ending;   // the one shown
    struct Person {
        int id = 0;
        std::string name, texture, tree;   // tree: the conversation they have, or ""
    };
    struct EndingsNow {
        int generation = -1;
        std::string ending;
        nlohmann::ordered_json entry;
        std::vector<EndingEditor::Found> places;
        std::vector<Person> people;
        std::vector<Answer> answers;
        std::vector<std::string> zones;
        LookAtPage::Asked asked;
        std::string over;   // LookAtPage::OverAtStart
    } m_Now;
    LookAtPage::Ticks m_Ticks;
    struct Adding {   // the place being put together
        int when = 0, only = 0;
        std::string which, onlyWhich;
    } m_Adding;
};
