-- Additive GM administration state. Character identity is owned by character_settings.
CREATE TABLE IF NOT EXISTS `playerbots_admin_registry` (
 `realm_id` int unsigned NOT NULL, `guid` int unsigned NOT NULL,
 `account_id` int unsigned NOT NULL, `incarnation` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `kind` varchar(16) NOT NULL, `revision` bigint unsigned NOT NULL DEFAULT 1,
 `first_seen` datetime NOT NULL, `last_seen` datetime NOT NULL,
 PRIMARY KEY (`realm_id`,`guid`,`incarnation`), KEY `account` (`account_id`)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS `playerbots_admin_control` (
 `realm_id` int unsigned NOT NULL, `guid` int unsigned NOT NULL,
 `incarnation` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `held` tinyint unsigned NOT NULL, `reason` varchar(255) NOT NULL, `actor` varchar(96) NOT NULL,
 `revision` bigint unsigned NOT NULL DEFAULT 1, `updated_at` datetime NOT NULL,
 PRIMARY KEY (`realm_id`,`guid`,`incarnation`)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS `playerbots_admin_operations` (
 `operation_id` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `realm_id` int unsigned NOT NULL, `actor` varchar(96) NOT NULL, `source` tinyint unsigned NOT NULL,
 `request_id` varchar(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `action` varchar(16) NOT NULL, `guid` int unsigned NOT NULL,
 `incarnation` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `payload` text NOT NULL, `fence` mediumtext NOT NULL, `state` varchar(32) NOT NULL, `result` mediumtext NOT NULL,
 `created_at` datetime NOT NULL, `updated_at` datetime NOT NULL,
 PRIMARY KEY (`operation_id`), UNIQUE KEY `request` (`realm_id`,`actor`,`request_id`),
 KEY `history` (`realm_id`,`guid`,`created_at`)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS `playerbots_admin_operation_events` (
 `event_id` bigint unsigned NOT NULL AUTO_INCREMENT, `operation_id` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `state` varchar(32) NOT NULL, `result` mediumtext NOT NULL, `created_at` datetime NOT NULL,
 PRIMARY KEY (`event_id`), KEY `operation` (`operation_id`,`event_id`)
) ENGINE=InnoDB;
DROP TRIGGER IF EXISTS `playerbots_admin_operation_insert`;
CREATE TRIGGER `playerbots_admin_operation_insert` AFTER INSERT ON `playerbots_admin_operations`
FOR EACH ROW INSERT INTO `playerbots_admin_operation_events` (`operation_id`,`state`,`result`,`created_at`)
VALUES (NEW.`operation_id`,NEW.`state`,NEW.`result`,UTC_TIMESTAMP());
DROP TRIGGER IF EXISTS `playerbots_admin_operation_update`;
CREATE TRIGGER `playerbots_admin_operation_update` AFTER UPDATE ON `playerbots_admin_operations`
FOR EACH ROW INSERT INTO `playerbots_admin_operation_events` (`operation_id`,`state`,`result`,`created_at`)
VALUES (NEW.`operation_id`,NEW.`state`,NEW.`result`,UTC_TIMESTAMP());
CREATE TABLE IF NOT EXISTS `playerbots_admin_save_receipts` (
 `save_token` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `operation_id` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `guid` int unsigned NOT NULL, `incarnation` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `saved_at` datetime NOT NULL, PRIMARY KEY (`save_token`)
) ENGINE=InnoDB;
