# Language pack contract (version 1)

This is the version 1 contract for external language definitions. The sample
packs live under `language-packs/<language-id>/pack.yaml`. They describe the
four currently visible languages and modes, including planned modes. The Qt
application loads these packs at runtime for its language selector and
practice-mode rows. Vocabulary is read from each pack's `vocabulary.sqlite`.
Verb, noun, pronoun, and adjective drills use the pack-driven paradigm engine.
Preposition drills use the pack-driven governed-phrase engine. German sentence
construction still uses its existing generator until the grammar interpreter
is implemented.

## Pack layout

```text
language-packs/
  es-MX/
    pack.yaml
    vocabulary.sqlite
  de-DE/
    pack.yaml
    sentence-templates.yaml
    vocabulary.sqlite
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
| `morphology` | Optional lookup tables for current drill adapters and offline suggestions. |
| `word_entry` | Optional Add word fields, form-set selection, hints, and offline suggestions. |
| `sentence_extension` | Optional filename of a sentence-template extension in the same pack directory. |

The validator rejects unknown fields. Breaking contract changes need a schema
version and migration policy. Use quoted YAML strings for words that
YAML may treat as booleans or numbers (for example, `"on"`). The current C++
reader accepts YAML mappings, indented lists, inline lists, quoted or plain
scalars, comments, and empty `{}` mappings. It does not accept anchors, tags,
block scalars, or nonempty inline mappings. Keep manifests within this subset
so they can be loaded without an extra runtime library.

`language.sort_order` is an optional nonnegative integer for the language
dropdown. Packs with the same order are sorted by ID; an omitted order is 100.
`language.legacy_attempt_name` is an optional compatibility label for packs
that previously logged attempts under an English language name. Keep it stable
when replacing an existing pack so older fluency scores remain attached. New
packs can omit it and use their pack ID for attempt lookup.

The app uses pack IDs for settings, vocabulary, and new attempt rows. It copies
settings saved under an older language-name prefix to the pack-ID prefix,
without deleting the old settings. Attempt lookup still uses the legacy
vocabulary key where declared, so historical attempt rows need no rewrite.

## Identity and references

- **Language ID:** a BCP-47-style ID such as `es-MX`, independent of its
  displayed name. Do not change it when translating or rewording a label.
- **Mode ID:** a pack-local lowercase identifier such as `verb_conjugation`.
  Settings and future session records will refer to this ID, not the title.
- **Word ID:** a stable, opaque UUID stored with each lexeme in SQLite.
  Editing its spelling or meaning must not change its ID. The manifest
  defines word *types*, not individual words. `legacy_attempt_id` retains
  the old attempt-log lookup key for existing history during this stage.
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
by the groups. The SQLite `forms` table relates a word ID and slot ID to
one or more accepted surface strings. A surface string may contain multiple
words, such as a German article and noun or a separable verb form.

## Add word definitions

`word_entry` controls which word types appear in **Add word**. Each entry names
its required `form_sets`; types without an entry are unavailable in the wizard.
The wizard generates one editable row per slot, requires every answer, and
saves the word in the user's SQLite database. A pack can also supply metadata
fields and optional suggestions:

```yaml
word_entry:
  noun:
    form_sets: [noun]
    hints: Enter the declined noun alone.
    fields:
      gender:
        label: Gender
        options:
          m: Masculine
          f: Feminine
    suggestions:
      - when:
          number: singular
          case: nominative
        template: "{lemma}"
```

A field can use `options` for a dropdown or `type: text` for free text. A text
field may set `default: lemma`. A derived field uses `derive_from` and a
`values` mapping instead of a visible control. For word families with
different paradigms, `form_sets_by` chooses a form set from a field value:

```yaml
form_sets_by:
  feature: kind
  values:
    personal: personal_pronoun
    possessive: possessive_pronoun
```

Suggestions fill empty cells only. `when` matches slot dimensions or word
metadata; an empty `{}` matches every slot. Templates can use `{lemma}`, a
metadata or dimension ID such as `{stem}` or `{subject}`, and
`{lemma_drop_2}` / `{lemma_last_2}` for regular endings. A lookup token reads
the pack's `morphology` table, for example
`{lookup:adjective_endings:article_pattern:case:referent}`. A missing lookup
leaves the cell blank. These are editing aids; every suggestion should be
reviewed before saving. Online lookup remains a placeholder.

## Modes and prompts

Modes appear in YAML order. `status: planned` means the row is visible but
disabled. `engine` names a generic drill shape: `paradigm`,
`governed_phrase`, `sentence`, or `audio`. `vocabulary` and `form_sets` refer
to definitions in the same pack. A prompt has a title and a mapping from
field IDs to display labels. Field IDs may be feature IDs, word-type IDs, or
`lemma`, `meaning`, `sentence`, `preposition`, and `context`. A mode can override any part
of the pack's `answer` policy.

The paradigm engine uses the first `vocabulary` entry as the answer word type.
It reads all matching `form_sets` and generates a card for each applicable
word and slot. Additional vocabulary types can provide context. A form set
may specify `fluency_dimensions` to order its rating key differently from its
slot dimensions or include empty dimensions. This preserves ratings when a
word type has multiple form families, such as German pronouns. The optional
`word_entry.<part>.form_sets_by` selector chooses which family applies to a
particular word. `word_entry.<part>.display_form` may name a form slot to show
in selection lists and prompts; German nouns use their nominative article and
noun so the base article remains visible.

An adjective mode may add a `context` mapping to display a declined noun
phrase with a blank in place of the adjective. The supported context type is
`noun_phrase`; it selects a compatible noun from the pack. `noun_class_feature`
names the noun feature, `noun_class_axis` or `referent_axis` names the target
axis, and `noun_form_layout` is `bare_noun` or `article_and_noun`. The latter
can use `article_pattern_axis` and `article_rules` to assemble the surrounding
article from `morphology`. `noun_class_map` can map a noun's class by number;
`plural_class` names the plural referent where needed.
The shipped German and Polish packs are examples.

A ready `governed_phrase` mode needs a `phrase` mapping. It specifies `numbers`
and `noun_form_layout` (`intact` or `drop_first_word`), then combines a
preposition's `case` and `spelling` features with the selected noun form.
Adjective phrases use `adjective_class_feature`; an optional
`adjective_class_map` references a morphology lookup. Article phrases use
`article_types`, `article_pattern_map`, and `article_rules`. Each article rule
uses `operation: lookup`, `stem_suffix`, or `omit`, with the corresponding
morphology table names. A `stem_suffix` rule can set `stem_selection: random`
to vary among listed stems; the default uses the first stem.
`preposition_variants_lookup` and `variant_trigger_lookup` select spelling
variants based on the following word. `surface_variants` can give accepted
alternative spellings. `skip` and `allowed_nouns` constrain combinations.
All of these values are in the pack; the engine contains the general phrase
assembly operations. See the Russian, German, and Polish pack definitions for
complete examples.

## Sentence extension placeholder

A pack can include a separate file for future custom sentence structures by
setting `sentence_extension` to a `.yaml` filename in its `pack.yaml`:

```yaml
sentence_extension: sentence-templates.yaml
```

The file must sit beside `pack.yaml`. LangTrainer loads and validates it when
discovering the pack, and exposes its parsed contents on the runtime pack
object. For now, its only supported content is:

```yaml
schema_version: 1
templates: []
```

The list must remain empty until the template syntax and sentence engine are
designed. The existing German sentence drill continues to use its current
curated cards and generator; this file does not change its exercises. Pack
overrides must include the referenced extension file.

`morphology` holds nested string lookup tables used by phrase assembly and Add
word suggestions: German adjective endings and determiners, Polish adjective
noun-class mapping, Russian preposition surface variants, and Spanish regular
present suggestions. These are data values, not executable grammar rules. The
validator permits nested mappings, strings, and nonempty string lists. Sentence
grammar rules remain for the later interpreter stage.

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
the Qt application has no Python dependency. LangTrainer also validates packs
when it opens them. Run `LangTrainer --check-packs` for a runtime check.

## Runtime discovery

LangTrainer searches these directories in priority order:

1. `LANGTRAINER_PACK_DIR`, when set to a directory containing `<id>/pack.yaml`.
2. `language-packs` under its operating-system application-data directory.
3. The source `language-packs` directory in a development build.
4. `language-packs` beside the executable (copied there by CMake).

A higher-priority pack with the same language ID replaces the lower-priority
copy. An invalid higher-priority pack is reported and is **not** silently
replaced by a lower-priority one. Changing a manifest's mode labels or rows is
visible the next time that language is selected; restart to discover a new
pack directory. Changing form dimensions in a manifest changes verb cards;
other drill dialogs still use their current adapters. A replacement pack must include
its `vocabulary.sqlite` and any referenced sentence extension beside `pack.yaml`.

## Vocabulary storage

Each shipped pack has a read-only `vocabulary.sqlite` seed. It contains
`lexemes` (stable ID, language, word type, dictionary key, lemma, English
meaning, metadata, display order) and `forms` (word ID, form-slot ID, accepted
surface and variant order). The schema is in `tools/vocabulary-schema-v1.sql`.
The app reads the selected pack database at runtime. The Add word dialog writes
to a second `vocabulary.sqlite` in the operating system's LangTrainer
application-data directory, next to `attempts.sqlite`; both are ordinary local
files. User words appear alongside pack words in the existing selectors and
drills. The user database is created automatically on first use.

On first use, the app imports old Add word entries from the `custom_words`
table in `attempts.sqlite` into the user vocabulary database. The import is
transactional and marked complete so it does not duplicate entries. The old
table and attempt log remain untouched. Current fluency lookups still use the
legacy attempt key, so previous attempts remain associated with migrated and
shipped words. A generic editing UI is a later stage.

## CSV exchange

Choose a language on the home screen, then use **Export vocab...** to write
either its pack and user words together or only its user words. **Import
vocab...** reads either export into the selected language. The CSV is UTF-8
with one row per word and these columns, in order:

```text
language_id,word_id,part_of_speech,entry_key,lemma,english,features_json,forms_json
```

`word_id` is the stable UUID. `features_json` is an object for metadata such
as gender or pronoun family. `forms_json` maps each pack slot ID to an array of
accepted strings, including alternate answers. A preposition without a form
paradigm has `{}` in that column. The language ID must match the selected
language, and every required form slot must be present. Keep the UUID when
sharing or reimporting a word; it lets LangTrainer recognize an identical
entry. Existing identical pack or user words are skipped. A conflicting UUID
or dictionary key, malformed row, incomplete paradigm, or wrong-language file
stops the import without adding any of its new words. The import never edits
the shipped pack database and does not transfer attempt history.

The pack SQLite databases are the shipped vocabulary source of truth. The
historical top-level vocabulary and spec YAML files, along with their
conversion scripts, have been removed. To audit the pack databases against
their form definitions with Python 3 and PyYAML:

```sh
python3 tools/check_seed_vocabulary.py
```

The Qt application does not need Python or PyYAML at runtime. Update shipped
words through SQLite tooling; use the app's CSV export for review and sharing.
The in-app CSV import and Add word wizard write to the separate user database.
`LangTrainer --check-data` checks the loaded catalogs and exercise decks.
