/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Queue.h"

#include <atomic>
#include <limits>

#include "Log.h"
#include "PlayerbotAIConfig.h"
#include "ScopedQueueTelemetry.h"

namespace
{
std::atomic<std::uint64_t> scopedQueueDrops{0};
std::atomic<std::uint64_t> emergencyQueueDrops{0};

void RecordScopedQueueDrop(bool emergency)
{
    auto& counter = emergency ? emergencyQueueDrops : scopedQueueDrops;
    auto value = counter.load(std::memory_order_relaxed);
    while (value != std::numeric_limits<std::uint64_t>::max() &&
           !counter.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
    {
    }
}

bool Scoped(PlayerbotPve::SharedExecutionIntent const& intent)
{
    return intent && intent->Origin != PlayerbotPve::ExecutionOrigin::Automatic;
}

bool SameAuthority(PlayerbotPve::SharedExecutionIntent const& first, PlayerbotPve::SharedExecutionIntent const& second)
{
    if (first == second || (!Scoped(first) && !Scoped(second)))
        return true;
    return first && second && first->Origin == PlayerbotPve::ExecutionOrigin::AssignedTask &&
           second->Origin == PlayerbotPve::ExecutionOrigin::AssignedTask && first->Token.Id &&
           first->Actor == second->Actor && first->ActorControlEpoch == second->ActorControlEpoch &&
           first->Token == second->Token;
}
}  // namespace

PlayerbotPve::ScopedQueueDropCounts PlayerbotPve::ReadScopedQueueDrops()
{
    return {scopedQueueDrops.load(std::memory_order_relaxed), emergencyQueueDrops.load(std::memory_order_relaxed)};
}

void Queue::Push(ActionBasket* action)
{
    if (!action)
    {
        return;
    }

    auto const& intent = action->GetExecutionIntent();
    bool const scoped = Scoped(intent);
    bool const emergency = scoped && intent->Origin == PlayerbotPve::ExecutionOrigin::Emergency;
    uint32 matchingScopes = 0;
    for (ActionBasket* basket : actions)
    {
        auto const& existing = basket->GetExecutionIntent();
        if (scoped && Scoped(existing) && emergency == (existing->Origin == PlayerbotPve::ExecutionOrigin::Emergency))
            ++matchingScopes;
        if (action->getAction()->getName() == basket->getAction()->getName() && SameAuthority(existing, intent))
        {
            updateExistingBasket(basket, action);
            return;
        }
    }

    if (scoped && matchingScopes >= (emergency ? MaximumEmergencyActions : MaximumScopedActions))
    {
        if (_scopedDrops != std::numeric_limits<uint64>::max())
            ++_scopedDrops;
        RecordScopedQueueDrop(emergency);
        delete action->getAction();
        delete action;
        return;
    }

    actions.push_back(action);
}

ActionNode* Queue::Pop()
{
    ActionBasket* highestRelevanceBasket = findHighestRelevanceBasket();
    if (!highestRelevanceBasket)
    {
        return nullptr;
    }

    return extractAndDeleteBasket(highestRelevanceBasket);
}

ActionBasket* Queue::Peek()
{
    return findHighestRelevanceBasket();
}

uint32 Queue::Size()
{
    return actions.size();
}

void Queue::RemoveExpired()
{
    if (!sPlayerbotAIConfig.ExpireActionTime)
    {
        return;
    }

    std::list<ActionBasket*> expiredBaskets;
    collectExpiredBaskets(expiredBaskets);
    removeAndDeleteBaskets(expiredBaskets);
}

// Private helper methods
void Queue::updateExistingBasket(ActionBasket* existing, ActionBasket* newBasket)
{
    if (existing->getRelevance() < newBasket->getRelevance())
    {
        existing->setRelevance(newBasket->getRelevance());
    }

    if (ActionNode* actionNode = newBasket->getAction())
    {
        delete actionNode;
    }

    delete newBasket;
}

ActionBasket* Queue::findHighestRelevanceBasket() const
{
    if (actions.empty())
    {
        return nullptr;
    }

    float maxRelevance = -1.0f;
    ActionBasket* selection = nullptr;

    for (ActionBasket* basket : actions)
    {
        if (!basket)
        {
            continue;
        }

        if (basket->getRelevance() > maxRelevance)
        {
            maxRelevance = basket->getRelevance();
            selection = basket;
        }
    }

    return selection;
}

ActionNode* Queue::extractAndDeleteBasket(ActionBasket* basket)
{
    ActionNode* action = basket->getAction();
    actions.remove(basket);
    delete basket;
    return action;
}

void Queue::collectExpiredBaskets(std::list<ActionBasket*>& expiredBaskets)
{
    uint32 expiryTime = sPlayerbotAIConfig.ExpireActionTime;
    for (ActionBasket* basket : actions)
    {
        if (basket->isExpired(expiryTime))
        {
            expiredBaskets.push_back(basket);
        }
    }
}

void Queue::removeAndDeleteBaskets(std::list<ActionBasket*>& basketsToRemove)
{
    for (ActionBasket* basket : basketsToRemove)
    {
        actions.remove(basket);

        if (ActionNode* action = basket->getAction())
        {
            delete action;
        }

        delete basket;
    }
}
