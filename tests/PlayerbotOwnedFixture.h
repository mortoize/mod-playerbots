/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_OWNED_FIXTURE_H
#define PLAYERBOTS_OWNED_FIXTURE_H

#include <memory>
#include <vector>

#include "Item.h"
#include "ObjectAccessor.h"

// Parse native/module declarations before the core fixture imports testing::Action and testing::Optional.
#include "IntegrationTestFixture.h"

class PlayerbotOwnedFixture : public IntegrationTestFixture
{
protected:
    TestPlayer* CreateTestPlayer(ObjectGuid::LowType guidLow = 1, std::string const& name = "TestPlayer",
                                 AccountTypes security = SEC_PLAYER)
    {
        auto* player = IntegrationTestFixture::CreateTestPlayer(guidLow, name, security);
        // ForceInitValues bypasses normal login/UpdateAllStats. The native Player constructor
        // leaves both combat expertise caches for that later initialization, unlike display fields.
        player->UpdateExpertise(BASE_ATTACK);
        player->UpdateExpertise(OFF_ATTACK);
        _players.push_back({std::unique_ptr<WorldSession>(player->GetSession()), std::unique_ptr<TestPlayer>(player)});
        return player;
    }

    void TearDown() override
    {
        for (auto const& owned : _players)
        {
            auto* player = owned.Player.get();
            player->InterruptNonMeleeSpells(true);
            player->m_Events.KillAllEvents(true);
            player->CleanupsBeforeDelete();
            // TestPlayer's lightweight RemoveFromWorld skips Player's inventory traversal.
            // Detach native owned items (bags recurse) before the fixture deletes the actor.
            for (std::uint16_t slot = PLAYER_SLOT_START; slot < PLAYER_SLOT_END; ++slot)
                if (auto* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, static_cast<std::uint8_t>(slot)))
                    item->RemoveFromWorld();
            if (player->IsInWorld())
                player->RemoveFromWorld();
            player->GetMapRef().unlink();
            ObjectAccessor::RemoveObject<Player>(player);
            player->ResetMap();
            // These are fixture sessions. Disconnect the player and skip real login DB writes at destruction.
            owned.Session->SetPlayer(nullptr);
            owned.Session->SetSessionOrigin(SessionOrigin::Headless);
        }
        // The core clears its borrowed player list without deletion. Keep our players alive until then.
        IntegrationTestFixture::TearDown();
        _players.clear();
    }

private:
    struct OwnedPlayer
    {
        std::unique_ptr<WorldSession> Session;
        std::unique_ptr<TestPlayer> Player;
    };
    std::vector<OwnedPlayer> _players;
};

#endif
