-- Module-owned autonomous PvE state. Character, talent, gear and instance bindings are unchanged.
-- Released lease rows retain their monotonically increasing generation.
CREATE TABLE IF NOT EXISTS `playerbots_pve_runs` (
  `realm_id` INT UNSIGNED NOT NULL,
  `run_id` BINARY(16) NOT NULL,
  `profile_id` VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `profile_version` INT UNSIGNED NOT NULL,
  `state` TINYINT UNSIGNED NOT NULL,
  `outcome` TINYINT UNSIGNED NULL,
  `revision` BIGINT UNSIGNED NOT NULL,
  `boot_epoch` BINARY(16) NOT NULL,
  `control_mode` TINYINT UNSIGNED NOT NULL,
  `human_control_seen` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `lease_count` TINYINT UNSIGNED NOT NULL,
  `active_group_guid` BIGINT UNSIGNED NULL,
  `map_id` SMALLINT UNSIGNED NULL,
  `instance_id` INT UNSIGNED NULL,
  `difficulty` TINYINT UNSIGNED NULL,
  `mode_mask` INT UNSIGNED NOT NULL DEFAULT 0,
  `last_confirmed_step` VARCHAR(96) CHARACTER SET ascii COLLATE ascii_bin NULL,
  `event_seq` BIGINT UNSIGNED NOT NULL DEFAULT 0,
  `created_at` DATETIME(3) NOT NULL,
  `updated_at` DATETIME(3) NOT NULL,
  `completed_at` DATETIME(3) NULL,
  `ended_at` DATETIME(3) NULL,
  PRIMARY KEY (`realm_id`, `run_id`),
  UNIQUE KEY `uq_active_group` (`realm_id`, `active_group_guid`),
  KEY `ix_recovery` (`realm_id`, `state`, `updated_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `playerbots_pve_members` (
  `realm_id` INT UNSIGNED NOT NULL,
  `run_id` BINARY(16) NOT NULL,
  `member_guid` BIGINT UNSIGNED NOT NULL,
  `member_kind` TINYINT UNSIGNED NOT NULL,
  `role` TINYINT UNSIGNED NOT NULL,
  `subgroup` TINYINT UNSIGNED NULL,
  `session_epoch` BIGINT UNSIGNED NOT NULL,
  `ai_epoch` BIGINT UNSIGNED NOT NULL,
  `controller_guid` BIGINT UNSIGNED NULL,
  `control_epoch` BIGINT UNSIGNED NOT NULL,
  `lease_generation` BIGINT UNSIGNED NULL,
  `joined_at` DATETIME(3) NOT NULL,
  `left_at` DATETIME(3) NULL,
  PRIMARY KEY (`realm_id`, `run_id`, `member_guid`),
  KEY `ix_member_history` (`realm_id`, `member_guid`, `joined_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `playerbots_pve_leases` (
  `realm_id` INT UNSIGNED NOT NULL,
  `bot_guid` BIGINT UNSIGNED NOT NULL,
  `run_id` BINARY(16) NULL,
  `generation` BIGINT UNSIGNED NOT NULL,
  `boot_epoch` BINARY(16) NULL,
  `expires_at` DATETIME(3) NULL,
  `updated_at` DATETIME(3) NOT NULL,
  PRIMARY KEY (`realm_id`, `bot_guid`),
  KEY `ix_run` (`realm_id`, `run_id`),
  KEY `ix_expiry` (`realm_id`, `expires_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `playerbots_pve_events` (
  `realm_id` INT UNSIGNED NOT NULL,
  `run_id` BINARY(16) NOT NULL,
  `seq` BIGINT UNSIGNED NOT NULL,
  `operation_id` BINARY(16) NOT NULL,
  `event_kind` TINYINT UNSIGNED NOT NULL,
  `run_revision` BIGINT UNSIGNED NOT NULL,
  `step_id` VARCHAR(96) CHARACTER SET ascii COLLATE ascii_bin NULL,
  `actor_guid` BIGINT UNSIGNED NULL,
  `native_ref` BIGINT UNSIGNED NULL,
  `reason_code` SMALLINT UNSIGNED NOT NULL DEFAULT 0,
  `detail` VARCHAR(1024) NOT NULL DEFAULT '',
  `created_at` DATETIME(3) NOT NULL,
  PRIMARY KEY (`realm_id`, `run_id`, `seq`),
  UNIQUE KEY `uq_operation_kind` (`realm_id`, `operation_id`, `event_kind`),
  KEY `ix_retention` (`realm_id`, `created_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
