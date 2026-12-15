# Hunter Pet Storage

## Expanded stable masters

On the expanded core, Claude defaults to withdrawals only. Keep
`HunterPetStorage.Enable = 1` to recover legacy snapshots and pending claims.
Set `HunterPetStorage.AllowDeposits = 1` explicitly to retain the old deposit
service. Stock four-slot builds continue to accept deposits by default.
This setting is read at startup. The login advertisement requires deposits.

For new pets, speak to a stable master. The fork's default
`HunterStable.Mode = 1` in worldserver.conf unlocks 16 places per native price
tier. Four purchases unlock 64 total. The original client shows up to four
companions per page. Use the directory to jump to a page, call a pet directly,
or open the stable window. A direct swap keeps the native pet record.

Claude's records remain separate. To move a companion, make room in the native
stable, withdraw from Claude as below and stable the recovered pet. Check its
appearance, action bar and talents after relogging. A legacy withdrawal still
requires taming. No bulk conversion or deletion is performed. A full Claude
collection plus four previously stabled pets fits in 64 places. Keep any
additional current pet in mind during transfers.

## Legacy storage

When deposits are enabled, Claude offers each hunter **60 storage slots** in addition to the native stable. The unmodified WotLK client shows
three pages of 20 slots. Slots 19 and 20 from older installations retain their original positions and are selectable.

## Store and withdraw

1. Speak to Claude with your hunter pet active and choose **Store Current Pet**. Claude records the beast before
   removing the active pet.
2. To withdraw, stable your current or dismissed hunter pet, open Claude's storage, and choose the stored slot.
   The stored beast appears nearby, visible to you, for up to five minutes. Exotic beasts still require Beast Mastery.
3. Cast **Tame Beast**. A failed or interrupted tame leaves the stored record available. A successful tame frees
   the slot once the new pet appears in the character database.

New deposits carry the pet's name, native appearance, talents, and action bar. The core reapplies talent ranks
the newly tamed pet still qualifies for and clears action-bar spells the pet cannot use. Earlier snapshots lack
talent records and may lack the pet's custom name or display. Claude uses the beast's default name and display in
those cases. The beast appears at its stored level, and the core applies its normal tame-level rules, health,
and happiness when creating the new pet.

If a confirmed tame is still saving, the slot is marked **Withdrawal pending**. The module retries during the
session and reconciles saved claims when the hunter logs in or opens storage. An incomplete claim with no matching
native pet becomes retryable after five minutes. If a database failure prevents recording the claim while the native pet save succeeds, the snapshot can still
appear alongside the new pet.

## Install or upgrade

The module targets the current AzerothCore WotLK module loader and the world schema with
`creature_template_model`. The changes were developed against the playerbots core at `03fe79587`.

1. Back up the character database and stop worldserver before upgrading. Replace the old module directory with
   this version at `modules/mod-hunter-pet-storage` so the core discovers its loader and SQL.
2. Rebuild worldserver. Apply the migrations through AzerothCore's database updater, or run the files in each
   `data/sql/db-*` directory in filename order against the corresponding database.
3. Restart worldserver. For a fresh install, spawn Claude (entry `991000`) wherever you want him. Existing Claude
   spawns and model choices are adopted in place. If another NPC or orphan spawn/model uses that entry, the
   installer skips creating Claude. Check the entry and resolve the conflict before spawning him.
4. Adjust `hunter_pet_storage.conf` in the server's module configuration directory. Enable, login announcements,
   protection duration, and rooting are read at startup. Protection defaults to 60 seconds. A duration of zero
   disables protection.

Existing character rows are upgraded in place. For a local acceptance check, fill slots 18–21 and 59–60, then
check navigation, a full deposit rejection, an interrupted tame, and a successful tame followed by relogging.
Also try withdrawing with a dismissed pet or an exotic beast without Beast Mastery. With a named, trained pet,
verify appearance, talents, and action bar after relogging.

## Credits

Theolin created the module for AzerothCore with coding assistance from Claude AI and ChatGPT.

## Fork settings and staging checks

Set `HunterStable.Mode` in worldserver.conf and restart the updated core.

| Mode | New capacity |
|---|---|
| 0 | Original four single purchases. Keep previously expanded pages. |
| 1 (default) | Four 16-place purchases through the stable master's conversation. |
| 2 | All 64 places free on first access. |

Mode 1 reads StableSlotPrices.dbc entries 1 through 4. On the reference build
the prices are 5 silver, 5 gold, 50 gold and 150 gold. Existing paid counts
0, 1, 2, 3 and 4 become 0, 16, 32, 48 and 64 on access. The normal character
save persists the expanded count. The stock client button cannot display
block pricing, so confirm purchases in gossip. The mobile stable spell only
shows the first four places. Use a stable master for the full directory.

**Rollback warning.** Before testing, back up all character tables and use a
disposable realm. Never run an older four-slot core against characters with
expanded pets. Its hunter save cleanup can delete pets in slots above four.
Changing to mode 0 on the expanded core keeps existing pages. Restoring an old
binary requires a compatible character backup or a reviewed conversion.

Before enabling on an existing realm check for conflicting custom slot use
and duplicates. These read-only counts should all be zero on a stock realm.

```sql
SELECT COUNT(*) FROM characters WHERE stable_slots > 4;
SELECT COUNT(*) FROM character_pet WHERE slot BETWEEN 5 AND 99 OR slot > 100;
SELECT COUNT(*) FROM (
  SELECT owner, slot FROM character_pet WHERE slot BETWEEN 1 AND 4
  GROUP BY owner, slot HAVING COUNT(*) > 1
) AS conflicts;
```

On a staging copy, test every prior paid count, insufficient gold, an exact
balance and repeated clicks. Verify the balance and capacity after relog.
Test slots 1, 4, 5, 16, 17, 63 and 64 with the original client. Check both
swap directions, dismissal, dead pets, exotic eligibility, a full page,
changing NPCs, stale menu selections, remote stable use and relogging.
Compare pet numbers, names, XP, spells, talents, happiness and action bars.
Check two hunters concurrently and repeat with Playerbots enabled. Confirm
Claude's pending claims still resolve with deposits disabled. These gameplay
checks remain pending until the fork has been built and exercised.
