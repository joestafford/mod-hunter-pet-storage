// HunterPetStorage_spell.cpp - protection window for spawned beasts (prevents grief kills while taming)

#include "ScriptMgr.h"
#include "Player.h"
#include "Creature.h"
#include "Config.h"
#include "GameTime.h"
#include "ObjectAccessor.h"
#include "SharedDefines.h"
#include "HunterPetStorage.h"

#include <unordered_map>
#include <vector>
#include <cstdint>

// We track protected creatures by a lightweight integer key to avoid hashing ObjectGuid types.
// Key = creature GUID counter (low part).
namespace
{
    using GuidKey = uint64_t;

    struct ProtectEntry
    {
        ObjectGuid creatureGuid;  // the spawned beast
        ObjectGuid ownerPlayer;   // hunter who clicked Claude
        uint32     expiresAtMs;   // protection end time
        bool       rooted;        // whether we rooted it during protection
    };

    // creatureGuidCounter -> entry
    std::unordered_map<GuidKey, ProtectEntry> s_protected;

    inline GuidKey KeyFrom(Creature* c) { return c ? static_cast<GuidKey>(c->GetGUID().GetCounter()) : 0; }

    inline uint32 GetProtectMs()
    {
        // default 60 seconds if not set in worldserver.conf
        return sConfigMgr->GetOption<uint32>("HunterPetStorage.ProtectDurationMs", 60000u);
    }

    inline bool GetProtectRoot()
    {
        // default true: keep it in place to avoid wandering out of range
        return sConfigMgr->GetOption<bool>("HunterPetStorage.ProtectRoot", true);
    }

    inline void ApplyProtectionFlags(Creature* c, bool root)
    {
        if (!c) return;

        // Passive behavior and pacified (won't attack back)
        c->SetReactState(REACT_PASSIVE);
        c->AttackStop();
        c->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PACIFIED);

        // 1) Make it IMMUNE to NPC damage so random mobs can't kill it
        c->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_NPC);

        // 2) Make it IMMUNE to ALL DAMAGE (melee + spell) — but NOT immune to player spells in general.
        //    This keeps Tame Beast castable while making all damage do 0.
        c->ApplySpellImmune(0, IMMUNITY_DAMAGE, SPELL_SCHOOL_MASK_ALL, true);

        // Optional: root in place
        if (root)
            c->AddUnitState(UNIT_STATE_ROOT);
    }

    inline void RemoveProtectionFlags(Creature* c, bool rooted)
    {
        if (!c) return;

        // Remove damage immunity and NPC immunity
        c->ApplySpellImmune(0, IMMUNITY_DAMAGE, SPELL_SCHOOL_MASK_ALL, false);
        c->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PACIFIED | UNIT_FLAG_IMMUNE_TO_NPC);

        if (rooted)
            c->ClearUnitState(UNIT_STATE_ROOT);

        // restore normal wild behavior
        c->SetReactState(REACT_AGGRESSIVE);
    }
}

// Public helper called from HunterPetStorage.cpp after the clone is spawned
void HPS_ProtectSpawnedClone(Player* player, Creature* creature)
{
    if (!player || !creature)
        return;

    const uint32 nowMs = GameTime::GetGameTimeMS().count();
    const uint32 durMs = GetProtectMs();
    const bool   root = GetProtectRoot();

    ApplyProtectionFlags(creature, root);

    ProtectEntry entry;
    entry.creatureGuid = creature->GetGUID();
    entry.ownerPlayer = player->GetGUID();
    entry.expiresAtMs = nowMs + durMs;
    entry.rooted = root;

    s_protected[KeyFrom(creature)] = entry;
}

// WorldScript: expire protections and restore creatures when the window ends
class HPS_Protect_World : public WorldScript
{
public:
    HPS_Protect_World() : WorldScript("HPS_Protect_World") {}

    void OnUpdate(uint32 /*diff*/) override
    {
        if (s_protected.empty())
            return;

        const uint32 nowMs = GameTime::GetGameTimeMS().count();
        std::vector<GuidKey> toErase;
        toErase.reserve(s_protected.size());

        for (auto const& kv : s_protected)
        {
            ProtectEntry const& p = kv.second;
            if (p.expiresAtMs > nowMs)
                continue;

            // Use the owner player (if online) as the lookup context to find the creature
            if (Player* owner = ObjectAccessor::FindPlayer(p.ownerPlayer))
            {
                if (Creature* c = ObjectAccessor::GetCreature(*owner, p.creatureGuid))
                    RemoveProtectionFlags(c, p.rooted);
            }

            toErase.push_back(kv.first);
        }

        for (GuidKey k : toErase)
            s_protected.erase(k);
    }
};

void AddSC_HunterPetStorage_spell()
{
    new HPS_Protect_World();
}
