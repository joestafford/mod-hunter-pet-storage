CREATE TABLE IF NOT EXISTS `character_hunter_pet_storage` (
  `player_guid` int(10) unsigned NOT NULL,
  `pet_number` int(10) unsigned NOT NULL,
  `slot_id` tinyint(3) unsigned NOT NULL,
  `entry` int(10) unsigned NOT NULL,
  PRIMARY KEY (`player_guid`,`slot_id`),
  KEY `pet_number` (`pet_number`)
);