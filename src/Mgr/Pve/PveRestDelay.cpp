/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRestDelay.h"

#include <map>
#include <mutex>
#include <optional>
#include <tuple>

#include "FoodActions.h"
#include "Group.h"
#include "Log.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PveRunActionGuard.h"
#include "PveRunMapStore.h"
#include "PveWaterPreparation.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "WorldSession.h"

namespace PlayerbotPve
{
namespace
{
constexpr std::uint8_t Health = 1, Mana = 2;
using Key = std::tuple<std::uint64_t, std::uint64_t, std::uint64_t>;
struct RestDelay
{
    PveStagedRunFrame Source;
    std::uint64_t Revision = 0;
    Milliseconds StartedAt = 0;
    std::uint8_t Primary = 0;
    std::uint8_t Observed = 0;
    bool Continued = false;
};
struct Delays
{
    std::mutex Mutex;
    std::map<Key, RestDelay> Entries;
};
Delays& Store()
{
    static Delays delays;
    return delays;
}
std::optional<Key> ActorKey(PlayerbotAI& ai)
{
    auto* player = ai.GetBot();
    auto* session = player ? player->GetSession() : nullptr;
    if (!player || !session || session->GetSessionOrigin() != SessionOrigin::Headless)
        return std::nullopt;
    return Key{player->GetGUID().GetRawValue(), session->GetSessionEpoch(), ai.GetInstanceEpoch()};
}
std::optional<std::uint8_t> NativeFoodMask(Player& player)
{
    std::uint8_t mask = 0;
    std::size_t visited = 0;
    for (auto const& [spellId, application] : player.GetAppliedAuras())
    {
        if (++visited > 128)
            return std::nullopt;
        auto const* aura = application ? application->GetBase() : nullptr;
        auto const* spell = aura ? aura->GetSpellInfo() : nullptr;
        if (!spell || aura->GetCasterGUID() != player.GetGUID() || !spell->IsPositive() ||
            !(spell->AuraInterruptFlags & AURA_INTERRUPT_FLAG_NOT_SEATED))
            continue;
        for (auto const& effect : spell->Effects)
            if (effect.Effect == SPELL_EFFECT_APPLY_AURA)
            {
                if (effect.ApplyAuraName == SPELL_AURA_MOD_REGEN)
                    mask |= Health;
                if (effect.ApplyAuraName == SPELL_AURA_MOD_POWER_REGEN && effect.MiscValue == POWER_MANA)
                    mask |= Mana;
            }
    }
    return mask;
}
}  // namespace

void TrackPveRestDelay(PlayerbotAI& ai, Action const& action)
{
    bool restAction = dynamic_cast<DrinkAction const*>(&action) || dynamic_cast<EatAction const*>(&action);
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !HasPveAutomaticRunHold(ai))
        return;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != ExecutionOrigin::Automatic)
    {
        if (restAction)
            LOG_DEBUG("playerbots", "PvE rest track denied actor={} reason=execution-origin origin={}",
                      ai.GetBot()->GetGUID().GetRawValue(), unsigned(intent->Origin));
        return;
    }
    auto key = ActorKey(ai);
    if (!key)
        return;
    auto& store = Store();
    {
        std::lock_guard lock(store.Mutex);
        store.Entries.erase(*key);
    }
    std::uint8_t kind = dynamic_cast<DrinkAction const*>(&action) ? Mana
                        : dynamic_cast<EatAction const*>(&action) ? Health
                                                                  : 0;
    auto revision = ai.GetActionDelayRevision();
    if (!kind || !revision || !IsPveQuietProvisioningCohort(ai))
    {
        if (kind)
            LOG_DEBUG("playerbots", "PvE rest track denied actor={} reason=cohort-or-revision revision={}",
                      ai.GetBot()->GetGUID().GetRawValue(), revision);
        return;
    }
    auto* player = ai.GetBot();
    auto now = MonotonicNow();
    auto frame = PveRunMapStore::Instance().Read(player->GetGroup()->GetGUID().GetRawValue(), player->GetMapId(),
                                                 player->GetInstanceId(), now);
    if (!frame)
        return;
    RestDelay delay{*frame, revision, now, kind, 0};
    std::lock_guard lock(store.Mutex);
    for (auto it = store.Entries.begin(); it != store.Entries.end();)
        if (it->second.StartedAt > now || now - it->second.StartedAt > 45000 || !it->second.Source.RunAuthority ||
            !it->second.Source.RunAuthority->load())
            it = store.Entries.erase(it);
        else
            ++it;
    if (store.Entries.size() < 512)
    {
        store.Entries.emplace(*key, std::move(delay));
        LOG_DEBUG("playerbots", "PvE rest tracked actor={} kind={} revision={}", player->GetGUID().GetRawValue(),
                  unsigned(kind), revision);
    }
}

void WakeCompletedPveRest(PlayerbotAI& ai)
{
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !HasPveAutomaticRunHold(ai))
        return;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != ExecutionOrigin::Automatic)
        return;
    auto key = ActorKey(ai);
    if (!key)
        return;
    auto& store = Store();
    std::optional<RestDelay> delay;
    {
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end())
            delay = it->second;
    }
    if (!delay)
        return;
    auto erase = [&]
    {
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end() && it->second.Revision == delay->Revision)
            store.Entries.erase(it);
    };
    auto now = MonotonicNow();
    auto* player = ai.GetBot();
    if (delay->Revision != ai.GetActionDelayRevision() || delay->StartedAt > now || now - delay->StartedAt > 45000 ||
        !IsPveQuietProvisioningCohort(ai))
    {
        LOG_DEBUG("playerbots", "PvE rest dropped actor={} reason=delay-or-cohort old={} current={} active={} age={}",
                  player->GetGUID().GetRawValue(), delay->Revision, ai.GetActionDelayRevision(),
                  ai.IsActionDurationActive(), now >= delay->StartedAt ? now - delay->StartedAt : 0);
        erase();
        return;
    }
    auto frame = PveRunMapStore::Instance().Read(delay->Source.Group, player->GetMapId(), player->GetInstanceId(), now);
    if (!frame || !HasSamePveStagedRunSource(delay->Source, *frame))
    {
        LOG_DEBUG("playerbots", "PvE rest dropped actor={} reason=frame-source", player->GetGUID().GetRawValue());
        erase();
        return;
    }
    auto mask = NativeFoodMask(*player);
    if (!mask || (!delay->Observed && now - delay->StartedAt > 1500))
    {
        LOG_DEBUG("playerbots", "PvE rest dropped actor={} reason=native-food-observation mask={} primary={} age={}",
                  player->GetGUID().GetRawValue(), mask ? unsigned(*mask) : 0, unsigned(delay->Primary),
                  now - delay->StartedAt);
        erase();
        return;
    }
    if (!delay->Observed && (*mask & delay->Primary))
    {
        delay->Observed = *mask;
        LOG_DEBUG("playerbots", "PvE rest observed actor={} resources={} revision={}", player->GetGUID().GetRawValue(),
                  unsigned(*mask), delay->Revision);
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end() && it->second.Revision == delay->Revision)
            it->second.Observed = delay->Observed;
    }
    auto resources = delay->Observed | *mask;
    if (!delay->Observed || player->IsNonMeleeSpellCast(false))
        return;
    bool complete =
        (!(resources & Health) || (player->GetMaxHealth() && player->GetHealth() == player->GetMaxHealth())) &&
        (!(resources & Mana) ||
         (player->GetMaxPower(POWER_MANA) && player->GetPower(POWER_MANA) == player->GetMaxPower(POWER_MANA)));
    if (!complete)
    {
        if (ai.IsActionDurationActive())
            return;
        // The estimate may expire before the real native drink. Continue only this exact
        // automatic rest while its own physical food/drink effect is still active.
        if (!(*mask & delay->Primary) || !frame->IsCurrent(MonotonicNow()))
        {
            erase();
            return;
        }
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it == store.Entries.end() || it->second.Revision != delay->Revision ||
            ai.GetActionDelayRevision() != delay->Revision)
            return;
        ai.SetActionDuration(250);
        it->second.Revision = ai.GetActionDelayRevision();
        if (!it->second.Continued)
            LOG_DEBUG("playerbots", "PvE native rest continuing actor={} resources={} original_revision={}",
                      player->GetGUID().GetRawValue(), unsigned(resources), delay->Revision);
        it->second.Continued = true;
        return;
    }
    if (ai.GetActionDelayRevision() != delay->Revision || !frame->IsCurrent(MonotonicNow()))
    {
        erase();
        return;
    }
    erase();
    ai.ResetActionDuration();  // Only exact completed rest scheduling; native cast/GCD/cooldowns remain.
    LOG_DEBUG("playerbots", "PvE owned rest completed actor={} resources={} delay_revision={}",
              player->GetGUID().GetRawValue(), unsigned(resources), delay->Revision);
}
}  // namespace PlayerbotPve
