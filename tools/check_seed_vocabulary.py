#!/usr/bin/env python3
"""Audit shipped pack SQLite vocabularies against their pack form definitions."""

from __future__ import annotations

import argparse
import itertools
import json
import sqlite3
from pathlib import Path

import yaml

from validate_language_packs import validate


ROOT = Path(__file__).resolve().parents[1]


def expected_slots(pack: dict, part: str, features: dict) -> set[str]:
    result: set[str] = set()
    for set_id, form_set in pack["form_sets"].items():
        if form_set["part_of_speech"] != part:
            continue
        if part == "pronoun" and set_id != f"{features.get('kind')}_pronoun":
            continue
        dimensions = form_set["dimensions"]
        for group in form_set["groups"]:
            for values in itertools.product(*(group[axis] for axis in dimensions)):
                result.add(".".join((set_id, *values)))
    return result


def audit(pack_file: Path) -> tuple[int, int]:
    validate(pack_file)
    pack = yaml.safe_load(pack_file.read_text(encoding="utf-8"))
    language = pack["language"]["id"]
    database = pack_file.parent / "vocabulary.sqlite"
    if not database.is_file():
        raise ValueError(f"{language}: missing {database.name}")
    with sqlite3.connect(f"file:{database}?mode=ro", uri=True) as db:
        if db.execute("PRAGMA integrity_check").fetchone()[0] != "ok":
            raise ValueError(f"{language}: SQLite integrity check failed")
        words = db.execute(
            "SELECT id, language_id, part_of_speech, entry_key, lemma, english, features_json "
            "FROM lexemes ORDER BY id").fetchall()
        forms = db.execute(
            "SELECT lexeme_id, slot_id, variant_index, surface "
            "FROM forms ORDER BY lexeme_id, slot_id, variant_index").fetchall()
        by_word: dict[str, dict[str, list[tuple[int, str]]]] = {}
        for word_id, slot, variant, surface in forms:
            by_word.setdefault(word_id, {}).setdefault(slot, []).append((variant, surface))
        if not words:
            raise ValueError(f"{language}: vocabulary database has no words")
        ids: set[str] = set()
        keys: set[tuple[str, str]] = set()
        for word_id, row_language, part, key, lemma, english, metadata in words:
            if word_id in ids or (part, key) in keys:
                raise ValueError(f"{language}: duplicate word identity {part}/{key}")
            ids.add(word_id)
            keys.add((part, key))
            if row_language != language or part not in pack["parts_of_speech"]:
                raise ValueError(f"{language}: wrong language or part for {key}")
            if not key.strip() or not lemma.strip():
                raise ValueError(f"{language}: empty word identity for {key}")
            try:
                features = json.loads(metadata)
            except (TypeError, ValueError) as exc:
                raise ValueError(f"{language}: invalid metadata for {key}") from exc
            if not isinstance(features, dict):
                raise ValueError(f"{language}: metadata must be an object for {key}")
            required = expected_slots(pack, part, features)
            if required and not english.strip():
                raise ValueError(f"{language}: missing meaning for drill word {key}")
            supplied = by_word.get(word_id, {})
            if set(supplied) != required:
                missing = sorted(required - set(supplied))
                extra = sorted(set(supplied) - required)
                raise ValueError(f"{language}: {key} has missing slots {missing} and extra slots {extra}")
            for slot, variants in supplied.items():
                if [number for number, _ in variants] != list(range(len(variants))) or any(
                    not isinstance(surface, str) or not surface.strip()
                    for _, surface in variants
                ):
                    raise ValueError(f"{language}: invalid answer variants for {key}/{slot}")
        unknown = set(by_word) - ids
        if unknown:
            raise ValueError(f"{language}: forms reference unknown words")
        return len(words), len(forms)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack", nargs="*", type=Path,
                        help="Pack directories or pack.yaml files (default: all shipped packs)")
    args = parser.parse_args()
    paths = args.pack or sorted((ROOT / "language-packs").glob("*/pack.yaml"))
    for path in paths:
        pack_file = path / "pack.yaml" if path.is_dir() else path
        words, forms = audit(pack_file)
        print(f"OK {pack_file.parent.name}: {words} words, {forms} forms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
