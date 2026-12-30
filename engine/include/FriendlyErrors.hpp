#pragma once
// Content problems in plain words (phase 34), for people who make a game in the studio and
// never open its JSON. Where the problem is becomes what that part does ("Janitor: after
// talking, step 1"), and the problem loses file names, brackets and field names ("there is
// no item called "Lamb": add it to the items first, or choose one that is there").
//
// It knows what these write: npcs.json's checks (CheckNpcs: a person's fields, their
// conditions and effects, and every kind's argument check), triggers.json's places,
// zones.json's (MapChecks::ZoneErrors) and the name checks' `no THING "id" in FILE`. A place
// or problem it doesn't know is kept as written. The map's own problems and warnings are said
// in words too: what the player can't get to and which triggers wait for it, two things whose
// draw order changes with the camera, a door that leads nowhere, somebody who watches a wall,
// a map without music, a prop too big for the margin drawn off-screen, no way back; so are
// game.json's, a new game that can't start (MapChecks::StartErrors), and the game's own files
// that aren't there or can't be read (CheckScreenPictures, CheckMusic). The
// studio's simple mode shows these; --check keeps the exact words.
#include <functional>
#include <string>

class MapCatalog;

namespace FriendlyErrors {

struct Words {
    std::function<std::string(int)> person;   // a person's name by NPC id; "" or none: "person 103"
    // What a tile, prop, NPC or item is called ("tile" for the ground layer's ids, else "prop",
    // "NPC" or "item"); "" or none: "the tile", "the prop"...
    std::function<std::string(const std::string& kind, int id)> thing;
};

// The names in `catalog`, as the palette shows them. It has to outlive the words.
Words WordsOf(const MapCatalog& catalog);

std::string Plain(const std::string& message, const Words& words = {});
// MapChecks::NamesOfCells' list without the files' names: "1 warp, the start of a new game".
std::string PlainNames(const std::string& names, const Words& words = {});

}  // namespace FriendlyErrors
