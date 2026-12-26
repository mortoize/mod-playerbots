-- Preserve spell_dru_innervate and every other core/third-party binding.
DELETE FROM `spell_script_names` WHERE `ScriptName` = 'playerbots_support_aura_observer';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(29166, 'playerbots_support_aura_observer');
