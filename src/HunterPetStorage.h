#ifndef MODULE_HUNTER_PET_STORAGE_H
#define MODULE_HUNTER_PET_STORAGE_H

#include "ScriptMgr.h"

namespace HunterPetStorage
{
    inline constexpr uint8 MaxSlots = 60;
    inline constexpr uint32 SummonLifetimeMs = 300000;

    struct PetTraining
    {
        std::string name;
        std::string actionBar;
        std::string talentSpells;
    };

    bool IsEnabled();
    bool AllowDeposits();
    bool HasPendingTame(Player& player);
    void RefreshClaims(Player& player);
    void SummonStoredPet(Player& player, Creature& claude, uint8 slot, uint32 petNumber,
        uint32 entry, uint8 level, uint32 displayId, PetTraining training);

    class StorageNpc : public CreatureScript
    {
    public:
        StorageNpc() : CreatureScript("npc_hunter_pet_storage") {}

        bool OnGossipHello(Player* player, Creature* creature) override;
        bool OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override;
    };
}

#endif
