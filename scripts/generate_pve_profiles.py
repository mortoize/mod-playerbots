#!/usr/bin/env python3
"""Generate the own support catalog from checked-in data. No runtime addon dependency."""
import argparse
import json
from pathlib import Path

from generate_pve_instances import run as generate_instances
from generate_pve_objectives import run as generate_objectives

ROOT = Path(__file__).resolve().parents[1]
INPUT = ROOT / "data/pve/abilities.json"
OUTPUT = ROOT / "src/Mgr/Support/SupportAbilityCatalog.h"
HEADER = """/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 *
 * Spell-family data adapted from Mortoize's RaidCooldowns-WOTLK, commit 2de055fd5ff716414fc0077fc9bbc5dc804c6906.
 * The original MIT notice is in docs/credits/RaidCooldowns-MIT.txt.
 */

#ifndef PLAYERBOTS_SUPPORT_ABILITY_CATALOG_H
#define PLAYERBOTS_SUPPORT_ABILITY_CATALOG_H

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

// clang-format off
namespace PlayerbotPve
{
"""


def generate(data):
    abilities = data["abilities"]
    if data["schema_version"] != 1 or len(abilities) != 53:
        raise ValueError("Invalid support catalog version or family count")
    names = [entry["cpp_name"] for entry in abilities]
    codes = [entry["family"] for entry in abilities]
    if len(set(names)) != len(names) or len(set(codes)) != len(codes):
        raise ValueError("Duplicate ability name or family")
    resources = {}
    lines = [HEADER, "enum class AbilityFamily : std::uint16_t", "{", "    Unknown,"]
    lines += ["    " + name + "," for name in names]
    lines += ["};", "", "enum class AbilityMode : std::uint8_t", "{"]
    modes = sorted({entry["mode"] for entry in abilities})
    lines += ["    " + mode + "," for mode in modes]
    lines += ["};", "", "struct SupportAbilityDefinition", "{",
              "    AbilityFamily Family;", "    std::string_view Code;",
              "    std::uint32_t CanonicalSpell;", "    std::span<std::uint32_t const> SpellIds;",
              "    std::span<std::uint32_t const> AuraIds;", "    std::span<std::uint32_t const> LearnSpellIds;",
              "    std::span<std::uint32_t const> ProcAuraIds;", "    std::span<std::uint32_t const> PulseSpellIds;",
              "    AbilityMode Mode;", "    bool Mana;", "    bool Personal;",
              "    std::uint32_t RequiredTalent;", "};", ""]
    for entry in abilities:
        spells = entry["spell_ids"]
        canonical = entry["canonical_spell"]
        if not spells or any(not isinstance(spell, int) or spell <= 0 for spell in spells):
            raise ValueError("Missing native spell IDs")
        for spell in spells:
            previous = resources.setdefault(spell, canonical)
            if previous != canonical:
                raise ValueError("Native spell belongs to different cooldown resources")
        for field, suffix in [('spell_ids', 'SpellIds'), ('aura_ids', 'AuraIds'),
                              ('learn_spell_ids', 'LearnSpellIds'), ('proc_aura_ids', 'ProcAuraIds'),
                              ('pulse_spell_ids', 'PulseSpellIds')]:
            values = entry[field]
            if len(set(values)) != len(values) or any(type(value) is not int or value <= 0 for value in values):
                raise ValueError(f"Invalid native identities in {entry['family']}.{field}")
            lines += [f"inline constexpr std::array<std::uint32_t, {len(values)}> {entry['cpp_name']}{suffix} =",
                      "    {" + ", ".join(str(value) for value in values) + "};", ""]
    lines += [f"inline constexpr std::array<SupportAbilityDefinition, {len(abilities)}> SupportAbilityDefinitions =",
              "{{"]
    for entry in abilities:
        lines += [f"    {{AbilityFamily::{entry['cpp_name']}, \"{entry['family']}\", {entry['canonical_spell']},",
                  f"     {entry['cpp_name']}SpellIds, {entry['cpp_name']}AuraIds, {entry['cpp_name']}LearnSpellIds,",
                  f"     {entry['cpp_name']}ProcAuraIds, {entry['cpp_name']}PulseSpellIds, AbilityMode::{entry['mode']}, " +
                  f"{str(entry['mana']).lower()}, {str(entry['personal']).lower()}, {entry['required_talent']}}},"]
    lines += ["}};", "", "inline constexpr SupportAbilityDefinition const* FindSupportAbility(AbilityFamily family)",
              "{", "    auto index = static_cast<std::uint16_t>(family);",
              "    return index && index <= SupportAbilityDefinitions.size()",
              "               ? &SupportAbilityDefinitions[index - 1] : nullptr;",
              "}", "", "inline constexpr AbilityFamily FindSupportFamily(std::string_view code)", "{",
              "    for (auto const& definition : SupportAbilityDefinitions)",
              "        if (definition.Code == code)", "            return definition.Family;",
              "    return AbilityFamily::Unknown;", "}", "",
              "inline constexpr std::uint32_t SupportResourceForSpell(std::uint32_t spell)", "{",
              "    switch (spell)", "    {"]
    groups = {}
    for spell, resource in sorted(resources.items()):
        groups.setdefault(resource, []).append(spell)
    for resource, spells in groups.items():
        lines += [f"        case {spell}:" for spell in spells]
        lines += [f"            return {resource};"]
    lines += ["        default:", "            return 0;", "    }", "}", ""]
    for fields, function in [(['aura_ids', 'proc_aura_ids'], 'SupportResourceForAura'),
                             (['pulse_spell_ids'], 'SupportResourceForPulse')]:
        identities = {}
        for entry in abilities:
            for field in fields:
                for identity in entry[field]:
                    resource = entry['canonical_spell']
                    if identities.setdefault(identity, resource) != resource:
                        raise ValueError('Effect belongs to conflicting resources')
        lines += [f"inline constexpr std::uint32_t {function}(std::uint32_t spell)",
                  "{", "    switch (spell)", "    {"]
        for identity, resource in sorted(identities.items()):
            lines += [f"        case {identity}: return {resource};"]
        lines += ["        default: return 0;", "    }", "}", ""]
    lines += ["}", "// clang-format on", "", "#endif", ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Check the committed catalog without changes")
    args = parser.parse_args()
    output = generate(json.loads(INPUT.read_text(encoding="utf-8")))
    if args.check:
        if OUTPUT.read_text(encoding="utf-8") != output:
            raise SystemExit("Support catalog is out of date; run scripts/generate_pve_profiles.py")
    else:
        OUTPUT.parent.mkdir(parents=True, exist_ok=True)
        OUTPUT.write_text(output, encoding="utf-8", newline="\n")
    print("Support catalog: 53 families; shared spell resources are consistent")
    generate_instances(args.check)
    generate_objectives(args.check)


if __name__ == "__main__":
    main()
