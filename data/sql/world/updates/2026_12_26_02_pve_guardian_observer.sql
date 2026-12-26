-- Keep all core/third-party bindings. DSac remains native; only assigned DG cancels its own redirect.
DELETE FROM `spell_script_names`
WHERE `spell_id` = 64205 AND `ScriptName` = 'playerbots_support_aura_observer';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(64205, 'playerbots_support_aura_observer');
