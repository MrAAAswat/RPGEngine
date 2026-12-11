#pragma once
// The Pokémon game's NPC actions (frozen; removed with the Pokémon game).
// The rules change the player's data and return text but don't touch the
// screen, so tests can call them without a window; RegisterPokemonActions puts
// them in the ActionRegistry, and the screen part goes through ActionScreen.
#include "ActionRegistry.hpp"
#include "Character.hpp"
#include "Pokemon.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace NpcActions {

// HEAL: restores HP, PP and status of every party member.
void HealParty(Character& player);

// SELECT_STARTER: the Pokemon an NPC offers for `species` ("Bulbasaur",
// "Charmander", "Squirtle" at Lv 5, or the Lv 30 "Gengar"), or nullptr if it
// isn't one of them.
std::shared_ptr<Pokemon> CreateStarter(const std::string& species);

// BUY_POKEMON: sells the first of Gengar (3000, Great Ball or better) and
// Charizard (10000, Master Ball) that isn't in the party. Uses the weakest ball
// that is good enough and sends the Pokemon to the PC if the party is full.
// Returns what the seller says.
std::vector<std::string> BuyPokemon(Character& buyer);

// Ball strength for BUY_POKEMON: Pokeball 1 ... Masterball 4, other names 0.
int BallRank(const std::string& ballName);

// The Pokémon game's NPC actions:
//   HEAL            heal the party, remember this spot for white-outs; set `flag`
//   BATTLE          trainer battle against `party`
//   SELECT_STARTER  offer starter `data` unless "chosen_starter" is set
//   BUY_POKEMON     BuyPokemon(); the seller's lines are the result's dialogue
void RegisterPokemonActions(ActionRegistry& registry, ActionScreen& screen);

}  // namespace NpcActions
