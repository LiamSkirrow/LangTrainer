# LangTrainer

_Disclaimer: I'm reviving this project with Codex, a lot of code and UI work are AI generated_

## Overview

The external language-pack contract is documented in
[`docs/language-pack-v1.md`](docs/language-pack-v1.md). LangTrainer now loads
pack manifests at runtime for language and practice-mode menus. Shipped
vocabulary lives in each pack's `vocabulary.sqlite`; words added in the app
live in a separate SQLite database in the user's application-data directory.
The home screen can export either a language's complete vocabulary or just
its user-added words as CSV, and import those CSV files into the selected
language.
This program is a C++/QT app that can be used to drill verb conjugations, noun declensions, prepositions... basically anything that you may want to outright practice in a tight loop in order to improve at your target language. For example, if you're learning Spanish, you may want to test how well you know your verb conjugations for the most common verbs across various tenses. LangTrainer allows you to do this with a custom selection of verbs, which over time you'll eventually master. This isn't intended to be a 'one resource to rule them all' type thing, it's not a 'course', it's simply a tool that can be used to automate self-testing of various repetitive aspects of a language.

Note: this is not a spaced repetition program, as soon as anything tries to do spaced repetition, it just becomes a worse Anki. The only reason this program exists is because it *isn't* spaced repetition. Simply drill your verb conjugations to your heart's content.

<img width="778" height="589" alt="image" src="https://github.com/user-attachments/assets/4a12bdd2-8d3b-4c04-939b-1631c1f5a384" />
<img width="495" height="377" alt="image" src="https://github.com/user-attachments/assets/51622114-5e91-4b09-97ab-ec8bb5d13813" />

### Supported Languages and Features (work in-progress)
    
| Spanish | Russian | German | Polish |
| --- | --- | --- | --- |
| Verb conjugations | Verb conjugations | Verb conjugations | Verb conjugations |
| | Noun declensions | Noun declensions (singular and plural) | Noun declensions (singular and plural) |
| | Preposition and declined noun phrases | Preposition, article, adjective, and noun phrases | Preposition, declined adjective, and noun phrases |
| | | Personal and possessive pronoun declensions | |
| | | Adjective endings (weak, mixed, and strong) | Adjective declensions |
| | | Sentence Construction (single-focus translation cards) | |

### Development Notes
  - The four shipped packs provide vocabulary, form definitions, labels, keyboard rows, answer rules, and morphology lookup tables at runtime. The pack SQLite databases are the shipped vocabulary source of truth. Verb, noun, pronoun, and adjective drills use the pack-driven paradigm engine; preposition drills use the governed-phrase engine and pack rules. Add word builds its fields, required forms, and offline suggestions from each pack's `word_entry` section. A pack can include a separate, currently empty sentence-template extension; German includes the placeholder. German sentence generation retains its existing C++ implementation. Pack IDs are used in settings, while legacy attempt names preserve existing fluency scores.
  - however for this, I need to strip out my own specificity. I'm learning Russian and Spanish, but that shouldn't be reflected in the state of the app as it appears on GitHub, need to figure out how to allow myself to represent the app generically here in the cloud, but also implement my own settings and configurations in my own local instance of the app.
- Originally, I was planning on encoding the generic grammar structure of a sentence across the supported languages, however the value proposition of this has now declined given I can just Codex-generate arbitrarily many sentences, either with/without the user stored vocab. It just seems like extra effort to generate sentences using the existing vocab, constrained to a rigid precoded grammar template... *Need to think more about this*
  - I'm tempted to just enter in a couple dozen/hundred example sentences at various difficulty levels and just drill those instead.
- TTS usecase will probably be super easy to implement now, give this some more thought. Maybe Pimsleur-like question/command prompting like "say that blah blah", "ask whether they want to blah blah blah"
- Would also be nice to include some form of session tracking, being able to analyse the accuracy/response rate for specific verbs would be very nice. And maybe even tracking the accuracy for specific *tenses*. This would make it obvious if there was an area that needed focusing on.
