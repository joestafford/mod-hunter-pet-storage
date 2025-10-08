#include "HunterPetStorage.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "WorldSession.h"
#include "ObjectMgr.h"
#include "WorldPacket.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "Pet.h"
#include "Player.h"
#include "GossipDef.h"
#include "SharedDefines.h"
#include "ScriptedGossip.h"
#include "SpellMgr.h"

#define GOSSIP_SENDER_MAIN 0
#define GOSSIP_ACTION_INFO_DEF 1000
#define DEFAULT_GOSSIP_MESSAGE 0xffffff

bool HunterPetStorage::OnGossipHello(Player* player, Creature* creature)
{
    LOG_DEBUG("module", "Hunter Pet Storage: OnGossipHello starting");
    if (!player || !creature)
        return false;
    try
    {
        if (player->getClass() != CLASS_HUNTER)
        {
            creature->Whisper("I can only help hunters store their pets.", Language::LANG_UNIVERSAL, player);
            return true;
        }
        player->PlayerTalkClass->ClearMenus();

        // Add current pet option if player has one
        if (Pet* pet = player->GetPet())
        {
            player->PlayerTalkClass->GetGossipMenu().AddMenuItem(-1, GOSSIP_ICON_CHAT, "Store Current Pet", GOSSIP_SENDER_MAIN, GOSSIP_ACTION_INFO_DEF + 1, "", 0);
        }

        // Query stored pets directly from our storage table with all details
        QueryResult result = CharacterDatabase.Query(
            "SELECT h.slot_id, h.entry, h.pet_number, h.level, COALESCE(h.health, 0) as health "
            "FROM character_hunter_pet_storage h "
            "WHERE h.player_guid = {} "
            "ORDER BY h.slot_id",
            player->GetGUID().GetCounter());

        std::map<uint8, StoredPetData> storedPets;

        if (result)
        {
            do
            {
                Field* fields = result->Fetch();
                uint8 slot = fields[0].Get<uint8>();
                uint32 entry = fields[1].Get<uint32>();
                uint32 petNumber = fields[2].Get<uint32>();
                uint32 level = fields[3].Get<uint32>();

                CreatureTemplate const* creatureInfo = sObjectMgr->GetCreatureTemplate(entry);
                std::string name = creatureInfo ? creatureInfo->Name : "Unknown Pet";

                LOG_DEBUG("module", "Hunter Pet Storage: Found stored pet in slot {} with entry {} and level {}", slot, entry, level);

                if (slot < MAX_PET_SLOTS)
                {
                    StoredPetData& data = storedPets[slot];
                    data.entry = entry;
                    data.name = name;
                    data.level = level;
                }
            } while (result->NextRow());
        }

        // Add menu items for each slot (4 rows x 5 columns = 20 shown; window scrolls if more)
        for (uint8 row = 0; row < 4; ++row)
        {
            for (uint8 col = 0; col < 5; ++col)
            {
                uint8 slot = row * 5 + col;
                auto it = storedPets.find(slot);
                std::string slotText;

                if (it != storedPets.end())
                {
                    slotText = "Slot " + std::to_string(slot + 1) + ": " + it->second.name + " (Level " + std::to_string(it->second.level) + ")";
                    LOG_DEBUG("module", "Hunter Pet Storage: Adding menu item for slot {} with text {}", slot, slotText);
                    player->PlayerTalkClass->GetGossipMenu().AddMenuItem(-1, GOSSIP_ICON_VENDOR, slotText, GOSSIP_SENDER_MAIN, GOSSIP_ACTION_INFO_DEF + 2 + slot, "", 0);
                }
                else
                {
                    slotText = "Empty Slot " + std::to_string(slot + 1);
                    player->PlayerTalkClass->GetGossipMenu().AddMenuItem(-1, GOSSIP_ICON_CHAT, slotText, GOSSIP_SENDER_MAIN, GOSSIP_ACTION_INFO_DEF + 2 + slot, "", 0);
                }
            }
        }

        player->PlayerTalkClass->SendGossipMenu(DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
        LOG_DEBUG("module", "Hunter Pet Storage: OnGossipHello completed successfully");
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("module", "Hunter Pet Storage: Exception in OnGossipHello: {}", e.what());
        return false;
    }
    catch (...)
    {
        LOG_ERROR("module", "Hunter Pet Storage: Unknown exception in OnGossipHello");
        return false;
    }
}

bool HunterPetStorage::OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action)
{
    if (!player || !creature)
        return false;

    try
    {
        player->PlayerTalkClass->ClearMenus();

        if (action == GOSSIP_ACTION_INFO_DEF + 1)  // Store Current Pet
        {
            if (Pet* pet = player->GetPet())
            {
                uint8 slot = GetFreePetSlot(player);
                if (slot < MAX_PET_SLOTS)
                {
                    StorePet(player, pet, slot);
                    creature->Whisper("Your pet has been stored successfully.", Language::LANG_UNIVERSAL, player);
                }
                else
                {
                    creature->Whisper("You have no free slots available.", Language::LANG_UNIVERSAL, player);
                }
            }
            player->PlayerTalkClass->SendCloseGossip();
        }
        else if (action >= GOSSIP_ACTION_INFO_DEF + 2 && action < GOSSIP_ACTION_INFO_DEF + 20)  // Slot clicked
        {
            uint8 slot = action - (GOSSIP_ACTION_INFO_DEF + 2);

            // Check if slot has a pet
            QueryResult result = CharacterDatabase.Query(
                "SELECT entry, level, display_id FROM character_hunter_pet_storage "
                "WHERE player_guid = {} AND slot_id = {}",
                player->GetGUID().GetCounter(), slot);

            if (result)
            {
                Field* fields = result->Fetch();
                uint32 entry = fields[0].Get<uint32>();
                uint8 level = fields[1].Get<uint8>();
                uint32 displayId = fields[2].Get<uint32>();

                float x = player->GetPositionX() + 3.0f * cos(player->GetOrientation());
                float y = player->GetPositionY() + 3.0f * sin(player->GetOrientation());
                float z = player->GetPositionZ();
                float o = player->GetOrientation();
                Position pos(x, y, z, o);

                if (Creature* spawnedCreature = player->GetMap()->SummonCreature(entry, pos, nullptr, 300000)) // 5 minutes
                {
                    spawnedCreature->SetLevel(level);
                    spawnedCreature->SetDisplayId(displayId);

                    CreatureTemplate const* cinfo = spawnedCreature->GetCreatureTemplate();
                    if (cinfo && !cinfo->IsTameable(player->CanTameExoticPets()))
                    {
                        if (!cinfo->IsTameable(true))
                        {
                            creature->Whisper("Warning: This creature might not be tameable. You may need Beast Mastery specialization.", Language::LANG_UNIVERSAL, player);
                        }
                    }

                    // >>> NEW: protect the spawned beast so others can't kill it during tame
                    HPS_ProtectSpawnedClone(player, spawnedCreature);
                    creature->Whisper("Your creature is protected from damage for a short time. Make haste and tame it!", Language::LANG_UNIVERSAL, player);

                    // Remove from storage (we spawned the clone successfully)
                    CharacterDatabase.Execute("DELETE FROM character_hunter_pet_storage "
                        "WHERE player_guid = {} AND slot_id = {}",
                        player->GetGUID().GetCounter(), slot);
                }
                else
                {
                    creature->Whisper("Failed to summon creature.", Language::LANG_UNIVERSAL, player);
                }
            }
            else
            {
                creature->Whisper("This slot is empty.", Language::LANG_UNIVERSAL, player);
            }
            player->PlayerTalkClass->SendCloseGossip();
        }

        return true;
    }
    catch (const std::exception& e)
    {
        creature->Whisper(Acore::StringFormat("Error: %s", e.what()), Language::LANG_UNIVERSAL, player);
        return false;
    }
    catch (...)
    {
        creature->Whisper("Unknown error occurred", Language::LANG_UNIVERSAL, player);
        return false;
    }
}

std::string HunterPetStorage::GetPetIconByFamily(uint32 family)
{
    switch (family)
    {
    case CREATURE_FAMILY_WOLF:         return "Ability_Hunter_Pet_Wolf";
    case CREATURE_FAMILY_CAT:          return "Ability_Hunter_Pet_Cat";
    case CREATURE_FAMILY_SPIDER:       return "Ability_Hunter_Pet_Spider";
    case CREATURE_FAMILY_BEAR:         return "Ability_Hunter_Pet_Bear";
    case CREATURE_FAMILY_BOAR:         return "Ability_Hunter_Pet_Boar";
    case CREATURE_FAMILY_CROCOLISK:    return "Ability_Hunter_Pet_Crocolisk";
    case CREATURE_FAMILY_CARRION_BIRD: return "Ability_Hunter_Pet_Vulture";
    case CREATURE_FAMILY_CRAB:         return "Ability_Hunter_Pet_Crab";
    case CREATURE_FAMILY_GORILLA:      return "Ability_Hunter_Pet_Gorilla";
    case CREATURE_FAMILY_RAPTOR:       return "Ability_Hunter_Pet_Raptor";
    case CREATURE_FAMILY_TALLSTRIDER:  return "Ability_Hunter_Pet_TallStrider";
    case CREATURE_FAMILY_SCORPID:      return "Ability_Hunter_Pet_Scorpid";
    case CREATURE_FAMILY_TURTLE:       return "Ability_Hunter_Pet_Turtle";
    case CREATURE_FAMILY_BAT:          return "Ability_Hunter_Pet_Bat";
    case CREATURE_FAMILY_HYENA:        return "Ability_Hunter_Pet_Hyena";
    case CREATURE_FAMILY_BIRD_OF_PREY: return "Ability_Hunter_Pet_Owl";
    case CREATURE_FAMILY_WIND_SERPENT: return "Ability_Hunter_Pet_WindSerpent";
    case CREATURE_FAMILY_MOTH:         return "Ability_Hunter_Pet_Moth";
    case CREATURE_FAMILY_SILITHID:     return "Ability_Hunter_Pet_Silithid";
    case CREATURE_FAMILY_WORM:         return "Ability_Hunter_Pet_Worm";
    case CREATURE_FAMILY_WASP:         return "Ability_Hunter_Pet_Wasp";
    case CREATURE_FAMILY_DEVILSAUR:    return "Ability_Hunter_Pet_Devilsaur";
    case CREATURE_FAMILY_RHINO:        return "Ability_Hunter_Pet_Rhino";
    case CREATURE_FAMILY_CORE_HOUND:   return "Ability_Hunter_Pet_CoreHound";
    case CREATURE_FAMILY_SPIRIT_BEAST: return "Ability_Hunter_Pet_SpiritBeast";
    case CREATURE_FAMILY_CHIMAERA:     return "Ability_Hunter_Pet_Chimera";
    default:                           return "Ability_Hunter_BeastTaming";
    }
}

std::string HunterPetStorage::GetPetFamilyName(uint32 family)
{
    CreatureFamilyEntry const* familyEntry = sCreatureFamilyStore.LookupEntry(family);
    return familyEntry ? familyEntry->Name[0] : "Unknown";
}

bool HunterPetStorage::CanStoreMorePets(Player* player)
{
    QueryResult result = CharacterDatabase.Query("SELECT COUNT(*) FROM character_hunter_pet_storage WHERE player_guid = {}",
        player->GetGUID().GetCounter());

    if (!result)
        return true;

    Field* fields = result->Fetch();
    uint32 count = fields[0].Get<uint32>();

    return count < MAX_PET_SLOTS;
}

uint8 HunterPetStorage::GetFreePetSlot(Player* player)
{
    for (uint8 slot = 0; slot < MAX_PET_SLOTS; ++slot)
    {
        QueryResult result = CharacterDatabase.Query("SELECT pet_number FROM character_hunter_pet_storage WHERE player_guid = {} AND slot_id = {}",
            player->GetGUID().GetCounter(), slot);

        if (!result)
            return slot;
    }

    return MAX_PET_SLOTS;
}

void HunterPetStorage::StorePet(Player* player, Pet* pet, uint8 slot)
{
    if (!player || !pet || slot >= MAX_PET_SLOTS)
        return;

    LOG_DEBUG("module", "Hunter Pet Storage: Starting to store pet");

    uint32 petEntry = pet->GetEntry();
    uint32 displayId = pet->GetDisplayId();
    uint32 petNumber = pet->GetCharmInfo()->GetPetNumber();
    uint32 playerGuid = player->GetGUID().GetCounter();
    uint8 level = pet->GetLevel();

    CharacterDatabase.Execute(
        "INSERT INTO character_hunter_pet_storage "
        "(player_guid, pet_number, slot_id, entry, level, display_id, health, mana, happiness, action_bar) "
        "VALUES ({}, {}, {}, {}, {}, {}, {}, {}, {}, '{}')",
        playerGuid, petNumber, slot, petEntry, level, displayId,
        pet->GetHealth(), pet->GetPower(POWER_MANA), pet->GetPower(POWER_HAPPINESS),
        pet->GenerateActionBarData());

    LOG_DEBUG("module", "Hunter Pet Storage: Added to storage table - Entry: {}, Level: {}, DisplayId: {}",
        petEntry, level, displayId);

    // Remove current pet without saving
    player->RemovePet(pet, PET_SAVE_AS_DELETED);
    LOG_DEBUG("module", "Hunter Pet Storage: Removed pet from player");
}
