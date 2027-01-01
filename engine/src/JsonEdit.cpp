#include "JsonEdit.hpp"

#include <algorithm>
#include <map>

using nlohmann::json;
using nlohmann::ordered_json;

namespace JsonEdit {

Change Change::Set(std::string list, json key, std::string field, ordered_json value) {
    Change c;
    c.kind = Kind::SET;
    c.list = std::move(list);
    c.key = std::move(key);
    c.field = std::move(field);
    c.value = std::move(value);
    return c;
}

Change Change::Insert(std::string list, ordered_json entry, json after) {
    Change c;
    c.kind = Kind::INSERT;
    c.list = std::move(list);
    c.key = entry.is_object() && entry.contains("id") ? json::parse(entry["id"].dump()) : json();
    c.value = std::move(entry);
    c.after = std::move(after);
    return c;
}

Change Change::Remove(std::string list, json key, std::string field) {
    Change c;
    c.kind = Kind::REMOVE;
    c.list = std::move(list);
    c.key = std::move(key);
    c.field = std::move(field);
    return c;
}

namespace {

// Where things are in a file that is valid JSON.
struct Field {
    std::string key;
    size_t keyFrom = 0, valueFrom = 0, valueTo = 0;
};
struct Entry {
    size_t from = 0, to = 0;   // [from, to): '{' to after '}'
    bool object = false;
    std::vector<Field> fields;
};
struct ListSpan {
    bool found = false;
    size_t open = 0, close = 0;   // '[' and ']'
    std::vector<Entry> entries;
};

class Scanner {
public:
    explicit Scanner(const std::string& text) : t(text) {}

    size_t Ws(size_t i) const {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r' || t[i] == '\n')) ++i;
        return i;
    }
    size_t String(size_t i) const {   // i at '"'; returns after the closing '"'
        for (++i; i < t.size() && t[i] != '"'; ++i)
            if (t[i] == '\\') ++i;
        return i + 1;
    }
    size_t Value(size_t i) const {   // returns after the value
        if (t[i] == '"') return String(i);
        if (t[i] == '{' || t[i] == '[') {
            int depth = 0;
            for (; i < t.size(); ++i) {
                if (t[i] == '"') {
                    i = String(i) - 1;
                    continue;
                }
                if (t[i] == '{' || t[i] == '[') ++depth;
                if (t[i] == '}' || t[i] == ']')
                    if (--depth == 0) return i + 1;
            }
            return i;
        }
        while (i < t.size() && t[i] != ',' && t[i] != '}' && t[i] != ']' && t[i] != ' ' && t[i] != '\t' && t[i] != '\r' &&
               t[i] != '\n')
            ++i;
        return i;
    }
    std::string Key(size_t from, size_t to) const { return json::parse(t.substr(from, to - from)).get<std::string>(); }

    // The fields of the object whose '{' is at i.
    std::vector<Field> Fields(size_t i, size_t& end) const {
        std::vector<Field> fields;
        i = Ws(i + 1);
        while (i < t.size() && t[i] != '}') {
            Field f;
            f.keyFrom = i;
            const size_t keyTo = String(i);
            f.key = Key(i, keyTo);
            i = Ws(Ws(keyTo) + 1);   // past ':'
            f.valueFrom = i;
            f.valueTo = Value(i);
            fields.push_back(f);
            i = Ws(f.valueTo);
            if (i < t.size() && t[i] == ',') i = Ws(i + 1);
        }
        end = i + 1;
        return fields;
    }

    ListSpan List(const std::string& name) const {
        ListSpan list;
        size_t i = Ws(0), end = 0;
        if (i >= t.size() || t[i] != '{') return list;
        for (const Field& f : Fields(i, end)) {
            if (f.key != name || t[f.valueFrom] != '[') continue;
            list.found = true;
            list.open = f.valueFrom;
            list.close = f.valueTo - 1;
            size_t j = Ws(f.valueFrom + 1);
            while (j < list.close) {
                Entry e;
                e.from = j;
                e.object = t[j] == '{';
                if (e.object) e.fields = Fields(j, e.to);
                else e.to = Value(j);
                list.entries.push_back(e);
                j = Ws(e.to);
                if (j < t.size() && t[j] == ',') j = Ws(j + 1);
            }
        }
        return list;
    }

private:
    const std::string& t;
};

std::string Spaces(const std::string& text, size_t at) {   // the indentation of the line `at` is on
    size_t start = text.rfind('\n', at);
    start = start == std::string::npos ? 0 : start + 1;
    size_t end = start;
    while (end < text.size() && (text[end] == ' ' || text[end] == '\t')) ++end;
    return text.substr(start, end - start);
}

bool OneLine(const std::string& text, size_t from, size_t to) { return text.find('\n', from) >= to; }

// On one line: {"a": 1, "b": [1, 2]}; the outer braces of an entry get spaces
// inside, and with `spaced` every object's do: [{ "flag": "x" }].
std::string Compact(const ordered_json& v, bool outer = false, bool spaced = false) {
    if (v.is_object()) {
        if (v.empty()) return "{}";
        const bool pad = outer || spaced;
        std::string s = pad ? "{ " : "{";
        bool first = true;
        for (const auto& [k, x] : v.items()) {
            s += (first ? "" : ", ") + json(k).dump() + ": " + Compact(x, false, spaced);
            first = false;
        }
        return s + (pad ? " }" : "}");
    }
    if (v.is_array()) {
        if (v.empty()) return "[]";
        std::string s = "[";
        for (size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + Compact(v[i], false, spaced);
        return s + "]";
    }
    return v.dump();
}

// Over several lines, as json::dump(step) does, each line after the first starting with `indent`.
std::string Multi(const ordered_json& v, const std::string& indent, int step, const std::string& newline) {
    const std::string dumped = v.dump(step);
    std::string out;
    for (char c : dumped) {
        if (c == '\n') out += newline + indent;
        else out += c;
    }
    return out;
}

struct Style {
    std::string newline = "\n";
    int step = 2;
};

Style StyleOf(const std::string& text) {
    Style s;
    if (text.find("\r\n") != std::string::npos) s.newline = "\r\n";
    // The first indented line's indentation is one step.
    const size_t line = text.find('\n');
    if (line != std::string::npos) {
        size_t n = 0;
        while (line + 1 + n < text.size() && text[line + 1 + n] == ' ') ++n;
        if (n > 0 && n <= 8) s.step = static_cast<int>(n);
    }
    return s;
}

const Entry* FindEntry(const ListSpan& list, const json& parsedList, const json& key, size_t* index = nullptr) {
    for (size_t i = 0; i < list.entries.size() && i < parsedList.size(); ++i)
        if (parsedList[i].is_object() && parsedList[i].contains("id") && parsedList[i]["id"] == key) {
            if (index) *index = i;
            return &list.entries[i];
        }
    return nullptr;
}

const Field* FindField(const Entry& e, const std::string& key) {
    for (const auto& f : e.fields)
        if (f.key == key) return &f;
    return nullptr;
}

// A field's value as written in place of `old` [from, to): on one line if the
// old one was (with spaces inside its objects' braces if it had them).
std::string ValueText(const std::string& text, const ordered_json& value, size_t from, size_t to, const Style& style) {
    if (!value.is_structured() || OneLine(text, from, to))
        return Compact(value, false, text.substr(from, to - from).find("{ ") != std::string::npos);
    return Multi(value, Spaces(text, from), style.step, style.newline);
}

// How a list's entries write a field's value that holds something ([...] or
// {...}): on one line or over several, with spaces inside braces or not. The
// first entry that has the field says.
struct ValueStyle {
    bool oneLine = false, spaced = false;
};
using ValueStyles = std::map<std::string, ValueStyle>;

ValueStyles StylesOf(const std::string& text, const ListSpan& list) {
    ValueStyles out;
    for (const auto& e : list.entries)
        for (const auto& f : e.fields) {
            if (out.count(f.key) || f.valueFrom >= f.valueTo) continue;
            const char first = text[f.valueFrom];
            if (first != '[' && first != '{') continue;
            const std::string value = text.substr(f.valueFrom, f.valueTo - f.valueFrom);
            if (value.find_first_not_of(" \t\r\n", 1) == value.size() - 1) continue;   // [] or {}: says nothing
            out[f.key] = {OneLine(text, f.valueFrom, f.valueTo), value.find("{ ") != std::string::npos};
        }
    return out;
}

// A field's new value in a multi-line entry whose fields start at `indent`.
std::string NewValueText(const std::string& key, const ordered_json& value, const std::string& indent, const Style& style,
                         const ValueStyles* styles) {
    if (!value.is_structured() || value.empty()) return Compact(value);
    const auto it = styles ? styles->find(key) : ValueStyles::const_iterator();
    if (styles && it != styles->end() && it->second.oneLine) return Compact(value, false, it->second.spaced);
    return Multi(value, indent, style.step, style.newline);
}

// A new entry over several lines, its first line at `indent`; each field as the list writes it.
std::string EntryText(const ordered_json& entry, const std::string& indent, const Style& style, const ValueStyles& styles) {
    if (entry.empty()) return "{}";
    const std::string inner = indent + std::string(static_cast<size_t>(style.step), ' ');
    std::string s = "{";
    bool first = true;
    for (const auto& [k, v] : entry.items()) {
        s += (first ? "" : ",") + style.newline + inner + json(k).dump() + ": " + NewValueText(k, v, inner, style, &styles);
        first = false;
    }
    return s + style.newline + indent + "}";
}

// One change, made to the text; false with `error` if it can't be.
bool ApplyOne(std::string& text, const Change& c, json& expected, std::string& error);

bool SetField(std::string& text, const Entry& e, const std::string& key, const ordered_json& value, const Style& style,
              const ValueStyles* styles = nullptr) {
    if (const Field* f = FindField(e, key)) {
        if (json::parse(text.substr(f->valueFrom, f->valueTo - f->valueFrom)) == json::parse(value.dump())) return true;
        text = text.substr(0, f->valueFrom) + ValueText(text, value, f->valueFrom, f->valueTo, style) + text.substr(f->valueTo);
        return true;
    }
    const std::string name = json(key).dump() + ": ";
    if (e.fields.empty()) {
        text = text.substr(0, e.from) + "{ " + name + Compact(value) + " }" + text.substr(e.to);
        return true;
    }
    const Field& last = e.fields.back();
    std::string added;
    if (OneLine(text, e.from, e.to)) {
        added = ", " + name + Compact(value);
    } else {
        const std::string indent = Spaces(text, e.fields.front().keyFrom);
        added = "," + style.newline + indent + name + NewValueText(key, value, indent, style, styles);
    }
    text.insert(last.valueTo, added);
    return true;
}

// Takes [from, to) out of a comma-separated run, with the separator before or after it; the
// only one from just after `open`.
void Cut(std::string& text, size_t from, size_t to, size_t prevEnd, size_t nextFrom, bool hasPrev, bool hasNext, size_t open) {
    if (hasPrev) text.erase(prevEnd, to - prevEnd);
    else if (hasNext) text.erase(from, nextFrom - from);
    else text.erase(open + 1, to - open - 1);
}

bool ApplyOne(std::string& text, const Change& c, json& expected, std::string& error) {
    const Scanner scan(text);
    const ListSpan list = scan.List(c.list);
    json& parsedList = expected[c.list];
    if (!list.found || !parsedList.is_array()) {
        error = "\"" + c.list + "\" isn't a list in this file";
        return false;
    }
    if (list.entries.size() != parsedList.size() ||
        std::any_of(list.entries.begin(), list.entries.end(), [](const Entry& e) { return !e.object; })) {
        error = "the list \"" + c.list + "\" has something in it that isn't an entry";
        return false;
    }
    const Style style = StyleOf(text);
    const json parsedNow = json::parse(text);
    const json& now = parsedNow[c.list];
    size_t index = 0;
    const Entry* e = FindEntry(list, now, c.key, &index);
    const std::string which = "\"" + c.list + "\" has no entry with id " + c.key.dump();

    if (c.kind == Change::Kind::INSERT) {
        if (!c.value.is_object() || c.key.is_null()) {
            error = "a new entry must be an object with an id";
            return false;
        }
        if (e) {
            error = "\"" + c.list + "\" already has an entry with id " + c.key.dump();
            return false;
        }
        size_t anchorIndex = list.entries.size();
        const Entry* anchor = list.entries.empty() ? nullptr : &list.entries.back();
        if (!c.after.is_null()) {
            anchor = FindEntry(list, now, c.after, &anchorIndex);
            if (!anchor) {
                error = "\"" + c.list + "\" has no entry with id " + c.after.dump() + " to put it after";
                return false;
            }
            ++anchorIndex;
        }
        const ValueStyles styles = StylesOf(text, list);
        if (anchor) {
            const bool oneLine = OneLine(text, anchor->from, anchor->to);
            const std::string indent = Spaces(text, anchor->from);
            text.insert(anchor->to, "," + style.newline + indent +
                                        (oneLine ? Compact(c.value, true) : EntryText(c.value, indent, style, styles)));
        } else {
            const std::string outer = Spaces(text, list.open), indent = outer + std::string(static_cast<size_t>(style.step), ' ');
            text = text.substr(0, list.open + 1) + style.newline + indent + EntryText(c.value, indent, style, styles) +
                   style.newline + outer + text.substr(list.close);
        }
        parsedList.insert(parsedList.begin() + static_cast<std::ptrdiff_t>(anchorIndex), json::parse(c.value.dump()));
        return true;
    }

    if (!e) {
        error = which;
        return false;
    }
    json& entry = parsedList[index];
    if (c.kind == Change::Kind::REMOVE) {
        if (c.field.empty()) {
            const bool hasPrev = index > 0, hasNext = index + 1 < list.entries.size();
            if (!hasPrev && !hasNext) text.erase(list.open + 1, list.close - list.open - 1);   // [], as before it came
            else Cut(text, e->from, e->to, hasPrev ? list.entries[index - 1].to : 0, hasNext ? list.entries[index + 1].from : 0, hasPrev,
                     hasNext, list.open);
            parsedList.erase(parsedList.begin() + static_cast<std::ptrdiff_t>(index));
            return true;
        }
        const auto it = std::find_if(e->fields.begin(), e->fields.end(), [&](const Field& f) { return f.key == c.field; });
        if (it == e->fields.end()) return true;   // nothing to take away
        if (c.field == "id") {
            error = "an entry keeps its id";
            return false;
        }
        const size_t i = static_cast<size_t>(it - e->fields.begin());
        const bool hasPrev = i > 0, hasNext = i + 1 < e->fields.size();
        Cut(text, it->keyFrom, it->valueTo, hasPrev ? e->fields[i - 1].valueTo : 0, hasNext ? e->fields[i + 1].keyFrom : 0, hasPrev,
            hasNext, it->keyFrom - 1);   // (an only field: just itself)
        entry.erase(c.field);
        return true;
    }

    // SET
    if (c.field.empty()) {
        // Field by field, so the fields that stay keep their text.
        if (!c.value.is_object() || !c.value.contains("id") || json::parse(c.value["id"].dump()) != c.key) {
            error = "an entry is set with its own id";
            return false;
        }
        std::vector<Change> steps;
        for (const auto& f : e->fields)
            if (!c.value.contains(f.key)) steps.push_back(Change::Remove(c.list, c.key, f.key));
        for (const auto& [k, v] : c.value.items())
            if (k != "id") steps.push_back(Change::Set(c.list, c.key, k, v));
        for (const auto& step : steps)
            if (!ApplyOne(text, step, expected, error)) return false;
        return true;
    }
    if (c.field == "id") {
        error = "an entry keeps its id";
        return false;
    }
    const ValueStyles styles = StylesOf(text, list);
    SetField(text, *e, c.field, c.value, style, &styles);
    entry[c.field] = json::parse(c.value.dump());
    return true;
}

}  // namespace

bool Apply(const std::string& text, const std::vector<Change>& changes, std::string& out, std::string& error) {
    json expected = json::parse(text, nullptr, false);
    if (!expected.is_object()) {
        error = "the file isn't a JSON object";
        return false;
    }
    std::string now = text;
    for (const auto& c : changes)
        if (!ApplyOne(now, c, expected, error)) return false;
    if (json::parse(now, nullptr, false) != expected) {
        error = "the file couldn't be changed safely; nothing was written";
        return false;
    }
    out = std::move(now);
    return true;
}

namespace {

Location LocationOf(const std::string& text, size_t at) {
    Location loc;
    loc.line = 1 + static_cast<int>(std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at), '\n'));
    const size_t start = text.rfind('\n', at);
    loc.col = 1 + static_cast<int>(start == std::string::npos ? at : at - start - 1);
    return loc;
}

// Where the value `pointer` names starts (`at`), and where it is shown: for a
// field, its name (`shown`). False if `text` isn't JSON or has no such value.
bool Walk(const std::string& text, const std::string& pointer, size_t& at, size_t& shown) {
    const json parsed = json::parse(text, nullptr, false);
    if (parsed.is_discarded()) return false;
    try {
        if (!parsed.contains(json::json_pointer(pointer))) return false;
    } catch (const json::exception&) {
        return false;
    }
    const Scanner scan(text);
    at = shown = scan.Ws(0);
    size_t from = 1;
    while (from <= pointer.size() && !pointer.empty()) {
        const size_t to = std::min(pointer.find('/', from), pointer.size());
        std::string token = pointer.substr(from, to - from);
        for (size_t k = 0; (k = token.find('~', k)) != std::string::npos; ++k)
            token.replace(k, 2, token.compare(k, 2, "~1") == 0 ? "/" : "~");
        from = to + 1;
        if (text[at] == '{') {
            size_t end = 0;
            bool found = false;
            for (const Field& f : scan.Fields(at, end))
                if (f.key == token) {   // the last of a repeated name, as the parser keeps it
                    at = f.valueFrom;
                    shown = f.keyFrom;
                    found = true;
                }
            if (!found) return false;
        } else if (text[at] == '[') {
            size_t i = scan.Ws(at + 1);
            for (size_t k = std::stoul(token); k > 0; --k) {
                i = scan.Ws(scan.Value(i));
                if (i < text.size() && text[i] == ',') i = scan.Ws(i + 1);
            }
            at = shown = i;
        } else {
            return false;
        }
    }
    return true;
}

// The object at `pointer` as an Entry (its fields found), or false with `error`.
bool ObjectAt(const std::string& text, const std::string& pointer, Entry& e, std::string& error) {
    size_t at = 0, shown = 0;
    if (!Walk(text, pointer, at, shown)) {
        error = "nothing at \"" + pointer + "\" in this file";
        return false;
    }
    if (text[at] != '{') {
        error = "\"" + pointer + "\" isn't an object";
        return false;
    }
    e.from = at;
    e.object = true;
    e.fields = Scanner(text).Fields(at, e.to);
    return true;
}

// The list at `pointer`: its brackets, and where each thing in it is; or false with `error`.
bool ItemsAt(const std::string& text, const std::string& pointer, ListSpan& list, std::string& error) {
    size_t at = 0, shown = 0;
    if (!Walk(text, pointer, at, shown)) {
        error = "nothing at \"" + pointer + "\" in this file";
        return false;
    }
    if (text[at] != '[') {
        error = "\"" + pointer + "\" isn't a list";
        return false;
    }
    const Scanner scan(text);
    list.found = true;
    list.open = at;
    list.close = scan.Value(at) - 1;
    for (size_t i = scan.Ws(at + 1); i < list.close;) {
        Entry e;
        e.from = i;
        e.to = scan.Value(i);
        list.entries.push_back(e);
        i = scan.Ws(e.to);
        if (i < text.size() && text[i] == ',') i = scan.Ws(i + 1);
    }
    return true;
}

// Whether the file writes { "x": 1 } more often than {"x": 1}.
bool MostlySpaced(const std::string& text) {
    int more = 0;
    for (size_t i = text.find('{'); i != std::string::npos; i = text.find('{', i + 1)) more += text.compare(i + 1, 2, " \"") == 0 ? 1 : text.compare(i + 1, 1, "\"") == 0 ? -1 : 0;
    return more > 0;
}

// `now` is the result if it reads back as `expected`.
bool Checked(std::string& now, const json& expected, std::string& out, std::string& error) {
    if (json::parse(now, nullptr, false) != expected) {
        error = "the file couldn't be changed safely; nothing was written";
        return false;
    }
    out = std::move(now);
    return true;
}

// Every string value equal to `from` in `v` becomes `to`; returns how many.
int Rename(json& v, const std::string& from, const std::string& to) {
    if (v.is_string()) {
        if (v.get<std::string>() != from) return 0;
        v = to;
        return 1;
    }
    int n = 0;
    if (v.is_structured())
        for (auto& x : v) n += Rename(x, from, to);
    return n;
}

}  // namespace

std::optional<Location> LocatePointer(const std::string& text, const std::string& pointer) {
    size_t at = 0, shown = 0;
    if (!Walk(text, pointer, at, shown)) return std::nullopt;
    return LocationOf(text, shown);
}

bool SetMember(const std::string& text, const std::string& object, const std::string& key, const ordered_json& value,
               std::string& out, std::string& error) {
    Entry e;
    if (!ObjectAt(text, object, e, error)) return false;
    json expected = json::parse(text);
    expected[json::json_pointer(object)][key] = json::parse(value.dump());
    std::string now = text;
    SetField(now, e, key, value, StyleOf(text));
    return Checked(now, expected, out, error);
}

bool RemoveMember(const std::string& text, const std::string& object, const std::string& key, std::string& out,
                  std::string& error) {
    Entry e;
    if (!ObjectAt(text, object, e, error)) return false;
    const auto it = std::find_if(e.fields.begin(), e.fields.end(), [&](const Field& f) { return f.key == key; });
    if (it == e.fields.end()) {
        error = "\"" + object + "\" has no \"" + key + "\"";
        return false;
    }
    json expected = json::parse(text);
    expected[json::json_pointer(object)].erase(key);
    std::string now = text;
    const size_t i = static_cast<size_t>(it - e.fields.begin());
    const bool hasPrev = i > 0, hasNext = i + 1 < e.fields.size();
    Cut(now, it->keyFrom, it->valueTo, hasPrev ? e.fields[i - 1].valueTo : 0, hasNext ? e.fields[i + 1].keyFrom : 0, hasPrev,
        hasNext, it->keyFrom - 1);   // (an only member: just itself)
    return Checked(now, expected, out, error);
}

bool RenameMember(const std::string& text, const std::string& object, const std::string& from, const std::string& to,
                  std::string& out, std::string& error) {
    Entry e;
    if (!ObjectAt(text, object, e, error)) return false;
    const Field* f = FindField(e, from);
    if (!f) {
        error = "\"" + object + "\" has no \"" + from + "\"";
        return false;
    }
    if (FindField(e, to)) {
        error = "\"" + object + "\" already has \"" + to + "\"";
        return false;
    }
    json expected = json::parse(text);
    json& o = expected[json::json_pointer(object)];
    o[to] = o[from];
    o.erase(from);
    std::string now = text;
    const size_t keyTo = Scanner(text).String(f->keyFrom);
    now.replace(f->keyFrom, keyTo - f->keyFrom, json(to).dump());
    return Checked(now, expected, out, error);
}

bool ReplaceString(const std::string& text, const std::string& pointer, const std::string& from, const std::string& to,
                   std::string& out, std::string& error) {
    size_t at = 0, shown = 0;
    if (!Walk(text, pointer, at, shown)) {
        error = "nothing at \"" + pointer + "\" in this file";
        return false;
    }
    json expected = json::parse(text);
    if (Rename(expected[json::json_pointer(pointer)], from, to) == 0) {
        error = "no \"" + from + "\" at \"" + pointer + "\"";
        return false;
    }
    const Scanner scan(text);
    const size_t end = scan.Value(at);
    std::vector<std::pair<size_t, size_t>> spans;   // the strings to replace, [from, to)
    for (size_t i = at; i < end; ++i) {
        if (text[i] != '"') continue;
        const size_t close = scan.String(i);
        const size_t next = scan.Ws(close);
        const bool name = next < text.size() && text[next] == ':';   // a field's name, not a value
        if (!name && json::parse(text.substr(i, close - i)).get<std::string>() == from) spans.push_back({i, close});
        i = close - 1;
    }
    std::string now = text;
    for (auto it = spans.rbegin(); it != spans.rend(); ++it) now.replace(it->first, it->second - it->first, json(to).dump());
    return Checked(now, expected, out, error);
}

bool InsertItem(const std::string& text, const std::string& list, size_t index, const ordered_json& value, std::string& out,
                std::string& error) {
    ListSpan l;
    if (!ItemsAt(text, list, l, error)) return false;
    if (index > l.entries.size()) {
        error = "\"" + list + "\" has no place " + std::to_string(index);
        return false;
    }
    json expected = json::parse(text);
    json& items = expected[json::json_pointer(list)];
    items.insert(items.begin() + static_cast<std::ptrdiff_t>(index), json::parse(value.dump()));
    std::string now = text;
    if (l.entries.empty()) {
        now.replace(l.open, l.close + 1 - l.open, "[" + Compact(value, false, MostlySpaced(text)) + "]");
        return Checked(now, expected, out, error);
    }
    const Style style = StyleOf(text);
    const bool last = index == l.entries.size();
    const Entry& beside = l.entries[last ? index - 1 : index];
    const std::string indent = Spaces(text, beside.from);
    const std::string item = OneLine(text, beside.from, beside.to) ? Compact(value, false, text[beside.from + 1] == ' ')
                                                                   : Multi(value, indent, style.step, style.newline);
    const std::string gap = "," + (OneLine(text, l.open, l.entries.front().from) ? " " : style.newline + indent);
    if (last) now.insert(beside.to, gap + item);
    else now.insert(beside.from, item + gap);
    return Checked(now, expected, out, error);
}

bool RemoveItem(const std::string& text, const std::string& list, size_t index, std::string& out, std::string& error) {
    ListSpan l;
    if (!ItemsAt(text, list, l, error)) return false;
    if (index >= l.entries.size()) {
        error = "\"" + list + "\" has nothing at " + std::to_string(index);
        return false;
    }
    json expected = json::parse(text);
    json& items = expected[json::json_pointer(list)];
    items.erase(items.begin() + static_cast<std::ptrdiff_t>(index));
    std::string now = text;
    const Entry& e = l.entries[index];
    if (index + 1 < l.entries.size()) now.erase(e.from, l.entries[index + 1].from - e.from);
    else if (index > 0) now.erase(l.entries[index - 1].to, e.to - l.entries[index - 1].to);
    else now.erase(l.open + 1, l.close - l.open - 1);
    return Checked(now, expected, out, error);
}

bool SwapItems(const std::string& text, const std::string& list, size_t a, size_t b, std::string& out, std::string& error) {
    ListSpan l;
    if (!ItemsAt(text, list, l, error)) return false;
    if (a > b) std::swap(a, b);
    if (b >= l.entries.size()) {
        error = "\"" + list + "\" has nothing at " + std::to_string(b);
        return false;
    }
    json expected = json::parse(text);
    json& items = expected[json::json_pointer(list)];
    if (a != b) std::swap(items[a], items[b]);
    const Entry &first = l.entries[a], &second = l.entries[b];
    std::string now = a == b ? text
                             : text.substr(0, first.from) + text.substr(second.from, second.to - second.from) +
                                   text.substr(first.to, second.from - first.to) + text.substr(first.from, first.to - first.from) +
                                   text.substr(second.to);
    return Checked(now, expected, out, error);
}

std::optional<Location> Locate(const std::string& text, const std::string& list, const json& key, const std::string& field) {
    const json parsed = json::parse(text, nullptr, false);
    if (!parsed.is_object() || !parsed.contains(list) || !parsed[list].is_array()) return std::nullopt;
    const ListSpan span = Scanner(text).List(list);
    const Entry* e = FindEntry(span, parsed[list], key);
    if (!e) return std::nullopt;
    size_t at = e->from;
    if (!field.empty()) {
        const Field* f = FindField(*e, field);
        if (!f) return std::nullopt;
        at = f->keyFrom;
    }
    return LocationOf(text, at);
}

}  // namespace JsonEdit
