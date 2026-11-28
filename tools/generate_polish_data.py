"""Regenerate the reviewed Polish starter paradigms in language.yaml."""

import json
import re
from pathlib import Path


# English meaning, six present forms (ja, ty, on/ona/ono, my, wy, oni/one),
# and five past stems (masculine, feminine, neuter, masculine-personal plural,
# non-masculine-personal plural).
VERBS = {
    "być": ("be", ("jestem", "jesteś", "jest", "jesteśmy", "jesteście", "są"),
            ("był", "była", "było", "byli", "były")),
    "mieć": ("have", ("mam", "masz", "ma", "mamy", "macie", "mają"),
             ("miał", "miała", "miało", "mieli", "miały")),
    "robić": ("do / make", ("robię", "robisz", "robi", "robimy", "robicie", "robią"),
              ("robił", "robiła", "robiło", "robili", "robiły")),
    "mówić": ("speak", ("mówię", "mówisz", "mówi", "mówimy", "mówicie", "mówią"),
              ("mówił", "mówiła", "mówiło", "mówili", "mówiły")),
    "chcieć": ("want", ("chcę", "chcesz", "chce", "chcemy", "chcecie", "chcą"),
               ("chciał", "chciała", "chciało", "chcieli", "chciały")),
    "wiedzieć": ("know (a fact)", ("wiem", "wiesz", "wie", "wiemy", "wiecie", "wiedzą"),
                 ("wiedział", "wiedziała", "wiedziało", "wiedzieli", "wiedziały")),
    "widzieć": ("see", ("widzę", "widzisz", "widzi", "widzimy", "widzicie", "widzą"),
                ("widział", "widziała", "widziało", "widzieli", "widziały")),
    "czytać": ("read", ("czytam", "czytasz", "czyta", "czytamy", "czytacie", "czytają"),
               ("czytał", "czytała", "czytało", "czytali", "czytały")),
    "pisać": ("write", ("piszę", "piszesz", "pisze", "piszemy", "piszecie", "piszą"),
              ("pisał", "pisała", "pisało", "pisali", "pisały")),
    "pracować": ("work", ("pracuję", "pracujesz", "pracuje", "pracujemy", "pracujecie", "pracują"),
                 ("pracował", "pracowała", "pracowało", "pracowali", "pracowały")),
    "mieszkać": ("live", ("mieszkam", "mieszkasz", "mieszka", "mieszkamy", "mieszkacie", "mieszkają"),
                 ("mieszkał", "mieszkała", "mieszkało", "mieszkali", "mieszkały")),
    "jeść": ("eat", ("jem", "jesz", "je", "jemy", "jecie", "jedzą"),
             ("jadł", "jadła", "jadło", "jedli", "jadły")),
    "lubić": ("like", ("lubię", "lubisz", "lubi", "lubimy", "lubicie", "lubią"),
              ("lubił", "lubiła", "lubiło", "lubili", "lubiły")),
    "znać": ("know (someone / something)", ("znam", "znasz", "zna", "znamy", "znacie", "znają"),
             ("znał", "znała", "znało", "znali", "znały")),
    "iść": ("go (on foot)", ("idę", "idziesz", "idzie", "idziemy", "idziecie", "idą"),
            ("szedł", "szła", "szło", "szli", "szły")),
    "móc": ("be able to", ("mogę", "możesz", "może", "możemy", "możecie", "mogą"),
           ("mógł", "mogła", "mogło", "mogli", "mogły")),
}

# English meaning, gender, then singular nominative, genitive, dative,
# accusative, instrumental, locative, and vocative.
NOUNS = {
    "dom": ("house", "m", ("dom", "domu", "domowi", "dom", "domem", "domu", "domu")),
    "człowiek": ("person", "m", ("człowiek", "człowieka", "człowiekowi", "człowieka", "człowiekiem", "człowieku", "człowieku")),
    "kobieta": ("woman", "f", ("kobieta", "kobiety", "kobiecie", "kobietę", "kobietą", "kobiecie", "kobieto")),
    "dziecko": ("child", "n", ("dziecko", "dziecka", "dziecku", "dziecko", "dzieckiem", "dziecku", "dziecko")),
    "miasto": ("city", "n", ("miasto", "miasta", "miastu", "miasto", "miastem", "mieście", "miasto")),
    "książka": ("book", "f", ("książka", "książki", "książce", "książkę", "książką", "książce", "książko")),
    "szkoła": ("school", "f", ("szkoła", "szkoły", "szkole", "szkołę", "szkołą", "szkole", "szkoło")),
    "samochód": ("car", "m", ("samochód", "samochodu", "samochodowi", "samochód", "samochodem", "samochodzie", "samochodzie")),
    "pies": ("dog", "m", ("pies", "psa", "psu", "psa", "psem", "psie", "psie")),
    "kot": ("cat", "m", ("kot", "kota", "kotu", "kota", "kotem", "kocie", "kocie")),
    "mama": ("mother", "f", ("mama", "mamy", "mamie", "mamę", "mamą", "mamie", "mamo")),
    "woda": ("water", "f", ("woda", "wody", "wodzie", "wodę", "wodą", "wodzie", "wodo")),
}

PRESENT_SUBJECTS = ("1psing", "2psing", "3psing", "1ppl", "2ppl", "3ppl")
GENDERED_SUBJECTS = (
    "1psing_m", "1psing_f", "2psing_m", "2psing_f", "3psing_m", "3psing_f", "3psing_n",
    "1ppl_mp", "1ppl_np", "2ppl_mp", "2ppl_np", "3ppl_mp", "3ppl_np",
)
CASES = ("nominative", "genitive", "dative", "accusative", "instrumental", "locative", "vocative")
FUTURE_AUX = {
    "1psing": "będę", "2psing": "będziesz", "3psing": "będzie",
    "1ppl": "będziemy", "2ppl": "będziecie", "3ppl": "będą",
}


def past_form(verb, stems, subject):
    masculine, feminine, neuter, masculine_plural, other_plural = stems
    forms = {
        "1psing_m": masculine + "em", "1psing_f": feminine + "m",
        "2psing_m": masculine + "eś", "2psing_f": feminine + "ś",
        "3psing_m": masculine, "3psing_f": feminine, "3psing_n": neuter,
        "1ppl_mp": masculine_plural + "śmy", "1ppl_np": other_plural + "śmy",
        "2ppl_mp": masculine_plural + "ście", "2ppl_np": other_plural + "ście",
        "3ppl_mp": masculine_plural, "3ppl_np": other_plural,
    }
    # Móc loses ó in the 1st and 2nd person masculine singular past forms.
    if verb == "móc":
        forms["1psing_m"] = "mogłem"
        forms["2psing_m"] = "mogłeś"
    return forms[subject]


def future_form(verb, stems, subject):
    person, gender = subject.rsplit("_", 1)
    auxiliary = FUTURE_AUX[person]
    if verb == "być":
        return auxiliary
    stem = stems[{"m": 0, "f": 1, "n": 2, "mp": 3, "np": 4}[gender]]
    return auxiliary + " " + stem


def emit_map(lines, title, entries):
    lines.append(f"    {title}:")
    for key, value in entries:
        lines.append(f"      {key}: {json.dumps(value, ensure_ascii=False)}")


def render_polish():
    lines = ["  Polish:", "    # Starter decks: singular nouns and imperfective verbs."]
    lines.append("    Nouns:")
    lines.extend(f"      - {noun}" for noun in NOUNS)
    emit_map(lines, "Nouns-en", ((noun, data[0]) for noun, data in NOUNS.items()))
    emit_map(lines, "Nouns-gender", ((noun, data[1]) for noun, data in NOUNS.items()))
    for index, case in enumerate(CASES):
        emit_map(lines, f"Nouns-singular-{case}",
                 ((noun, data[2][index]) for noun, data in NOUNS.items()))

    lines.append("    # Future forms use być + past stem; być itself has a simple future.")
    lines.append("    Verbs:")
    lines.extend(f"      - {verb}" for verb in VERBS)
    emit_map(lines, "Verbs-en-inf", ((verb, data[0]) for verb, data in VERBS.items()))
    for index, subject in enumerate(PRESENT_SUBJECTS):
        emit_map(lines, f"Verbs-present-{subject}",
                 ((verb, data[1][index]) for verb, data in VERBS.items()))
    for subject in GENDERED_SUBJECTS:
        emit_map(lines, f"Verbs-past-{subject}",
                 ((verb, past_form(verb, data[2], subject)) for verb, data in VERBS.items()))
    for subject in GENDERED_SUBJECTS:
        emit_map(lines, f"Verbs-future-{subject}",
                 ((verb, future_form(verb, data[2], subject)) for verb, data in VERBS.items()))
    return "\n".join(lines) + "\n"


def main():
    path = Path(__file__).resolve().parents[1] / "language.yaml"
    source = path.read_text(encoding="utf-8")
    updated, count = re.subn(r"(?ms)^  Polish:\n.*?(?=^  French:\n)", render_polish(), source)
    if count != 1:
        raise RuntimeError("Expected exactly one Polish section before French in language.yaml")
    path.write_text(updated, encoding="utf-8")


if __name__ == "__main__":
    main()
