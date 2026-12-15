#include "HunterPetStorage.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "ObjectMgr.h"
#include "Pet.h"
#include "Player.h"
#include "ScriptedGossip.h"
#include "WorldSession.h"
#include <algorithm>
#include <array>

namespace HunterPetStorage
{
namespace
{
    constexpr uint32 SlotsPerPage = 20;
    constexpr uint32 PageCount = (MaxSlots + SlotsPerPage - 1) / SlotsPerPage;
    constexpr uint32 StoreAction = GOSSIP_ACTION_INFO_DEF + 1;
    constexpr uint32 FirstSlotAction = StoreAction + 1;
    constexpr uint32 FirstPageAction = FirstSlotAction + MaxSlots;
    static_assert(SlotsPerPage + 3 <= GOSSIP_MAX_MENU_ITEMS);

    struct Slot
    {
        uint32 petNumber = 0;
        uint32 entry = 0;
        uint8 level = 0;
        std::string name;
        uint32 claim = 0;
    };

    bool CanUseStorage(Player& player, Creature& claude)
    {
        if (!IsEnabled())
            claude.Whisper("Pet storage is currently closed.", LANG_UNIVERSAL, &player);
        else if (player.getClass() != CLASS_HUNTER)
            claude.Whisper("I can only help hunters store their pets.", LANG_UNIVERSAL, &player);
        else
            return true;

        player.PlayerTalkClass->SendCloseGossip();
        return false;
    }

    void ShowPage(Player& player, Creature& claude, uint32 page)
    {
        ObjectGuid::LowType owner = player.GetGUID().GetCounter();
        uint32 begin = page * SlotsPerPage;
        uint32 end = std::min<uint32>(begin + SlotsPerPage, MaxSlots);
        std::array<Slot, SlotsPerPage> slots{};
        if (QueryResult result = CharacterDatabase.Query(
            "SELECT slot_id, pet_number, entry, level, pet_name, claim_pet_number "
            "FROM character_hunter_pet_storage WHERE player_guid = {} AND slot_id >= {} AND slot_id < {}",
            owner, begin, end))
        {
            do
            {
                Field* fields = result->Fetch();
                slots[fields[0].Get<uint8>() - begin] = {
                    fields[1].Get<uint32>(), fields[2].Get<uint32>(), fields[3].Get<uint8>(),
                    fields[4].Get<std::string>(), fields[5].Get<uint32>() };
            } while (result->NextRow());
        }

        ClearGossipMenuFor(&player);
        if (AllowDeposits() && player.GetPet())
            AddGossipItemFor(&player, GOSSIP_ICON_CHAT, "Store Current Pet", GOSSIP_SENDER_MAIN, StoreAction);

        for (uint32 slot = begin; slot < end; ++slot)
        {
            Slot const& data = slots[slot - begin];
            std::string label = "Slot " + std::to_string(slot + 1) + ": ";
            if (!data.petNumber)
                label += "Empty";
            else
            {
                CreatureTemplate const* info = sObjectMgr->GetCreatureTemplate(data.entry);
                label += data.name.empty() ? (info ? info->Name : "Unknown Beast") : data.name;
                label += " (Level " + std::to_string(data.level) + ")";
                if (data.claim)
                    label += " - Withdrawal pending";
            }
            AddGossipItemFor(&player, data.petNumber ? GOSSIP_ICON_VENDOR : GOSSIP_ICON_CHAT, label,
                GOSSIP_SENDER_MAIN, FirstSlotAction + slot);
        }

        if (page > 0)
            AddGossipItemFor(&player, GOSSIP_ICON_CHAT, "Previous Page", GOSSIP_SENDER_MAIN, FirstPageAction + page - 1);
        if (page + 1 < PageCount)
            AddGossipItemFor(&player, GOSSIP_ICON_CHAT, "Next Page", GOSSIP_SENDER_MAIN, FirstPageAction + page + 1);

        SendGossipMenuFor(&player, DEFAULT_GOSSIP_MESSAGE, claude.GetGUID());
    }

    void StorePet(Player& player, Creature& claude)
    {
        Pet* pet = player.GetPet();
        if (!pet || pet->getPetType() != HUNTER_PET || !pet->GetCharmInfo())
        {
            claude.Whisper("Call your hunter pet before storing it.", LANG_UNIVERSAL, &player);
            return;
        }
        if (HasPendingTame(player))
        {
            claude.Whisper("Wait for your last withdrawal to finish before storing this pet.", LANG_UNIVERSAL, &player);
            return;
        }

        ObjectGuid::LowType owner = player.GetGUID().GetCounter();
        uint32 petNumber = pet->GetCharmInfo()->GetPetNumber();
        std::array<bool, MaxSlots> occupied{};
        // A retry can finish removing the same native pet after its deposit was written.
        bool alreadyStored = false;
        if (QueryResult result = CharacterDatabase.Query(
            "SELECT slot_id, pet_number FROM character_hunter_pet_storage WHERE player_guid = {} AND slot_id < {}",
            owner, MaxSlots))
        {
            do
            {
                Field* fields = result->Fetch();
                occupied[fields[0].Get<uint8>()] = true;
                alreadyStored |= fields[1].Get<uint32>() == petNumber;
            } while (result->NextRow());
        }

        if (!alreadyStored)
        {
            auto freeSlot = std::find(occupied.begin(), occupied.end(), false);
            if (freeSlot == occupied.end())
            {
                claude.Whisper("You have no free storage slots.", LANG_UNIVERSAL, &player);
                return;
            }
            uint32 slot = std::distance(occupied.begin(), freeSlot);
            std::string name = pet->GetName();
            CharacterDatabase.EscapeString(name);
            std::string actionBar = pet->GenerateActionBarData();
            CharacterDatabase.EscapeString(actionBar);
            std::string talentSpells;
            for (auto const& [spell, data] : pet->m_spells)
                if (data.state != PETSPELL_REMOVED && GetTalentSpellPos(spell))
                    talentSpells += std::to_string(spell) + ' ';

            CharacterDatabase.DirectExecute(
                "INSERT INTO character_hunter_pet_storage "
                "(player_guid, pet_number, slot_id, entry, level, display_id, pet_name, action_bar, talent_spells) "
                "VALUES ({}, {}, {}, {}, {}, {}, '{}', '{}', '{}')",
                owner, petNumber, slot, pet->GetEntry(), pet->GetLevel(), pet->GetNativeDisplayId(),
                name, actionBar, talentSpells);

            if (!CharacterDatabase.Query(
                "SELECT 1 FROM character_hunter_pet_storage WHERE player_guid = {} AND slot_id = {} AND pet_number = {}",
                owner, slot, petNumber))
            {
                claude.Whisper("I couldn't confirm the deposit. Your pet is still with you.", LANG_UNIVERSAL, &player);
                return;
            }
        }

        player.RemovePet(pet, PET_SAVE_AS_DELETED);
        claude.Whisper("Your pet has been stored.", LANG_UNIVERSAL, &player);
    }

    void WithdrawPet(Player& player, Creature& claude, uint8 slot)
    {
        if (HasPendingTame(player))
        {
            claude.Whisper("Your previous withdrawal is still being saved.", LANG_UNIVERSAL, &player);
            return;
        }

        ObjectGuid::LowType owner = player.GetGUID().GetCounter();
        QueryResult result = CharacterDatabase.Query(
            "SELECT h.pet_number, h.entry, h.level, h.display_id, h.claim_pet_number, COALESCE(p.id, 0), "
            "h.pet_name, h.action_bar, h.talent_spells "
            "FROM character_hunter_pet_storage h LEFT JOIN character_pet p ON p.owner = h.player_guid AND p.id = h.pet_number "
            "WHERE h.player_guid = {} AND h.slot_id = {}", owner, slot);
        if (!result)
        {
            claude.Whisper("I couldn't find a pet in that slot.", LANG_UNIVERSAL, &player);
            return;
        }

        Field* fields = result->Fetch();
        if (fields[4].Get<uint32>() || fields[5].Get<uint32>())
        {
            claude.Whisper("This slot has an unfinished transfer. Reopen storage to check its status.", LANG_UNIVERSAL, &player);
            return;
        }

        SummonStoredPet(player, claude, slot, fields[0].Get<uint32>(), fields[1].Get<uint32>(),
            fields[2].Get<uint8>(), fields[3].Get<uint32>(),
            { fields[6].Get<std::string>(), fields[7].Get<std::string>(), fields[8].Get<std::string>() });
    }
}

bool StorageNpc::OnGossipHello(Player* player, Creature* creature)
{
    if (CanUseStorage(*player, *creature))
    {
        RefreshClaims(*player);
        ShowPage(*player, *creature, 0);
    }

    return true;
}

bool StorageNpc::OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action)
{
    if (sender != GOSSIP_SENDER_MAIN || !CanUseStorage(*player, *creature))
        return true;

    if (action >= FirstPageAction && action < FirstPageAction + PageCount)
    {
        ShowPage(*player, *creature, action - FirstPageAction);
        return true;
    }

    if (action == StoreAction && AllowDeposits())
        StorePet(*player, *creature);
    else if (action >= FirstSlotAction && action < FirstPageAction)
        WithdrawPet(*player, *creature, action - FirstSlotAction);

    CloseGossipMenuFor(player);
    return true;
}
}
