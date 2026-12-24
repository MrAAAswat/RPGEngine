#include "StoryGraph.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace {

void AddEdge(StoryGraph& g, std::set<std::pair<std::string, std::string>>& seen, const std::string& from,
             const std::string& to) {
    if (from == to || !seen.insert({from, to}).second) return;
    g.edges.push_back({from, to});
}

}  // namespace

StoryGraph StoryGraph::FromStory(const Story& story, const StoryIndex& index) {
    if (story.Situations().empty()) return Derive(index);
    StoryGraph g;
    // Main quests first, then the others; both in file order. Situations
    // without a quest get a lane of their own, last.
    for (const bool main : {true, false})
        for (const auto& q : story.Quests())
            if (q.main == main) g.lanes.push_back({q.id, q.title.empty() ? q.id : q.title, q.main});
    bool unfiled = false;
    for (const auto& s : story.Situations()) {
        Node n;
        n.id = Id("situation", s.id);
        n.topic = "situation";
        n.name = s.id;
        n.title = s.title.empty() ? s.id : s.title;
        n.lane = s.quest;
        n.ends = s.ends;
        unfiled = unfiled || s.quest.empty();
        g.nodes.push_back(std::move(n));
    }
    if (unfiled) g.lanes.push_back({"", "No quest", false});
    g.lanes.erase(std::remove_if(g.lanes.begin(), g.lanes.end(),
                                 [&](const Lane& l) {
                                     return std::none_of(g.nodes.begin(), g.nodes.end(),
                                                         [&](const Node& n) { return n.lane == l.id; });
                                 }),
                  g.lanes.end());
    std::set<std::pair<std::string, std::string>> seen;
    for (const auto& s : story.Situations())
        for (const auto& before : s.after) AddEdge(g, seen, Id("situation", before), Id("situation", s.id));
    return g;
}

StoryGraph StoryGraph::Derive(const StoryIndex& index) {
    StoryGraph g;
    g.derived = true;
    // What each place reads and sets: a place is an entry of a file (an NPC, a
    // trigger, a dialogue tree) or a map.
    std::map<std::string, std::set<std::string>> reads, sets;
    std::map<std::string, bool> live;                  // node id -> some live use
    std::map<std::string, std::pair<int, int>> count;   // node id -> places that set it, that read it
    for (const auto& [key, entries] : index.Things()) {
        if (key.first == "situation") continue;
        const std::string node = Id(key.first, key.second);
        for (const auto& e : entries) {
            live[node] = live[node] || e.live;
            const std::string place = e.where.kind + ":" + e.where.id;
            if (e.use == StoryIndex::Use::READS) {
                reads[place].insert(node);
                ++count[node].second;
            }
            if (e.use == StoryIndex::Use::SETS) {
                sets[place].insert(node);
                ++count[node].first;
            }
        }
    }
    for (const auto& start : index.Starts()) {
        const std::string node = Id("dialogue", start.dialogue);
        live[node] = true;
        sets[start.where.kind + ":" + start.where.id].insert(node);
        ++count[node].first;
    }

    // Lanes: the topics in the rules' order, then conversations, then any other.
    std::vector<std::string> topics = index.Topics();
    if (std::find(topics.begin(), topics.end(), "dialogue") == topics.end()) topics.push_back("dialogue");
    for (const auto& [node, isLive] : live) {
        const std::string topic = node.substr(0, node.find(':'));
        if (std::find(topics.begin(), topics.end(), topic) == topics.end()) topics.push_back(topic);
    }
    for (const auto& topic : topics) {
        bool any = false;
        for (const auto& [node, isLive] : live) {   // ordered by id, so by name within a topic
            if (node.compare(0, topic.size() + 1, topic + ":") != 0) continue;
            Node n;
            n.id = node;
            n.topic = topic;
            n.name = node.substr(topic.size() + 1);
            n.title = n.name;
            n.lane = topic;
            n.live = isLive;
            n.sets = count[node].first;
            n.reads = count[node].second;
            g.nodes.push_back(std::move(n));
            any = true;
        }
        if (any) g.lanes.push_back({topic, topic, false});
    }

    std::set<std::pair<std::string, std::string>> seen;
    for (const auto& [place, made] : sets) {
        const auto read = reads.find(place);
        for (const auto& b : made) {
            if (live.count(place)) AddEdge(g, seen, place, b);   // a conversation leads to what it sets
            if (read != reads.end())
                for (const auto& a : read->second) AddEdge(g, seen, a, b);
        }
    }
    return g;
}

const StoryGraph::Node* StoryGraph::Find(const std::string& id) const {
    for (const auto& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

std::vector<std::string> StoryGraph::Before(const std::string& id) const {
    std::vector<std::string> out;
    for (const auto& e : edges)
        if (e.to == id) out.push_back(e.from);
    return out;
}

std::vector<std::string> StoryGraph::After(const std::string& id) const {
    std::vector<std::string> out;
    for (const auto& e : edges)
        if (e.from == id) out.push_back(e.to);
    return out;
}
