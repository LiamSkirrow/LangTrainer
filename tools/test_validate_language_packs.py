"""Regression checks for the pack contract and its authoring diagnostics."""

import tempfile
import unittest
from pathlib import Path

import yaml

from validate_language_packs import PackError, validate


ROOT = Path(__file__).resolve().parents[1]
SPANISH = ROOT / "language-packs" / "es-MX" / "pack.yaml"


class PackValidationTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        target = Path(self.folder.name) / "es-MX"
        target.mkdir()
        self.path = target / "pack.yaml"
        self.source = SPANISH.read_text(encoding="utf-8")
        self.path.write_text(self.source, encoding="utf-8")

    def write_data(self, transform):
        data = yaml.safe_load(self.source)
        transform(data)
        self.path.write_text(yaml.safe_dump(data, allow_unicode=True, sort_keys=False),
                             encoding="utf-8")

    def test_shipped_pack_slot_counts(self):
        for language, count in (("es-MX", 70), ("ru-RU", 28),
                                ("de-DE", 124), ("pl-PL", 88)):
            with self.subTest(language=language):
                result = validate(ROOT / "language-packs" / language / "pack.yaml")
                self.assertEqual(result[0], language)
                self.assertEqual(result[2], count)

    def test_unknown_feature_value(self):
        self.write_data(lambda data: data["form_sets"]["verb"]["groups"][0]
                        ["subject"].append("missing_subject"))
        with self.assertRaisesRegex(PackError, "unknown subject value"):
            validate(self.path)

    def test_duplicate_generated_slot(self):
        def duplicate(data):
            data["form_sets"]["verb"]["groups"].append({
                "tense": ["present"], "subject": ["1psing"]
            })
        self.write_data(duplicate)
        with self.assertRaisesRegex(PackError, "duplicate generated form slot"):
            validate(self.path)

    def test_unknown_form_set_reference(self):
        self.write_data(lambda data: data["modes"][0]["form_sets"].append("missing"))
        with self.assertRaisesRegex(PackError, "unknown reference 'missing'"):
            validate(self.path)

    def test_word_type_must_match_form_set(self):
        self.write_data(lambda data: data["modes"][0].update(vocabulary=["noun"]))
        with self.assertRaisesRegex(PackError, "needs its word type in vocabulary"):
            validate(self.path)

    def test_word_entry_rejects_unknown_form_set(self):
        self.write_data(lambda data: data["word_entry"]["verb"]
                        .update(form_sets=["missing"]))
        with self.assertRaisesRegex(PackError, "unknown or incompatible form set"):
            validate(self.path)

    def test_word_entry_rejects_bad_suggestion(self):
        self.write_data(lambda data: data["word_entry"]["verb"]["suggestions"][0]
                        .update(template=""))
        with self.assertRaisesRegex(PackError, "template.*nonempty"):
            validate(self.path)

    def test_sentence_extension_placeholder_loads(self):
        self.write_data(lambda data: data.update(sentence_extension="sentence-templates.yaml"))
        (self.path.parent / "sentence-templates.yaml").write_text(
            "schema_version: 1\ntemplates: []\n", encoding="utf-8")
        self.assertEqual(validate(self.path)[0], "es-MX")

    def test_sentence_extension_must_exist_in_pack(self):
        self.write_data(lambda data: data.update(sentence_extension="missing.yaml"))
        with self.assertRaisesRegex(PackError, "file must exist inside the pack directory"):
            validate(self.path)
        self.write_data(lambda data: data.update(sentence_extension="../elsewhere.yaml"))
        with self.assertRaisesRegex(PackError, "expected a YAML filename"):
            validate(self.path)

    def test_sentence_extension_rejects_unimplemented_templates(self):
        self.write_data(lambda data: data.update(sentence_extension="sentence-templates.yaml"))
        (self.path.parent / "sentence-templates.yaml").write_text(
            "schema_version: 1\ntemplates: [example]\n", encoding="utf-8")
        with self.assertRaisesRegex(PackError, "requires an empty list"):
            validate(self.path)

    def test_duplicate_yaml_key(self):
        self.path.write_text(self.source + "\nschema_version: 1\n", encoding="utf-8")
        with self.assertRaisesRegex(PackError, "duplicate YAML key"):
            validate(self.path)

    def test_bad_syntax_reports_yaml_error(self):
        self.path.write_text("language: [unfinished\n", encoding="utf-8")
        with self.assertRaisesRegex(PackError, "invalid YAML"):
            validate(self.path)

    def test_unsupported_version(self):
        self.write_data(lambda data: data.update(schema_version=2))
        with self.assertRaisesRegex(PackError, "expected version 1"):
            validate(self.path)

    def test_wrong_field_type_has_pack_error(self):
        self.write_data(lambda data: data["modes"][0].update(status=["ready"]))
        with self.assertRaisesRegex(PackError, "status: expected a nonempty string"):
            validate(self.path)

    def test_morphology_rule_values_are_strings(self):
        self.write_data(lambda data: data["morphology"]["regular_present_endings"]
                        ["ar"].update({"1psing": 5}))
        with self.assertRaisesRegex(PackError, "morphology.*expected"):
            validate(self.path)

    def test_legacy_attempt_name_is_nonempty(self):
        self.write_data(lambda data: data["language"].update(legacy_attempt_name=""))
        with self.assertRaisesRegex(PackError, "legacy_attempt_name.*nonempty"):
            validate(self.path)

    def test_runtime_subset_rejects_yaml_anchors(self):
        self.path.write_text(self.source + "\n# unsupported\nextra: &name value\n", encoding="utf-8")
        with self.assertRaisesRegex(PackError, "outside the runtime pack subset"):
            validate(self.path)


if __name__ == "__main__":
    unittest.main()
