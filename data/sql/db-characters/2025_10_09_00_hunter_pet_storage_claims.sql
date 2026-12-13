-- Existing slot IDs and snapshots remain in place.
SET @hps_sql := IF(EXISTS (
  SELECT 1 FROM information_schema.columns
  WHERE table_schema = DATABASE() AND table_name = 'character_hunter_pet_storage' AND column_name = 'pet_name'
), 'SELECT 1', 'ALTER TABLE character_hunter_pet_storage ADD pet_name VARCHAR(21) NOT NULL DEFAULT ''''');
PREPARE hps_stmt FROM @hps_sql;
EXECUTE hps_stmt;
DEALLOCATE PREPARE hps_stmt;

SET @hps_sql := IF(EXISTS (
  SELECT 1 FROM information_schema.columns
  WHERE table_schema = DATABASE() AND table_name = 'character_hunter_pet_storage' AND column_name = 'claim_pet_number'
), 'SELECT 1', 'ALTER TABLE character_hunter_pet_storage ADD claim_pet_number INT UNSIGNED NOT NULL DEFAULT 0');
PREPARE hps_stmt FROM @hps_sql;
EXECUTE hps_stmt;
DEALLOCATE PREPARE hps_stmt;

SET @hps_sql := IF(EXISTS (
  SELECT 1 FROM information_schema.columns
  WHERE table_schema = DATABASE() AND table_name = 'character_hunter_pet_storage' AND column_name = 'claim_started_at'
), 'SELECT 1', 'ALTER TABLE character_hunter_pet_storage ADD claim_started_at BIGINT UNSIGNED NOT NULL DEFAULT 0');
PREPARE hps_stmt FROM @hps_sql;
EXECUTE hps_stmt;
DEALLOCATE PREPARE hps_stmt;

SET @hps_sql := IF(EXISTS (
  SELECT 1 FROM information_schema.columns
  WHERE table_schema = DATABASE() AND table_name = 'character_hunter_pet_storage' AND column_name = 'talent_spells'
), 'SELECT 1', 'ALTER TABLE character_hunter_pet_storage ADD talent_spells VARCHAR(512) NOT NULL DEFAULT ''''');
PREPARE hps_stmt FROM @hps_sql;
EXECUTE hps_stmt;
DEALLOCATE PREPARE hps_stmt;
