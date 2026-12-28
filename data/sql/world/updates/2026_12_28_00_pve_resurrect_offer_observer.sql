-- Observe only newly landed native party-resurrection requests; preserve other scripts.
DELETE FROM `spell_script_names`
WHERE `ScriptName` = 'playerbots_party_resurrect_offer_observer'
  AND `spell_id` IN (-2006,-2008,-7328,-20484,-50769);
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(-2006, 'playerbots_party_resurrect_offer_observer'),
(-2008, 'playerbots_party_resurrect_offer_observer'),
(-7328, 'playerbots_party_resurrect_offer_observer'),
(-20484, 'playerbots_party_resurrect_offer_observer'),
(-50769, 'playerbots_party_resurrect_offer_observer');
