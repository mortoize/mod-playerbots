# Valithria and Lich King repair candidate

Valithria now has shared stable outside/portal healer roles, owned portal claims and native direct/HoT healing
against the friendly dragon. Outside coverage is rechecked at portal click; human presence is not assumed to be
healing coverage. One outside healer is retained in 10-player mode, two in25-player mode, capped to leave a portal
healer when possible. A single physical healer stays outside. Existing support effects remain.

LK uses shared phase/MT/add-tank/add ownership, sphere shooters, Infest targets, plague deadlines and Vile slots.
Actual tank victims and a nominated human MT are respected. Loose adds have an assigned pickup owner; no AoE
taunt steals another tank's pack. Native plague cures wait for delivery/isolation with fresh distance/deadline
checks; class cures, horror stun/Enrage fallback and room roles use normal native actions. Defile escape and winter
staging cannot be starved by nonurgent spells. Checked movement refuses unsafe fallback points. Val'kyr markers
do not overwrite the Raging skull and exclude healers/tanks from chase assignments.

Verification: native build/link and75 combined targeted tests passed; the full core suite passed 7190 cases and all
158 mandatory regressions, with 5479 skips/1 disabled reported separately.18 ICC policies passed under ASan/UBSan.
Actual client encounter acceptance is pending. No live restart/deployment accompanies this branch.

Acceptance should use normal ICC 10 first, without GM mode: mixed/all-same-class healer compositions, a sole healer,
portal expiry/ownership and a friendly Valithria IN_PROGRESS; LK human/bot MT swap or death, loose horror ownership,
plague carrier delivery versus nearby players, late cure, winter staging/spheres, Defile escape, room interrupt and
Val'kyr ownership. Repeat affected normal/heroic and25-player paths after the initial 10-player acceptance.

The branch also registers generic controlled-character persistence for Native Trade. Bot-system accounts and
managed characters are refused for whole-character ownership transfer. This does not bypass REAL_PLAYER/SelfBot
protection or change marketplace settlement.
