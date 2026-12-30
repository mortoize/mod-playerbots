/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "PveRestDelay.h"

#include <algorithm>
#include <ctime>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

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
struct RestAuraSource
{
    std::uint32_t Spell = 0;
    std::uint64_t Item = 0;
    std::time_t AppliedAt = 0;
    std::uint8_t Resources = 0;
    bool operator==(RestAuraSource const&) const = default;
};
struct NativeFoodObservation
{
    std::uint8_t Mask = 0;
    std::vector<RestAuraSource> Sources;
};
struct RestDelay
{
    PveStagedRunFrame Source;
    std::uint64_t Revision = 0;
    Milliseconds StartedAt = 0;
    Milliseconds AttemptAt = 0;
    std::uint8_t Primary = 0;
    std::uint8_t Observed = 0;
    std::uint8_t Goals = 0;
    std::uint8_t Expired = 0;
    std::uint8_t Renewal = 0;
    bool Continued = false;
    std::vector<RestAuraSource> Auras;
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
std::optional<RestAuraSource> FoodAuraSource(Player& player, Aura const& aura)
{
    auto const* spell = aura.GetSpellInfo();
    if (!spell || aura.GetCasterGUID() != player.GetGUID() || !spell->IsPositive() ||
        !(spell->AuraInterruptFlags & AURA_INTERRUPT_FLAG_NOT_SEATED))
        return std::nullopt;
    std::uint8_t mask = 0;
    for (auto const& effect : spell->Effects)
        if (effect.Effect == SPELL_EFFECT_APPLY_AURA)
        {
            if (effect.ApplyAuraName == SPELL_AURA_MOD_REGEN)
                mask |= Health;
            // Conjured refreshment also applies a drink aura to rage, energy and runic power users.
            // Retain a shapeshifted caster's real mana pool even if mana is not the active bar.
            if (effect.ApplyAuraName == SPELL_AURA_MOD_POWER_REGEN && effect.MiscValue == POWER_MANA &&
                player.GetMaxPower(POWER_MANA))
                mask |= Mana;
        }
    if (!mask)
        return std::nullopt;
    return RestAuraSource{spell->Id, aura.GetCastItemGUID().GetRawValue(), aura.GetApplyTime(), mask};
}
std::optional<NativeFoodObservation> NativeFoodMask(Player& player)
{
    NativeFoodObservation observed;
    std::size_t visited = 0;
    for (auto const& [spellId, application] : player.GetAppliedAuras())
    {
        if (++visited > 128)
            return std::nullopt;
        auto const* aura = application ? application->GetBase() : nullptr;
        if (!aura)
            continue;
        if (auto source = FoodAuraSource(player, *aura))
        {
            if (observed.Sources.size() == 8)
                return std::nullopt;
            observed.Mask |= source->Resources;
            observed.Sources.push_back(*source);
        }
    }
    return observed;
}
std::uint8_t Missing(Player& player, std::uint8_t goals)
{
    std::uint8_t missing = 0;
    if ((goals & Health) && player.GetMaxHealth() && player.GetHealth() < player.GetMaxHealth())
        missing |= Health;
    if ((goals & Mana) && player.GetMaxPower(POWER_MANA) &&
        player.GetPower(POWER_MANA) < player.GetMaxPower(POWER_MANA))
        missing |= Mana;
    return missing;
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
    std::optional<RestDelay> previous;
    {
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end())
        {
            previous = it->second;
            store.Entries.erase(it);
        }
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
    RestDelay delay;
    delay.Source = *frame;
    delay.Revision = revision;
    delay.StartedAt = delay.AttemptAt = now;
    delay.Primary = delay.Goals = kind;
    if (previous && (previous->Renewal & kind) && previous->StartedAt <= now && now - previous->StartedAt <= 45000 &&
        previous->Revision != std::numeric_limits<std::uint64_t>::max() && previous->Revision + 1 == revision &&
        HasSamePveStagedRunSource(previous->Source, *frame))
    {
        delay.StartedAt = previous->StartedAt;  // A real renewed item does not restart the episode budget.
        delay.Goals |= previous->Goals;
    }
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
    if (!mask || (!delay->Observed && now - delay->AttemptAt > 1500))
    {
        LOG_DEBUG("playerbots", "PvE rest dropped actor={} reason=native-food-observation mask={} primary={} age={}",
                  player->GetGUID().GetRawValue(), mask ? unsigned(mask->Mask) : 0, unsigned(delay->Primary),
                  now - delay->StartedAt);
        erase();
        return;
    }
    if (!delay->Observed && (mask->Mask & delay->Primary))
    {
        delay->Observed = mask->Mask;
        delay->Goals |= mask->Mask;
        delay->Auras = mask->Sources;
        LOG_DEBUG("playerbots", "PvE rest observed actor={} resources={} revision={}", player->GetGUID().GetRawValue(),
                  unsigned(mask->Mask), delay->Revision);
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end() && it->second.Revision == delay->Revision)
        {
            it->second.Observed = delay->Observed;
            it->second.Goals = delay->Goals;
            it->second.Auras = delay->Auras;
        }
    }
    auto resources = delay->Goals | delay->Observed | mask->Mask;
    if (!delay->Observed || player->IsNonMeleeSpellCast(false))
        return;
    bool complete =
        (!(resources & Health) || (player->GetMaxHealth() && player->GetHealth() == player->GetMaxHealth())) &&
        (!(resources & Mana) ||
         (player->GetMaxPower(POWER_MANA) && player->GetPower(POWER_MANA) == player->GetMaxPower(POWER_MANA)));
    if (!complete)
    {
        auto renewal = delay->Expired & Missing(*player, resources);
        if (renewal && player->getStandState() == UNIT_STAND_STATE_SIT && frame->IsCurrent(MonotonicNow()))
        {
            std::lock_guard lock(store.Mutex);
            auto it = store.Entries.find(*key);
            if (it == store.Entries.end() || it->second.Revision != delay->Revision ||
                ai.GetActionDelayRevision() != delay->Revision)
                return;
            if (ai.IsActionDurationActive())
            {
                ai.ResetActionDuration();  // Only this exact ended native rest's own scheduling wait.
                it->second.Revision = ai.GetActionDelayRevision();
            }
            if (!it->second.Renewal)
                LOG_DEBUG("playerbots", "PvE native rest needs renewed item actor={} resources={} episode_age={}",
                          player->GetGUID().GetRawValue(), unsigned(renewal), now - delay->StartedAt);
            it->second.Renewal = renewal;
            return;  // Normal typed Eat/Drink must consume another actual item; no aura/resource is extended.
        }
        if (ai.IsActionDurationActive())
            return;
        // The estimate may expire before the real native drink. Continue only this exact
        // automatic rest while its own physical food/drink effect is still active.
        if (!(mask->Mask & delay->Primary) || !frame->IsCurrent(MonotonicNow()))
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
void ObservePveRestAuraExpiry(PlayerbotAI& ai, Aura const& aura)
{
    if (!sPlayerbotAIConfig.AutonomousPveEnabled || !HasPveAutomaticRunHold(ai))
        return;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != ExecutionOrigin::Automatic)
        return;
    auto key = ActorKey(ai);
    auto* player = ai.GetBot();
    if (!key || !player || !IsPveQuietProvisioningCohort(ai))
        return;
    auto source = FoodAuraSource(*player, aura);
    if (!source)
        return;
    std::optional<RestDelay> delay;
    auto& store = Store();
    {
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end())
            delay = it->second;
    }
    auto now = MonotonicNow();
    if (!delay || delay->Revision != ai.GetActionDelayRevision() || delay->StartedAt > now ||
        now - delay->StartedAt > 45000 ||
        std::find(delay->Auras.begin(), delay->Auras.end(), *source) == delay->Auras.end())
        return;
    auto frame = PveRunMapStore::Instance().Read(delay->Source.Group, player->GetMapId(), player->GetInstanceId(), now);
    if (!frame || !HasSamePveStagedRunSource(delay->Source, *frame))
        return;
    std::lock_guard lock(store.Mutex);
    auto it = store.Entries.find(*key);
    if (it != store.Entries.end() && it->second.Revision == delay->Revision &&
        ai.GetActionDelayRevision() == delay->Revision)
        it->second.Expired |= source->Resources;
}

bool NeedsPveOwnedRestRenewal(PlayerbotAI& ai, std::uint8_t resource)
{
    if (!resource || (resource & ~3u) || !sPlayerbotAIConfig.AutonomousPveEnabled || !HasPveAutomaticRunHold(ai))
        return false;
    auto const& intent = ai.GetSupportState().Intent();
    if (intent && intent->Origin != ExecutionOrigin::Automatic)
        return false;
    auto key = ActorKey(ai);
    auto* player = ai.GetBot();
    if (!key || !player || player->getStandState() != UNIT_STAND_STATE_SIT || player->IsNonMeleeSpellCast(false) ||
        !IsPveQuietProvisioningCohort(ai))
        return false;
    std::optional<RestDelay> delay;
    auto& store = Store();
    {
        std::lock_guard lock(store.Mutex);
        auto it = store.Entries.find(*key);
        if (it != store.Entries.end())
            delay = it->second;
    }
    auto now = MonotonicNow();
    if (!delay || !delay->Renewal || delay->Revision != ai.GetActionDelayRevision() || delay->StartedAt > now ||
        now - delay->StartedAt > 45000 || !(delay->Renewal & resource & Missing(*player, delay->Goals)))
        return false;
    auto frame = PveRunMapStore::Instance().Read(delay->Source.Group, player->GetMapId(), player->GetInstanceId(), now);
    return frame && HasSamePveStagedRunSource(delay->Source, *frame) && frame->IsCurrent(MonotonicNow());
}
}  // namespace PlayerbotPve
