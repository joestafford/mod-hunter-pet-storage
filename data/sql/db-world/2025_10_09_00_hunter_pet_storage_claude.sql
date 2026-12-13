-- Adopt an existing Claude with the original script binding, or install a fresh template.
-- An unrelated template or orphan model at 991000 blocks fresh installation at that ID.
START TRANSACTION;

INSERT INTO creature_template
  (entry, name, subname, minlevel, maxlevel, faction, npcflag, BaseAttackTime, RangeAttackTime, unit_class, type, ScriptName)
SELECT 991000, 'Claude', 'Hunter Pet Storage', 80, 80, 35, 1, 2000, 2000, 1, 7, 'npc_hunter_pet_storage'
WHERE NOT EXISTS (SELECT 1 FROM creature_template WHERE entry = 991000)
  AND NOT EXISTS (SELECT 1 FROM creature_template_model WHERE CreatureID = 991000)
  AND NOT EXISTS (SELECT 1 FROM creature WHERE id1 = 991000 OR id2 = 991000 OR id3 = 991000);

INSERT INTO creature_template_model (CreatureID, Idx, CreatureDisplayID, DisplayScale, Probability)
SELECT 991000, 0, 1349, 1, 1
FROM creature_template
WHERE entry = 991000 AND ScriptName = 'npc_hunter_pet_storage'
  AND NOT EXISTS (SELECT 1 FROM creature_template_model WHERE CreatureID = 991000);

INSERT INTO spell_script_names (spell_id, ScriptName)
SELECT 1515, 'spell_hps_tame_stored_beast'
WHERE NOT EXISTS (
  SELECT 1 FROM spell_script_names WHERE spell_id = 1515 AND ScriptName = 'spell_hps_tame_stored_beast'
);

COMMIT;
