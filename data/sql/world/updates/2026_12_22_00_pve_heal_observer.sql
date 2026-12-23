-- Keep every existing core spell script. Replace only this module's own binding.
DELETE FROM `spell_script_names` WHERE `ScriptName` = 'playerbots_support_heal_observer';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(-633, 'playerbots_support_heal_observer');
