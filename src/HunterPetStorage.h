#ifndef MODULE_HUNTER_PET_STORAGE_H
#define MODULE_HUNTER_PET_STORAGE_H

#include "ScriptMgr.h"
#include "Player.h"
#include "Config.h"
#include "Pet.h"
#include "DBCStructure.h"
#include "Define.h"

struct StoredPetData
{
    uint32 entry;
    std::string name;
    uint32 level;
    uint32 family;
};

class HunterPetStorage : public CreatureScript
{
public:
    HunterPetStorage() : CreatureScript("npc_hunter_pet_storage") {}

    static bool  CanStoreMorePets(Player* player);
    static uint8 GetFreePetSlot(Player* player);
    static void  StorePet(Player* player, Pet* pet, uint8 slot);

    bool OnGossipHello(Player* player, Creature* creature) override;
    bool OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override;

private:
    // Set this to your current desired count; you mentioned you're using 20 right now.
    static const uint8 MAX_PET_SLOTS = 20;

    static std::string GetPetIconByFamily(uint32 family);
    static std::string GetPetFamilyName(uint32 family);

    void AddGossipItemFor(Player* player, uint32 icon, std::string const& text, uint32 sender, uint32 action)
    {
        player->PlayerTalkClass->GetGossipMenu().AddMenuItem(-1, icon, text, sender, action, "", 0);
    }
};

// Exposed helper implemented in HunterPetStorage_spell.cpp
class Creature;
void HPS_ProtectSpawnedClone(Player* player, Creature* creature);

#endif

