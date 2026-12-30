/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GroupSupportAi.h"

#include "Group.h"
#include "GroupSupportMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotTextMgr.h"
#include "PveCommand.h"
#include "SupportCapability.h"
#include "SupportExecutionPolicy.h"
#include "SupportNames.h"
#include "Util.h"

namespace PlayerbotPve
{
namespace
{
SupportTask const* CurrentTask(PlayerbotAI& ai)
{
    auto const& state = ai.GetSupportState();
    auto const& intent = state.Intent();
    return intent && intent->Origin == ExecutionOrigin::AssignedTask && state.Reservations()
               ? state.Reservations()->Find(intent->Token)
               : nullptr;
}
}  // namespace

Event AssignedSupportDueTrigger::Check()
{
    auto const& intent = botAI->GetSupportState().DueIntent();
    if (!sPlayerbotAIConfig.GroupSupportEnabled || !intent)
        return Event();
    Event event(getName());
    event.SetExecutionIntent(intent);
    return event;
}

void GroupSupportStrategy::InitTriggers(std::vector<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("assigned support due", {NextAction("assigned support cast", ACTION_RAID)}));
    triggers.push_back(new TriggerNode("pve entry muster", {NextAction("pve entry muster", 4.0f)}));
    // Verified quiet cohort steps follow provisioning and precede optional party buff cycles.
    // The route observer still stops every member for physical health deficits or native hazards.
    triggers.push_back(new TriggerNode("pve route approach", {NextAction("pve route approach", 22.0f)}));
    triggers.push_back(new TriggerNode("pve nexus opening", {NextAction("pve nexus opening", 23.0f)}));
    triggers.push_back(new TriggerNode("pve opening pull", {NextAction("pve opening pull", 21.5f)}));
    triggers.push_back(new TriggerNode("pve prepare water", {NextAction("pve prepare water", 25.0f)}));
    triggers.push_back(new TriggerNode("pve supply water", {NextAction("pve supply water", 24.0f)}));
    triggers.push_back(new TriggerNode("pve prepare food", {NextAction("pve prepare food", 23.5f)}));
    triggers.push_back(new TriggerNode("pve supply food", {NextAction("pve supply food", 23.0f)}));
}

bool AssignedSupportCastAction::isUseful()
{
    return sPlayerbotAIConfig.GroupSupportEnabled && CurrentTask(*botAI) &&
           SupportExecutionPolicy::CheckScope(*botAI).Allowed;
}

uint32 AssignedSupportCastAction::GetSupportSpellId()
{
    auto const* task = CurrentTask(*botAI);
    return task ? KnownSupportSpell(*bot, task->Family) : 0;
}

Unit* AssignedSupportCastAction::GetTarget()
{
    auto const* task = CurrentTask(*botAI);
    if (!task || !task->TargetGuid)
        return nullptr;
    Unit* target = ObjectAccessor::GetUnit(*bot, ObjectGuid(task->TargetGuid));
    if (task->TargetSessionEpoch && (!target || !target->IsPlayer() || !target->ToPlayer()->GetSession() ||
                                     target->ToPlayer()->GetSession()->GetSessionEpoch() != task->TargetSessionEpoch))
        return nullptr;
    return target && target->GetMap() == bot->GetMap() && bot->InSamePhase(target) ? target : nullptr;
}

bool AssignedSupportCastAction::isPossible()
{
    auto const* task = CurrentTask(*botAI);
    auto const* definition = task ? FindSupportAbility(task->Family) : nullptr;
    if (!definition || definition->Mode == AbilityMode::Item || definition->Mode == AbilityMode::SelfResurrection)
        return false;
    Unit* target = GetTarget();
    auto spell = GetSupportSpellId();
    if (definition->Mode == AbilityMode::Resurrection &&
        (!target || !target->IsPlayer() || target->IsAlive() || target->ToPlayer()->isResurrectRequested() ||
         target->ToPlayer()->HasPreventResurectionAura()))
        return false;
    return spell && target && SupportExecutionPolicy::AllowSpell(*botAI, spell, target) &&
           botAI->CanCastSpell(spell, target);
}

bool AssignedSupportCastAction::Execute(Event)
{
    if (!isUseful() || !isPossible())
        return false;
    auto spell = GetSupportSpellId();
    Unit* target = GetTarget();
    return spell && target && botAI->CastSpell(spell, target);
}

bool PveCommandAction::Execute(Event event)
{
    auto const authority = botAI->GetSupportState().Intent();
    if (!authority || authority->Origin != ExecutionOrigin::AuthorizedManual ||
        !SupportExecutionPolicy::CheckScope(*botAI).Allowed)
        return false;
    Player* issuer = ObjectAccessor::FindConnectedPlayer(ObjectGuid(authority->IssuerGuid));
    if (!issuer)
        return false;
    auto localized = [](std::string key, std::string fallback, std::map<std::string, std::string> placeholders = {})
    {
        return PlayerbotTextMgr::instance().GetBotTextOrDefault(std::move(key), std::move(fallback),
                                                                std::move(placeholders));
    };
    auto reply = [&](std::string key, std::string fallback, std::map<std::string, std::string> placeholders = {})
    { bot->Whisper(localized(std::move(key), std::move(fallback), std::move(placeholders)), LANG_UNIVERSAL, issuer); };
    auto reasonText = [&](SupportReason reason) {
        return localized("pve_reason_" + std::to_string(static_cast<unsigned>(reason)),
                         std::string(SupportName(reason)));
    };
    auto command = ParsePveCommand(event.getParam());
    auto& support = botAI->GetSupportState();
    if (command.Kind == PveCommandKind::Invalid)
    {
        reply(
            "pve_usage",
            "PvE: status | explain | pause | resume | release | assign <family> <self|player> [delay seconds: 0-120]");
        return false;
    }
    if (command.Kind == PveCommandKind::Status || command.Kind == PveCommandKind::Explain)
    {
        auto ledger = GroupSupportMgr::Instance().Bind(*botAI);
        auto mode = support.IsPaused() ? localized("pve_paused", "paused") : localized("pve_active", "active");
        reply("pve_status", "PvE support: <mode>; map=<map>; instance=<instance>",
              {{"<mode>", mode},
               {"<map>", std::to_string(bot->GetMapId())},
               {"<instance>", std::to_string(bot->GetInstanceId())}});
        auto tasks = ledger ? ledger->Snapshot(support.Identity().Guid) : std::vector<SupportTask>{};
        if (tasks.empty())
            reply("pve_no_tasks", "No assigned support tasks.");
        std::size_t count = 0;
        for (auto const& task : tasks)
        {
            if (++count > 10)
                break;
            auto const* definition = FindSupportAbility(task.Family);
            auto state = localized("pve_state_" + std::to_string(static_cast<unsigned>(task.State)),
                                   std::string(SupportName(task.State)));
            auto outcome = localized("pve_outcome_" + std::to_string(static_cast<unsigned>(task.Outcome)),
                                     std::string(SupportName(task.Outcome)));
            reply("pve_task", "#<id> <ability>: <state>/<outcome>; <reason>; recipients=<count>; evidence=<evidence>",
                  {{"<id>", std::to_string(task.Token.Id)},
                   {"<ability>", definition ? std::string(definition->Code) : "?"},
                   {"<state>", state},
                   {"<outcome>", outcome},
                   {"<reason>", reasonText(task.Reason)},
                   {"<count>", std::to_string(task.ObservedRecipients.size())},
                   {"<evidence>", std::to_string(task.ObservedEvidence)}});
            if (command.Kind == PveCommandKind::Explain)
                reply("pve_explain",
                      "Target=<target>; expected recipients=<count>; minimum pulses=<pulses>; duration=<coverage>",
                      {{"<target>", std::to_string(task.TargetGuid)},
                       {"<count>", std::to_string(task.Recipients.size())},
                       {"<pulses>", std::to_string(task.MinimumPulses)},
                       {"<coverage>", task.CoverageWindow.IsValid()
                                          ? localized("pve_duration_required", "required")
                                          : localized("pve_application_only", "application only")}});
        }
        return true;
    }
    auto const issuerGuid = issuer->GetGUID();
    Group* group = bot->GetGroup();
    if ((!botAI->GetMaster() || botAI->GetMaster()->GetGUID() != issuerGuid) &&
        (!group || group->GetLeaderGUID() != issuerGuid))
    {
        reply("pve_requires_control", "PvE changes require the bot controller or an authorized group leader.");
        return false;
    }
    if (command.Kind == PveCommandKind::Pause || command.Kind == PveCommandKind::Resume)
    {
        bool const paused = command.Kind == PveCommandKind::Pause;
        if (!support.SetPaused(paused))
            return false;
        if (paused)
            reply("pve_pause_done", "PvE support tasks paused and released.");
        else
            reply("pve_resume_done", "PvE support tasks resumed.");
        return true;
    }
    if (command.Kind == PveCommandKind::Release)
    {
        auto ledger = GroupSupportMgr::Instance().Bind(*botAI);
        auto count = ledger ? ledger->CancelActor(support.Identity(), SupportReason::Cancelled) : 0;
        support.SetDueIntent({});
        reply("pve_release_done", "Released support tasks: <count>", {{"<count>", std::to_string(count)}});
        return true;
    }
    Unit* target = nullptr;
    if (command.Target == "self")
        target = bot;
    else if (normalizePlayerName(command.Target))
        for (auto const& reference : bot->GetMap()->GetPlayers())
            if (Player* player = reference.GetSource(); player && player->GetName() == command.Target)
            {
                target = player;
                break;
            }
    if (!target)
    {
        reply("pve_target_invalid", "PvE assignment target must be self or the name of a player on this map.");
        return false;
    }
    auto now = MonotonicNow();
    Milliseconds begin = now + static_cast<Milliseconds>(command.DelaySeconds) * 1000;
    SupportRequest request;
    request.Family = command.Family;
    request.TargetGuid = target->GetGUID().GetRawValue();
    request.CastWindow = {begin, begin + 3000};
    request.EffectWindow = {begin, begin + 20000};
    auto result = GroupSupportMgr::Instance().Schedule(*botAI, request, authority);
    if (!result.Decision.Allowed)
    {
        reply("pve_assignment_rejected", "PvE assignment rejected: <reason>",
              {{"<reason>", reasonText(result.Decision.Reason)}});
        return false;
    }
    reply("pve_assignment_reserved", "Reserved support task #<id>. Effect confirmation is pending.",
          {{"<id>", std::to_string(result.Token.Id)}});
    return true;
}
}  // namespace PlayerbotPve
