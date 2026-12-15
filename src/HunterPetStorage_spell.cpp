#include "HunterPetStorage.h"
#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Pet.h"
#include "PetDefines.h"
#include "Player.h"
#include "SpellScript.h"
#include "TemporarySummon.h"
#include "WorldSession.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace HunterPetStorage
{
namespace
{
    constexpr uint32 TameBeast = 1515;
    constexpr char TameScriptName[] = "spell_hps_tame_stored_beast";
    constexpr char StateKey[] = "mod-hunter-pet-storage";
    constexpr uint32 ClaimRetryMs = 2000;
    constexpr uint32 ClaimRecoverySeconds = 300;

    bool Enabled = true;
    bool Announce = true;
    bool Deposits = false;
    bool ProtectRoot = true;
    uint32 ProtectDuration = 60000;
    bool StorageReady = false;

    struct Claim
    {
        uint8 slot = 0;
        uint32 originalPet = 0;
        uint32 newPet = 0;
    };

    struct StorageState : DataMap::Base
    {
        ObjectGuid summon;
        uint32 map = 0;
        uint32 instance = 0;
        uint32 entry = 0;
        uint32 display = 0;
        PetTraining training;
        bool taming = false;
        uint32 retryMs = ClaimRetryMs;
        Claim claim;
    };

    struct StoredSummon : DataMap::Base
    {
        explicit StoredSummon(ObjectGuid owner) : owner(owner) {}
        ObjectGuid owner;
    };

    void RecordClaim(ObjectGuid::LowType owner, Claim const& claim)
    {
        CharacterDatabase.DirectExecute(
            "UPDATE character_hunter_pet_storage SET claim_pet_number = {}, claim_started_at = UNIX_TIMESTAMP() "
            "WHERE player_guid = {} AND slot_id = {} AND pet_number = {} AND claim_pet_number = 0",
            claim.newPet, owner, claim.slot, claim.originalPet);
    }

    bool RecordAndConfirmClaim(Player& player, Claim const& claim)
    {
        ObjectGuid::LowType owner = player.GetGUID().GetCounter();
        RecordClaim(owner, claim);

        // Delete only when the matching hunter owns the newly tamed, persisted pet.
        CharacterDatabase.DirectExecute(
            "DELETE h FROM character_hunter_pet_storage h JOIN character_pet p "
            "ON p.owner = h.player_guid AND p.id = h.claim_pet_number "
            "WHERE h.player_guid = {} AND h.slot_id = {} AND h.pet_number = {} AND h.claim_pet_number = {}",
            owner, claim.slot, claim.originalPet, claim.newPet);

        // Return an explicit count so a failed query is distinct from a completed claim.
        QueryResult result = CharacterDatabase.Query(
            "SELECT COUNT(*) FROM character_hunter_pet_storage WHERE player_guid = {} AND slot_id = {} AND pet_number = {}",
            owner, claim.slot, claim.originalPet);
        return result && result->Fetch()[0].Get<uint64>() == 0;
    }

    void RecoverClaims(Player& player)
    {
        ObjectGuid::LowType owner = player.GetGUID().GetCounter();
        if (!CharacterDatabase.Query(
            "SELECT 1 FROM character_hunter_pet_storage WHERE player_guid = {} AND claim_pet_number <> 0 LIMIT 1", owner))
            return;

        CharacterDatabase.DirectExecute(
            "DELETE h FROM character_hunter_pet_storage h JOIN character_pet p "
            "ON p.owner = h.player_guid AND p.id = h.claim_pet_number WHERE h.player_guid = {}", owner);

        // A claim whose pet never reached the native database can be retried after a grace period.
        CharacterDatabase.DirectExecute(
            "UPDATE character_hunter_pet_storage h LEFT JOIN character_pet p "
            "ON p.owner = h.player_guid AND p.id = h.claim_pet_number "
            "SET h.claim_pet_number = 0, h.claim_started_at = 0 "
            "WHERE h.player_guid = {} AND h.claim_pet_number <> 0 AND p.id IS NULL "
            "AND h.claim_started_at <= UNIX_TIMESTAMP() - {}", owner, ClaimRecoverySeconds);
    }

    void ProtectSummon(TempSummon& summon)
    {
        ReactStates originalReaction = summon.GetReactState();
        summon.SetReactState(REACT_PASSIVE);
        if (!ProtectDuration)
            return;

        bool alreadyImmune = summon.IsImmuneToNPC();
        bool alreadyPacified = summon.HasUnitFlag(UNIT_FLAG_PACIFIED);
        summon.SetUnitFlag(UNIT_FLAG_PACIFIED);
        summon.SetImmuneToNPC(true);
        summon.ApplySpellImmune(TameBeast, IMMUNITY_DAMAGE, SPELL_SCHOOL_MASK_ALL, true);
        bool shouldRoot = ProtectRoot && !summon.HasUnitState(UNIT_STATE_ROOT);
        if (shouldRoot)
            summon.SetControlled(true, UNIT_STATE_ROOT);

        summon.m_Events.AddEventAtOffset([&summon, alreadyImmune, alreadyPacified, shouldRoot, originalReaction]
        {
            summon.ApplySpellImmune(TameBeast, IMMUNITY_DAMAGE, SPELL_SCHOOL_MASK_ALL, false);
            if (!alreadyPacified)
                summon.RemoveUnitFlag(UNIT_FLAG_PACIFIED);
            if (!alreadyImmune)
                summon.SetImmuneToNPC(false);
            if (shouldRoot)
                summon.SetControlled(false, UNIT_STATE_ROOT);
            summon.SetReactState(originalReaction);
        }, Milliseconds(ProtectDuration));
    }

    class StorageWorld : public WorldScript
    {
    public:
        StorageWorld() : WorldScript("hps_world", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP }) {}

        void OnAfterConfigLoad(bool reload) override
        {
            if (reload)
                return;

            Enabled = sConfigMgr->GetOption<bool>("HunterPetStorage.Enable", true);
            Deposits = sConfigMgr->GetOption<bool>("HunterPetStorage.AllowDeposits", MAX_PET_STABLES == 4);
            Announce = sConfigMgr->GetOption<bool>("HunterPetStorage.Announce", true);
            ProtectDuration = std::min(sConfigMgr->GetOption<uint32>("HunterPetStorage.ProtectDurationMs", 60000u),
                SummonLifetimeMs);
            ProtectRoot = sConfigMgr->GetOption<bool>("HunterPetStorage.ProtectRoot", true);
        }

        void OnStartup() override
        {
            uint32 scriptId = sObjectMgr->GetScriptId(TameScriptName);
            auto [begin, end] = sObjectMgr->GetSpellScriptsBounds(TameBeast);
            bool tameScriptReady = scriptId && std::any_of(begin, end,
                [scriptId](auto const& binding) { return binding.second == scriptId; });
            if (!Enabled)
                return;

            if (!tameScriptReady)
            {
                LOG_ERROR("module", "Hunter Pet Storage is closed because its Tame Beast script is not bound.");
                return;
            }

            StorageReady = bool(CharacterDatabase.Query(
                "SELECT COUNT(pet_name), COUNT(talent_spells), COUNT(claim_pet_number), COUNT(claim_started_at) "
                "FROM character_hunter_pet_storage WHERE 1 = 0"));
            if (!StorageReady)
                LOG_ERROR("module", "Hunter Pet Storage is closed because its character database schema is unavailable.");
        }
    };

    class StoragePlayer : public PlayerScript
    {
    public:
        StoragePlayer() : PlayerScript("hps_player", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_UPDATE }) {}

        void OnPlayerLogin(Player* player) override
        {
            if (!IsEnabled() || player->getClass() != CLASS_HUNTER)
                return;

            RefreshClaims(*player);
            if (Announce && Deposits)
                ChatHandler(player->GetSession()).SendSysMessage("Claude offers hunters 60 additional pet storage slots.");
        }

        void OnPlayerUpdate(Player* player, uint32 diff) override
        {
            StorageState* state = player->CustomData.Get<StorageState>(StateKey);
            if (!state || !state->claim.newPet)
                return;

            if (state->retryMs > diff)
            {
                state->retryMs -= diff;
                return;
            }

            state->retryMs = ClaimRetryMs;
            if (RecordAndConfirmClaim(*player, state->claim))
            {
                state->claim = {};
                ChatHandler(player->GetSession()).SendSysMessage("Claude has released the pet from storage.");
            }
        }
    };

    class StoredPetDetails : public PetScript
    {
    public:
        StoredPetDetails() : PetScript("hps_pet_details") {}

        void OnInitStatsForLevel(Guardian* guardian, uint8 /*level*/) override
        {
            Pet* pet = guardian->ToPet();
            if (!pet || pet->getPetType() != HUNTER_PET ||
                pet->GetUInt32Value(UNIT_CREATED_BY_SPELL) != TameBeast)
                return;

            Player* owner = pet->GetOwner();
            StorageState* state = owner ? owner->CustomData.Get<StorageState>(StateKey) : nullptr;
            if (state && state->taming && state->entry == pet->GetEntry())
            {
                pet->SetNativeDisplayId(state->display);
                pet->SetDisplayId(state->display);
                if (!state->training.name.empty())
                    pet->SetName(state->training.name);
            }
        }

        void OnCalculateMaxTalentPointsForLevel(Pet* pet, uint8 /*level*/, uint8& points) override
        {
            Player* owner = pet->GetOwner();
            StorageState* state = owner ? owner->CustomData.Get<StorageState>(StateKey) : nullptr;
            // The core initializes talents after attaching the new pet and before saving it.
            if (!state || !state->taming || state->claim.newPet ||
                owner->GetPet() != pet || pet->GetEntry() != state->entry || !pet->GetCharmInfo())
                return;

            state->claim.newPet = pet->GetCharmInfo()->GetPetNumber();
            RecordClaim(owner->GetGUID().GetCounter(), state->claim);

            pet->SetFreeTalentPoints(static_cast<uint8>(points * sWorld->getRate(RATE_TALENT_PET)));

            // Replay validated talents through the same path as the client. Repeat passes to allow prerequisites.
            std::istringstream spells(state->training.talentSpells);
            std::vector<uint32> savedSpells;
            for (uint32 spell; spells >> spell;)
                savedSpells.push_back(spell);

            bool learned;
            do
            {
                learned = false;
                for (uint32 spell : savedSpells)
                {
                    if (pet->HasSpell(spell))
                        continue;
                    if (TalentSpellPos const* talent = GetTalentSpellPos(spell))
                    {
                        owner->LearnPetTalent(pet->GetGUID(), talent->talent_id, talent->rank);
                        learned |= pet->HasSpell(spell);
                    }
                }
            } while (learned && pet->GetFreeTalentPoints());

            if (!state->training.actionBar.empty())
            {
                pet->GetCharmInfo()->LoadPetActionBar(state->training.actionBar);
                pet->CleanupActionBar();
            }
        }
    };

    class spell_hps_tame_stored_beast : public SpellScript
    {
        PrepareSpellScript(spell_hps_tame_stored_beast);

        SpellCastResult CheckOwner()
        {
            Unit* target = GetExplTargetUnit();
            StoredSummon* stored = target ? target->CustomData.Get<StoredSummon>(StateKey) : nullptr;
            return stored && stored->owner != GetCaster()->GetGUID() ? SPELL_FAILED_BAD_TARGETS : SPELL_CAST_OK;
        }

        void PrepareStoredTame(SpellEffIndex effect)
        {
            Player* player = GetCaster()->ToPlayer();
            Creature* target = GetHitCreature();
            StoredSummon* stored = target ? target->CustomData.Get<StoredSummon>(StateKey) : nullptr;
            if (!stored)
                return;

            StorageState* state = player ? player->CustomData.Get<StorageState>(StateKey) : nullptr;
            if (!state || stored->owner != player->GetGUID() || state->summon != target->GetGUID() ||
                state->map != target->GetMapId() || state->instance != target->GetInstanceId() || state->claim.newPet ||
                player->GetPetGUID())
            {
                PreventHitDefaultEffect(effect);
                return;
            }

            state->taming = true;
        }

        void CompleteStoredTame()
        {
            Player* player = GetCaster()->ToPlayer();
            StorageState* state = player ? player->CustomData.Get<StorageState>(StateKey) : nullptr;
            if (!state || !state->taming)
                return;

            state->taming = false;
            Pet* pet = player->GetPet();
            if (!pet || pet->GetEntry() != state->entry || !pet->GetCharmInfo())
                return;

            state->summon.Clear();
            // Fall back to recording the claim here if the core skipped pet talent initialization.
            state->claim.newPet = pet->GetCharmInfo()->GetPetNumber();
            if (RecordAndConfirmClaim(*player, state->claim))
                state->claim = {};
        }

        void Register() override
        {
            OnCheckCast += SpellCheckCastFn(spell_hps_tame_stored_beast::CheckOwner);
            OnEffectHitTarget += SpellEffectFn(spell_hps_tame_stored_beast::PrepareStoredTame, EFFECT_ALL,
                SPELL_EFFECT_TAMECREATURE);
            AfterHit += SpellHitFn(spell_hps_tame_stored_beast::CompleteStoredTame);
        }
    };
}

bool IsEnabled()
{
    return Enabled && StorageReady;
}

bool AllowDeposits()
{
    return IsEnabled() && Deposits;
}

bool HasPendingTame(Player& player)
{
    StorageState* state = player.CustomData.Get<StorageState>(StateKey);
    return state && state->claim.newPet;
}

void RefreshClaims(Player& player)
{
    if (!HasPendingTame(player))
        RecoverClaims(player);
}

void SummonStoredPet(Player& player, Creature& claude, uint8 slot, uint32 petNumber,
    uint32 entry, uint8 level, uint32 displayId, PetTraining training)
{
    PetStable const* stable = player.GetPetStable();
    if (player.GetPetGUID() || player.GetCharmGUID() || player.GetTemporaryUnsummonedPetNumber() ||
        (stable && (stable->CurrentPet || stable->GetUnslottedHunterPet())))
    {
        claude.Whisper("Stable your current pet before trying to tame a stored beast.", LANG_UNIVERSAL, &player);
        return;
    }

    CreatureTemplate const* info = sObjectMgr->GetCreatureTemplate(entry);
    if (!info || !info->IsTameable(player.CanTameExoticPets()) || level > player.GetLevel())
    {
        claude.Whisper("You can't tame this beast at your current level or with your current talents.", LANG_UNIVERSAL, &player);
        return;
    }

    auto* state = player.CustomData.GetDefault<StorageState>(StateKey);
    if (state->summon && state->map == player.GetMapId() && state->instance == player.GetInstanceId())
        if (Creature* previous = ObjectAccessor::GetCreature(player, state->summon))
            previous->DespawnOrUnsummon();

    float facing = player.GetOrientation();
    Position pos(player.GetPositionX() + 3.0f * std::cos(facing), player.GetPositionY() + 3.0f * std::sin(facing),
        player.GetPositionZ(), facing);
    TempSummon* summon = player.SummonCreature(entry, pos, TEMPSUMMON_TIMED_DESPAWN, SummonLifetimeMs, 0, nullptr, true);
    if (!summon)
    {
        claude.Whisper("I couldn't summon your beast. It is still in storage.", LANG_UNIVERSAL, &player);
        return;
    }

    summon->SetLevel(std::max<uint8>(level, 1));
    if (displayId && sCreatureDisplayInfoStore.LookupEntry(displayId))
        summon->SetDisplayId(displayId);
    summon->CustomData.Set(StateKey, new StoredSummon(player.GetGUID()));
    state->summon = summon->GetGUID();
    state->map = player.GetMapId();
    state->instance = player.GetInstanceId();
    state->entry = entry;
    state->display = summon->GetDisplayId();
    state->training = std::move(training);
    state->taming = false;
    state->claim = { slot, petNumber, 0 };
    ProtectSummon(*summon);
    claude.Whisper("Use Tame Beast when you're ready. I'll keep your slot until the tame is saved.", LANG_UNIVERSAL, &player);
}
}

void AddHunterPetStorageScripts()
{
    new HunterPetStorage::StorageWorld();
    new HunterPetStorage::StoragePlayer();
    new HunterPetStorage::StoredPetDetails();
    using HunterPetStorage::spell_hps_tame_stored_beast;
    RegisterSpellScript(spell_hps_tame_stored_beast);
}
