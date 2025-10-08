-- Ensure Claude (entry 991000) uses display/model 1349
SET @Entry := 991000;
UPDATE creature_template
SET modelid1 = 1349
WHERE entry = @Entry;
