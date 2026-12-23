# Credits

## Independent maintenance

Derived from [mod-playerbots/mod-playerbots](https://github.com/mod-playerbots/mod-playerbots); its authors and earlier project lineage retain their credits.

Mortoize maintains the own changes, publication tooling and repository identity.
Original AUTHORS, copyright headers, licences, Git author history and bundled component notices are preserved.

## Original Playerbots lineage

The original work includes [IKE3's Playerbots](https://github.com/ike3/mangosbot),
[ZhengPeiRu21](https://github.com/ZhengPeiRu21/mod-playerbots), [celguar](https://github.com/celguar/mangosbot-bots),
and the [mod-playerbots maintainers and contributors](https://github.com/mod-playerbots/mod-playerbots).
Original notices and author history remain intact alongside the own changes.

## Cooperative PvE support data

Spell-family identity data is adapted from [Mortoize's RaidCooldowns-WOTLK](https://github.com/mortoize/RaidCooldowns-WOTLK)
at commit `2de055fd5ff716414fc0077fc9bbc5dc804c6906`, `Abilities.lua` and `TankDefense.lua`.
Copyright (c) 2026 KAISER, Laszlo (Mortoize). The original MIT notice is preserved in
[RaidCooldowns-MIT.txt](docs/credits/RaidCooldowns-MIT.txt). The own core supplies live spell rules and cooldowns.
The support catalog has no client addon dependency.

Native cast, channel, heal, mana and cooldown behavior is referenced from the paired own
[AzerothCore snapshot](https://github.com/mortoize/azerothcore-wotlk/tree/0f6350f552cd8d99d011cc7df4dc2b5d05556c29).
The original GPL notices remain. Exact source paths, symbols and independently implemented module adapters
are recorded in [the provenance manifest](docs/cooperative-pve-provenance.json).

Instance selector identities, encounter states, native save formats and random-dungeon category semantics
also reference that paired core. The independently written observers, objective evaluator and coverage checks
retain the original distinction between boss states, event gates and counters. Native references and source hashes
are recorded in `data/pve/instances.json`; objective selection is recorded in `data/pve/objectives.json`.

Run, boot and operation IDs use the existing Boost.UUID dependency (Boost 1.90.0, Boost Software License 1.0).
No Boost source is copied into the module; the installed library retains its original notices.
