-- Hunter Pet Storage: add missing columns compatibly (no IF NOT EXISTS)

-- level
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'level');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `level` TINYINT UNSIGNED NOT NULL DEFAULT 1',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- display_id
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'display_id');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `display_id` INT UNSIGNED NOT NULL DEFAULT 0',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- health
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'health');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `health` INT UNSIGNED NOT NULL DEFAULT 0',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- mana
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'mana');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `mana` INT UNSIGNED NOT NULL DEFAULT 0',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- happiness
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'happiness');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `happiness` INT UNSIGNED NOT NULL DEFAULT 0',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- action_bar
SET @col := (SELECT COUNT(*) FROM information_schema.columns
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND column_name = 'action_bar');
SET @sql := IF(@col = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD COLUMN `action_bar` VARCHAR(255) NOT NULL DEFAULT ''''',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;

-- index on pet_number
SET @idx := (SELECT COUNT(*) FROM information_schema.statistics
             WHERE table_schema = DATABASE()
               AND table_name = 'character_hunter_pet_storage'
               AND index_name = 'idx_pet_number');
SET @sql := IF(@idx = 0,
  'ALTER TABLE `character_hunter_pet_storage` ADD INDEX `idx_pet_number` (`pet_number`)',
  'SELECT 1');
PREPARE stmt FROM @sql; EXECUTE stmt; DEALLOCATE PREPARE stmt;
