/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_PVE_RUN_STATEMENTS_H
#define PLAYERBOTS_PVE_RUN_STATEMENTS_H

#include <array>
#include <cstdint>
#include <string_view>

#include "PlayerbotsDatabase.h"

namespace PlayerbotPve
{
struct PveStatementDefinition
{
    PlayerbotsDatabaseStatements Index;
    std::string_view Sql;

    constexpr std::uint8_t Parameters() const
    {
        std::uint8_t count = 0;
        for (auto value : Sql)
            if (value == '?')
                ++count;
        return count;
    }
};

inline constexpr std::array PveStatements = {
    // The requested GUID row exists even when its lease does not. A null result
    // therefore means an unknown read, not twenty-five free bots.
    PveStatementDefinition{
        PLAYERBOTS_SEL_PVE_LEASE_CANDIDATES,
        "SELECT CAST(requested.bot_guid AS UNSIGNED),lease.generation,lease.run_id,lease.boot_epoch,"
        "CAST(CASE WHEN lease.run_id IS NULL THEN 1 WHEN lease.expires_at<=UTC_TIMESTAMP(3) THEN 1 ELSE 0 END AS "
        "UNSIGNED),"
        "CAST(GREATEST(0,TIMESTAMPDIFF(MICROSECOND,UTC_TIMESTAMP(3),lease.expires_at) DIV 1000) AS UNSIGNED) "
        "FROM (SELECT ? AS bot_guid UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? "
        "UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? "
        "UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? "
        "UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? "
        "UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ? UNION ALL SELECT ?) requested "
        "LEFT JOIN playerbots_pve_leases lease ON lease.realm_id=? AND lease.bot_guid=requested.bot_guid "
        "WHERE requested.bot_guid<>0 ORDER BY requested.bot_guid"},
    PveStatementDefinition{
        PLAYERBOTS_INS_PVE_LEASE_ROW,
        "INSERT INTO playerbots_pve_leases (realm_id,bot_guid,generation,updated_at) VALUES (?,?,0,UTC_TIMESTAMP(3)) "
        "ON DUPLICATE KEY UPDATE bot_guid=bot_guid"},
    PveStatementDefinition{
        PLAYERBOTS_GUARD_PVE_AVAILABLE_LEASE,
        "SELECT bot_guid FROM playerbots_pve_leases WHERE realm_id=? AND bot_guid=? AND generation=? "
        "AND generation<18446744073709551614 AND (run_id IS NULL OR "
        "(expires_at IS NOT NULL AND expires_at<=UTC_TIMESTAMP(3) AND ?=1)) FOR UPDATE"},
    PveStatementDefinition{PLAYERBOTS_GUARD_PVE_OWNED_LEASE,
                           "SELECT bot_guid FROM playerbots_pve_leases WHERE realm_id=? AND bot_guid=? AND run_id=? "
                           "AND generation=? AND boot_epoch=? AND generation<18446744073709551615 "
                           "AND CASE ? WHEN 0 THEN TRUE WHEN 1 THEN expires_at>UTC_TIMESTAMP(3) "
                           "WHEN 2 THEN expires_at IS NOT NULL AND expires_at<=UTC_TIMESTAMP(3) "
                           "ELSE FALSE END FOR UPDATE"},
    PveStatementDefinition{
        PLAYERBOTS_GUARD_PVE_RUN,
        "SELECT run_id FROM playerbots_pve_runs WHERE realm_id=? AND run_id=? AND revision=? AND boot_epoch=? "
        "AND state=? AND profile_version=? AND event_seq=? AND revision<18446744073709551615 "
        "AND event_seq<18446744073709551615 AND (human_control_seen=0 OR ?<>1) AND lease_count=? "
        "AND profile_id=? AND (outcome IS NULL OR ? IN (10,11,12,13,14)) "
        "AND (?=0 OR active_group_guid=?) AND COALESCE(map_id,0)=? "
        "AND COALESCE(instance_id,0)=? AND difficulty=? AND mode_mask=? FOR UPDATE"},
    PveStatementDefinition{PLAYERBOTS_GUARD_PVE_GROUP_BINDING,
                           "SELECT run_id FROM playerbots_pve_runs WHERE realm_id=? AND run_id=? AND revision=? "
                           "AND (active_group_guid IS NULL OR ?=0 OR active_group_guid=?) FOR UPDATE"},
    PveStatementDefinition{
        PLAYERBOTS_INS_PVE_RUN,
        "INSERT INTO playerbots_pve_runs (realm_id,run_id,profile_id,profile_version,state,revision,boot_epoch,"
        "control_mode,map_id,difficulty,mode_mask,lease_count,event_seq,created_at,updated_at) "
        "VALUES (?,?,?,?,2,1,?,1,?,?,?,?,1,UTC_TIMESTAMP(3),UTC_TIMESTAMP(3))"},
    PveStatementDefinition{
        PLAYERBOTS_INS_PVE_MEMBER,
        "INSERT INTO playerbots_pve_members (realm_id,run_id,member_guid,member_kind,role,subgroup,session_epoch,"
        "ai_epoch,controller_guid,control_epoch,lease_generation,joined_at) "
        "VALUES (?,?,?,1,?,?,?,?,NULLIF(?,0),?,?,UTC_TIMESTAMP(3))"},
    PveStatementDefinition{PLAYERBOTS_UPD_PVE_RESERVE_LEASE,
                           "UPDATE playerbots_pve_leases SET run_id=?,generation=generation+1,boot_epoch=?,"
                           "expires_at=DATE_ADD(UTC_TIMESTAMP(3),INTERVAL 90 SECOND),updated_at=UTC_TIMESTAMP(3) "
                           "WHERE realm_id=? AND bot_guid=? AND generation=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_RENEW_LEASE,
        "UPDATE playerbots_pve_leases SET expires_at=DATE_ADD(UTC_TIMESTAMP(3),INTERVAL 90 SECOND),"
        "updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND bot_guid=? AND run_id=? AND generation=? AND boot_epoch=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_RELEASE_LEASE,
        "UPDATE playerbots_pve_leases SET run_id=NULL,generation=generation+1,boot_epoch=NULL,expires_at=NULL,"
        "updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND bot_guid=? AND run_id=? AND generation=? AND boot_epoch=?"},
    PveStatementDefinition{PLAYERBOTS_UPD_PVE_MEMBER_LEFT,
                           "UPDATE playerbots_pve_members SET left_at=COALESCE(left_at,UTC_TIMESTAMP(3)) "
                           "WHERE realm_id=? AND run_id=? AND member_guid=? AND lease_generation=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_MEMBERS_LEFT,
        "UPDATE playerbots_pve_members SET left_at=COALESCE(left_at,UTC_TIMESTAMP(3)) WHERE realm_id=? AND run_id=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_RUN_TRANSITION,
        "UPDATE playerbots_pve_runs SET state=?,human_control_seen=(human_control_seen=1 OR ?=2),control_mode=?,"
        "outcome=COALESCE(outcome,NULLIF(?,0)),"
        "completed_at=CASE WHEN ?<>0 THEN COALESCE(completed_at,UTC_TIMESTAMP(3)) ELSE completed_at END,"
        "profile_id=?,profile_version=?,map_id=?,instance_id=NULLIF(?,0),difficulty=?,mode_mask=?,revision=revision+1,"
        "event_seq=event_seq+1,"
        "updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND run_id=? AND revision=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_RUN_ACK,
        "UPDATE playerbots_pve_runs SET last_confirmed_step=?,"
        "active_group_guid=COALESCE(active_group_guid,NULLIF(?,0)),revision=revision+1,event_seq=event_seq+1,"
        "updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND run_id=? AND revision=?"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_RUN_RELEASE,
        "UPDATE playerbots_pve_runs SET state=14,revision=revision+1,event_seq=event_seq+1,active_group_guid=NULL,"
        "ended_at=UTC_TIMESTAMP(3),updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND run_id=? AND revision=?"},
    PveStatementDefinition{
        PLAYERBOTS_INS_PVE_EVENT,
        "INSERT INTO playerbots_pve_events (realm_id,run_id,seq,operation_id,event_kind,run_revision,step_id,"
        "actor_guid,native_ref,reason_code,detail,created_at) "
        "VALUES (?,?,?,?,?,?,NULLIF(?,''),NULLIF(?,0),NULLIF(?,0),?,?,UTC_TIMESTAMP(3))"},
    PveStatementDefinition{
        PLAYERBOTS_SEL_PVE_RUN,
        "SELECT profile_id,profile_version,state,outcome,revision,boot_epoch,control_mode,active_group_guid,"
        "map_id,instance_id,difficulty,mode_mask,last_confirmed_step,event_seq,human_control_seen,lease_count "
        "FROM (SELECT 1) anchor LEFT JOIN playerbots_pve_runs ON realm_id=? AND run_id=?"},
    PveStatementDefinition{
        PLAYERBOTS_SEL_PVE_MEMBERS,
        "SELECT member_guid,member_kind,role,subgroup,session_epoch,ai_epoch,controller_guid,control_epoch,"
        "lease_generation FROM playerbots_pve_members WHERE realm_id=? AND run_id=? AND left_at IS NULL "
        "ORDER BY member_guid"},
    PveStatementDefinition{PLAYERBOTS_SEL_PVE_RUN_LEASES,
                           "SELECT bot_guid,generation,boot_epoch,CAST(expires_at>UTC_TIMESTAMP(3) AS UNSIGNED) FROM "
                           "playerbots_pve_leases "
                           "WHERE realm_id=? AND run_id=? ORDER BY bot_guid"},
    PveStatementDefinition{
        PLAYERBOTS_SEL_PVE_OPERATION,
        "SELECT CAST(EXISTS(SELECT 1 FROM playerbots_pve_events WHERE realm_id=? AND run_id=? AND operation_id=? "
        "AND event_kind=1) AS UNSIGNED),CAST(EXISTS(SELECT 1 FROM playerbots_pve_events WHERE realm_id=? AND run_id=? "
        "AND operation_id=? AND event_kind=2) AS UNSIGNED)"},
    PveStatementDefinition{PLAYERBOTS_SEL_PVE_RECOVERABLE_RUNS,
                           "SELECT r.run_id,r.boot_epoch,r.revision FROM (SELECT 1) anchor LEFT JOIN "
                           "(SELECT run_id,boot_epoch,revision FROM playerbots_pve_runs WHERE realm_id=? AND state<>14 "
                           "AND (?=0 OR run_id>?) ORDER BY run_id LIMIT 128) r ON 1=1 ORDER BY r.run_id"},
    PveStatementDefinition{
        PLAYERBOTS_DEL_PVE_OLD_EVENTS,
        "DELETE FROM playerbots_pve_events WHERE realm_id=? AND created_at<DATE_SUB(UTC_TIMESTAMP(3),INTERVAL ? DAY) "
        "AND run_id IN (SELECT run_id FROM playerbots_pve_runs WHERE realm_id=? AND state=14) "
        "AND NOT EXISTS(SELECT 1 FROM playerbots_pve_leases l WHERE l.realm_id=playerbots_pve_events.realm_id "
        "AND l.run_id=playerbots_pve_events.run_id) "
        "ORDER BY created_at LIMIT ?"},
    PveStatementDefinition{
        PLAYERBOTS_DEL_PVE_OLD_MEMBERS,
        "DELETE FROM playerbots_pve_members WHERE realm_id=? AND run_id IN "
        "(SELECT run_id FROM playerbots_pve_runs WHERE realm_id=? AND state=14 "
        "AND ended_at<DATE_SUB(UTC_TIMESTAMP(3),INTERVAL ? DAY)) "
        "AND NOT EXISTS(SELECT 1 FROM playerbots_pve_leases l WHERE l.realm_id=playerbots_pve_members.realm_id "
        "AND l.run_id=playerbots_pve_members.run_id) LIMIT ?"},
    PveStatementDefinition{
        PLAYERBOTS_DEL_PVE_OLD_RUNS,
        "DELETE FROM playerbots_pve_runs WHERE realm_id=? AND state=14 "
        "AND ended_at<DATE_SUB(UTC_TIMESTAMP(3),INTERVAL ? DAY) "
        "AND NOT EXISTS(SELECT 1 FROM playerbots_pve_members member WHERE member.realm_id=playerbots_pve_runs.realm_id "
        "AND member.run_id=playerbots_pve_runs.run_id) "
        "AND NOT EXISTS(SELECT 1 FROM playerbots_pve_events event WHERE event.realm_id=playerbots_pve_runs.realm_id "
        "AND event.run_id=playerbots_pve_runs.run_id) "
        "AND NOT EXISTS(SELECT 1 FROM playerbots_pve_leases lease WHERE lease.realm_id=playerbots_pve_runs.realm_id "
        "AND lease.run_id=playerbots_pve_runs.run_id) ORDER BY ended_at LIMIT ?"},
    PveStatementDefinition{
        PLAYERBOTS_GUARD_PVE_INTENT,
        "SELECT operation_id FROM playerbots_pve_events WHERE realm_id=? AND run_id=? AND operation_id=? "
        "AND event_kind=1 FOR UPDATE"},
    PveStatementDefinition{
        PLAYERBOTS_SEL_PVE_SNAPSHOT,
        "SELECT r.profile_id,r.profile_version,r.state,r.outcome,r.revision,r.boot_epoch,r.control_mode,"
        "r.active_group_guid,r.map_id,r.instance_id,r.difficulty,r.mode_mask,r.last_confirmed_step,r.event_seq,"
        "r.human_control_seen,r.lease_count,m.member_guid,m.member_kind,m.role,m.subgroup,m.session_epoch,"
        "m.ai_epoch,m.controller_guid,m.control_epoch,m.lease_generation,l.run_id,l.generation,l.boot_epoch,"
        "CAST(GREATEST(0,TIMESTAMPDIFF(MICROSECOND,UTC_TIMESTAMP(3),l.expires_at) DIV 1000) AS UNSIGNED),"
        "CAST(CASE WHEN l.run_id IS NULL THEN 1 WHEN l.expires_at<=UTC_TIMESTAMP(3) THEN 1 ELSE 0 END AS UNSIGNED),"
        "event_origin.operation_id,CAST(CASE WHEN event_origin.event_kind=1 AND event_origin.run_revision=1 "
        "AND BINARY event_origin.step_id='reserve' AND event_origin.actor_guid IS NULL AND event_origin.native_ref IS "
        "NULL "
        "AND (r.revision>2 OR NOT EXISTS(SELECT 1 FROM playerbots_pve_events later "
        "WHERE later.realm_id=r.realm_id AND later.run_id=r.run_id AND later.seq>r.event_seq)) "
        "THEN 1 ELSE 0 END AS UNSIGNED),creation.operation_id,creation.actor_guid "
        "FROM (SELECT 1) anchor LEFT JOIN playerbots_pve_runs r ON r.realm_id=? AND r.run_id=? "
        "LEFT JOIN playerbots_pve_members m ON m.realm_id=r.realm_id AND m.run_id=r.run_id AND m.left_at IS NULL "
        "LEFT JOIN playerbots_pve_leases l ON l.realm_id=m.realm_id AND l.bot_guid=m.member_guid "
        "LEFT JOIN playerbots_pve_events event_origin ON event_origin.realm_id=r.realm_id "
        "AND event_origin.run_id=r.run_id AND event_origin.seq=1 "
        "LEFT JOIN playerbots_pve_events creation ON r.revision=2 AND r.event_seq=2 "
        "AND creation.realm_id=r.realm_id AND creation.run_id=r.run_id AND creation.seq=2 "
        "AND creation.event_kind=1 AND creation.run_revision=2 AND BINARY creation.step_id='create-group' "
        "AND creation.actor_guid IS NOT NULL AND creation.native_ref IS NULL "
        "ORDER BY m.member_guid LIMIT 26"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_ADOPT_RUN,
        "UPDATE playerbots_pve_runs SET boot_epoch=?,state=CASE WHEN outcome IS NULL THEN 9 ELSE 13 END,"
        "control_mode=CASE WHEN human_control_seen=1 THEN 2 ELSE 3 END,revision=revision+1,event_seq=event_seq+1,"
        "updated_at=UTC_TIMESTAMP(3) WHERE realm_id=? AND run_id=? AND revision=?"},
    PveStatementDefinition{
        PLAYERBOTS_GUARD_PVE_MEMBER,
        "SELECT member_guid FROM playerbots_pve_members WHERE realm_id=? AND run_id=? AND member_guid=? "
        "AND member_kind=1 AND lease_generation=? AND left_at IS NULL FOR UPDATE"},
    PveStatementDefinition{
        PLAYERBOTS_UPD_PVE_ADOPT_MEMBER,
        "UPDATE playerbots_pve_members SET role=?,subgroup=?,session_epoch=?,ai_epoch=?,controller_guid=NULLIF(?,0),"
        "control_epoch=?,lease_generation=? WHERE realm_id=? AND run_id=? AND member_guid=? AND left_at IS NULL"}};

static_assert(PveStatements.size() == MAX_PLAYERBOTS_STATEMENTS - PLAYERBOTS_SEL_PVE_LEASE_CANDIDATES);

inline constexpr PveStatementDefinition const* FindPveStatement(PlayerbotsDatabaseStatements index)
{
    auto offset = static_cast<std::uint32_t>(index) - PLAYERBOTS_SEL_PVE_LEASE_CANDIDATES;
    return offset < PveStatements.size() ? &PveStatements[offset] : nullptr;
}
}  // namespace PlayerbotPve

#endif
