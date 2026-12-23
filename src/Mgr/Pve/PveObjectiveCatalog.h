/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 *
 * Generated from data/pve/objectives.json; these objectives do not grant run-clear authority.
 */

#ifndef PLAYERBOTS_PVE_OBJECTIVE_CATALOG_H
#define PLAYERBOTS_PVE_OBJECTIVE_CATALOG_H

#include "PveContentCatalog.h"

// clang-format off
namespace PlayerbotPve
{
enum class PveObjectiveKind : std::uint8_t
{
    Encounter,
    EventGate
};

struct PveObjectiveRule
{
    std::uint16_t Selector;
    std::uint8_t DifficultyMask;
    bool Optional;
    PveObjectiveKind Kind;
};

struct PveObjectiveSet
{
    std::uint32_t ProfileId;
    std::uint32_t ProfileVersion;
    std::span<PveObjectiveRule const> Rules;
};

inline constexpr std::array<PveObjectiveRule, 1> PveONYObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 15> PveNAXXObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
    {5, 3, false, PveObjectiveKind::Encounter},
    {6, 3, false, PveObjectiveKind::Encounter},
    {7, 3, false, PveObjectiveKind::Encounter},
    {8, 3, false, PveObjectiveKind::Encounter},
    {9, 3, false, PveObjectiveKind::Encounter},
    {10, 3, false, PveObjectiveKind::Encounter},
    {11, 3, false, PveObjectiveKind::Encounter},
    {12, 3, false, PveObjectiveKind::Encounter},
    {13, 3, false, PveObjectiveKind::Encounter},
    {14, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 3> PveUKObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
    {5, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveUPObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 8> PveNEXObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::EventGate},
    {2, 2, true, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
    {5, 3, false, PveObjectiveKind::Encounter},
    {6, 3, false, PveObjectiveKind::EventGate},
    {7, 3, false, PveObjectiveKind::EventGate},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveOCObjectives =
{{
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 5> PveCOSObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 2, true, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveHOSObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveDTKObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 3> PveANObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveHOLObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 14> PveULDObjectives =
{{
    {0, 3, true, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
    {5, 3, false, PveObjectiveKind::Encounter},
    {6, 3, false, PveObjectiveKind::Encounter},
    {7, 3, false, PveObjectiveKind::Encounter},
    {8, 3, false, PveObjectiveKind::Encounter},
    {9, 3, false, PveObjectiveKind::Encounter},
    {10, 3, false, PveObjectiveKind::Encounter},
    {11, 3, false, PveObjectiveKind::Encounter},
    {12, 3, false, PveObjectiveKind::Encounter},
    {13, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 5> PveGDObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 2, true, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveVHObjectives =
{{
    {6, 3, false, PveObjectiveKind::Encounter},
    {7, 3, false, PveObjectiveKind::Encounter},
    {8, 3, false, PveObjectiveKind::Encounter},
    {9, 3, false, PveObjectiveKind::EventGate},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveOSObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 1> PveEOEObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 5> PveAKObjectives =
{{
    {0, 2, true, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveVOAObjectives =
{{
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 15> PveICCObjectives =
{{
    {0, 15, false, PveObjectiveKind::Encounter},
    {1, 15, false, PveObjectiveKind::EventGate},
    {2, 15, false, PveObjectiveKind::Encounter},
    {6, 15, false, PveObjectiveKind::Encounter},
    {7, 15, false, PveObjectiveKind::Encounter},
    {10, 15, false, PveObjectiveKind::Encounter},
    {11, 15, false, PveObjectiveKind::Encounter},
    {13, 15, false, PveObjectiveKind::Encounter},
    {14, 15, false, PveObjectiveKind::Encounter},
    {17, 15, false, PveObjectiveKind::Encounter},
    {19, 15, false, PveObjectiveKind::Encounter},
    {21, 15, false, PveObjectiveKind::EventGate},
    {23, 15, false, PveObjectiveKind::EventGate},
    {26, 15, false, PveObjectiveKind::Encounter},
    {27, 15, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 2> PveFOSObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 5> PveTOCRObjectives =
{{
    {0, 15, false, PveObjectiveKind::Encounter},
    {1, 15, false, PveObjectiveKind::Encounter},
    {2, 15, false, PveObjectiveKind::Encounter},
    {3, 15, false, PveObjectiveKind::Encounter},
    {4, 15, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 3> PveTOC5Objectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 3> PvePOSObjectives =
{{
    {0, 3, false, PveObjectiveKind::Encounter},
    {1, 3, false, PveObjectiveKind::Encounter},
    {4, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 3> PveHORObjectives =
{{
    {1, 3, false, PveObjectiveKind::Encounter},
    {2, 3, false, PveObjectiveKind::Encounter},
    {3, 3, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveRule, 4> PveRSObjectives =
{{
    {0, 15, false, PveObjectiveKind::Encounter},
    {1, 15, false, PveObjectiveKind::Encounter},
    {2, 15, false, PveObjectiveKind::Encounter},
    {6, 15, false, PveObjectiveKind::Encounter},
}};

inline constexpr std::array<PveObjectiveSet, 25> PveObjectiveSets =
{{
    {249, 1, PveONYObjectives},
    {533, 1, PveNAXXObjectives},
    {574, 1, PveUKObjectives},
    {575, 1, PveUPObjectives},
    {576, 1, PveNEXObjectives},
    {578, 1, PveOCObjectives},
    {595, 1, PveCOSObjectives},
    {599, 1, PveHOSObjectives},
    {600, 1, PveDTKObjectives},
    {601, 1, PveANObjectives},
    {602, 1, PveHOLObjectives},
    {603, 1, PveULDObjectives},
    {604, 1, PveGDObjectives},
    {608, 1, PveVHObjectives},
    {615, 1, PveOSObjectives},
    {616, 1, PveEOEObjectives},
    {619, 1, PveAKObjectives},
    {624, 1, PveVOAObjectives},
    {631, 1, PveICCObjectives},
    {632, 1, PveFOSObjectives},
    {649, 1, PveTOCRObjectives},
    {650, 1, PveTOC5Objectives},
    {658, 1, PvePOSObjectives},
    {668, 1, PveHORObjectives},
    {724, 1, PveRSObjectives},
}};

inline constexpr PveObjectiveSet const* FindPveObjectiveSet(std::uint32_t id)
{
    for (auto const& group : PveObjectiveSets)
        if (group.ProfileId == id)
            return &group;
    return nullptr;
}
}  // namespace PlayerbotPve
// clang-format on

#endif
