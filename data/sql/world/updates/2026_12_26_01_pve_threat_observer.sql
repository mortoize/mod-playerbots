-- Observe native hunter/rogue mechanics without replacing their core scripts.
DELETE FROM `spell_script_names`
WHERE `ScriptName` IN ('playerbots_support_threat_source', 'playerbots_support_threat_proc');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(34477, 'playerbots_support_threat_source'),
(57934, 'playerbots_support_threat_source'),
(35079, 'playerbots_support_threat_proc'),
(57933, 'playerbots_support_threat_proc'),
(59628, 'playerbots_support_threat_proc');
