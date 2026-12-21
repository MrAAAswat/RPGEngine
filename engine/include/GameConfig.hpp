#ifndef GAMECONFIG_HPP
#define GAMECONFIG_HPP
#include "config.hpp"
#include "ResourcePaths.hpp"
#include <string> 
#include <unordered_set> 
#include <unordered_map>

namespace GameConfig {
    constexpr float TILE_SIZE   = 16.0f;
    constexpr float SCALE       = 4.0f;
    constexpr float SCALED_TILE_SIZE    = TILE_SIZE * SCALE; // 48.0f
    constexpr float EFFECTIVE_TILE_SIZE = SCALED_TILE_SIZE - 0.1f; 

    //Camera
    constexpr float CAMERA_START_X = -288.0f; 
    constexpr float CAMERA_START_Y =  288.0f;

    // Tile IDs
    constexpr int TILE_GRASS        = 0;
    constexpr int TILE_WATER_SOLID  = 1;
    constexpr int TILE_DIRT         = 2;
    constexpr int TILE_ROAD         = 12;

    // Prop IDs 
    constexpr int PROP_INVISIBLE_DOOR   = 990;
    constexpr int PROP_INVISIBLE_WALL   = 999;
    constexpr int PROP_LAMP_POST        = 507;
    constexpr int PROP_CHECKPOINT       = 15;
    constexpr int PROP_CHECKPOINT2      = 16;
    constexpr int PROP_INTERACTABLE_WALL= 24;
    constexpr int PROP_TREE             = 60;
    constexpr int PROP_TALLGRASS        = 61;
    constexpr int PROP_CAR_MOVE        = 204;
    

     //

    //NPC IDs
    constexpr int NPC_TA1       = 101;

    struct WarpDestination {
        std::string levelPath;
        int spawnX;
        int spawnY;
    };

    inline std::unordered_set<std::string> LootedItems; //registry for items that have already been looted so they don't respawn

 

    inline std::unordered_map<std::string, WarpDestination> DoorRouting;
}
#endif