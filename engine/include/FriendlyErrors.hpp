#pragma once
// Content problems in plain words (phase 34), for people who make a game in the studio and
// never open its JSON. Where the problem is becomes what that part does ("Janitor: after
// talking, step 1"), and the problem loses file names, brackets and field names ("there is
// no item called "Lamb": add it to the items first, or choose one that is there").
//
// It knows what these write: npcs.json's checks (CheckNpcs: a person's fields, their
// conditions and effects, and every kind's argument check), triggers.json's places,
// zones.json's (MapChecks::ZoneErrors) and the name checks' `no THING "id" in FILE`. A place
// or problem it doesn't know is kept as written. The studio's simple mode shows these;
// --check keeps the exact words.
#include <functional>
#include <string>

namespace FriendlyErrors {

struct Words {
    std::function<std::string(int)> person;   // a person's name by NPC id; "" or none: "person 103"
};

std::string Plain(const std::string& message, const Words& words = {});

}  // namespace FriendlyErrors
