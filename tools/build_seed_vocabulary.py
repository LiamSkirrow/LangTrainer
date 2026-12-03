#!/usr/bin/env python3
"""One-time/reproducible conversion of the reviewed legacy YAML into pack SQLite files."""

from __future__ import annotations

import argparse
import base64
import itertools
import json
import sqlite3
import tempfile
import uuid
from pathlib import Path

import yaml


ROOT = Path(__file__).resolve().parents[1]
NAMESPACE = uuid.UUID("1e4c7725-9209-4f56-89a3-13d9ac5b43b7")
PACK_IDS = {"Spanish": "es-MX", "Russian": "ru-RU",
            "German": "de-DE", "Polish": "pl-PL"}
GERMAN_ENDINGS = {
    "definite": [["e", "e", "e", "en"], ["en", "e", "e", "en"],
                 ["en", "en", "en", "en"], ["en", "en", "en", "en"]],
    "mixed": [["er", "e", "es", "en"], ["en", "e", "es", "en"],
              ["en", "en", "en", "en"], ["en", "en", "en", "en"]],
    "none": [["er", "e", "es", "e"], ["en", "e", "es", "e"],
             ["em", "er", "em", "en"], ["en", "er", "en", "er"]],
}
CASES = ["nominative", "accusative", "dative", "genitive"]
REFERENTS = ["m", "f", "n", "pl"]


def slot_rows(pack: dict, set_id: str):
    definition = pack["form_sets"][set_id]
    axes = definition["dimensions"]
    for group in definition["groups"]:
        for values in itertools.product(*(group[axis] for axis in axes)):
            yield ".".join((set_id, *values)), dict(zip(axes, values))


def old_attempt_id(language: str, part: str, key: str) -> str:
    packed = b"".join(str(len(value.encode("utf-8"))).encode("ascii") + b":" +
                      value.encode("utf-8") for value in (language, part, key))
    return "builtin:" + base64.urlsafe_b64encode(packed).decode("ascii").rstrip("=")


def import_language(db: sqlite3.Connection, language: str, source: dict, pack: dict):
    pack_id = PACK_IDS[language]
    order = 0

    def add(part: str, key: str, lemma: str, english: str, features: dict,
            answers: list[tuple[str, str]]):
        nonlocal order
        word_id = str(uuid.uuid5(NAMESPACE, "\x1f".join((pack_id, part, key))))
        db.execute("INSERT INTO lexemes VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                   (word_id, pack_id, part, key, lemma, english or "",
                    json.dumps(features, ensure_ascii=False, sort_keys=True), order,
                    old_attempt_id(language, part, key)))
        order += 1
        counts = {}
        for slot, surface in answers:
            if not isinstance(surface, str) or not surface.strip():
                raise ValueError(f"Missing {slot} for {language} {part} {key}")
            variant = counts.get(slot, 0)
            db.execute("INSERT INTO forms VALUES (?, ?, ?, ?)",
                       (word_id, slot, variant, surface.strip()))
            counts[slot] = variant + 1

    for verb in source.get("Verbs", []):
        answers = []
        for slot, axes in slot_rows(pack, "verb"):
            field = f"Verbs-{axes['tense']}-{axes['subject']}"
            answers.append((slot, source[field][verb]))
        features = {}
        past = source.get("Verbs-en-simple-past", {}).get(verb)
        if past:
            features["english_simple_past"] = past
        add("verb", verb, verb, source["Verbs-en-inf"][verb], features, answers)

    for noun in source.get("Nouns", []):
        answers = []
        if "noun" in pack["form_sets"]:
            for slot, axes in slot_rows(pack, "noun"):
                field = f"Nouns-{axes['number']}-{axes['case']}"
                answers.append((slot, source[field][noun]))
        features = {"gender": source.get("Nouns-gender", {}).get(noun, "")}
        noun_class = source.get("Nouns-class", {}).get(noun)
        if noun_class:
            features["noun_class"] = noun_class
        add("noun", noun, noun, source.get("Nouns-en", {}).get(noun, ""), features, answers)

    for adjective in source.get("Adjectives", []):
        answers = []
        features = {}
        if language == "German":
            stem = source.get("Adjectives-stem", {}).get(adjective, adjective)
            features["stem"] = stem
            for slot, axes in slot_rows(pack, "adjective"):
                ending = GERMAN_ENDINGS[axes["article_pattern"]][
                    CASES.index(axes["case"])][REFERENTS.index(axes["referent"])]
                answers.append((slot, stem + ending))
        elif language == "Polish":
            for slot, axes in slot_rows(pack, "adjective"):
                field = (f"Adjectives-{axes['number']}-{axes['case']}-"
                         f"{axes['noun_class']}")
                answers.append((slot, source[field][adjective]))
        add("adjective", adjective, adjective,
            source.get("Adjectives-en", {}).get(adjective, ""), features, answers)

    for key in source.get("Pronouns", []):
        kind = source["Pronouns-kind"][key]
        set_id = "personal_pronoun" if kind == "personal" else "possessive_pronoun"
        answers = []
        for slot, axes in slot_rows(pack, set_id):
            if kind == "personal":
                field = f"Pronouns-personal-{axes['case']}"
            else:
                field = (f"Pronouns-{axes['pronoun_use']}-{axes['referent']}-"
                         f"{axes['case']}")
            answers.extend((slot, answer.strip()) for answer in source[field][key].split("|")
                           if answer.strip())
        add("pronoun", key, source["Pronouns-lemma"][key],
            source["Pronouns-en"][key], {"kind": kind}, answers)

    spelling_field = {"Spanish": "Prepositions-es", "Russian": "Prepositions-ru",
                      "German": "Prepositions-de", "Polish": "Prepositions-pl"}[language]
    for key in source.get("Prepositions", []):
        features = {"spelling": source.get(spelling_field, {}).get(key, key)}
        governed = source.get("Prepositions-case", {}).get(key)
        if governed:
            features["case"] = governed
        add("preposition", key, features["spelling"],
            source.get("Prepositions-en", {}).get(key, ""), features, [])


def build(root: Path, *, write: bool, check: bool):
    data = yaml.safe_load((root / "language.yaml").read_text(encoding="utf-8"))["languages"]
    schema = (root / "tools" / "vocabulary-schema-v1.sql").read_text(encoding="utf-8")
    for language, pack_id in PACK_IDS.items():
        pack_folder = root / "language-packs" / pack_id
        pack = yaml.safe_load((pack_folder / "pack.yaml").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as folder:
            staged = Path(folder) / "vocabulary.sqlite"
            db = sqlite3.connect(staged)
            db.executescript(schema)
            import_language(db, language, data[language], pack)
            db.commit()
            counts = db.execute("SELECT (SELECT COUNT(*) FROM lexemes), "
                                "(SELECT COUNT(*) FROM forms)").fetchone()
            if db.execute("PRAGMA integrity_check").fetchone()[0] != "ok":
                raise RuntimeError(f"{pack_id} database failed integrity_check")
            db.close()
            print(f"{pack_id}: {counts[0]} words, {counts[1]} forms")
            if write:
                staged.replace(pack_folder / "vocabulary.sqlite")
            elif check:
                existing = pack_folder / "vocabulary.sqlite"
                if not existing.exists():
                    raise FileNotFoundError(existing)
                with sqlite3.connect(staged) as expected, sqlite3.connect(existing) as actual:
                    for table, ordering in (("lexemes", "id"),
                                            ("forms", "lexeme_id, slot_id, variant_index")):
                        query = f"SELECT * FROM {table} ORDER BY {ordering}"
                        if expected.execute(query).fetchall() != actual.execute(query).fetchall():
                            raise ValueError(f"{pack_id}: {table} differs from legacy YAML conversion")
                    if actual.execute("PRAGMA integrity_check").fetchone()[0] != "ok":
                        raise ValueError(f"{pack_id}: stored database failed integrity_check")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--write", action="store_true", help="Replace the generated pack databases")
    action.add_argument("--check", action="store_true", help="Compare pack databases with reviewed YAML")
    args = parser.parse_args()
    build(ROOT, write=args.write, check=args.check)
