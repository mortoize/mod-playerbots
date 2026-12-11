# Public encounter mechanics

The companion PlayerBots core fork provides `PublicEncounterHazards.h`. Publishers
mark a specific generated instance with `SetCustomEncounterMode` and publish only
mechanics already telegraphed to players. Unmarked instances retain native strategy
selection.

In a marked instance, automatic instance strategy selection removes native map
strategies and enables the existing `avoid aoe` strategy. A mode transition refreshes
the selection once. On exit, the prior combat/noncombat avoidance settings are
restored and native routing still honors `Playerbots.ApplyInstanceStrategies`.
Ordinary combat, healing, tanking and target selection continue.
The AoE avoidance action also checks public circle/cone geometry, including the
warning period before damage. It searches nearby collision-valid destinations outside
all currently announced hazards and uses normal movement/pathfinding. It does not
teleport or read the encounter's seed, HP phase thresholds or future ability list.

When no custom instance or hazard exists, core registry reads use an empty fast
path. Active hazard buckets are bounded. Publishers remove state on reset and
teardown, and map destruction provides final cleanup. Avoidance can still fail when
rooted, in a vehicle or when no reachable safe destination exists; encounter loadout
validation must keep movement mechanics fair for the group and room.

Build this branch against the companion **Playerbot** core, not vanilla AzerothCore.
Validate generated encounters with a tank/healer/DPS bot group and check an ordinary
native dungeon afterwards. Core tests cover public geometry and identity isolation;
client playtesting is still required for route quality and encounter balance.
