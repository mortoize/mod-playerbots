#!/usr/bin/env python3
"""Generate explicitly selected encounter objectives, independently of run-clear authority."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'src/Mgr/Pve/PveObjectiveCatalog.h'
HEADER = '''/*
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

'''


def generate(data, content):
    profiles = {p['profile_id']: p for p in content['profiles']}
    if data['schema_version'] != 1 or len(data['profiles']) != len(profiles):
        raise ValueError('Objectives must cover every native content profile')
    seen = set()
    lines = [HEADER.rstrip(), '']
    for group in sorted(data['profiles'], key=lambda p: p['profile_id']):
        identity = group['profile_id']
        profile = profiles.get(identity)
        if profile is None or identity in seen or group['profile_version'] != profile['profile_version']:
            raise ValueError('Unknown, duplicate or stale objective profile')
        seen.add(identity)
        selectors = {s['symbol']: (i, s) for i, s in enumerate(profile['selectors'])}
        covered = set()
        rules = group['objectives']
        if not rules or len(rules) > 64:
            raise ValueError('Invalid objective count')
        lines += [f'inline constexpr std::array<PveObjectiveRule, {len(rules)}> Pve{profile["code"]}Objectives =', '{{']
        for rule in rules:
            symbol = rule['selector']
            if symbol not in selectors or symbol in covered:
                raise ValueError('Unknown or duplicate objective selector')
            covered.add(symbol)
            modes = rule['modes']
            if not modes or modes != sorted(set(modes)) or any(type(m) is not int or m not in profile['modes'] for m in modes):
                raise ValueError('Invalid objective difficulty')
            if type(rule['optional']) is not bool or rule['expected'] != 'Done':
                raise ValueError('Objectives require an explicit native DONE state')
            index, selector = selectors[symbol]
            if rule['kind'] not in ['Encounter', 'EventGate']:
                raise ValueError('Invalid objective kind')
            if rule['kind'] == 'Encounter' and not selector['required_state']:
                raise ValueError('A counter or event gate cannot be promoted to an encounter')
            mask = sum(1 << m for m in modes)
            lines += [f'    {{{index}, {mask}, {str(rule["optional"]).lower()}, PveObjectiveKind::{rule["kind"]}}},']
        if not {s['symbol'] for s in profile['selectors'] if s['required_state']}.issubset(covered):
            raise ValueError('A declared encounter lacks an explicit objective policy')
        lines += ['}};', '']
    lines += [f'inline constexpr std::array<PveObjectiveSet, {len(profiles)}> PveObjectiveSets =', '{{']
    for group in sorted(data['profiles'], key=lambda p: p['profile_id']):
        p = profiles[group['profile_id']]
        lines += [f'    {{{p["profile_id"]}, {p["profile_version"]}, Pve{p["code"]}Objectives}},']
    lines += ['}};', '', 'inline constexpr PveObjectiveSet const* FindPveObjectiveSet(std::uint32_t id)',
              '{', '    for (auto const& group : PveObjectiveSets)',
              '        if (group.ProfileId == id)', '            return &group;', '    return nullptr;', '}',
              '}  // namespace PlayerbotPve', '// clang-format on', '', '#endif', '']
    return '\n'.join(lines)


def run(check=False):
    data = json.loads((ROOT / 'data/pve/objectives.json').read_text(encoding='utf-8'))
    content = json.loads((ROOT / 'data/pve/instances.json').read_text(encoding='utf-8'))
    output = generate(data, content)
    if check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding='utf-8') != output:
            raise ValueError('Objective catalog is out of date; run scripts/generate_pve_profiles.py')
    else:
        OUTPUT.write_text(output, encoding='utf-8', newline='\n')
    print('Instance objectives: 25 explicit encounter/event-gate sets; no run-clear authority')
