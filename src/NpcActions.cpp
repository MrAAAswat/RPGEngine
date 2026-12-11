#include "NpcActions.hpp"
#include "PokemonDatabase.hpp"
#include "Util/Logger.hpp"

namespace NpcActions {

void HealParty(Character& player) {
    for (auto& pokemon : player.GetParty())
        if (pokemon) pokemon->FullRestore();   // HP, PP and status
}

std::shared_ptr<Pokemon> CreateStarter(const std::string& species) {
    // Starters come from pokemon.json like every other Pokemon, so their stats
    // follow the level formula.
    if (species == "Bulbasaur" || species == "Charmander" || species == "Squirtle")
        return PokemonDatabase::CreatePokemon(species, 5);

    if (species == "Gengar") {
        auto gengar = PokemonDatabase::CreatePokemon("Gengar", 30);
        if (gengar) {
            gengar->ClearMoves();
            gengar->LearnMove("Thunderbolt");
            gengar->LearnMove("Flamethrower");
        }
        return gengar;
    }
    return nullptr;
}

int BallRank(const std::string& ballName) {
    if (ballName == "Pokeball") return 1;
    if (ballName == "Greatball") return 2;
    if (ballName == "Ultraball") return 3;
    if (ballName == "Masterball") return 4;
    return 0;
}

std::vector<std::string> BuyPokemon(Character& buyer) {
    struct Offer {
        const char* species;
        int price;
        const char* minBall;
    };
    static const Offer offers[] = {
        {"Gengar", 3000, "Greatball"},
        {"Charizard", 10000, "Masterball"},
    };

    // The first Pokemon on sale that the player doesn't have yet.
    const Offer* offer = nullptr;
    for (const auto& o : offers) {
        bool owned = false;
        for (const auto& p : buyer.GetParty())
            if (p && p->GetName() == o.species) owned = true;
        if (!owned) {
            offer = &o;
            break;
        }
    }
    if (!offer) return {"I have no more powerful Pokemon to sell."};

    const std::string species = offer->species;

    // The weakest ball that is still good enough.
    const int requiredRank = BallRank(offer->minBall);
    std::string bestBall;
    int bestRank = 100;
    for (const auto& [name, inv] : buyer.GetInventory()) {
        if (inv.category != ItemCategory::POKEBALLS) continue;
        const int r = BallRank(name);
        if (r >= requiredRank && r < bestRank) {
            bestRank = r;
            bestBall = name;
        }
    }

    if (bestBall.empty())
        return {"Go get the right ball!", "That " + species + " won't fit in what you have."};
    if (buyer.GetMoney() < offer->price)
        return {"You don't have enough money!",
                "That " + species + " costs " + std::to_string(offer->price) + "."};

    auto pokemon = PokemonDatabase::CreatePokemon(species, 50);
    if (!pokemon) return {"Something went wrong. Come back later."};

    buyer.SpendMoney(offer->price);
    buyer.RemoveItem(bestBall, 1);
    pokemon->SetCaughtBall(bestBall);
    if (buyer.ReceivePokemon(pokemon))
        return {"Transaction complete!", "Received " + species + "! It was placed in your party."};
    return {"Transaction complete!", "Your party is full, so " + species + " was sent to the PC."};
}

void RegisterPokemonActions(ActionRegistry& registry, ActionScreen& screen) {
    registry.Register("HEAL", [&screen](GameContext& game, const ActionArgs& args) {
        HealParty(game.Player());
        screen.SetRespawnPointHere();   // a white-out brings the player back here
        if (!args.flag.empty()) game.SetFlag(args.flag);
        return ActionResult{};
    });

    registry.Register("BATTLE", [&screen](GameContext&, const ActionArgs& args) {
        screen.StartTrainerBattle(args);   // rewards and `flag` are handled when it is won
        return ActionResult{};
    });

    registry.Register("SELECT_STARTER", [&screen](GameContext& game, const ActionArgs& args) {
        if (args.data.empty() || game.Flag("chosen_starter")) return ActionResult{};
        auto starter = CreateStarter(args.data);
        if (!starter)
            LOG_ERROR("Unknown starter species: {}", args.data);
        else
            screen.OfferStarter(starter);   // asks; the answer sets "chosen_starter"
        return ActionResult{};
    });

    registry.Register("BUY_POKEMON", [](GameContext& game, const ActionArgs&) {
        return ActionResult{BuyPokemon(game.Player())};
    });
}

}  // namespace NpcActions
