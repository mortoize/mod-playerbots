"""Fresh private actor state; preserve original native schemas, reference data and fixture histories."""
import hashlib
import json
import re
import subprocess

CHARACTER_REFERENCES = {'addons', 'instance_reset', 'updates', 'active_arena_season',
                        'pool_quest_save', 'updates_include', 'world_state', 'worldstates', 'warden_action'}

REFERENCES = {
    'ai_playerbot_texts', 'ai_playerbot_texts_chance', 'playerbots_bis_gear',
    'playerbots_custom_strategy', 'playerbots_dungeon_suggestion_abbrevation',
    'playerbots_dungeon_suggestion_definition', 'playerbots_dungeon_suggestion_strategy',
    'playerbots_enchants', 'playerbots_equip_cache', 'playerbots_item_info_cache',
    'playerbots_rarity_cache', 'playerbots_rnditem_cache', 'playerbots_tele_cache',
    'playerbots_travelnode', 'playerbots_travelnode_link', 'playerbots_travelnode_path',
    'playerbots_weightscale_data', 'playerbots_weightscales', 'updates', 'updates_include',
    'version_db_playerbots',
}


def prepare_actor_databases(client, names, suffix, directory):
    assert re.fullmatch(r'[a-z0-9]{1,24}', suffix)
    assert names == {kind: 'playerbots_native_full_' + kind + '_test'
                     for kind in ['auth', 'characters', 'world', 'playerbots']}
    target = dict(names)
    for kind in ['characters', 'playerbots']:
        target[kind] += '_' + suffix
        assert len(target[kind]) <= 64
    def query(sql):
        return subprocess.check_output(client + ['--raw', '-e', sql], text=True)
    bind_query = ('SELECT guid,instance,permanent FROM ' + names['characters'] +
                  '.character_instance ORDER BY guid,instance,permanent')
    source_binds = query(bind_query)
    schema, statements = [], ['SET FOREIGN_KEY_CHECKS=0;']
    for kind in ['characters', 'playerbots']:
        statements.append('CREATE DATABASE `' + target[kind] + '` CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;')
    for kind, expected in [('characters', 114), ('playerbots', 37)]:
        tables = query("SELECT TABLE_NAME FROM information_schema.tables WHERE TABLE_SCHEMA='" +
                       names[kind] + "' AND TABLE_TYPE='BASE TABLE' ORDER BY TABLE_NAME").splitlines()
        assert len(tables) == expected, (kind, len(tables))
        assert (CHARACTER_REFERENCES if kind == 'characters' else REFERENCES) <= set(tables)
        definitions = []
        native_ddl = {}
        for table in tables:
            assert re.fullmatch(r'[a-zA-Z0-9_]+', table)
            row = query('SHOW CREATE TABLE `' + names[kind] + '`.`' + table + '`')
            prefix, ddl = row.split('\t', 1)
            assert prefix == table and ddl.startswith('CREATE TABLE `' + table + '` ')
            native_ddl[table] = ddl.rstrip()
            definitions.append(dict(table=table, sha256=hashlib.sha256(ddl.encode()).hexdigest(),
                                    foreign_keys=ddl.count('FOREIGN KEY')))
        statements.append('USE `' + target[kind] + '`;')
        copied = []
        for table in tables:
            ddl = native_ddl[table]
            for referenced_kind in ['characters', 'playerbots']:
                ddl = ddl.replace('`' + names[referenced_kind] + '`.`', '`' + target[referenced_kind] + '`.`')
            statements.append(ddl + ';')
            if table in (CHARACTER_REFERENCES if kind == 'characters' else REFERENCES):
                copied.append(table)
                statements.append('INSERT INTO `' + target[kind] + '`.`' + table + '` SELECT * FROM `' + names[kind] + '`.`' + table + '`;')
        schema.append(dict(kind=kind, source=names[kind], target=target[kind], tables=expected,
                           native_definition_sha256=definitions, copied_reference_tables=copied))
    statements.append('SET FOREIGN_KEY_CHECKS=1;')
    sql = '\n'.join(statements) + '\n'
    (directory / 'fresh-actor-schema.sql').write_text(sql)
    assert client[:2] == ['docker', 'exec']
    input_client = list(client)
    if input_client[2] != '-i':
        input_client.insert(2, '-i')
    result = subprocess.run(input_client, input=sql.encode(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (directory / 'fresh-actor-schema.log').write_bytes(result.stdout)
    assert result.returncode == 0
    for item in schema:
        count = query("SELECT COUNT(*) FROM information_schema.tables WHERE TABLE_SCHEMA='" + item['target'] + "'").strip()
        assert int(count) == item['tables']
        constraints = query("SELECT COUNT(*) FROM information_schema.referential_constraints WHERE CONSTRAINT_SCHEMA='" + item['target'] + "'").strip()
        assert int(constraints) == sum(row['foreign_keys'] for row in item['native_definition_sha256'])
    assert query('SELECT COUNT(*) FROM ' + target['characters'] + '.characters').strip() == '0'
    assert query('SELECT COUNT(*) FROM ' + target['characters'] + '.character_instance').strip() == '0'
    assert int(query('SELECT COUNT(*) FROM ' + target['characters'] + '.active_arena_season').strip()) > 0
    for table in ['playerbots_admin_registry', 'playerbots_account_type', 'playerbots_pve_runs']:
        assert query('SELECT COUNT(*) FROM ' + target['playerbots'] + '.' + table).strip() == '0'
    assert source_binds == query(bind_query)
    report = dict(suffix=suffix, names=target, newly_created=True, schema=schema,
                  sql_sha256=hashlib.sha256(sql.encode()).hexdigest(),
                  original_binding_rows_sha256=hashlib.sha256(source_binds.encode()).hexdigest(),
                  original_bindings_unchanged=True, original_schemas_preserved=True, native_foreign_keys_preserved=True,
                  character_state='Empty new native actor state; all original base character-schema reference/seed tables copied',
                  playerbots_state='Original reference/catalog/cache data copied; new actor/ownership state empty',
                  world='Original complete native World database shared read only by fixture preparation', live_sql=False)
    (directory / 'fresh-actor-databases.json').write_text(json.dumps(report, indent=2) + '\n')
    return report
