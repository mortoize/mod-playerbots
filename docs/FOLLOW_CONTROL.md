# Playerbot chat control and addclass follow mode

Queued chat commands retain the sender's captured access generation and session
epoch when copied into the command list. A new session or authorization change
still invalidates an old queued command. Whisper, party and raid commands use
the same check.

The `follow` shortcut removes autonomous RPG, grind, travel, explore, random
movement and automatic LFG/BG strategies from the non-combat engine. It also
discards old RPG/travel goals and stay/return positions. Outside combat and taxi
flight it cancels the previous movement, so the next action can follow the
master. Combat roles, encounter strategies, reaction strategies, equipment and
the master/group relationship remain intact.

An addclass bot with a game-client master starts in this follow mode after its
saved profile and any level/gear initialization have been applied. This also
handles profiles saved before the fix. Battleground logins retain their native
strategy setup. Other altbot logins and autonomous random bots keep their
existing behavior. Explicit `nc -follow,+new rpg,+grind` can still enable
autonomous behavior after login.

`playerbots bot addclass paladin` and the chat command `summon` belong to
Playerbots. The core GM command `.summon NAME` is a separate teleport route.

## Regression checks

`PlayerbotFollowCommandTest` runs in the core's `unit_tests` target. It exercises
the real command holder, engine strategy sets and follow configuration with the
core's in-process player/session fixture. It covers queue copies, session
replacement, saved autonomous profiles, combat/taxi movement, explicit return
to autonomous mode and a missing master.

Native acceptance must use a bot with an older saved profile, such as Silton:

1. Add the bot with `.playerbots bot addclass paladin`. Confirm its master and
   group through `.playerbots admin show name:Silton --detail ai`.
2. Verify it follows without an extra command and has no autonomous RPG/grind
   strategies in its non-combat set.
3. Use `stay`, move away, then use `follow` and `summon` through whisper, party
   and raid chat. Confirm the actions execute and the bot remains with the
   group. Use the Playerbots chat `summon` for this check.
4. Repeat after logout/login, then verify ordinary combat and a dungeon/raid
   encounter's required movement.

The unit tests do not establish native dungeon/raid gameplay acceptance.
