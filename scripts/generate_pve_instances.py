#!/usr/bin/env python3
"""Validate the paired native source and generate the own instance declarations."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re

ROOT = Path(__file__).resolve().parents[1]
INPUT = ROOT / 'data/pve/instances.json'
OUTPUT = ROOT / 'src/Mgr/Pve/PveContentCatalog.h'
HEADER = '''/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 *
 * Native identities are checked against the paired core source listed in data/pve/instances.json.
 */

#ifndef PLAYERBOTS_PVE_CONTENT_CATALOG_H
#define PLAYERBOTS_PVE_CONTENT_CATALOG_H

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

// clang-format off
namespace PlayerbotPve
{
enum class PveNativeSelectorKind : std::uint8_t
{
    BossState,
    Data,
    SaveState
};

enum class PveContentStatus : std::uint8_t
{
    Declared,
    Ready
};

struct PveNativeSelector
{
    std::string_view Symbol;
    PveNativeSelectorKind Kind;
    std::uint32_t Value;
    bool RequiredState;
};

struct PveContentProfile
{
    std::uint32_t Id;
    std::uint32_t Version;
    std::string_view Code;
    std::string_view NativeScript;
    bool Raid;
    std::uint8_t DifficultyMask;
    PveContentStatus Status;
    std::span<PveNativeSelector const> Selectors;
};

'''


def validate(data, core):
    if data['schema_version'] != 1 or len(data['profiles']) != 25:
        raise ValueError('The Wrath instance declaration must contain 25 profiles')
    if not re.fullmatch(r'[0-9a-f]{40}', data['native_core']['commit']):
        raise ValueError('Missing paired native core identity')
    ids, codes, checked = set(), set(), {}
    for profile in data['profiles']:
        if type(profile['profile_id']) is not int or not 0 < profile['profile_id'] <= 65535:
            raise ValueError('Invalid native map/profile identity')
        if profile['profile_id'] in ids or profile['code'] in codes:
            raise ValueError('Duplicate native profile identity')
        ids.add(profile['profile_id'])
        codes.add(profile['code'])
        if not re.fullmatch(r'[A-Z][A-Z0-9]*', profile['code']) or profile['kind'] not in ['Dungeon', 'Raid']:
            raise ValueError('Invalid profile code or group type')
        if type(profile['profile_version']) is not int or not 0 < profile['profile_version'] <= 0xffffffff:
            raise ValueError('Invalid profile version')
        modes = profile['modes']
        if not modes or modes != sorted(set(modes)) or any(type(m) is not int or not 0 <= m <= 3 for m in modes):
            raise ValueError('Invalid native difficulties')
        if profile['kind'] == 'Dungeon' and modes != [0, 1]:
            raise ValueError('Wrath dungeon declarations need native normal and heroic')
        if not re.fullmatch(r'instance_[a-z0-9_]+', profile['native_script']):
            raise ValueError('Missing native instance script identity')
        if profile['status'] != 'Declared':
            raise ValueError('Ready profiles require executable route, mechanic, readiness and completion adapters')
        if profile['routes'] or profile['mechanics'] or profile['readiness_policy'] is not None or profile['completion'] is not None:
            raise ValueError('Executable profile data needs its adapter schema before activation')
        symbols = set()
        for selector in profile['selectors']:
            symbol = selector['symbol']
            if not re.fullmatch(r'[A-Z][A-Z0-9_]*', symbol) or symbol in symbols:
                raise ValueError('Invalid or duplicate native selector')
            symbols.add(symbol)
            if selector['kind'] not in ['BossState', 'Data', 'SaveState']:
                raise ValueError('Unresolved native selector kind')
            if type(selector['value']) is not int or not 0 <= selector['value'] <= 0xffffffff:
                raise ValueError('Invalid native selector value')
            if type(selector['required_state']) is not bool:
                raise ValueError('Invalid required-state marker')
            if selector['kind'] == 'SaveState' and (profile['code'] != 'VOA' or selector['value'] >= 4):
                raise ValueError('Unregistered native save-state layout')
        if not any(s['required_state'] for s in profile['selectors']):
            raise ValueError('Profile has no native completion-state references')
        if profile['code'] == 'VOA' and profile['save_state'] != dict(tag=['V', 'A'], states=4, format_version=1):
            raise ValueError('Changed native Vault save-state layout')
        if profile['code'] != 'VOA' and profile['save_state'] is not None:
            raise ValueError('Unregistered native save-state format')
        if not profile['source_lock'] or profile['native_header'] not in {s['path'] for s in profile['source_lock']}:
            raise ValueError('Native declaration lacks its source lock')
        for source in profile['source_lock']:
            relative = PurePosixPath(source['path'])
            if relative.is_absolute() or '..' in relative.parts or relative.parts[:1] != ('src',):
                raise ValueError('Invalid native source path')
            path = (core / str(relative)).resolve()
            if not path.is_relative_to(core.resolve()):
                raise ValueError('Native source path leaves the paired core')
            if path not in checked:
                checked[path] = hashlib.sha256(path.read_bytes()).hexdigest()
            if not re.fullmatch(r'[0-9a-f]{64}', source['sha256']) or checked[path] != source['sha256']:
                raise ValueError('Changed paired native source: ' + source['path'])
    if sum(p['kind'] == 'Dungeon' for p in data['profiles']) != 16:
        raise ValueError('The Wrath declaration needs 16 dungeons and 9 raids')


def generate(data):
    lines = [HEADER.rstrip(), '', 'inline constexpr std::string_view PveContentCoreCommit = "' + data['native_core']['commit'] + '";', '']
    profiles = sorted(data['profiles'], key=lambda p: p['profile_id'])
    for profile in profiles:
        name = 'Pve' + profile['code'] + 'Selectors'
        lines += [f'inline constexpr std::array<PveNativeSelector, {len(profile["selectors"])}> {name} =', '{{']
        for selector in profile['selectors']:
            lines += [f'    {{"{selector["symbol"]}", PveNativeSelectorKind::{selector["kind"]}, '
                      f'{selector["value"]}, {str(selector["required_state"]).lower()}}},']
        lines += ['}};', '']
    lines += ['inline constexpr std::array<PveContentProfile, 25> PveContentProfiles =', '{{']
    for profile in profiles:
        mask = sum(1 << m for m in profile['modes'])
        lines += [f'    {{{profile["profile_id"]}, {profile["profile_version"]}, "{profile["code"]}", '
                  f'"{profile["native_script"]}", {str(profile["kind"] == "Raid").lower()}, {mask},',
                  f'     PveContentStatus::Declared, Pve{profile["code"]}Selectors}},']
    lines += ['}};', '', 'inline constexpr PveContentProfile const* FindPveContentProfile(std::uint32_t id)',
              '{', '    for (auto const& profile : PveContentProfiles)',
              '        if (profile.Id == id)', '            return &profile;', '    return nullptr;', '}',
              '}  // namespace PlayerbotPve', '// clang-format on', '', '#endif', '']
    return '\n'.join(lines)


def run(check=False, core=None):
    data = json.loads(INPUT.read_text(encoding='utf-8'))
    validate(data, core or ROOT.parents[1])
    output = generate(data)
    if check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding='utf-8') != output:
            raise ValueError('Instance catalog is out of date; run scripts/generate_pve_profiles.py')
    else:
        OUTPUT.write_text(output, encoding='utf-8', newline='\n')
    print('Instance declarations: 25 source-locked profiles; none production-enabled')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--core-root', type=Path)
    args = parser.parse_args()
    run(args.check, args.core_root)
