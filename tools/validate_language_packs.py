#!/usr/bin/env python3
"""Validate LangTrainer language-pack v1 manifests. Requires PyYAML >= 6."""

from __future__ import annotations

import argparse
import itertools
import re
import sys
from pathlib import Path

import yaml
from yaml.tokens import (AliasToken, AnchorToken, FlowMappingEndToken,
                         FlowMappingStartToken, ScalarToken, TagToken)


ID = re.compile(r"^[a-z0-9][a-z0-9_]*$")
LANGUAGE_ID = re.compile(r"^[a-z]{2,3}(?:-[A-Z][A-Za-z0-9]{1,7})*$")
EXTENSION_FILE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*\.yaml$")
ENGINES = {"paradigm", "governed_phrase", "sentence", "audio"}
STATUSES = {"ready", "planned"}
ANSWER_FIELDS = {
    "unicode_normalization", "trim_whitespace", "collapse_whitespace",
    "case_sensitive", "diacritics_required", "final_period_optional",
}


class PackError(Exception):
    pass


class UniqueKeyLoader(yaml.SafeLoader):
    pass


def unique_mapping(loader: UniqueKeyLoader, node: yaml.MappingNode) -> dict:
    result = {}
    for key_node, value_node in node.value:
        key = loader.construct_object(key_node)
        if not isinstance(key, str):
            raise PackError(f"line {key_node.start_mark.line + 1}: mapping keys must be strings")
        if key in result:
            raise PackError(f"line {key_node.start_mark.line + 1}: duplicate YAML key {key!r}")
        result[key] = loader.construct_object(value_node)
    return result


UniqueKeyLoader.add_constructor(
    yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, unique_mapping
)


def fail(path: str, message: str) -> None:
    raise PackError(f"{path}: {message}")


def mapping(value: object, path: str, required: set[str], optional: set[str] = frozenset()) -> dict:
    if not isinstance(value, dict):
        fail(path, "expected a mapping")
    missing = required - value.keys()
    unknown = value.keys() - required - optional
    if missing:
        fail(path, f"missing {', '.join(sorted(missing))}")
    if unknown:
        fail(path, f"unknown field(s): {', '.join(sorted(unknown))}")
    return value


def labeled_mapping(value: object, path: str) -> dict:
    if not isinstance(value, dict) or not value:
        fail(path, "expected a nonempty mapping")
    return value


def string(value: object, path: str) -> str:
    if not isinstance(value, str) or not value.strip():
        fail(path, "expected a nonempty string")
    return value


def identifier(value: object, path: str) -> str:
    result = string(value, path)
    if not ID.fullmatch(result):
        fail(path, "use a stable lowercase ID: [a-z0-9][a-z0-9_]*")
    return result


def strings(value: object, path: str, *, unique: bool = True) -> list[str]:
    if not isinstance(value, list) or not value:
        fail(path, "expected a nonempty list")
    result = [string(item, f"{path}[{index}]") for index, item in enumerate(value)]
    if unique and len(result) != len(set(result)):
        fail(path, "duplicate list value")
    return result


def ids(value: object, path: str) -> list[str]:
    return [identifier(item, f"{path}[{index}]")
            for index, item in enumerate(strings(value, path))]


def answer_policy(value: object, path: str, *, partial: bool = False) -> None:
    policy = mapping(value, path, set() if partial else ANSWER_FIELDS,
                     ANSWER_FIELDS if partial else set())
    if "unicode_normalization" in policy and policy["unicode_normalization"] != "NFC":
        fail(f"{path}.unicode_normalization", "v1 supports NFC")
    for key in ANSWER_FIELDS - {"unicode_normalization"}:
        if key in policy and type(policy[key]) is not bool:
            fail(f"{path}.{key}", "expected true or false")


def morphology(value: object, path: str) -> None:
    if isinstance(value, str):
        return
    if isinstance(value, list) and value and all(isinstance(item, str) for item in value):
        return
    if isinstance(value, dict) and value:
        for key, item in value.items():
            if not isinstance(key, str) or not key:
                fail(path, "expected nonempty string keys")
            morphology(item, f"{path}.{key}")
        return
    fail(path, "expected nested mapping, string, or nonempty string list")


def read_yaml_subset(path: Path) -> object:
    try:
        source = path.read_text(encoding="utf-8")
    except OSError as exc:
        raise PackError(f"{path}: {exc}") from exc
    if len(source) > 1_000_000:
        raise PackError(f"{path}: manifest exceeds the 1 MB limit")
    try:
        tokens = list(yaml.scan(source))
        for index, token in enumerate(tokens):
            if isinstance(token, (AnchorToken, AliasToken, TagToken)) or (
                isinstance(token, ScalarToken) and (
                    token.style in ("|", ">") or
                    token.start_mark.line != token.end_mark.line
                )
            ):
                fail(f"{path}:line {token.start_mark.line + 1}",
                     "this YAML construct is outside the runtime pack subset")
            if isinstance(token, FlowMappingStartToken) and not isinstance(
                tokens[index + 1], FlowMappingEndToken
            ):
                fail(f"{path}:line {token.start_mark.line + 1}",
                     "only empty inline mappings ({}) are supported")
        return yaml.load(source, Loader=UniqueKeyLoader)
    except yaml.YAMLError as exc:
        raise PackError(f"{path}: invalid YAML: {exc}") from exc


def validate(path: Path) -> tuple[str, int, int]:
    pack = read_yaml_subset(path)
    root = str(path)
    pack = mapping(pack, root, {
        "schema_version", "language", "parts_of_speech", "features",
        "form_sets", "modes", "keyboard", "answer",
    }, {"morphology", "word_entry", "sentence_extension"})
    if type(pack["schema_version"]) is not int or pack["schema_version"] != 1:
        fail(f"{root}.schema_version", "expected version 1")
    if "sentence_extension" in pack:
        name = string(pack["sentence_extension"], f"{root}.sentence_extension")
        if not EXTENSION_FILE.fullmatch(name):
            fail(f"{root}.sentence_extension", "expected a YAML filename in the pack directory")
        extension_path = path.parent / name
        if not extension_path.exists() or not extension_path.resolve().is_relative_to(path.parent.resolve()):
            fail(f"{root}.sentence_extension", "file must exist inside the pack directory")
        extension = mapping(read_yaml_subset(extension_path), str(extension_path),
                            {"schema_version", "templates"})
        if type(extension["schema_version"]) is not int or extension["schema_version"] != 1:
            fail(f"{extension_path}.schema_version", "expected version 1")
        if extension["templates"] != []:
            fail(f"{extension_path}.templates", "version 1 currently requires an empty list")

    language = mapping(pack["language"], f"{root}.language",
                       {"id", "display_name", "autonym", "locale"},
                       {"sort_order", "legacy_attempt_name"})
    language_id = string(language["id"], f"{root}.language.id")
    if not LANGUAGE_ID.fullmatch(language_id):
        fail(f"{root}.language.id", "expected a BCP-47-style ID such as es-MX")
    if path.parent.name != language_id:
        fail(f"{root}.language.id", "must match the pack directory name")
    for key in ("display_name", "autonym", "locale"):
        string(language[key], f"{root}.language.{key}")
    if "legacy_attempt_name" in language:
        string(language["legacy_attempt_name"],
               f"{root}.language.legacy_attempt_name")
    if not LANGUAGE_ID.fullmatch(language["locale"]):
        fail(f"{root}.language.locale", "expected a BCP-47-style locale")
    if "sort_order" in language and (
        type(language["sort_order"]) is not int or language["sort_order"] < 0
    ):
        fail(f"{root}.language.sort_order", "expected a nonnegative integer")

    parts = labeled_mapping(pack["parts_of_speech"], f"{root}.parts_of_speech")
    for part, label in parts.items():
        identifier(part, f"{root}.parts_of_speech")
        string(label, f"{root}.parts_of_speech.{part}")

    features = labeled_mapping(pack["features"], f"{root}.features")
    for axis, values in features.items():
        identifier(axis, f"{root}.features")
        value_map = labeled_mapping(values, f"{root}.features.{axis}")
        for value_id, label in value_map.items():
            identifier(value_id, f"{root}.features.{axis}")
            string(label, f"{root}.features.{axis}.{value_id}")

    keyboard = mapping(pack["keyboard"], f"{root}.keyboard", {"rows"})
    strings(keyboard["rows"], f"{root}.keyboard.rows", unique=False)
    answer_policy(pack["answer"], f"{root}.answer")
    if "morphology" in pack:
        morphology(pack["morphology"], f"{root}.morphology")

    form_sets = labeled_mapping(pack["form_sets"], f"{root}.form_sets")
    slots: set[str] = set()
    for set_id, definition in form_sets.items():
        identifier(set_id, f"{root}.form_sets")
        where = f"{root}.form_sets.{set_id}"
        definition = mapping(definition, where, {"part_of_speech", "dimensions", "groups"},
                             {"fluency_dimensions"})
        part = identifier(definition["part_of_speech"], f"{where}.part_of_speech")
        if part not in parts:
            fail(f"{where}.part_of_speech", "unknown word type")
        dimensions = ids(definition["dimensions"], f"{where}.dimensions")
        if len(dimensions) != len(set(dimensions)):
            fail(f"{where}.dimensions", "duplicate dimension")
        for axis in dimensions:
            if axis not in features:
                fail(f"{where}.dimensions", f"unknown feature {axis!r}")
        if "fluency_dimensions" in definition:
            for axis in ids(definition["fluency_dimensions"], f"{where}.fluency_dimensions"):
                if axis not in features:
                    fail(f"{where}.fluency_dimensions", f"unknown feature {axis!r}")
        groups = definition["groups"]
        if not isinstance(groups, list) or not groups:
            fail(f"{where}.groups", "expected at least one group")
        for index, raw_group in enumerate(groups):
            group_path = f"{where}.groups[{index}]"
            group = mapping(raw_group, group_path, set(dimensions))
            values_by_axis = []
            for axis in dimensions:
                choices = ids(group[axis], f"{group_path}.{axis}")
                for choice in choices:
                    if choice not in features[axis]:
                        fail(f"{group_path}.{axis}", f"unknown {axis} value {choice!r}")
                values_by_axis.append(choices)
            for combination in itertools.product(*values_by_axis):
                slot_id = ".".join((set_id, *combination))
                if slot_id in slots:
                    fail(group_path, f"duplicate generated form slot {slot_id!r}")
                slots.add(slot_id)
                if len(slots) > 10_000:
                    fail(where, "too many form slots (maximum 10,000)")

    if "word_entry" in pack:
        entries = labeled_mapping(pack["word_entry"], f"{root}.word_entry")
        for part, raw_entry in entries.items():
            where = f"{root}.word_entry.{part}"
            if part not in parts:
                fail(where, "unknown word type")
            entry = mapping(raw_entry, where, set(),
                            {"form_sets", "form_sets_by", "fields", "hints", "suggestions",
                             "display_form"})
            if "display_form" in entry and entry["display_form"] not in slots:
                fail(f"{where}.display_form", "unknown form slot")
            selected = []
            if "form_sets" in entry:
                selected.extend(ids(entry["form_sets"], f"{where}.form_sets"))
            if "form_sets_by" in entry:
                by = mapping(entry["form_sets_by"], f"{where}.form_sets_by",
                             {"feature", "values"})
                selector = identifier(by["feature"], f"{where}.form_sets_by.feature")
                values = labeled_mapping(by["values"], f"{where}.form_sets_by.values")
                for value, set_id in values.items():
                    identifier(value, f"{where}.form_sets_by.values")
                    selected.append(identifier(set_id, f"{where}.form_sets_by.values.{value}"))
            if not selected:
                fail(where, "requires form_sets or form_sets_by")
            for set_id in selected:
                if set_id not in form_sets or form_sets[set_id]["part_of_speech"] != part:
                    fail(where, f"unknown or incompatible form set {set_id!r}")
            fields = entry.get("fields", {})
            if not isinstance(fields, dict):
                fail(f"{where}.fields", "expected a mapping")
            if "form_sets_by" in entry and selector not in fields:
                fail(where, "form-set selector must be an entry field")
            for field_id, raw_field in fields.items():
                field_where = f"{where}.fields.{field_id}"
                identifier(field_id, field_where)
                field = mapping(raw_field, field_where, {"label"},
                                {"options", "type", "default", "derive_from", "values"})
                string(field["label"], f"{field_where}.label")
                kinds = sum(["options" in field, "derive_from" in field,
                             field.get("type") == "text"])
                if kinds != 1:
                    fail(field_where, "choose options, derived value, or text")
                if "options" in field:
                    options = labeled_mapping(field["options"], f"{field_where}.options")
                    for key, label in options.items():
                        identifier(key, f"{field_where}.options")
                        string(label, f"{field_where}.options.{key}")
                if "derive_from" in field:
                    source = identifier(field["derive_from"], f"{field_where}.derive_from")
                    if source not in fields:
                        fail(field_where, "unknown derivation source")
                    values = labeled_mapping(field.get("values"), f"{field_where}.values")
                    for key, value in values.items():
                        identifier(key, f"{field_where}.values")
                        identifier(value, f"{field_where}.values.{key}")
                if "default" in field and field["default"] != "lemma":
                    fail(f"{field_where}.default", "only lemma is supported")
            if "hints" in entry:
                string(entry["hints"], f"{where}.hints")
            for index, raw_rule in enumerate(entry.get("suggestions", [])):
                rule_where = f"{where}.suggestions[{index}]"
                rule = mapping(raw_rule, rule_where, {"when", "template"})
                if not isinstance(rule["when"], dict):
                    fail(f"{rule_where}.when", "expected a mapping")
                for key, value in rule["when"].items():
                    identifier(key, f"{rule_where}.when")
                    identifier(value, f"{rule_where}.when.{key}")
                string(rule["template"], f"{rule_where}.template")

    modes = pack["modes"]
    if not isinstance(modes, list) or not modes:
        fail(f"{root}.modes", "expected at least one mode")
    mode_ids: set[str] = set()
    for index, raw_mode in enumerate(modes):
        where = f"{root}.modes[{index}]"
        mode = mapping(raw_mode, where, {
            "id", "title", "description", "action", "status", "engine",
            "vocabulary", "form_sets", "prompt",
        }, {"answer", "context", "phrase"})
        mode_id = identifier(mode["id"], f"{where}.id")
        if mode_id in mode_ids:
            fail(f"{where}.id", f"duplicate mode ID {mode_id!r}")
        mode_ids.add(mode_id)
        for key in ("title", "description", "action"):
            string(mode[key], f"{where}.{key}")
        status = string(mode["status"], f"{where}.status")
        engine = string(mode["engine"], f"{where}.engine")
        if status not in STATUSES:
            fail(f"{where}.status", f"expected one of {', '.join(sorted(STATUSES))}")
        if engine not in ENGINES:
            fail(f"{where}.engine", f"expected one of {', '.join(sorted(ENGINES))}")
        for key, valid in (("vocabulary", parts), ("form_sets", form_sets)):
            values = mode[key]
            if not isinstance(values, list):
                fail(f"{where}.{key}", "expected a list")
            for value in values:
                identifier(value, f"{where}.{key}")
                if value not in valid:
                    fail(f"{where}.{key}", f"unknown reference {value!r}")
            if len(values) != len(set(values)):
                fail(f"{where}.{key}", "duplicate reference")
        for set_id in mode["form_sets"]:
            if form_sets[set_id]["part_of_speech"] not in mode["vocabulary"]:
                fail(f"{where}.form_sets", f"{set_id!r} needs its word type in vocabulary")
        if status == "ready" and engine == "paradigm" and not mode["form_sets"]:
            fail(f"{where}.form_sets", "a ready paradigm mode needs form slots")
        if status == "ready" and engine == "governed_phrase" and len(mode["vocabulary"]) < 2:
            fail(f"{where}.vocabulary", "a ready phrase mode needs at least two word types")
        prompt = mapping(mode["prompt"], f"{where}.prompt", {"title", "fields"})
        string(prompt["title"], f"{where}.prompt.title")
        field_map = prompt["fields"]
        if not isinstance(field_map, dict):
            fail(f"{where}.prompt.fields", "expected a mapping of field IDs to labels")
        for field_id, label in field_map.items():
            identifier(field_id, f"{where}.prompt.fields")
            string(label, f"{where}.prompt.fields.{field_id}")
            if field_id not in features and field_id not in parts and field_id not in {
                "lemma", "meaning", "sentence", "preposition", "context",
            }:
                fail(f"{where}.prompt.fields.{field_id}", "unknown prompt field")
        if "context" in mode:
            context = mode["context"]
            if not isinstance(context, dict) or context.get("type") != "noun_phrase" or \
                    engine != "paradigm" or "noun" not in mode["vocabulary"] or \
                    context.get("noun_form_layout") not in {"bare_noun", "article_and_noun"} or \
                    not isinstance(context.get("noun_class_feature"), str):
                fail(f"{where}.context", "invalid noun phrase context")
        if engine == "governed_phrase" and status == "ready":
            phrase = mode.get("phrase")
            if not isinstance(phrase, dict) or \
                    phrase.get("noun_form_layout") not in {"intact", "drop_first_word"} or \
                    "preposition" not in mode["vocabulary"] or "noun" not in mode["vocabulary"]:
                fail(f"{where}.phrase", "invalid phrase rules")
            for number in ids(phrase.get("numbers"), f"{where}.phrase.numbers"):
                if number not in features.get("number", {}):
                    fail(f"{where}.phrase.numbers", f"unknown number {number!r}")
        if "answer" in mode:
            answer_policy(mode["answer"], f"{where}.answer", partial=True)

    return language_id, len(modes), len(slots)


def candidates(arguments: list[str]) -> list[Path]:
    paths = [Path(argument) for argument in arguments] if arguments else [
        Path(__file__).resolve().parents[1] / "language-packs"
    ]
    result = []
    for path in paths:
        if path.is_dir():
            result.extend(sorted(path.glob("*/pack.yaml")))
        else:
            result.append(path)
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packs", nargs="*", help="Pack YAML files or parent directories")
    args = parser.parse_args(argv)
    files = candidates(args.packs)
    if not files:
        print("No pack.yaml files found.", file=sys.stderr)
        return 1
    errors = 0
    language_ids: set[str] = set()
    for path in files:
        try:
            language_id, modes, slots = validate(path)
            if language_id in language_ids:
                raise PackError(f"{path}: duplicate language ID {language_id!r}")
            language_ids.add(language_id)
            print(f"OK {language_id}: {modes} modes, {slots} form slots")
        except PackError as exc:
            errors += 1
            print(f"ERROR {exc}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
