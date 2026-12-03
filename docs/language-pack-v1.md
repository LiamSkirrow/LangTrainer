# Language pack contract (version 1)

This is the **stage 1 contract** for external language definitions. The sample
packs live under `language-packs/<language-id>/pack.yaml`. They describe the
four currently visible languages and modes, including planned modes. The Qt
application still reads its existing bundled `spec.yaml` and `language.yaml`;
switching the runtime to these packs is a later stage.

## Pack layout

```text
language-packs/
  es-MX/
    pack.yaml
  de-DE/
    pack.yaml
```

`pack.yaml` is UTF-8 YAML. `schema_version` is the integer `1`; readers must
reject an unsupported version. The pack directory must match `language.id`.
The manifest currently has these required top-level fields:

| Field | Purpose |
| --- | --- |
| `language` | Stable ID, display name, autonym, and locale. |
| `parts_of_speech` | Stable word-type IDs and user-facing labels. |
| `features` | Allowed values and labels for dimensions such as tense, case, number, and subject. |
| `form_sets` | Named form paradigms and their required slots. |
| `modes` | Ordered home-screen rows, status, engine, vocabulary dependencies, and prompts. |
| `keyboard` | Rows of characters for the on-screen input aid. |
| `answer` | Default Unicode, whitespace, case, diacritic, and final-period policy. |

The validator rejects unknown fields. Additions that change the contract need
a schema version and migration policy. Use quoted YAML strings for words that
YAML may treat as booleans or numbers (for example, `"on"`).

## Identity and references

- **Language ID:** a BCP-47-style ID such as `es-MX`, independent of its
  displayed name. Do not change it when translating or rewording a label.
- **Mode ID:** a pack-local lowercase identifier such as `verb_conjugation`.
  Settings and future session records will refer to this ID, not the title.
- **Word ID:** a stable, opaque UUID stored with the lexeme in the future
  SQLite vocabulary database. Editing its spelling or meaning must not change
  its ID. The YAML manifest defines word *types*, not individual words. The
  legacy migration must map existing attempt-log IDs to the new word IDs.
- **Form-slot ID:** generated from a form-set ID followed by its feature values
  in `dimensions` order. For example, `verb.present.1psing` or
  `noun.plural.dative`. Changing a label or list order does not change a slot ID;
  renaming an ID requires an explicit migration.
- **Feature IDs:** local to a language pack. The same ID can have different
  labels in different packs. IDs in `form_sets` and `modes` must resolve within
  that pack.

## Form sets

A form set declares its word type, ordered dimensions, and one or more groups.
Each group supplies a nonempty list of feature values for every dimension.
The required slots are the Cartesian product of each group, with duplicates
rejected. This expresses different subject sets for Russian and Polish past
tenses without special cases in the pack schema.

```yaml
form_sets:
  verb:
    part_of_speech: verb
    dimensions: [tense, subject]
    groups:
      - tense: [present, future]
        subject: [1psing, 2psing, 3psing]
      - tense: [past]
        subject: [1psing_m, 1psing_f, 3psing_m, 3psing_f]
```

The example creates `verb.present.1psing` and the other combinations listed
by the groups. An eventual `forms` table will relate a word ID and slot ID to
one or more accepted surface strings. A surface string may contain multiple
words, such as a German article and noun or a separable verb form.

## Modes and prompts

Modes appear in YAML order. `status: planned` means the row is visible but
disabled. `engine` names a generic drill shape: `paradigm`,
`governed_phrase`, `sentence`, or `audio`. `vocabulary` and `form_sets` refer
to definitions in the same pack. A prompt has a title and a mapping from
field IDs to display labels. Field IDs may be feature IDs, word-type IDs, or
`lemma`, `meaning`, `sentence`, and `preposition`. A mode can override any part
of the pack's `answer` policy.

These declarations establish the interface for later generic drill work.
They do **not** claim that the existing language-specific exercise dialogs
already consume this manifest. The sentence structure language and its
optional included rules file are reserved for the future sentence stage;
version 1 deliberately does not define executable grammar syntax.

## Validation

The authoring checker uses Python 3 and PyYAML 6. Install the dependency in a
virtual environment if needed, then run:

```sh
python3 -m pip install -r tools/requirements-pack-validation.txt
python3 tools/validate_language_packs.py
python3 -m unittest discover -s tools -p 'test_validate_language_packs.py'
```

Pass one or more `pack.yaml` paths or pack-parent directories to check custom
packs. The checker reports the pack and field path for errors, including
unknown references, malformed YAML, duplicate keys, duplicate generated form
slots, incomplete groups, and unsupported versions. It is an authoring tool;
the Qt application has no Python dependency. Runtime pack loading and
validation belong to stage 2.
