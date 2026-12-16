/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_SAVE_QUEUE_H
#define PLAYERBOTS_SAVE_QUEUE_H

#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

// Serialize snapshots for one character even when the database has several workers.
template <typename Batch>
class PlayerbotSaveQueue
{
public:
    using Completion = std::function<void(bool)>;

    void Push(uint32_t guid, Batch batch, Completion complete)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _characters[guid].Pending.push_back({std::move(batch), std::move(complete)});
    }

    bool Pending(uint32_t guid) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _characters.count(guid) != 0;
    }

    bool Empty() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _characters.empty();
    }

    // Call on the world thread. Completion callbacks run on that same thread.
    template <typename Submit>
    void Update(Submit submit)
    {
        std::vector<std::pair<uint32_t, Batch>> ready;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            for (auto& [guid, character] : _characters)
                if (!character.Running)
                {
                    character.Running = true;
                    ready.emplace_back(guid, character.Pending.front().Data);
                }
        }
        for (auto& [guid, batch] : ready)
            submit(std::move(batch),
                   [this, guid](bool success)
                   {
                       Completion complete;
                       {
                           std::lock_guard<std::mutex> lock(_mutex);
                           auto found = _characters.find(guid);
                           complete = std::move(found->second.Pending.front().Complete);
                           found->second.Pending.pop_front();
                           if (found->second.Pending.empty())
                               _characters.erase(found);
                           else
                               found->second.Running = false;
                       }
                       if (complete)
                           complete(success);
                   });
    }

private:
    struct Work
    {
        Batch Data;
        Completion Complete;
    };

    struct Character
    {
        std::deque<Work> Pending;
        bool Running = false;
    };

    mutable std::mutex _mutex;
    std::unordered_map<uint32_t, Character> _characters;
};

#endif
