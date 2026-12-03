PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS lexemes (
    id TEXT PRIMARY KEY,
    language_id TEXT NOT NULL,
    part_of_speech TEXT NOT NULL,
    entry_key TEXT NOT NULL,
    lemma TEXT NOT NULL,
    english TEXT NOT NULL DEFAULT '',
    features_json TEXT NOT NULL DEFAULT '{}',
    display_order INTEGER NOT NULL,
    legacy_attempt_id TEXT NOT NULL DEFAULT '',
    UNIQUE(language_id, part_of_speech, entry_key)
);
CREATE INDEX IF NOT EXISTS lexemes_by_language_part
    ON lexemes(language_id, part_of_speech, display_order);
CREATE TABLE IF NOT EXISTS forms (
    lexeme_id TEXT NOT NULL REFERENCES lexemes(id) ON DELETE CASCADE,
    slot_id TEXT NOT NULL,
    variant_index INTEGER NOT NULL DEFAULT 0,
    surface TEXT NOT NULL,
    PRIMARY KEY(lexeme_id, slot_id, variant_index)
);
CREATE TABLE IF NOT EXISTS migration_state (
    migration_key TEXT PRIMARY KEY,
    completed_at_utc TEXT NOT NULL
);
PRAGMA user_version = 1;
