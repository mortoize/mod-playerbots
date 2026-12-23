/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_NATIVE_SPELL_OBSERVER_FIXTURE_H
#define PLAYERBOTS_NATIVE_SPELL_OBSERVER_FIXTURE_H

#include <algorithm>
#include <memory>

#include "ScriptMgr.h"

void AddPlayerbotsPveCastObserverScripts();
void AddPlayerbotsPveUnitObserverScript();

class ScopedPlayerbotSpellObserver
{
public:
    explicit ScopedPlayerbotSpellObserver(bool observeUnits = false)
    {
        if (Find<AllSpellScript>("PlayerbotPveSpellObserver") || Find<PlayerScript>("PlayerbotPvePlayerObserver"))
            return;
        AddPlayerbotsPveCastObserverScripts();
        _spell = Find<AllSpellScript>("PlayerbotPveSpellObserver");
        _player = Find<PlayerScript>("PlayerbotPvePlayerObserver");
        if (observeUnits && !Find<UnitScript>("PlayerbotPveUnitObserver"))
        {
            AddPlayerbotsPveUnitObserverScript();
            _unit = Find<UnitScript>("PlayerbotPveUnitObserver");
        }
    }

    ~ScopedPlayerbotSpellObserver()
    {
        Remove(_spell);
        Remove(_player);
        Remove(_unit);
    }

    bool IsRegistered() const { return _spell && _player; }
    ScopedPlayerbotSpellObserver(ScopedPlayerbotSpellObserver const&) = delete;
    ScopedPlayerbotSpellObserver& operator=(ScopedPlayerbotSpellObserver const&) = delete;

private:
    template <class Script>
    static Script* Find(char const* name)
    {
        for (auto const& [id, script] : ScriptRegistry<Script>::ScriptPointerList)
            if (script->GetName() == name)
                return script;
        return nullptr;
    }

    template <class Script>
    static void Remove(Script* script)
    {
        if (!script)
            return;
        for (auto& hooks : ScriptRegistry<Script>::EnabledHooks)
            std::erase(hooks, script);
        std::erase_if(ScriptRegistry<Script>::ScriptPointerList,
                      [&](auto const& item) { return item.second == script; });
        std::unique_ptr<Script> owned(script);
    }

    AllSpellScript* _spell = nullptr;
    PlayerScript* _player = nullptr;
    UnitScript* _unit = nullptr;
};

#endif
