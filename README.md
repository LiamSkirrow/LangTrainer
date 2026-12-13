# LangTrainer

## Overview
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
- I'm currently in the midst of a major refactor, aiming to completely eliminate any hardcoded language constructs from the source code, instead shifting this information to a set of dedicated language specs. The lang specs will sit externally to the project, probably living in the home dir or LangTrainer specific directory. This makes the project more modular, and adding/modifying language details easier.
