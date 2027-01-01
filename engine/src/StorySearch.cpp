#include "StorySearch.hpp"

#include "Character.hpp"
#include "ContentTools.hpp"
#include "Fields.hpp"
#include "ItemDatabase.hpp"
#include "MapChecks.hpp"
#include "MapGrid.hpp"
#include "NpcRules.hpp"
#include "Story.hpp"
#include "Triggers.hpp"
#include "Zones.hpp"
#include "Util/Logger.hpp"

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <utility>

using json = nlohmann::json;
using Key = StorySearch::Key;

namespace {

constexpr int MAX_CHOICES = 12;        // choices followed in one conversation
constexpr int MAX_CONVERSATIONS = 8;   // conversations that one move leads into, one after another
constexpr int MAX_ROUNDS = 64;         // rounds of events after one thing (App: 8 a frame, the rest in the next)
constexpr int MAX_LINES = 1000;        // lines read without a choice: a dialogue that goes round for ever
constexpr size_t FREE_EVENTS = 256;    // events after one thing; each one more counts as a move
constexpr size_t MAX_EVENTS = 2000;    // and no more than these: they can double every round
constexpr int MAX_STEPS = 5000;        // steps taken at once from one state
constexpr size_t MAX_WAYS = 32;        // ways to one node of a dialogue kept apart
constexpr size_t MAX_FOUND = 256;      // and found, those left out again for one that asks less among them
constexpr size_t MAX_TREES = 2000;     // ways that dialogues start each other, looked at for what the order can matter for
constexpr size_t AGAIN = 5;            // a step done so often on the way to one state is done without end

json ReadFile(const std::string& root, const std::string& file) {
    std::ifstream in(std::filesystem::u8path(root + "/data/" + file), std::ios::binary);
    return in ? json::parse(in, nullptr, false) : json();
}

json ListIn(const json& file, const char* key) {
    return file.is_object() && file.contains(key) && file[key].is_array() ? file[key] : json::array();
}

std::string Text(const json& entry, const char* key) {
    return entry.contains(key) && entry[key].is_string() ? entry[key].get<std::string>() : "";
}

std::string CellName(const std::string& map, int x, int y) { return map + " " + std::to_string(x) + " " + std::to_string(y); }

// Everything the rules read, and where the search stands in a move.
struct State {
    std::map<std::string, bool> flags;   // the ones set
    std::unordered_map<std::string, InventoryData> items;
    int money = 0;
    std::map<std::string, json> modules;   // each module's Save()
    json fired;                            // the search's own triggers: those that fire once and have
    std::vector<GameEvent> events;         // waiting to be handled; none between moves
    std::set<std::string> maps;            // reached
    std::set<std::string> entered;         // maps a MapEntered trigger waits for, once walked into
    std::string here;                      // the map the player was last put on (not part of the identity)
    std::set<std::string> picked;          // items taken from the ground: CellName
    std::set<Key> kept;                    // things once got that can go again, and screens once opened
    std::string pending;                   // a dialogue that an effect started
    bool warped = false;                   // a warp while talking: the NPC is gone, so their "then" won't run
};

struct Outcome {
    State state;
    std::string key;                 // Explorer::Identity
    std::vector<std::string> said;   // the options picked on the way, in order
    std::vector<Key> reads;          // what its own rules read on this way through (while recording)
    bool cut = false;                // what follows was cut short (Explorer::Cut): the state lacks some of it
};

struct Npc {
    int id = 0;
    std::string label;       // "Chief (NPC 140)", or "NPC 140" without a name
    NpcRules rules;
    std::string sightFlag;   // the flagOnInteract of an NPC who sees: set when they walk up
    bool acts = false;       // talking to them can change something
};

struct Cell {
    int x = 0, y = 0, id = 0;
};

// What a map offers: who stands on it, what lies there, what a trigger waits for.
struct MapInfo {
    std::vector<Cell> npcs, items, examine;
    std::set<int> watchers;   // of npcs, those with a sightFlag who can see the player here
    std::vector<std::string> zones;
    bool enter = false;   // a MapEntered trigger can match it
};

struct Move {
    enum class Kind { TALK, SEEN, PICK, ENTER, ZONE, EXAMINE };
    Move(Kind k, const Npc* who, std::string where, std::string z = "", std::string what = "", int cx = 0, int cy = 0, int i = 0)
        : kind(k), npc(who), map(std::move(where)), zone(std::move(z)), item(std::move(what)), x(cx), y(cy), id(i) {}

    Kind kind;
    const Npc* npc;
    std::string map, zone, item;
    int x, y, id;

    std::string Text() const {
        const std::string at = " at " + map + " " + std::to_string(x) + "," + std::to_string(y);
        switch (kind) {
        case Kind::TALK: return "talk to " + npc->label + " on " + map;
        case Kind::SEEN: return "be seen by " + npc->label + " on " + map;
        case Kind::PICK: return "pick up " + item + at;
        case Kind::ENTER: return "walk into " + map;
        case Kind::ZONE: return "walk into the zone " + zone + " on " + map;
        case Kind::EXAMINE: return "examine prop " + std::to_string(id) + at;
        }
        return "";
    }
};

std::string Said(const std::vector<std::string>& said) {
    std::string out;
    for (size_t i = 0; i < said.size(); ++i) out += (i == 0 ? ", choosing \"" : ", then \"") + said[i] + "\"";
    return out;
}

bool Matches(const Trigger& t, const GameEvent& e) {
    if (t.on != e.type) return false;
    for (const auto& [field, value] : t.match) {
        const auto it = e.fields.find(field);
        if (it == e.fields.end() || it->second != value) return false;
    }
    return true;
}

// The plainest condition that says a thing is had now: one named after its
// topic ("flag", "situation"), then "has_<topic>", then any other that reads
// it with the bare name (never one whose name starts with "not").
std::optional<Conditions> ProbeFor(const Rules& rules, const std::string& topic, const std::string& name) {
    std::vector<std::string> kinds;
    for (const auto& kind : rules.ConditionKinds()) {
        const KindInfo* info = rules.Info(kind);
        if (info && info->topic == topic && info->use == KindInfo::Use::READS && kind.rfind("not", 0) != 0) kinds.push_back(kind);
    }
    const auto rank = [&](const std::string& k) { return k == topic ? 0 : k == "has_" + topic ? 1 : 2; };
    std::stable_sort(kinds.begin(), kinds.end(), [&](const std::string& a, const std::string& b) { return rank(a) < rank(b); });
    for (const auto& kind : kinds) {
        std::vector<std::string> errors;
        Conditions c = rules.ParseConditions(json{{kind, name}}, "", errors);
        if (errors.empty()) return c;
    }
    return std::nullopt;
}

// Whether effects decide anything themselves (an "if"), or start a dialogue that might.
bool Decides(const Effects& es) {
    return std::any_of(es.begin(), es.end(), [](const Effect& e) {
        return e.kind == "if" || e.kind == "start_dialogue" || Decides(e.then) || Decides(e.otherwise);
    });
}

// ---- Which things the order of play can matter for ----
//
// The search takes every step that changes none of them as soon as it can
// (such a step only ever helps: it takes nothing away and closes no way), and
// tries every order of the steps that change one. A thing is order-sensitive if
//  (a) something reads it under a "not" (not_flag, not) to decide what happens;
//  (b) something takes it away;
//  (c) it picks one way of several: the "if" of an effect with an "else", or the
//      way into a dialogue (the start's conditions before the first way in
//      from which every later one reaches the node too);
//  (d) a trigger's conditions read it (a trigger runs once per event, so when it
//      is read matters), or it is what the event of a trigger with conditions is about;
//  (e) it is given under such a read, or under a read of something that can be taken away;
//  (f) it decides whether an order-sensitive thing is given (applied until nothing is added).
// A read under (a), (c) or (d) that only ever guards giving the thing it reads
// doesn't count: an NPC who goes away once talked to, or a greeting said only
// the first time, loses nothing by coming late, since what it gives is had.
// A read that only opens the way is not "deciding" for (f): it can only make a
// thing possible sooner. Such reads are an NPC's visibleIf, a choice offered
// or a thing shown in a dialogue, and the "if" around all a plain-spoken NPC
// does. Lines that are only said don't count. A condition whose kind names no
// thing (case_outcome) is taken to stay as it is while the search plays, which
// no effect of the data can change; the search checks that it does, and plays
// every order if not.

struct Reads {
    std::map<Key, bool> deciding, opening;   // thing -> read in an order-sensitive way

    void Add(const Key& thing, bool sensitive, bool decides) {
        auto& in = decides ? deciding : opening;
        const auto [it, fresh] = in.emplace(thing, sensitive);
        if (!fresh) it->second = it->second || sensitive;
    }
    void Merge(const Reads& o) {
        for (const auto& [k, s] : o.deciding) Add(k, s, true);
        for (const auto& [k, s] : o.opening) Add(k, s, false);
    }
    bool Covers(const Reads& o) const {
        const auto covers = [](const std::map<Key, bool>& a, const std::map<Key, bool>& b) {
            return std::all_of(b.begin(), b.end(), [&](const auto& e) {
                const auto it = a.find(e.first);
                return it != a.end() && (it->second || !e.second);
            });
        };
        return covers(deciding, o.deciding) && covers(opening, o.opening);
    }
};

class Order {
public:
    Order(const Rules& rules, const DialogueLibrary& dialogues) : m_Rules(rules), m_Dialogues(dialogues) {
        const auto topics = rules.Topics();
        m_Topics = {topics.begin(), topics.end()};
    }

    // Triggers that run when someone is talked to are part of talking to them:
    // call this before Npc, and Trigger for those after the others.
    void Listen(const std::vector<::Trigger>& triggers) {
        for (const auto& t : triggers) {
            if (!AboutTalking(t)) continue;
            if (const auto it = t.match.find("npc"); it != t.match.end()) m_Keyed.insert(it->second);
            else if (!t.match.count("dialogue")) m_AnyKeyed = true;
        }
    }
    static bool AboutTalking(const ::Trigger& t) { return t.on == "NpcTalkedTo" || t.on == "DialogueEnded"; }

    void Npc(int id, const NpcRules& rules, const std::string& sightFlag) {
        Reads open;
        Conds(rules.visibleIf, false, How::PLAIN, false, open);
        m_NpcOpen[std::to_string(id)] = open;
        if (!rules.tree.empty()) Tree(rules.tree, open, false);
        const bool alone = rules.tree.empty() && sightFlag.empty() && !m_Keyed.count(std::to_string(id)) && !m_AnyKeyed;
        Effs(rules.then, open, false, alone);
        if (!sightFlag.empty()) Give({"flag", sightFlag}, open);
    }
    void Trigger(const ::Trigger& t) {
        Reads g;   // what it takes for the event to happen, in all the ways it can
        if (AboutTalking(t)) {
            const auto npc = t.match.find("npc"), dialogue = t.match.find("dialogue");
            if (npc != t.match.end()) {
                const auto it = m_NpcOpen.find(npc->second);
                if (it == m_NpcOpen.end()) return;   // nobody stands anywhere to be talked to
                g.Merge(it->second);
            } else if (dialogue != t.match.end()) {
                if (const auto it = m_Starts.find(dialogue->second); it != m_Starts.end()) g.Merge(it->second);
            } else {
                for (const auto& [who, open] : m_NpcOpen) g.Merge(open);
                for (const auto& [tree, start] : m_Starts) g.Merge(start);
            }
        }
        std::vector<Key> about;
        for (const auto& [field, value] : t.match)
            if (m_Topics.count(field)) {
                about.push_back({field, value});
                g.Add({field, value}, false, false);
            }
        Conds(t.when, false, How::ONCE, true, g);
        const size_t done = m_Done;
        Effs(t.then, g, true);
        const bool acts = m_Done > done;
        if (acts && (!t.when.empty() || Decides(t.then))) m_About.insert(about.begin(), about.end());
    }
    void Situation(const StorySituation& s) {
        Reads g;
        Conds(s.when, false, How::PLAIN, true, g);
        for (const auto& a : s.after) g.Add({"situation", a}, false, true);
        Give({"situation", s.id}, g);
    }
    void Item(const std::string& name) { Give({"item", name}, {}); }

    // The order-sensitive things; `namesOf` lists a topic's names (for "any thing shown").
    std::set<Key> Sensitive(const std::function<std::set<std::string>(const std::string&)>& namesOf) const {
        // The things read in an order-sensitive way, and whether all such reads
        // only guard giving the thing itself (then they don't count).
        std::map<Key, bool> onlyItself;
        for (const auto& [thing, guard] : m_Given)
            for (const auto* reads : {&guard.deciding, &guard.opening})
                for (const auto& [k, sensitive] : *reads)
                    if (sensitive) {
                        const auto [it, fresh] = onlyItself.emplace(k, true);
                        if (thing != k) it->second = false;
                    }
        const auto counts = [&](const Key& k) {
            const auto it = onlyItself.find(k);
            return it != onlyItself.end() && !it->second;
        };
        std::set<Key> n(m_Removable.begin(), m_Removable.end());
        n.insert(m_About.begin(), m_About.end());
        for (const auto& [thing, guard] : m_Given) {
            bool tainted = false;
            for (const auto* reads : {&guard.deciding, &guard.opening})
                for (const auto& [k, sensitive] : *reads) {
                    if (sensitive && counts(k)) n.insert(k);
                    if ((sensitive && counts(k)) || m_Removable.count(k)) tainted = true;
                }
            if (tainted) n.insert(thing);
        }
        const auto has = [&](const Key& k) { return n.count(k) || n.count({k.first, "*"}); };
        for (bool grew = true; grew;) {
            grew = false;
            for (const auto& [thing, guard] : m_Given)
                if (has(thing))
                    for (const auto& [k, sensitive] : guard.deciding)
                        if (n.insert(k).second) grew = true;
        }
        std::set<Key> out;
        for (const auto& [topic, name] : n) {
            if (name != "*") out.insert({topic, name});
            else
                for (const auto& each : namesOf(topic)) out.insert({topic, each});
        }
        return out;
    }
    const std::string& Off() const { return m_Off; }   // why steps can't be taken at once ("" = they can)
    const std::vector<Condition>& Unnamed() const { return m_Unnamed; }   // conditions that name no thing
    bool Warps() const {   // whether an effect takes the player to another map
        return std::any_of(m_Given.begin(), m_Given.end(), [](const auto& g) { return g.first.first == "map"; });
    }

private:
    enum class How { PLAIN, SWITCH, ONCE };   // PLAIN: sensitive only under a "not"

    // A thing something gives (or takes), and what it reads for that. Sensitive goes by all
    // the places that give it together, so one entry each is enough, however many there are.
    void Give(const Key& thing, const Reads& guard) {
        ++m_Done;
        m_Given[thing].Merge(guard);
    }

    void Conds(const Conditions& cs, bool negated, How how, bool decides, Reads& out) {
        for (const auto& c : cs) {
            if (c.kind == "all" || c.kind == "any") {
                Conds(c.nested, negated, how, decides, out);
                continue;
            }
            if (c.kind == "not") {
                Conds(c.nested, !negated, how, decides, out);
                continue;
            }
            const KindInfo* info = m_Rules.Info(c.kind);
            if (!info || info->topic.empty() || info->use != KindInfo::Use::READS) {
                m_Unnamed.push_back(c);
                continue;
            }
            const bool no = negated != (c.kind.rfind("not", 0) == 0);
            const auto names = info->spec.NamesIn(c.arg, info->topic);
            if (names.empty()) m_Unnamed.push_back(c);   // its ArgSpec doesn't say where they are
            for (const auto& name : names) out.Add({info->topic, name}, how != How::PLAIN || no, decides);
        }
    }

    // `alone`: these effects are all a step does, so an "if" without an "else"
    // around everything they change only says whether the step does anything.
    void Effs(const Effects& es, const Reads& guard, bool once, bool alone = false) {
        if (alone && !once) {
            const Effect* only = nullptr;
            size_t changing = 0;
            for (const auto& e : es)
                if (e.kind != "say" && e.kind != "shop" && e.kind != "ending") {
                    ++changing;
                    only = &e;
                }
            if (changing == 1 && only->kind == "if" && only->otherwise.empty()) {
                Reads then = guard;
                Conds(only->when, false, How::PLAIN, false, then);
                Effs(only->then, then, once, true);
                return;
            }
        }
        for (const auto& e : es) {
            if (e.kind == "if") {
                Reads then = guard;
                Conds(e.when, false, once ? How::ONCE : e.otherwise.empty() ? How::PLAIN : How::SWITCH, true, then);
                Effs(e.then, then, once);
                if (!e.otherwise.empty()) {
                    Reads otherwise = guard;
                    Conds(e.when, true, once ? How::ONCE : How::SWITCH, true, otherwise);
                    Effs(e.otherwise, otherwise, once);
                }
                continue;
            }
            if (e.kind == "start_dialogue") {
                ++m_Done;
                if (e.arg.is_string()) Tree(e.arg.get<std::string>(), guard, once);
                continue;
            }
            if (e.kind == "warp") {
                if (const auto target = e.arg.is_string() ? ParseWarp(e.arg.get<std::string>()) : std::nullopt)
                    Give({"map", target->mapFile}, guard);
                continue;
            }
            if (e.kind == "say" || e.kind == "shop" || e.kind == "ending") continue;   // it buys nothing, and plays on after an ending
            const KindInfo* info = m_Rules.Info(e.kind);
            const bool says = info && !info->topic.empty() && (info->use == KindInfo::Use::SETS || info->use == KindInfo::Use::CLEARS);
            const auto names = says ? info->spec.NamesIn(e.arg, info->topic) : std::vector<std::string>{};
            if (names.empty()) {   // no topic, or an ArgSpec that doesn't say where its names are
                if (m_Off.empty()) m_Off = "the effect \"" + e.kind + "\" doesn't say what it changes";
                continue;
            }
            for (const auto& name : names) {
                Give({info->topic, name}, guard);
                if (info->use == KindInfo::Use::CLEARS) m_Removable.insert({info->topic, name});
            }
        }
    }

    // A dialogue tree, and those it starts. Dialogues that start each other can be
    // gone through in more ways than can be looked at: then every order is tried.
    void Tree(const std::string& id, const Reads& guard, bool once) {
        const DialogueTree* t = m_Dialogues.Find(id);
        if (!t) return;
        m_Starts[id].Merge(guard);
        if (std::find(m_Walking.begin(), m_Walking.end(), id) != m_Walking.end()) return;
        if (++m_Trees > MAX_TREES) {
            if (m_Off.empty()) m_Off = "conversations start each other in too many ways to tell where the order matters";
            return;
        }
        const auto [known, fresh] = m_NodeReads.try_emplace({id, once});
        if (fresh) known->second = NodeReads(*t, once);
        m_Walking.push_back(id);
        for (const auto& [node, reads] : known->second) {
            Reads g = guard;
            g.Merge(reads);
            Effs(node->then, g, once);
            for (const auto& c : node->choices) {
                Reads cg = g;
                Conds(c.when, false, once ? How::ONCE : How::PLAIN, once, cg);
                Effs(c.then, cg, once);
            }
        }
        m_Walking.pop_back();
    }

    // What decides that each node of a tree is reached: the way in (unless every
    // way in leads there) and the choices and things shown on the way.
    std::map<const DialogueNode*, Reads> NodeReads(const DialogueTree& tree, bool once) {
        const DialogueTree* t = &tree;
        const std::string& shown = m_Dialogues.Presentable().topic;
        // A choice offered or a thing shown only opens its own way (unless the
        // dialogue runs once, for a trigger: then when it is offered matters).
        const auto edges = [&](const DialogueNode& node, const std::function<void(const std::string&, const Reads&)>& to) {
            to(node.next, {});
            for (const auto& c : node.choices) {
                Reads r;
                Conds(c.when, false, once ? How::ONCE : How::PLAIN, once, r);
                to(c.next, r);
            }
            if (!shown.empty())
                for (const auto& [thing, next] : node.present) {
                    Reads r;
                    r.Add({shown, thing == "default" ? "*" : thing}, once, once);
                    to(next, r);
                }
        };
        // The nodes each way in reaches.
        std::vector<std::set<std::string>> reach;
        for (const auto& s : t->start) {
            std::set<std::string> seen{s.node};
            std::deque<std::string> todo{s.node};
            while (!todo.empty()) {
                const auto it = t->nodes.find(todo.front());
                todo.pop_front();
                if (it == t->nodes.end()) continue;
                edges(it->second, [&](const std::string& next, const Reads&) {
                    if (!next.empty() && seen.insert(next).second) todo.push_back(next);
                });
            }
            reach.push_back(std::move(seen));
        }
        std::vector<Reads> picks;   // each way in's conditions, which pick it over the ways after it
        for (const auto& s : t->start) {
            Reads r;
            Conds(s.when, false, once ? How::ONCE : How::SWITCH, true, r);
            picks.push_back(std::move(r));
        }
        // What decides that each node is reached: the ways there that ask the
        // least (a way that asks all another asks, and more, is left out).
        // A node with too many has one way instead, that asks everything they ask and
        // every later one: it only grows, so this ends.
        std::map<std::string, std::vector<Reads>> ways;
        std::map<std::string, size_t> found;
        std::deque<std::string> todo;
        const auto reachVia = [&](const std::string& node, Reads r) {
            auto& known = ways[node];
            if (found[node] > MAX_FOUND) {
                Reads all = known[0];
                all.Merge(r);
                if (known[0].Covers(all)) return;
                known[0] = std::move(all);
                todo.push_back(node);
                return;
            }
            if (std::any_of(known.begin(), known.end(), [&](const Reads& k) { return r.Covers(k); })) return;
            known.erase(std::remove_if(known.begin(), known.end(), [&](const Reads& k) { return k.Covers(r); }), known.end());
            if (++found[node] > MAX_FOUND || known.size() >= MAX_WAYS) {
                for (const auto& k : known) r.Merge(k);
                known.clear();
                found[node] = MAX_FOUND + 1;
            }
            known.push_back(r);
            todo.push_back(node);
        };
        for (const auto& s : t->start) reachVia(s.node, {});
        while (!todo.empty()) {
            const std::string at = todo.front();
            todo.pop_front();
            const auto it = t->nodes.find(at);
            if (it == t->nodes.end()) continue;
            const std::vector<Reads> here = ways[at];
            edges(it->second, [&](const std::string& next, const Reads& extra) {
                if (next.empty()) return;
                for (const auto& way : here) {
                    Reads r = way;
                    r.Merge(extra);
                    reachVia(next, r);
                }
            });
        }
        std::map<const DialogueNode*, Reads> out;
        for (const auto& [name, alternatives] : ways) {
            const auto it = t->nodes.find(name);
            if (it == t->nodes.end()) continue;
            // Whether the node is reached depends on the conditions of the ways
            // in before the first from which it is reached by every later one or none.
            size_t from = reach.size() - 1;
            const bool last = reach[from].count(name) > 0;
            while (from > 0 && (reach[from - 1].count(name) > 0) == last) --from;
            Reads& reads = out[&it->second];
            for (size_t j = 0; j < from; ++j) reads.Merge(picks[j]);
            for (const auto& way : alternatives) reads.Merge(way);
        }
        return out;
    }

    const Rules& m_Rules;
    const DialogueLibrary& m_Dialogues;
    std::set<std::string> m_Topics;
    std::map<Key, Reads> m_Given;
    std::set<Key> m_Removable, m_About;
    std::vector<Condition> m_Unnamed;
    std::vector<std::string> m_Walking;
    std::map<std::pair<std::string, bool>, std::map<const DialogueNode*, Reads>> m_NodeReads;   // of the trees gone through
    size_t m_Done = 0;    // things given and dialogues started so far
    size_t m_Trees = 0;   // trees gone through, each as often as something leads to it
    std::string m_Off;
    std::set<std::string> m_Keyed;                         // NPCs a trigger listens to
    bool m_AnyKeyed = false;                               // a trigger listens to everyone
    std::map<std::string, Reads> m_NpcOpen;                // NPC id -> what lets them be talked to
    std::map<std::string, Reads> m_Starts;                 // dialogue -> what it takes to start it, in all the ways
};

// One step of play: what the player does, what it depended on and what it changed.
struct Step {
    std::string text;
    std::vector<Key> reads;
    std::set<Key> writes;
    std::optional<StorySearch::Action> action;   // none: starting the game
};

StorySearch::Action ActionOf(const Move& m, const std::vector<std::string>& said) {
    using K = StorySearch::Action::Kind;
    StorySearch::Action a;
    a.map = m.map;
    a.zone = m.zone;
    a.item = m.item;
    a.x = m.x;
    a.y = m.y;
    a.id = m.id;
    a.said = said;
    a.text = m.Text();
    switch (m.kind) {
    case Move::Kind::TALK: a.kind = K::TALK; break;
    case Move::Kind::SEEN: a.kind = K::SEEN; break;
    case Move::Kind::PICK: a.kind = K::PICK; break;
    case Move::Kind::ENTER: a.kind = K::WARP; break;
    case Move::Kind::ZONE: a.kind = K::ZONE; break;
    case Move::Kind::EXAMINE: a.kind = K::EXAMINE; break;
    }
    if (m.npc) {
        a.npc = m.npc->id;
        if (m.kind == Move::Kind::SEEN) a.flag = m.npc->sightFlag;
    }
    return a;
}

struct Node {
    State state;
    int parent = -1;
    std::string how;   // the move from the parent
    // That move, then the steps taken at once after it (when steps are).
    std::vector<Step> trail;
    std::vector<int> next;
    bool expanded = false;
    bool cut = false;   // a way from it (or what led to it) wasn't followed to its end: more may be possible
    int depth = 0;
};

// What changed between two Things().
std::set<Key> Changed(const std::map<Key, std::string>& a, const std::map<Key, std::string>& b) {
    std::set<Key> c;
    for (const auto& [k, v] : a)
        if (const auto it = b.find(k); it == b.end() || it->second != v) c.insert(k);
    for (const auto& [k, v] : b)
        if (!a.count(k)) c.insert(k);
    return c;
}

// Quiets the log while the search runs every effect thousands of times.
// (spdlog's own calls: PTSD's Logger::GetLevel is declared but not defined.)
class Quiet {
public:
    Quiet() : m_Level(spdlog::get_level()) { spdlog::set_level(spdlog::level::critical); }
    ~Quiet() { spdlog::set_level(m_Level); }
    Quiet(const Quiet&) = delete;
    Quiet& operator=(const Quiet&) = delete;

private:
    spdlog::level::level_enum m_Level;
};

class Explorer {
public:
    // `played`: the moves of a search before this one, which count towards Setup::maxMoves.
    Explorer(const StorySearch::Setup& setup, bool reduce, std::string whyNot = "", size_t played = 0)
        : m_S(setup), m_Rules(setup.rules), m_Game(setup.game), m_Screen(setup.screen), m_Watchers(setup.root), m_Moves(played), m_Limit(setup.maxMoves),
          m_Reduce(reduce), m_WhyNot(std::move(whyNot)) {
        ReadFiles();
        Watch();
        if (m_Reduce) FindSensitive();
    }
    StorySearch::Result Run();
    // A condition that names no thing changed while it played: run again, every order.
    bool Unsure() const { return m_Unsure; }
    const std::string& WhyNot() const { return m_WhyNot; }   // why every order is tried ("" if it isn't)

private:
    void ReadFiles();
    void Watch();
    const MapInfo& Info(const std::string& map);
    void Join(std::set<std::string>& maps) const;

    void FindSensitive();
    std::string Sensitive();       // the order-sensitive part of the state, as text
    void Saturate();               // every step that changes none of it, until none is left
    bool Unchanged();              // the conditions that name no thing hold as they did at the start
    struct Memo {
        std::vector<Key> reads;
        std::string values;
        bool cut;   // it did nothing as far as it was followed
    };
    std::vector<Key> Recorded(const Move& move, std::vector<Outcome>& out);
    void Read(const Key& thing);
    void Note(const std::string& kind, const json& arg);
    const Memo* Still(const std::unordered_map<std::string, Memo>& memos, const std::string& move);   // null: do it
    std::string Values(const std::vector<Key>& things);
    std::string ValuesNow(const std::vector<Key>& things);
    bool Available(const Move& move);

    State Take();
    void Put(const State& s);
    std::string Identity(bool betweenMoves);
    bool HasNow(const Key& thing) const;

    std::vector<Move> Moves();
    bool Spent();                         // whether the moves it may play are used up
    void Cut(const std::string& why);     // a way isn't followed further
    std::string BusyWith();
    void Do(const Move& move, std::vector<Outcome>& out);
    void Talk(const Npc& npc, bool seen, std::vector<Outcome>& out);
    void Walk(const DialogueRunner& from, const Npc* npc, const std::vector<std::string>& said, int depth, int chain,
              std::set<std::string>& seen, std::vector<Outcome>& out);
    void End(const std::string& tree, const Npc* npc, const std::vector<std::string>& said, int chain, std::vector<Outcome>& out);
    void StartPending(const std::vector<std::string>& before, const std::vector<std::string>& said, int chain,
                      std::vector<Outcome>& out);
    void Settle(const std::vector<std::string>& said, int chain, std::vector<Outcome>& out);
    bool Absorb();
    Outcome Finish(const std::vector<std::string>& said);

    int Add(Outcome&& o, int parent, const std::string& how, std::vector<Step> trail = {});
    void Analyse(StorySearch::Result& r);
    Order ReadOrder() const;
    std::optional<std::set<Key>> HangOn(const std::set<std::string>& items) const;
    void FindWays(StorySearch::Result& r);
    std::set<Key> Goal(const std::string& situation) const;
    void LeavesOf(const Conditions& cs, std::set<Key>& out) const;
    bool Replay(const std::vector<StorySearch::Action>& plan, const std::string& goal, StorySearch::Way& way, std::string& why);
    bool Arrive(const std::string& map, const std::vector<std::string>* want, std::vector<std::string>& said, std::string& why);
    Move MoveOf(const StorySearch::Action& a) const;
    bool Inside(const std::string& map) { return !Info(map).enter || m_Entered.count(map) > 0; }
    void Enter(const std::string& map) {
        m_Here = map;
        if (Info(map).enter) m_Entered.insert(map);
    }
    std::vector<std::string> Recipe(const std::vector<int>& path, size_t closedBy) const;
    std::map<Key, std::string> Things();   // what is had now, with how many of an item

    const StorySearch::Setup& m_S;
    const Rules& m_Rules;
    GameContext& m_Game;
    SearchScreen& m_Screen;
    Triggers m_Triggers;
    Story* m_Story = nullptr;

    std::vector<Npc> m_Npcs;
    std::map<int, size_t> m_NpcAt;   // id -> index in m_Npcs
    std::map<int, std::pair<std::string, ItemCategory>> m_Items;
    std::vector<std::pair<std::string, std::string>> m_Zones;   // id, map
    std::vector<ContentTools::Warp> m_Warps;
    std::map<std::string, MapInfo> m_MapInfo;
    MapChecks::Watchers m_Watchers;

    std::vector<Key> m_Watched;
    std::map<Key, size_t> m_WatchAt;
    std::vector<std::optional<Conditions>> m_Probes;   // none: a screen, had only when it opens
    std::set<Key> m_Removable;                          // something takes it away again
    std::set<std::string> m_WatchedScreens;

    // The part of the state the game doesn't hold.
    std::set<std::string> m_Reached, m_Picked, m_Entered;
    std::string m_Here;
    State m_Start;   // a new game, before its first events are handled
    std::set<Key> m_Kept;
    std::string m_Pending;
    bool m_Warped = false;

    std::vector<Node> m_Nodes;
    std::unordered_map<std::string, int> m_Ids;
    std::deque<int> m_Queue;

    // Where it stops.
    size_t m_Moves, m_Limit;   // played, and how many it may play (0: any number)
    bool m_Spent = false;      // it wanted to play more: it stopped in the middle of a state
    std::string m_Doing;       // the move being played
    std::map<std::string, size_t> m_PlayedIn;   // a move -> how many of m_Moves it and its answers were
    size_t m_Cut = 0;
    bool m_CutHere = false;    // something was cut since this was last set to false
    std::map<std::string, std::string> m_CutAt;   // why -> the first move it was in

    // Taking the steps that can't matter at once.
    bool m_Reduce;
    std::vector<Key> m_Sensitive;
    std::vector<std::optional<Conditions>> m_SensitiveProbes;   // a thing whose topic has no plain way to read it
    std::vector<std::string> m_SensitiveFired;                  // triggers with conditions: once fired, never again
    std::set<std::string> m_SensitiveScreens;
    std::vector<Condition> m_Unnamed;
    std::vector<bool> m_UnnamedAtStart;
    bool m_Unsure = false;
    std::string m_WhyNot;
    // What each move read when it last did nothing (m_Noop), or nothing that
    // changes no order-sensitive thing (m_Unsafe): it does so again until one changes.
    std::unordered_map<std::string, Memo> m_Noop, m_Unsafe;
    std::set<Key> m_Read, m_Own;   // what a move read; of that, what its own rules read (not the story's)
    bool m_Updating = false;
    bool m_Recording = false;
    std::vector<Step> m_Trail;   // the steps Saturate took
    std::map<Key, std::optional<Conditions>> m_ProbeOf;
};

void Explorer::ReadFiles() {
    std::vector<std::string> errors;   // the other checks report these
    for (const auto& entry : ListIn(ReadFile(m_S.root, "npcs.json"), "npcs")) {
        if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_number_integer()) continue;
        Npc npc;
        npc.id = entry["id"].get<int>();
        const std::string name = Text(entry, "name"), id = std::to_string(npc.id);
        npc.label = name.empty() ? "NPC " + id : name + " (NPC " + id + ")";
        npc.rules = ParseNpcRules(entry, m_Rules, "npcs.json: NPC " + id, errors);
        if (Fields(entry).Whole("sightRange", 0) > 0)
            npc.sightFlag = Text(entry, "flagOnInteract");
        m_NpcAt[npc.id] = m_Npcs.size();
        m_Npcs.push_back(std::move(npc));
    }
    for (const auto& entry : ListIn(ReadFile(m_S.root, "items.json"), "items"))
        if (entry.is_object() && entry.contains("id") && entry["id"].is_number_integer() && !Text(entry, "name").empty())
            m_Items[entry["id"].get<int>()] = {Text(entry, "name"),
                                               Text(entry, "category") == "KEY_ITEMS" ? ItemCategory::KEY_ITEMS : ItemCategory::GENERAL};
    Zones zones;
    zones.Define(ReadFile(m_S.root, "zones.json"), errors);
    for (const auto& zone : zones.All()) m_Zones.emplace_back(zone.id, zone.map);
    m_Warps = ContentTools::ReadWarps(m_S.root, nullptr);
    if (const json triggers = ReadFile(m_S.root, "triggers.json"); triggers.is_object()) m_Triggers.Define(triggers, m_Rules, errors);
    m_Story = m_Game.GetModule<Story>();
    for (auto& npc : m_Npcs) {
        npc.acts = !npc.rules.tree.empty() || !npc.rules.then.empty() || !npc.sightFlag.empty();
        for (const auto& t : m_Triggers.All())
            if ((t.on == "NpcTalkedTo" || t.on == "DialogueEnded") && (!t.match.count("npc") || t.match.at("npc") == std::to_string(npc.id)))
                npc.acts = true;
    }
}

void Explorer::Watch() {
    for (const auto& [key, entries] : m_S.index.Things()) {
        const auto has = [&](StoryIndex::Use use) {
            return std::any_of(entries.begin(), entries.end(), [&](const StoryIndex::Entry& e) { return e.use == use && e.live; });
        };
        if (!has(StoryIndex::Use::SETS)) continue;   // nothing gives it: StoryReach's checks say so
        const auto& [topic, name] = key;
        if (topic == "flag" && m_Story) {   // an answer that shuts out another is meant to
            const auto flag = m_Story->Flags().find(name);
            if (flag != m_Story->Flags().end() && flag->second.choice) continue;
        }
        std::optional<Conditions> probe;
        if (topic == "screen") {
            if (m_S.menuScreens.count(name)) continue;
            m_WatchedScreens.insert(name);
        } else if (!(probe = ProbeFor(m_Rules, topic, name))) {
            continue;   // nothing can say whether it is had (a dialogue started)
        }
        if (has(StoryIndex::Use::CLEARS)) m_Removable.insert(key);
        m_WatchAt[key] = m_Watched.size();
        m_Watched.push_back(key);
        m_Probes.push_back(std::move(probe));
    }
}

const MapInfo& Explorer::Info(const std::string& map) {
    if (const auto it = m_MapInfo.find(map); it != m_MapInfo.end()) return it->second;
    MapInfo& info = m_MapInfo[map];
    const auto anyTrigger = [&](const GameEvent& e) {
        return std::any_of(m_Triggers.All().begin(), m_Triggers.All().end(), [&](const Trigger& t) { return Matches(t, e); });
    };
    const auto grid = MapGrid::LoadCsv(m_S.root + "/maps/" + map + "_props.csv");
    for (size_t y = 0; y < grid.size(); ++y)
        for (size_t x = 0; x < grid[y].size(); ++x) {
            const Cell c{static_cast<int>(x), static_cast<int>(y), grid[y][x]};
            if (c.id <= 0) continue;
            if (const auto npc = m_NpcAt.find(c.id); npc != m_NpcAt.end()) {
                info.npcs.push_back(c);
                if (!m_Npcs[npc->second].sightFlag.empty() && !info.watchers.count(c.id) && m_Watchers.See(c.id, map)) info.watchers.insert(c.id);
            }
            else if (m_Items.count(c.id)) info.items.push_back(c);
            else if (anyTrigger({"PropExamined", {{"map", map}, {"prop", std::to_string(c.id)}, {"x", std::to_string(c.x)}, {"y", std::to_string(c.y)}}}))
                info.examine.push_back(c);
        }
    info.enter = anyTrigger({"MapEntered", {{"map", map}}});
    for (const auto& [zone, zoneMap] : m_Zones)
        if (zoneMap == map && anyTrigger({"ZoneEntered", {{"zone", zone}, {"map", map}}})) info.zones.push_back(zone);
    return info;
}

void Explorer::Join(std::set<std::string>& maps) const {
    for (bool grew = true; grew;) {
        grew = false;
        for (const auto& w : m_Warps)
            if (maps.count(w.from) && maps.insert(w.to).second) grew = true;
    }
}

Order Explorer::ReadOrder() const {
    Order order(m_Rules, m_S.dialogues);
    std::set<int> placed;
    std::set<std::string> lying;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::u8path(m_S.root + "/maps"), ec)) {
        const std::string file = entry.path().filename().u8string(), tail = "_props.csv";
        if (file.size() <= tail.size() || file.compare(file.size() - tail.size(), tail.size(), tail) != 0) continue;
        for (const auto& row : MapGrid::LoadCsv(entry.path().u8string()))
            for (const int id : row) {
                if (m_NpcAt.count(id)) placed.insert(id);
                else if (const auto it = m_Items.find(id); it != m_Items.end()) lying.insert(it->second.first);
            }
    }
    order.Listen(m_Triggers.All());
    for (const auto& npc : m_Npcs)
        if (placed.count(npc.id)) order.Npc(npc.id, npc.rules, npc.sightFlag);
    for (const bool talking : {false, true})
        for (const auto& t : m_Triggers.All())
            if (Order::AboutTalking(t) == talking) order.Trigger(t);
    if (m_Story)
        for (const auto& s : m_Story->Situations()) order.Situation(s);
    for (const auto& item : lying) order.Item(item);
    return order;
}

void Explorer::FindSensitive() {
    const Order order = ReadOrder();
    if (!order.Off().empty()) {
        m_Reduce = false;
        m_WhyNot = order.Off();
        return;
    }
    for (const auto& thing : order.Sensitive([&](const std::string& topic) { return m_S.index.Names(topic); })) {
        std::optional<Conditions> probe;
        if (thing.first != "flag" && thing.first != "item" && thing.first != "map" && thing.first != "screen" &&
            !(probe = ProbeFor(m_Rules, thing.first, thing.second))) {
            m_Reduce = false;
            m_WhyNot = "no condition says whether a " + thing.first + " is had";
            return;
        }
        if (thing.first == "screen") m_SensitiveScreens.insert(thing.second);
        m_Sensitive.push_back(thing);
        m_SensitiveProbes.push_back(std::move(probe));
    }
    for (const auto& t : m_Triggers.All())
        if (t.once && (!t.when.empty() || Decides(t.then))) m_SensitiveFired.push_back(t.id);
    m_Unnamed = order.Unnamed();
}

std::string Explorer::Sensitive() {
    std::string k;
    const auto& inventory = m_Game.Player().GetInventory();
    for (size_t i = 0; i < m_Sensitive.size(); ++i) {
        const auto& [topic, name] = m_Sensitive[i];
        if (topic == "flag") k += m_Game.Flag(name) ? '1' : '0';
        else if (topic == "item") {
            const auto it = inventory.find(name);
            k += std::to_string(it == inventory.end() ? 0 : it->second.quantity) + ',';
        } else if (topic == "map") k += m_Reached.count(name) ? '1' : '0';
        else if (topic == "screen") k += m_Kept.count({"screen", name}) ? '1' : '0';
        else k += m_Rules.Holds(*m_SensitiveProbes[i], m_Game) ? '1' : '0';
    }
    for (const auto& id : m_SensitiveFired) k += m_Triggers.HasFired(id) ? '1' : '0';
    return k;
}

bool Explorer::Unchanged() {
    for (size_t i = 0; i < m_Unnamed.size(); ++i)
        if (m_Rules.Holds(Conditions{m_Unnamed[i]}, m_Game) != m_UnnamedAtStart[i]) {
            m_WhyNot = "the condition \"" + m_Unnamed[i].kind + "\" names no thing and changed while the story was played";
            return false;
        }
    return true;
}

// Takes every step that changes no order-sensitive thing and does change
// something, again and again until none is left. Such a step only adds what
// nothing reads in an order-sensitive way, so it closes no way and taking it
// sooner only helps: which of them come first doesn't matter.
void Explorer::Saturate() {
    const std::string sensitive = Sensitive();
    std::string key = Identity(true);
    std::map<Key, std::string> have = Things();
    int steps = 0;
    for (bool grew = true; grew && !m_Unsure;) {
        grew = false;
        for (const Move& move : Moves()) {
            const std::string name = move.Text();
            for (bool took = true; took;) {
                took = false;
                if (!Available(move)) break;   // a step before closed it: gone, picked up
                const Memo* done = Still(m_Noop, name);
                if (!done) done = Still(m_Unsafe, name);
                if (done) {   // nothing it read has changed
                    m_CutHere = m_CutHere || done->cut;
                    break;
                }
                if (Spent()) return;
                const State here = Take();
                std::vector<Outcome> out;
                const bool cutBefore = std::exchange(m_CutHere, false);
                const std::vector<Key> reads = Recorded(move, out);
                const bool cut = m_CutHere;
                m_CutHere = cut || cutBefore;
                if (m_Spent) {   // in the middle of the move: as if it wasn't made
                    Put(here);
                    return;
                }
                bool changes = false;
                for (auto& o : out) {
                    if (o.key == key) continue;
                    changes = true;
                    Put(o.state);
                    if (Sensitive() != sensitive) continue;
                    if (!Unchanged()) m_Unsure = true;
                    if (++steps > MAX_STEPS) {   // something given without end: an item handed out every time
                        Cut("a step that changes something every time");
                        return;
                    }
                    key = std::move(o.key);
                    std::map<Key, std::string> now = Things();
                    m_Trail.push_back({name + Said(o.said), o.reads, Changed(have, now), ActionOf(move, o.said)});
                    have = std::move(now);
                    took = grew = true;
                    break;
                }
                if (m_Unsure) return;
                if (took) {
                    m_Noop.erase(name);
                    m_Unsafe.erase(name);
                    continue;
                }
                Put(here);
                (changes ? m_Unsafe : m_Noop)[name] = {reads, ValuesNow(reads), cut};
            }
        }
    }
}

// Runs a move, noting every thing its rules read (and the things its effects
// change, which they read first), the story's conditions among them.
std::vector<Key> Explorer::Recorded(const Move& move, std::vector<Outcome>& out) {
    m_Read.clear();
    m_Own.clear();
    m_Recording = true;
    if (move.npc) (void)m_Rules.Holds(move.npc->rules.visibleIf, m_Game);   // what lets them be met
    if (move.kind == Move::Kind::SEEN) Read({"flag", move.npc->sightFlag});
    if (!move.map.empty()) Read({"map", move.map});
    Do(move, out);
    m_Recording = false;
    return {m_Read.begin(), m_Read.end()};
}

void Explorer::Read(const Key& thing) {
    m_Read.insert(thing);
    if (!m_Updating) m_Own.insert(thing);
}

std::map<Key, std::string> Explorer::Things() {
    const bool recording = std::exchange(m_Recording, false);
    std::map<Key, std::string> t;
    for (const auto& [flag, on] : m_Game.Flags())
        if (on) t[{"flag", flag}] = "1";
    for (const auto& [item, data] : m_Game.Player().GetInventory())
        if (data.quantity > 0) t[{"item", item}] = std::to_string(data.quantity);
    for (const auto& map : m_Reached) t[{"map", map}] = "1";
    for (const auto& k : m_Watched)
        if (k.first != "flag" && k.first != "item" && (k.first == "screen" ? m_Kept.count(k) > 0 : HasNow(k))) t[k] = "1";
    m_Recording = recording;
    return t;
}

void Explorer::Note(const std::string& kind, const json& arg) {
    if (!m_Recording) return;
    if (kind == "warp") {
        if (const auto target = arg.is_string() ? ParseWarp(arg.get<std::string>()) : std::nullopt) Read({"map", target->mapFile});
        return;
    }
    const KindInfo* info = m_Rules.Info(kind);
    if (!info || info->topic.empty() || info->use == KindInfo::Use::NONE) return;   // names no thing: stays as it is (Unchanged)
    for (const auto& name : info->spec.NamesIn(arg, info->topic)) Read({info->topic, name});
}

// Whether a move that did nothing (or nothing safe) last time would do the same
// now: everything it read is as it was.
const Explorer::Memo* Explorer::Still(const std::unordered_map<std::string, Memo>& memos, const std::string& move) {
    const auto it = memos.find(move);
    return it != memos.end() && ValuesNow(it->second.reads) == it->second.values ? &it->second : nullptr;
}

// What a move's outcome depends on: what its rules read, which once-only
// triggers have run and which situations are reached (the story checks
// "after" itself, past the rules).
std::string Explorer::ValuesNow(const std::vector<Key>& things) {
    std::string v = Values(things);
    v += '\x1f' + m_Triggers.StateKey().dump();
    if (m_Story) v += '\x1f' + m_Story->StateKey().dump();
    return v;
}

std::string Explorer::Values(const std::vector<Key>& things) {
    const bool recording = std::exchange(m_Recording, false);
    std::string v;
    const auto& inventory = m_Game.Player().GetInventory();
    std::function<void(const Key&)> value = [&](const Key& k) {
        const auto& [topic, name] = k;
        if (name == "*") {
            for (const auto& each : m_S.index.Names(topic)) value({topic, each});
            return;
        }
        if (topic == "flag") v += m_Game.Flag(name) ? '1' : '0';
        else if (topic == "item") {
            const auto it = inventory.find(name);
            v += std::to_string(it == inventory.end() ? 0 : it->second.quantity) + ',';
        } else if (topic == "map") v += m_Reached.count(name) ? '1' : '0';
        else if (topic == "screen") v += m_Kept.count({"screen", name}) ? '1' : '0';
        else {
            auto it = m_ProbeOf.find(k);
            if (it == m_ProbeOf.end()) it = m_ProbeOf.emplace(k, ProbeFor(m_Rules, topic, name)).first;
            v += !it->second ? '?' : m_Rules.Holds(*it->second, m_Game) ? '1' : '0';
        }
    };
    for (const auto& k : things) value(k);
    m_Recording = recording;
    return v;
}

State Explorer::Take() {
    State s;
    for (const auto& [flag, on] : m_Game.Flags())
        if (on) s.flags.emplace(flag, true);
    s.items = m_Game.Player().GetInventory();
    s.money = m_Game.Money();
    s.modules = m_Game.SaveModules();
    s.fired = m_Triggers.Save();
    s.events = m_Game.Events();
    s.maps = m_Reached;
    s.entered = m_Entered;
    s.here = m_Here;
    s.picked = m_Picked;
    s.kept = m_Kept;
    s.pending = m_Pending;
    s.warped = m_Warped;
    return s;
}

void Explorer::Put(const State& s) {
    m_Game.RestoreFlags(s.flags);
    m_Game.Player().SetInventory(s.items);
    m_Game.Player().SetMoney(s.money);
    m_Game.LoadModules(s.modules);
    m_Triggers.Reset();
    m_Triggers.Load(s.fired);
    m_Game.TakeEvents();
    for (const auto& e : s.events) m_Game.Emit(e);
    m_Reached = s.maps;
    m_Entered = s.entered;
    m_Here = s.here;
    m_Picked = s.picked;
    m_Kept = s.kept;
    m_Pending = s.pending;
    m_Warped = s.warped;
    m_Screen.Clear();
}

// The same text for states the rules can't tell apart. Between moves, of what
// was once got only what has gone again counts (what is still had is in the
// rest); inside a move, also the events waiting and a dialogue to start.
std::string Explorer::Identity(bool betweenMoves) {
    std::string k;
    for (const auto& [flag, on] : m_Game.Flags())
        if (on) k += flag + '\n';
    k += '\x1e';
    const auto inventory = m_Game.Player().GetInventory();
    for (const auto& [item, data] : std::map<std::string, InventoryData>(inventory.begin(), inventory.end()))
        if (data.quantity > 0) k += item + ':' + std::to_string(data.quantity) + ':' + std::to_string(static_cast<int>(data.category)) + '\n';
    k += '\x1e' + std::to_string(m_Game.Money());
    for (const auto& [name, key] : m_Game.StateKeys()) k += '\x1e' + name + '=' + key.dump();
    k += '\x1e' + m_Triggers.StateKey().dump() + '\x1e';
    for (const auto& map : m_Reached) k += map + '\n';
    k += '\x1e';
    for (const auto& map : m_Entered) k += map + '\n';
    k += '\x1e';
    for (const auto& cell : m_Picked) k += cell + '\n';
    k += '\x1e';
    for (const auto& thing : m_Kept)
        if (!betweenMoves || !HasNow(thing)) k += thing.first + ':' + thing.second + '\n';
    if (betweenMoves) return k;
    k += '\x1e' + m_Pending + (m_Warped ? "\x1ewarped" : "");
    for (const auto& e : m_Game.Events()) {
        k += '\x1e' + e.type;
        for (const auto& [field, value] : e.fields) k += ' ' + field + '=' + value;
        if (e.from) k += '@' + std::to_string(e.from);
    }
    return k;
}

bool Explorer::HasNow(const Key& thing) const {
    const auto it = m_WatchAt.find(thing);
    if (it == m_WatchAt.end()) return false;
    const auto& probe = m_Probes[it->second];
    return probe && m_Rules.Holds(*probe, m_Game);
}

// Whether a move of Moves() can still be made after the steps taken since.
bool Explorer::Available(const Move& move) {
    using K = Move::Kind;
    if (move.kind != K::ENTER && !move.map.empty() && !Inside(move.map)) return false;   // walk in first
    switch (move.kind) {
    case K::TALK: return m_Rules.Holds(move.npc->rules.visibleIf, m_Game);
    case K::SEEN: return m_Rules.Holds(move.npc->rules.visibleIf, m_Game) && !m_Game.Flag(move.npc->sightFlag);
    case K::PICK: return !m_Picked.count(CellName(move.map, move.x, move.y));
    default: return true;   // maps reached stay reached
    }
}

std::vector<Move> Explorer::Moves() {
    using K = Move::Kind;
    std::vector<Move> moves;
    std::set<int> met, seen;   // one person, wherever they stand (or see the player)
    for (const auto& map : m_Reached) {
        const MapInfo& info = Info(map);
        if (info.enter) moves.push_back({K::ENTER, nullptr, map});
        if (!Inside(map)) continue;   // nothing there is done before walking in: a trigger waits for that
        for (const auto& zone : info.zones) moves.push_back({K::ZONE, nullptr, map, zone});
        for (const Cell& c : info.npcs) {
            const bool talks = met.insert(c.id).second, sees = info.watchers.count(c.id) && seen.insert(c.id).second;
            if (!talks && !sees) continue;
            const Npc& npc = m_Npcs[m_NpcAt.at(c.id)];
            if (!m_Rules.Holds(npc.rules.visibleIf, m_Game)) continue;
            if (talks && npc.acts) moves.push_back({K::TALK, &npc, map});
            if (sees && !m_Game.Flag(npc.sightFlag)) moves.push_back({K::SEEN, &npc, map});
        }
        for (const Cell& c : info.items)
            if (!m_Picked.count(CellName(map, c.x, c.y))) moves.push_back({K::PICK, nullptr, map, "", m_Items.at(c.id).first, c.x, c.y, c.id});
        for (const Cell& c : info.examine) moves.push_back({K::EXAMINE, nullptr, map, "", "", c.x, c.y, c.id});
    }
    return moves;
}

bool Explorer::Spent() {
    if (m_Limit != 0 && m_Moves >= m_Limit) m_Spent = true;
    return m_Spent;
}

void Explorer::Cut(const std::string& why) {
    ++m_Cut;
    m_CutHere = true;
    m_CutAt.emplace(why, m_Doing);
}

void Explorer::Do(const Move& move, std::vector<Outcome>& out) {
    using K = Move::Kind;
    ++m_Moves;
    m_Doing = move.Text();
    ++m_PlayedIn[m_Doing];
    switch (move.kind) {
    case K::TALK:
    case K::SEEN: Talk(*move.npc, move.kind == K::SEEN, out); return;
    case K::PICK: {   // App: Map::CollectItemAt, then ItemObtained
        m_Picked.insert(CellName(move.map, move.x, move.y));
        const auto& [name, category] = m_Items.at(move.id);
        m_Game.GiveItem(name, category, 1);
        break;
    }
    case K::ENTER:
        Enter(move.map);
        m_Game.Emit({"MapEntered", {{"map", move.map}}});
        break;
    case K::ZONE: m_Game.Emit({"ZoneEntered", {{"zone", move.zone}, {"map", move.map}}}); break;
    case K::EXAMINE:
        m_Game.Emit({"PropExamined",
                     {{"map", move.map}, {"prop", std::to_string(move.id)}, {"x", std::to_string(move.x)}, {"y", std::to_string(move.y)}}});
        break;
    }
    Settle({}, 0, out);
}

// App::TalkTo, then the frames of the dialogue: every way through it.
void Explorer::Talk(const Npc& npc, bool seen, std::vector<Outcome>& out) {
    const NpcSpeech speech = ChooseSpeech(npc.rules, m_Rules, m_Game);
    m_Game.Emit({"NpcTalkedTo", {{"npc", std::to_string(npc.id)}}});
    const DialogueTree* tree = m_S.dialogues.Find(speech.dialogue);
    DialogueRunner runner(m_Rules, m_Game, m_S.dialogues);
    const bool talks = tree && runner.Start(*tree);
    if (seen) m_Game.SetFlag(npc.sightFlag, true);   // after the words are chosen, as NPC::Update does
    if (talks) {
        std::set<std::string> been;
        Walk(runner, &npc, {}, 0, 0, been, out);
        return;
    }
    Absorb();
    End("", &npc, {}, 0, out);   // nothing to say (or only lines): its "then" still runs
}

void Explorer::Walk(const DialogueRunner& from, const Npc* npc, const std::vector<std::string>& said, int depth, int chain,
                    std::set<std::string>& seen, std::vector<Outcome>& out) {
    DialogueRunner runner(from);
    const std::string tree = runner.TreeId();
    for (int lines = 0;; ++lines) {
        if (Absorb() || !runner.Active()) break;   // over; or an effect opened something else, which ends it too
        if (lines > MAX_LINES) {
            Cut("a conversation that goes round without a choice");
            return;
        }
        if (runner.Options().empty()) {
            runner.Advance();
            continue;
        }
        // Whether there is anything to show, and what: the move as a whole reads every thing
        // (m_Read); a way through only the thing it shows.
        const std::string topic = m_S.dialogues.Presentable().topic;
        if ((runner.Presenting() || runner.TakesThings()) && m_Recording) m_Read.insert({topic, "*"});
        if (!seen.insert(runner.Where() + '\x1f' + Identity(false)).second) return;   // been here: what follows is found from there
        if (depth >= MAX_CHOICES) {
            Cut("a conversation " + std::to_string(MAX_CHOICES) + " choices deep");
            return;
        }
        const State here = Take();
        const std::vector<std::string> options = runner.Options();
        std::vector<std::pair<std::string, std::string>> things;   // while presenting: option i shows things[i]
        if (runner.Presenting() && m_S.dialogues.Presentable().list) things = m_S.dialogues.Presentable().list(m_Game);
        std::set<std::string> shownTo;   // things shown that lead to the same node do the same: one of them is enough
        const std::set<Key> before = m_Own;
        std::set<Key> all = m_Own;
        for (size_t i = 0; i < options.size(); ++i) {
            if (runner.Presenting() && !runner.ShowLeadsTo(i).empty() && !shownTo.insert(runner.ShowLeadsTo(i)).second) continue;
            if (Spent()) return;
            ++m_Moves;   // an answer is a move too: a talk can have more ways through it than the rest of the story
            ++m_PlayedIn[m_Doing];
            Put(here);
            m_Own = before;   // this way through reads what the ways before it read, and its own
            if (m_Recording && i < things.size()) m_Own.insert({topic, things[i].first});
            DialogueRunner next(runner);
            next.Choose(i);
            std::vector<std::string> nextSaid = said;
            nextSaid.push_back(options[i]);
            Walk(next, npc, nextSaid, depth + 1, chain, seen, out);
            all.insert(m_Own.begin(), m_Own.end());
        }
        m_Own = all;
        return;
    }
    End(tree, npc, said, chain, out);
}

// App::EndDialogue: the event, the NPC's "then", and a dialogue an effect started.
void Explorer::End(const std::string& tree, const Npc* npc, const std::vector<std::string>& said, int chain,
                   std::vector<Outcome>& out) {
    if (m_Warped) npc = nullptr;   // the warp loaded a map: the NPC is gone, and so is what they would do
    GameEvent ended{"DialogueEnded", {}};
    if (!tree.empty()) ended.fields["dialogue"] = tree;
    if (npc) ended.fields["npc"] = std::to_string(npc->id);
    if (!ended.fields.empty()) m_Game.Emit(ended);
    m_Warped = false;
    EffectResult result;
    if (npc) {
        m_Rules.Run(npc->rules.then, m_Game, result);
        Absorb();
    }
    if (!m_Pending.empty()) StartPending(result.dialogue, said, chain, out);
    else Settle(said, chain, out);
}

// App::ShowResult with a dialogue to start.
void Explorer::StartPending(const std::vector<std::string>& before, const std::vector<std::string>& said, int chain,
                            std::vector<Outcome>& out) {
    const std::string id = std::exchange(m_Pending, "");
    const DialogueTree* tree = m_S.dialogues.Find(id);
    if (tree && chain + 1 >= MAX_CONVERSATIONS) {
        Cut(std::to_string(MAX_CONVERSATIONS) + " conversations in a row");
        return;
    }
    DialogueRunner runner(m_Rules, m_Game, m_S.dialogues);
    if (tree && runner.Start(*tree, before)) {
        std::set<std::string> been;
        Walk(runner, nullptr, said, 0, chain + 1, been, out);
        return;
    }
    Absorb();   // nothing to say: App shows nothing, and no dialogue ends
    if (!m_Pending.empty()) StartPending({}, said, chain + 1, out);
    else Settle(said, chain + 1, out);
}

// App::ProcessEvents, frame after frame, until nothing more happens. As there, what comes after a
// trigger that opens something waits: a shop or a screen closes at once here, a dialogue is played.
void Explorer::Settle(const std::vector<std::string>& said, int chain, std::vector<Outcome>& out) {
    bool cut = false;
    size_t events = 0;
    for (int round = 0;; ++round) {
        if (m_Story) {
            m_Updating = true;
            m_Story->Update(m_Game, m_Rules);
            m_Updating = false;
        }
        if (!m_Game.HasEvents()) break;
        if (round == MAX_ROUNDS) {   // the rest is dropped
            Cut("triggers that keep causing each other");
            cut = true;
            m_Game.TakeEvents();
            break;
        }
        EffectResult result;
        const auto opened = [this] { return m_Screen.shop || !m_Screen.screens.empty() || !m_Screen.dialogue.empty(); };
        for (size_t left = m_Game.Events().size(); left > 0 && !opened(); --left) {
            if (++events > FREE_EVENTS) {
                if (Spent()) return;
                ++m_Moves;
                ++m_PlayedIn[m_Doing];
            }
            if (events > MAX_EVENTS) {   // no outcome: with what it gave so far it would only start again from there
                Cut("triggers that keep causing each other");
                m_Game.TakeEvents();
                return;
            }
            m_Triggers.HandleNext(m_Game, m_Rules, result, opened);
        }
        Absorb();
        if (!m_Pending.empty()) {
            StartPending(result.dialogue, said, chain, out);
            return;
        }
    }
    out.push_back(Finish(said));
    out.back().cut = cut;
}

// What effects asked of the screen, into the state. True if it ends a conversation.
bool Explorer::Absorb() {
    const bool over = m_Screen.shop || !m_Screen.screens.empty() || !m_Screen.dialogue.empty();
    for (const auto& map : m_Screen.warps) {
        if (m_Reached.insert(map).second) Join(m_Reached);
        Enter(map);
        m_Game.Emit({"MapEntered", {{"map", map}}});
        m_Warped = true;
    }
    for (const auto& name : m_Screen.screens)
        if (m_WatchedScreens.count(name) || m_SensitiveScreens.count(name)) m_Kept.insert({"screen", name});
    if (!m_Screen.dialogue.empty()) m_Pending = m_Screen.dialogue;
    m_Screen.Clear();
    return over;
}

Outcome Explorer::Finish(const std::vector<std::string>& said) {
    for (const auto& thing : m_Removable)
        if (HasNow(thing)) m_Kept.insert(thing);
    m_Warped = false;
    Outcome o;
    o.state = Take();
    o.key = Identity(true);
    o.said = said;
    if (m_Recording) o.reads.assign(m_Own.begin(), m_Own.end());
    return o;
}

int Explorer::Add(Outcome&& o, int parent, const std::string& how, std::vector<Step> trail) {
    const auto [it, fresh] = m_Ids.emplace(std::move(o.key), static_cast<int>(m_Nodes.size()));
    if (fresh) {
        Node n;
        n.state = std::move(o.state);
        n.parent = parent;
        n.how = how + Said(o.said);
        n.trail = std::move(trail);
        n.depth = m_Nodes[parent].depth + 1;
        m_Nodes.push_back(std::move(n));
        m_Queue.push_back(it->second);
    }
    return it->second;
}

StorySearch::Result Explorer::Run() {
    const auto started = std::chrono::steady_clock::now();
    StorySearch::Result r;
    r.watched = m_Watched;
    const Quiet quiet;
    FlagsGuard flags(m_Game);
    const State before = Take();
    struct Unwatch {
        const Rules& rules;
        ~Unwatch() { rules.Watch(nullptr); }
    } unwatch{m_Rules};
    if (m_Reduce) m_Rules.Watch([this](const std::string& kind, const json& arg) { Note(kind, arg); });

    // A new game, as App::InitGameLoad starts one.
    m_Game.ClearFlags();
    m_Game.TakeEvents();
    m_Game.Player().SetInventory({});
    m_Game.ResetModules();
    m_Triggers.Reset();
    m_Reached = {m_S.start};
    Join(m_Reached);
    m_Entered.clear();
    Enter(m_S.start);
    m_Picked.clear();
    m_Kept.clear();
    m_Pending.clear();
    m_Warped = false;
    m_Screen.Clear();
    m_Game.Emit({"MapEntered", {{"map", m_S.start}}});
    m_Start = Take();

    for (const auto& c : m_Unnamed) m_UnnamedAtStart.push_back(m_Rules.Holds(Conditions{c}, m_Game));

    m_Nodes.emplace_back();   // the root: before the game starts
    std::vector<Outcome> out;
    ++m_Moves;
    m_Doing = "start a new game";
    m_CutHere = false;
    Settle({}, 0, out);
    m_Nodes[0].cut = m_CutHere;
    for (auto& o : out) {
        m_CutHere = o.cut;
        std::vector<Step> trail{{"start a new game", {}, {}, std::nullopt}};
        if (m_Reduce) {
            Put(o.state);
            m_Trail.clear();
            Saturate();
            trail.insert(trail.end(), m_Trail.begin(), m_Trail.end());
            o = Finish(o.said);
        }
        const int to = Add(std::move(o), 0, "start a new game", std::move(trail));   // first: Add may move m_Nodes
        m_Nodes[0].next.push_back(to);
        m_Nodes[to].cut = m_Nodes[to].cut || m_CutHere;
    }
    m_Nodes[0].expanded = !m_Spent;

    while (!m_Queue.empty() && !m_Unsure && !m_Spent) {
        if (static_cast<int>(m_Nodes.size()) - 1 >= (m_Reduce ? m_S.cap : std::min(m_S.cap, StorySearch::PLAIN_CAP))) {
            r.capped = true;
            break;
        }
        const int id = m_Queue.front();
        m_Queue.pop_front();
        Put(m_Nodes[id].state);
        const std::string sensitive = m_Reduce ? Sensitive() : "", here = m_Reduce ? Identity(true) : "";
        const std::map<Key, std::string> had = m_Reduce ? Things() : std::map<Key, std::string>{};
        for (const Move& move : Moves()) {
            const std::string name = move.Text();
            Put(m_Nodes[id].state);
            if (const Memo* done = m_Reduce ? Still(m_Noop, name) : nullptr) {
                m_Nodes[id].cut = m_Nodes[id].cut || done->cut;
                continue;
            }
            if (Spent()) break;
            out.clear();
            m_CutHere = false;
            const std::vector<Key> reads = m_Reduce ? Recorded(move, out) : std::vector<Key>{};
            if (!m_Reduce) Do(move, out);
            if (m_Spent) break;   // in the middle of the move: as if it wasn't made
            const bool cut = m_CutHere;
            m_Nodes[id].cut = m_Nodes[id].cut || cut;
            bool changes = false;
            for (auto& o : out) {
                m_CutHere = o.cut;
                std::vector<Step> trail;
                if (!m_Reduce) trail.push_back({name + Said(o.said), {}, {}, ActionOf(move, o.said)});
                if (m_Reduce) {
                    if (o.key == here) continue;
                    changes = true;
                    Put(o.state);
                    if (Sensitive() == sensitive) continue;   // the state has it already: it is saturated
                    trail.push_back({name + Said(o.said), o.reads, Changed(had, Things()), ActionOf(move, o.said)});
                    m_Trail.clear();
                    Saturate();
                    if (!Unchanged()) m_Unsure = true;
                    if (m_Unsure) break;
                    trail.insert(trail.end(), m_Trail.begin(), m_Trail.end());
                    o = Finish(o.said);
                }
                const int to = Add(std::move(o), id, name, std::move(trail));
                m_Nodes[id].next.push_back(to);
                m_Nodes[to].cut = m_Nodes[to].cut || m_CutHere;
                if (m_Spent) break;
            }
            if (m_Unsure || m_Spent) break;
            if (m_Reduce && !changes) {
                Put(m_Nodes[id].state);
                m_Noop[name] = {reads, ValuesNow(reads), cut};
            }
        }
        auto& next = m_Nodes[id].next;
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
        m_Nodes[id].expanded = !m_Spent;
    }
    r.moves = m_Moves;
    r.spent = m_Spent;
    if ((r.capped || r.spent) && !m_S.ways) r.busyWith = BusyWith();
    for (const auto& [why, move] : m_CutAt) r.notFollowed.push_back(why + " (" + move + ")");
    r.cut = m_Cut;
    Analyse(r);
    m_Limit = 0;   // the ways found are played again, however many moves that takes
    m_Spent = false;
    if (m_S.ways && !m_Unsure) FindWays(r);
    Put(before);
    r.states = m_Nodes.size() - 1;
    r.reduced = m_Reduce;
    r.sensitive = m_Sensitive.size();
    r.whyEveryOrder = m_Reduce ? "" : m_WhyNot;

    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return r;
}

// What kept it busy, from the states it hadn't looked at yet: a step done again and
// again on the way to one of them, or else the quests they are at different points of,
// and a step that took more than half of the moves (a conversation with many answers).
std::string Explorer::BusyWith() {
    const Step* again = nullptr;
    int at = 0;   // the state it led to last
    size_t times = 0;
    for (int v = 1; v < static_cast<int>(m_Nodes.size()); ++v) {
        if (m_Nodes[v].expanded) continue;
        std::map<std::string, std::pair<size_t, const Step*>> done;   // how often, and the last of them
        std::map<std::string, int> last;
        for (int u = v; u > 0; u = m_Nodes[u].parent)
            for (auto step = m_Nodes[u].trail.rbegin(); step != m_Nodes[u].trail.rend(); ++step) {
                auto& [count, latest] = done[step->text];
                if (++count == 1) {
                    latest = &*step;
                    last[step->text] = u;
                }
                if (count <= times) continue;
                times = count;
                again = latest;
                at = last[step->text];
            }
    }
    if (times >= AGAIN) {
        std::set<Key> gives = again->writes;
        if (gives.empty())   // every order was tried: a state for each step
            for (const auto& [item, data] : m_Nodes[at].state.items) {
                const auto& before = m_Nodes[m_Nodes[at].parent].state.items;
                const auto it = before.find(item);
                if (data.quantity > (it == before.end() ? 0 : it->second.quantity)) gives.insert({"item", item});
            }
        std::string what;
        for (const auto& [topic, name] : gives) what += (what.empty() ? "the " : ", the ") + topic + " \"" + name + "\"";
        return (what.empty() ? "the same step" : what) + " again and again (" + std::to_string(times) + " times so far: " + again->text + ")";
    }

    std::string step;
    for (const auto& [name, moves] : m_PlayedIn)
        if (moves > m_Moves / 2) step = "one step (" + name + ": " + std::to_string(moves) + " of the moves)";
    if (!m_Story) return step;
    std::map<std::string, size_t> reached;   // a situation -> in how many of the states
    size_t states = 0;
    for (const Node& node : m_Nodes) {
        const auto story = node.state.modules.find(m_Story->SaveKey());
        if (node.expanded || story == node.state.modules.end()) continue;
        ++states;
        m_Story->Load(story->second);
        for (const auto& id : m_Story->ReachedInOrder()) ++reached[id];
    }
    std::vector<std::string> quests;
    for (const auto& quest : m_Story->Quests())
        if (std::any_of(m_Story->Situations().begin(), m_Story->Situations().end(), [&](const StorySituation& s) {
                const auto it = reached.find(s.id);
                return s.quest == quest.id && it != reached.end() && it->second < states;
            }))
            quests.push_back("\"" + quest.id + "\"");
    if (quests.empty()) return step;
    std::string list = quests[0];
    for (size_t i = 1; i < quests.size(); ++i) list += (i + 1 == quests.size() ? " and " : ", ") + quests[i];
    return (quests.size() == 1 ? "the quest " : "the quests ") + list + (step.empty() ? "" : ", and most of all with " + step);
}

// Everything that having these items could change, directly or through other
// things; none if that can't be told. It goes by whole places (an NPC, a
// trigger, a conversation, a situation): one that reads such a thing anywhere
// may do all it does differently. So it names too much rather than too little.
std::optional<std::set<Key>> Explorer::HangOn(const std::set<std::string>& items) const {
    const Order order = ReadOrder();
    // Effects or conditions that don't say what they are about; a way to another map, where anything can be.
    if (!order.Off().empty() || !order.Unnamed().empty() || order.Warps()) return std::nullopt;

    using Place = std::pair<std::string, std::string>;   // a StoryRef's kind and id
    const auto placeOf = [](const StoryRef& at) { return Place{at.kind, at.id}; };
    std::map<Place, std::set<Key>> reads, changes;
    std::map<Place, std::set<Place>> leadsTo;   // conversations started, triggers that wait for the talk
    std::set<Place> touched;
    for (const auto& [thing, entries] : m_S.index.Things())
        for (const auto& e : entries) (e.use == StoryIndex::Use::READS ? reads : changes)[placeOf(e.where)].insert(thing);
    for (const auto& start : m_S.index.Starts()) {
        leadsTo[placeOf(start.where)].insert({"dialogue", start.dialogue});
        leadsTo[{"dialogue", start.dialogue}].insert(placeOf(start.where));   // what follows the talk waits for its end
    }
    const auto topics = m_S.index.Topics();
    for (const auto& t : m_S.index.Triggers()) {
        const Place place = placeOf(t.where);
        if (t.on == "MapEntered" || t.on == "ZoneEntered" || t.on == "PropExamined") continue;   // the player only has to go there
        bool named = false;
        for (const auto& [field, value] : t.fields) {
            if (field == "npc" || field == "dialogue") leadsTo[{field, value}].insert(place);
            named = named || field == "npc" || field == "dialogue" || std::find(topics.begin(), topics.end(), field) != topics.end();
        }
        if (!named) touched.insert(place);   // waits for anything of its kind
    }

    std::set<Key> hang;
    for (const auto& item : items) hang.insert({"item", item});
    const std::string& shown = m_S.dialogues.Presentable().topic;
    for (bool grew = true; grew;) {
        grew = false;
        // "default" in a "present" takes anything shown.
        const bool shows = std::any_of(hang.begin(), hang.end(), [&](const Key& k) { return k.first == shown; });
        for (const auto& [place, things] : reads)
            if (std::any_of(things.begin(), things.end(), [&](const Key& k) { return hang.count(k) > 0; })) grew = touched.insert(place).second || grew;
        if (shows)
            for (const auto& start : m_S.index.Starts()) grew = touched.insert({"dialogue", start.dialogue}).second || grew;
        for (const Place& place : std::set<Place>(touched)) {
            if (const auto it = leadsTo.find(place); it != leadsTo.end())
                for (const Place& to : it->second) grew = touched.insert(to).second || grew;
            if (const auto it = changes.find(place); it != changes.end())
                for (const Key& thing : it->second) grew = hang.insert(thing).second || grew;
        }
    }
    return hang;
}

void Explorer::Analyse(StorySearch::Result& r) {
    const size_t n = m_Nodes.size(), w = m_Watched.size();
    // What each state has got: what holds there, and what it once had.
    std::vector<std::vector<char>> got(n, std::vector<char>(w, 0));
    for (size_t v = 1; v < n; ++v) {
        Put(m_Nodes[v].state);
        for (size_t i = 0; i < w; ++i)
            got[v][i] = m_Nodes[v].state.kept.count(m_Watched[i]) || (m_Probes[i] && m_Rules.Holds(*m_Probes[i], m_Game));
    }

    // Groups of states that lead to each other (Tarjan's strongly connected
    // components, without recursion: a long story is a deep graph).
    std::vector<int> index(n, -1), low(n, 0), comp(n, -1), stack;
    std::vector<char> onStack(n, 0);
    std::vector<std::pair<int, size_t>> calls;   // a state, and the next of its moves to follow
    int counter = 0, comps = 0;
    const auto visit = [&](int v) {
        index[v] = low[v] = counter++;
        stack.push_back(v);
        onStack[v] = 1;
        calls.emplace_back(v, 0);
    };
    for (int s = 0; s < static_cast<int>(n); ++s) {
        if (index[s] != -1) continue;
        visit(s);
        while (!calls.empty()) {
            const int v = calls.back().first;
            const std::vector<int>& next = m_Nodes[v].next;
            if (calls.back().second < next.size()) {
                const int u = next[calls.back().second++];
                if (index[u] == -1) visit(u);
                else if (onStack[u]) low[v] = std::min(low[v], index[u]);
                continue;
            }
            calls.pop_back();
            if (!calls.empty()) low[calls.back().first] = std::min(low[calls.back().first], low[v]);
            if (low[v] != index[v]) continue;
            for (int u = -1; u != v;) {
                u = stack.back();
                stack.pop_back();
                onStack[u] = 0;
                comp[u] = comps;
            }
            ++comps;
        }
    }

    // An end is a group nothing leads out of, all of it looked at.
    std::vector<char> open(comps, 0);
    std::vector<int> nearest(comps, -1);   // its state closest to the start
    for (size_t v = 0; v < n; ++v) {
        const int c = comp[v];
        if (!m_Nodes[v].expanded) open[c] = 1;
        for (const int u : m_Nodes[v].next)
            if (comp[u] != c) open[c] = 1;
        if (nearest[c] == -1 || m_Nodes[v].depth < m_Nodes[nearest[c]].depth) nearest[c] = static_cast<int>(v);
    }
    std::vector<int> ends;
    for (int c = 0; c < comps; ++c)
        if (!open[c]) ends.push_back(nearest[c]);
    std::sort(ends.begin(), ends.end(), [&](int a, int b) { return m_Nodes[a].depth < m_Nodes[b].depth || (m_Nodes[a].depth == m_Nodes[b].depth && a < b); });
    for (const int e : ends) {
        std::set<Key> had;
        for (size_t i = 0; i < w; ++i)
            if (got[e][i]) had.insert(m_Watched[i]);
        r.ends.push_back(std::move(had));
    }

    std::vector<std::vector<int>> back(n);
    for (size_t v = 0; v < n; ++v)
        for (const int u : m_Nodes[v].next) back[u].push_back(static_cast<int>(v));

    // Whether something the shops sell is what a rule asks for or takes: then more
    // may be possible for who buys it than the search, which buys nothing, saw.
    // A trigger that waits for ItemObtained of any item asks for all of it, and
    // a "present" with a "default" takes any item, if items are what is shown.
    const auto takesAny = [&](const StoryIndex::Start& start) {
        const DialogueTree* tree = start.live ? m_S.dialogues.Find(start.dialogue) : nullptr;
        return tree && std::any_of(tree->nodes.begin(), tree->nodes.end(), [](const auto& n) { return n.second.present.count("default") > 0; });
    };
    const auto waitsForAny = [](const StoryIndex::Trigger& t) {
        return t.on == "ItemObtained" && std::none_of(t.fields.begin(), t.fields.end(), [](const auto& f) { return f.first == "item"; });
    };
    if (std::any_of(m_S.index.Triggers().begin(), m_S.index.Triggers().end(), waitsForAny) ||
        (m_S.dialogues.Presentable().topic == "item" && std::any_of(m_S.index.Starts().begin(), m_S.index.Starts().end(), takesAny)))
        r.unbought = m_Screen.sold;
    const auto onlyWords = [](const StoryIndex::Entry& e) { return e.where.kind == "ending"; };   // a page's "if" opens nothing
    for (const auto& item : m_Screen.sold)
        for (const auto& e : m_S.index.Of("item", item))
            if (e.live && e.use != StoryIndex::Use::SETS && !onlyWords(e)) r.unbought.insert(item);

    // The other way round: the player can sell any thing somebody pays for, in any
    // shop, and then be without it. A trigger on ItemObtained doesn't need them to have it still.
    if (m_Screen.anyShop) {
        const bool any = m_S.dialogues.Presentable().topic == "item" &&
                         std::any_of(m_S.index.Starts().begin(), m_S.index.Starts().end(), takesAny);
        for (const auto& item : m_S.index.Names("item")) {
            if (ItemDatabase::GetProperties(item).sellPrice <= 0) continue;
            const auto uses = m_S.index.Of("item", item);
            const bool given = std::any_of(uses.begin(), uses.end(), [](const auto& e) { return e.live && e.use == StoryIndex::Use::SETS; });
            const bool asked = any || std::any_of(uses.begin(), uses.end(), [&](const auto& e) {
                return e.live && e.use != StoryIndex::Use::SETS && !onlyWords(e) && !(e.where.kind == "trigger" && e.where.pointer == "/item");
            });
            if (given && asked) r.unsold.insert(item);
        }
    }

    const std::optional<std::set<Key>> hang = r.unbought.empty() ? std::set<Key>{} : HangOn(r.unbought);

    for (size_t i = 0; i < w; ++i) {
        // Got somewhere, but not at some end: the nearest such end shows how.
        if (std::none_of(got.begin(), got.end(), [&](const std::vector<char>& g) { return g[i] != 0; })) continue;
        const auto missed = std::find_if(ends.begin(), ends.end(), [&](int e) { return !got[e][i]; });
        if (missed == ends.end()) continue;
        // The states from which it can still be got: those with it, those that
        // lead to one, and those not looked at (they might); if `cut`, also those
        // from which a way wasn't followed to its end.
        const auto getsIt = [&](bool cut) {
            std::vector<char> can(n, 0);
            std::deque<int> todo;
            for (size_t v = 0; v < n; ++v)
                if (got[v][i] || !m_Nodes[v].expanded || (cut && m_Nodes[v].cut)) {
                    can[v] = 1;
                    todo.push_back(static_cast<int>(v));
                }
            while (!todo.empty()) {
                const int v = todo.front();
                todo.pop_front();
                for (const int u : back[v])
                    if (!can[u]) {
                        can[u] = 1;
                        todo.push_back(u);
                    }
            }
            return can;
        };
        // The way to the nearest state from which it can't be got (the first
        // found of the fewest moves): every state before it on the way still can.
        // Best one that no way cut short could undo; if there is none, it isn't sure.
        int closed = -1;
        bool sure = false;
        for (const bool cut : {true, false}) {
            const std::vector<char> can = getsIt(cut);
            for (size_t v = 1; v < n; ++v)
                if (!can[v] && (closed == -1 || m_Nodes[v].depth < m_Nodes[closed].depth)) closed = static_cast<int>(v);
            sure = cut && closed != -1;
            if (closed != -1) break;
        }
        if (closed == -1) closed = *missed;   // the root: a story that never starts
        std::vector<int> path;
        for (int v = closed; v > 0; v = m_Nodes[v].parent) path.push_back(v);
        std::reverse(path.begin(), path.end());
        StorySearch::Lockout lockout;
        lockout.thing = m_Watched[i];
        lockout.moves = Recipe(path, path.empty() ? 0 : path.size() - 1);
        lockout.closedBy = lockout.moves.empty() ? 0 : lockout.moves.size() - 1;
        if (!sure) lockout.unsure = "not every way from there was followed";
        if (!hang || hang->count(m_Watched[i]) || (m_Watched[i].first == "item" && m_Screen.sold.count(m_Watched[i].second)))
            lockout.unsure += (lockout.unsure.empty() ? "" : ", and ") + std::string("what shops sell wasn't bought");
        r.lockouts.push_back(std::move(lockout));
    }
}

}  // namespace

// The steps that close it, from a new game: the moves along the path, and of
// the steps taken at once on the way only those that a later one needed (one
// that changed something it read). A step taken at once never closes
// anything, so the path's last move is the one that does.
std::vector<std::string> Explorer::Recipe(const std::vector<int>& path, size_t closedBy) const {
    struct At {
        Step step;
        bool move;
    };
    std::vector<At> steps;
    for (size_t k = 0; k <= closedBy && k < path.size(); ++k) {
        const Node& node = m_Nodes[path[k]];
        if (node.trail.empty()) {   // every order was tried: each move is one
            steps.push_back({{node.how, {}, {}, std::nullopt}, true});
            continue;
        }
        for (size_t j = 0; j < node.trail.size() && (k < closedBy || j == 0); ++j) steps.push_back({node.trail[j], j == 0});
    }
    std::set<Key> needed;
    std::vector<char> keep(steps.size(), 0);
    const auto isNeeded = [&](const Key& k) { return needed.count(k) || needed.count({k.first, "*"}); };
    for (size_t i = steps.size(); i-- > 0;) {
        const Step& s = steps[i].step;
        if (!steps[i].move && std::none_of(s.writes.begin(), s.writes.end(), isNeeded)) continue;
        keep[i] = 1;
        needed.insert(s.reads.begin(), s.reads.end());
    }
    std::vector<std::string> out;
    for (size_t i = 0; i < steps.size(); ++i)
        if (keep[i]) out.push_back(steps[i].step.text);
    return out;
}

// ---- A way to each situation ----

// The first state (states are made in order of depth) in which each situation
// is reached; the steps there, less those it doesn't need; played again to be sure.
void Explorer::FindWays(StorySearch::Result& r) {
    if (!m_Story) return;
    std::map<std::string, int> first;
    for (size_t v = 1; v < m_Nodes.size(); ++v) {
        Put(m_Nodes[v].state);
        for (const auto& s : m_Story->Situations())
            if (!first.count(s.id) && m_Story->Reached(s.id)) first[s.id] = static_cast<int>(v);
    }
    for (const auto& s : m_Story->Situations()) {
        const auto at = first.find(s.id);
        if (at == first.end()) {
            r.noWay[s.id] = r.capped || r.spent ? "the search stopped before any way of playing reached it"
                            : r.cut             ? "no way of playing that was followed to its end reaches it"
                                                : "no way of playing reaches it (the search opens a screen but doesn't play it" +
                                                      std::string(m_Screen.sold.empty() ? ")" : ", and buys nothing in shops)");
            continue;
        }
        std::vector<int> path;
        for (int v = at->second; v > 0; v = m_Nodes[static_cast<size_t>(v)].parent) path.push_back(v);
        std::vector<const Step*> steps;
        for (auto v = path.rbegin(); v != path.rend(); ++v)
            for (const Step& step : m_Nodes[static_cast<size_t>(*v)].trail)
                if (step.action) steps.push_back(&step);

        // Backwards from the situation: a step is needed if it changed something a needed one read.
        std::set<Key> need = Goal(s.id);
        const auto needed = [&](const std::set<Key>& writes) {
            return std::any_of(writes.begin(), writes.end(),
                               [&](const Key& w) { return need.count(w) || need.count({w.first, "*"}); });
        };
        std::vector<StorySearch::Action> kept;
        for (size_t i = steps.size(); i-- > 0;) {
            if (!needed(steps[i]->writes)) continue;
            kept.push_back(*steps[i]->action);
            need.insert(steps[i]->reads.begin(), steps[i]->reads.end());
        }
        std::reverse(kept.begin(), kept.end());

        StorySearch::Way way;
        std::string why;
        if (!Replay(kept, s.id, way, why)) {   // something left out was needed after all: the whole way
            kept.clear();
            for (const Step* step : steps) kept.push_back(*step->action);
            if (!Replay(kept, s.id, way, why)) {
                r.noWay[s.id] = "the way the search found can't be played again: " + why;
                continue;
            }
        }
        // What was read is no proof of need (a line chosen by a flag it didn't
        // need): each step is left out if the situation is still reached without it.
        for (size_t i = 0; i < kept.size();) {
            std::vector<StorySearch::Action> fewer = kept;
            fewer.erase(fewer.begin() + static_cast<std::ptrdiff_t>(i));
            StorySearch::Way shorter;
            std::string ignored;
            if (Replay(fewer, s.id, shorter, ignored)) {
                kept = std::move(fewer);
                way = std::move(shorter);
            } else {
                ++i;
            }
        }
        way.steps = steps.size();
        r.ways[s.id] = std::move(way);
    }
}

// What reaching a situation reads: its "when" and those of the situations it comes after.
std::set<Key> Explorer::Goal(const std::string& situation) const {
    std::set<Key> need;
    std::set<std::string> seen;
    std::function<void(const std::string&)> add = [&](const std::string& id) {
        const StorySituation* s = seen.insert(id).second ? m_Story->Find(id) : nullptr;
        if (!s) return;
        need.insert({"situation", id});
        LeavesOf(s->when, need);
        for (const auto& before : s->after) add(before);
    };
    add(situation);
    return need;
}

void Explorer::LeavesOf(const Conditions& cs, std::set<Key>& out) const {
    for (const auto& c : cs) {
        if (c.kind == "all" || c.kind == "any" || c.kind == "not") {
            LeavesOf(c.nested, out);
            continue;
        }
        const KindInfo* info = m_Rules.Info(c.kind);
        if (!info || info->topic.empty()) continue;
        for (const auto& name : info->spec.NamesIn(c.arg, info->topic)) out.insert({info->topic, name});
    }
}

Move Explorer::MoveOf(const StorySearch::Action& a) const {
    using K = StorySearch::Action::Kind;
    const Npc* npc = m_NpcAt.count(a.npc) ? &m_Npcs[m_NpcAt.at(a.npc)] : nullptr;
    switch (a.kind) {
    case K::TALK: return {Move::Kind::TALK, npc, a.map};
    case K::SEEN: return {Move::Kind::SEEN, npc, a.map};
    case K::PICK: return {Move::Kind::PICK, nullptr, a.map, "", a.item, a.x, a.y, a.id};
    case K::ZONE: return {Move::Kind::ZONE, nullptr, a.map, a.zone};
    case K::EXAMINE: return {Move::Kind::EXAMINE, nullptr, a.map, "", "", a.x, a.y, a.id};
    case K::WARP: break;
    }
    return {Move::Kind::ENTER, nullptr, a.map};
}

// A warp to `map`: MapEntered, and what it starts. In a dialogue that opens,
// the options in `want` are picked, or else the first each time (as a play
// script's settle does); they are added to `said`.
bool Explorer::Arrive(const std::string& map, const std::vector<std::string>* want, std::vector<std::string>& said,
                      std::string& why) {
    std::vector<Outcome> out;
    Do({Move::Kind::ENTER, nullptr, map}, out);
    const auto it = want ? std::find_if(out.begin(), out.end(), [&](const Outcome& o) { return o.said == *want; }) : out.begin();
    if (it == out.end()) {
        why = "going to " + map + (want ? Said(*want) + " goes another way then" : " leads nowhere");
        return false;
    }
    Put(it->state);
    said.insert(said.end(), it->said.begin(), it->said.end());
    return true;
}

// Plays `plan` from a new game, going to each map before anything is done on
// it, as a script must; `way` gets what was done and the state at the end.
bool Explorer::Replay(const std::vector<StorySearch::Action>& plan, const std::string& goal, StorySearch::Way& way,
                      std::string& why) {
    using K = StorySearch::Action::Kind;
    way = {};
    Put(m_Start);
    std::vector<Outcome> out;
    Settle({}, 0, out);
    if (out.empty()) {
        why = "a new game doesn't start";
        return false;
    }
    Put(out.front().state);
    for (const auto& a : plan) {
        StorySearch::Action done = a;
        done.said.clear();
        const bool goes = a.kind == K::WARP || a.kind == K::SEEN || a.kind == K::ZONE;
        if (!m_Reached.count(a.map)) {   // no door leads there yet: only what the step before it did would
            why = a.map + " can't be reached by then";
            return false;
        }
        if (!goes && a.map != m_Here) {
            StorySearch::Action go;
            go.kind = K::WARP;
            go.map = a.map;
            go.text = "go to " + a.map;
            if (!Arrive(a.map, nullptr, go.said, why)) return false;
            way.actions.push_back(std::move(go));
        }
        if (a.kind == K::WARP) {
            if (!Arrive(a.map, &a.said, done.said, why)) return false;
            way.actions.push_back(std::move(done));
            continue;
        }
        if (goes && !Arrive(a.map, nullptr, done.said, why)) return false;
        const Move move = MoveOf(a);
        if ((move.kind == Move::Kind::TALK || move.kind == Move::Kind::SEEN) && !move.npc) {
            why = "there is no NPC " + std::to_string(a.npc);
            return false;
        }
        if (!Available(move)) {
            why = "one can't " + a.text + " then";
            return false;
        }
        out.clear();
        Do(move, out);
        const auto it = std::find_if(out.begin(), out.end(), [&](const Outcome& o) { return o.said == a.said; });
        if (it == out.end()) {
            why = a.text + Said(a.said) + " goes another way then";
            return false;
        }
        Put(it->state);
        done.said.insert(done.said.end(), a.said.begin(), a.said.end());
        way.actions.push_back(std::move(done));
    }
    if (!m_Story->Reached(goal)) {
        why = "it isn't reached at the end";
        return false;
    }
    for (const auto& [flag, on] : m_Game.Flags())
        if (on) way.flags[flag] = true;
    for (const auto& [item, data] : m_Game.Player().GetInventory())
        if (data.quantity > 0) way.items[item] = data.quantity;
    way.money = m_Game.Money();
    way.modules = m_Game.SaveModules();
    way.modules[m_Triggers.SaveKey()] = m_Triggers.Save();
    return true;
}

StorySearch::Result StorySearch::Run(const Setup& setup) {
    std::string why = "asked to";
    size_t played = 0;
    if (setup.reduce) {
        Explorer first(setup, true);
        StorySearch::Result r = first.Run();
        if (!first.Unsure()) return r;
        why = first.WhyNot();   // a condition that names no thing changed while it played
        played = r.moves;
    }
    return Explorer(setup, false, why, played).Run();
}

std::string StorySearch::Describe(const Lockout& lockout, const StoryIndex& index, const std::string& root) {
    std::string where;
    for (const auto& e : index.Of(lockout.thing.first, lockout.thing.second)) {
        if (e.use != StoryIndex::Use::SETS || !e.live) continue;
        const auto place = e.where.Resolve(root);
        where = (place ? std::filesystem::u8path(place->file).filename().u8string() : e.where.Text()) + ": " + e.label + ": ";
        break;
    }
    std::string moves;
    for (size_t i = 0; i <= lockout.closedBy && i < lockout.moves.size(); ++i) {
        if (i == 0 && lockout.moves[i] == "start a new game") continue;   // said by "a player who"
        moves += (moves.empty() ? "" : "; then ") + lockout.moves[i];
    }
    if (moves.empty()) moves = "start a new game";
    const std::string thing = where + "the " + lockout.thing.first + " \"" + lockout.thing.second + "\" ";
    if (!lockout.unsure.empty())
        return thing + "may be missed for good: a player who does this may never get it any more: " + moves + "; " + lockout.unsure;
    return thing + "can be missed for good: a player who does this can never get it any more: " + moves;
}
