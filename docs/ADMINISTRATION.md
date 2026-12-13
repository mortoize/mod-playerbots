# Account access and managed bot administration

Playerbots.Use (RBAC permission 100002) grants normal accounts control of bots.
Game masters (security 2+) bypass this flag, including with GM mode off.
New permissions have no normal-account default grants. Fake bot sessions never
provide a human account entitlement. Unknown session provenance fails closed.

## Access commands

In game, `.playerbots access status` privately reports the caller's own access
and the separate module-enabled state. It works without the Use flag.
Game masters and the local console can specify an offline account by account
name or `id:123`:

```
.playerbots access status ACCOUNT
.playerbots access grant ACCOUNT --request-id support-123
.playerbots access revoke ACCOUNT --request-id support-124
.playerbots access operation OPERATION_ID
```

Only a strictly higher current rank can change a target account. A globally
higher target rank remains protected. An explicit local console principal is the
exception. SOAP retains the core security-3 login requirement; RA is an
authenticated account, not a local console. Remote mutations require a request
ID (1-64 ASCII letters, digits, dot, underscore, colon or hyphen).

Grant never overwrites a deny. Revoke removes only a granted row for this realm;
global/inherited access, denies and other realms remain. Commands say when access
remains effective. Native RBAC changes also refresh the access cache. Revocation
blocks new control immediately and initiates audited cleanup, allowing the
current combat up to 30 seconds before detaching. Database failures remain
visible as interrupted/reconciling operations, not successful saves.

## Bot inventory

Every command below starts with `.playerbots admin` in game. Omit the leading dot
in SOAP/console commands. They require a current GM rank, not merely Playerbots.Use.

```
.playerbots admin summary --format json
.playerbots admin list --type random --state offline --page-size 50 --format json
.playerbots admin list --cursor CURSOR --format json
.playerbots admin show guid:123 --detail ai --format json
.playerbots admin history --bot guid:123 --page-size 50 --format json
.playerbots admin operation OPERATION_ID --format json
```

Selectors are `guid:NUMBER` or `name:NAME`. Inventory includes offline random,
addclass, previously verified alt and SelfBots. Other account characters require
`--include-candidates` and remain explicitly unverified. A normal human character
is never converted into a bot just because it appears in the inventory.

Filters: `type`, `state`, `account`, `master`, `name`, `class`, `faction`,
`level-min`, `level-max`, `map`, `zone`, `held`, `sort`. Use `--key value` or
`--key=value`. Pages default to 20 text/50 JSON rows, max 100; immutable cursors
expire after 60 seconds and are bound to actor and realm. Limits are 16 snapshots
per actor and 64 per realm, with JSON responses bounded to 128 KiB. History has a
10,000-row snapshot limit; narrow by bot when SNAPSHOT_TOO_LARGE is returned.
These cache deadlines do not expire durable holds or account access.

## Mutations

```
.playerbots admin hold guid:123 --reason "GM investigation" --request-id ticket-1
.playerbots admin unhold guid:123 --request-id ticket-2
.playerbots admin login guid:123 --request-id ticket-3
.playerbots admin login guid:123 --master name:OWNER --request-id ticket-4
.playerbots admin logout guid:123 --request-id ticket-5
.playerbots admin assign guid:123 --master name:OWNER --request-id ticket-6
.playerbots admin release guid:123 --request-id ticket-7
.playerbots admin summon guid:123 --to name:OWNER --request-id ticket-8
.playerbots admin revive guid:123 --request-id ticket-9
.playerbots admin resetai guid:123 --request-id ticket-10
.playerbots admin selfoff guid:123 --request-id ticket-11
```

Holds persist across restarts and block all fake login paths. Unhold never logs a
bot in. Login preserves existing character gear/talents/progress. Assignment
requires an eligible online human master and does not steal a bot or convert a
party into a raid. Random bots may return to autonomous operation; release of an
alt/addclass bot saves and logs it out. Summon is limited to open-world locations.
Revive restores 50% health without resurrection sickness. Resetai is a soft
runtime reset preserving configured strategies and character progress. Real
human sessions are protected; only explicit SelfBot AI shutdown is allowed, and
the human remains connected.

## Durable operations and saves

JSON replies use schemaVersion 1, string identifiers and UTC timestamps. Domain
errors have `ok:false`; authentication/transport/core-parser SOAP faults retain
native behavior. An accepted mutation has a durable operation ID; query it for
status and audit events. Operation details include authoritative `saveReceipts`
for character/pet and AI batches (`null` means a failed read, not absence). Request keys bind actor + realm + request ID. Exact
retries return the original operation; changed payloads return REQUEST_ID_CONFLICT.
Changing output format does not change the domain payload.

Queued work rechecks current rank, account binding, character incarnation,
session and AI instance. Queue start/short operations have 30-second deadlines;
login/logout/drain and hold completion have 120 seconds. Holds require their
control write within 30 seconds. Limits are 256 realm/16 actor pending requests,
one conflicting mutation per bot, and at most eight starts per 50 ms.

Tracked fake logout keeps an owned, detached session until character, pet and AI
batches are acknowledged. Character transactions lock and verify account +
incarnation before writes. Immutable batches retry only after a successful
receipt-absence read, at 1/5/15/60-second backoff. AI profiles carry incarnation
metadata so reused GUIDs do not load a previous character's managed profile.
A database failure can leave an interrupted operation requiring attention.
Restart never blindly replays gameplay; inspect operation/history and reconcile
with current state. Cross-database exactly-once execution is not promised.

Apply the paired core auth/character migrations and this module's
`2026_12_13_00_admin_management.sql` before startup. The core essential settings
source remains persisted even if optional player settings are disabled. Keep
schema changes additive; before an older-image rollback, disable DM/PB and drain
managed sessions. Never drop the audit/control/receipt tables as rollback.
