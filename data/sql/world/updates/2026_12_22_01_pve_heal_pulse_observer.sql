-- Preserve every core/third-party binding; replace only this module's own observer.
DELETE FROM `spell_script_names` WHERE `ScriptName` = 'playerbots_support_heal_pulse_observer';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(44203, 'playerbots_support_heal_pulse_observer'),
(44205, 'playerbots_support_heal_pulse_observer'),
(44206, 'playerbots_support_heal_pulse_observer'),
(44207, 'playerbots_support_heal_pulse_observer'),
(44208, 'playerbots_support_heal_pulse_observer'),
(48444, 'playerbots_support_heal_pulse_observer'),
(48445, 'playerbots_support_heal_pulse_observer'),
(64844, 'playerbots_support_heal_pulse_observer');
