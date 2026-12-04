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

# English meaning, gender, noun class, then singular and plural forms in case order.
NOUNS = {
    "dom": ("house", "m", "m_inanimate", ("dom", "domu", "domowi", "dom", "domem", "domu", "domu"), ("domy", "domów", "domom", "domy", "domami", "domach", "domy")),
    "człowiek": ("person", "m", "m_personal", ("człowiek", "człowieka", "człowiekowi", "człowieka", "człowiekiem", "człowieku", "człowieku"), ("ludzie", "ludzi", "ludziom", "ludzi", "ludźmi", "ludziach", "ludzie")),
    "kobieta": ("woman", "f", "f", ("kobieta", "kobiety", "kobiecie", "kobietę", "kobietą", "kobiecie", "kobieto"), ("kobiety", "kobiet", "kobietom", "kobiety", "kobietami", "kobietach", "kobiety")),
    "dziecko": ("child", "n", "n", ("dziecko", "dziecka", "dziecku", "dziecko", "dzieckiem", "dziecku", "dziecko"), ("dzieci", "dzieci", "dzieciom", "dzieci", "dziećmi", "dzieciach", "dzieci")),
    "miasto": ("city", "n", "n", ("miasto", "miasta", "miastu", "miasto", "miastem", "mieście", "miasto"), ("miasta", "miast", "miastom", "miasta", "miastami", "miastach", "miasta")),
    "książka": ("book", "f", "f", ("książka", "książki", "książce", "książkę", "książką", "książce", "książko"), ("książki", "książek", "książkom", "książki", "książkami", "książkach", "książki")),
    "szkoła": ("school", "f", "f", ("szkoła", "szkoły", "szkole", "szkołę", "szkołą", "szkole", "szkoło"), ("szkoły", "szkół", "szkołom", "szkoły", "szkołami", "szkołach", "szkoły")),
    "samochód": ("car", "m", "m_inanimate", ("samochód", "samochodu", "samochodowi", "samochód", "samochodem", "samochodzie", "samochodzie"), ("samochody", "samochodów", "samochodom", "samochody", "samochodami", "samochodach", "samochody")),
    "pies": ("dog", "m", "m_animate", ("pies", "psa", "psu", "psa", "psem", "psie", "psie"), ("psy", "psów", "psom", "psy", "psami", "psach", "psy")),
    "kot": ("cat", "m", "m_animate", ("kot", "kota", "kotu", "kota", "kotem", "kocie", "kocie"), ("koty", "kotów", "kotom", "koty", "kotami", "kotach", "koty")),
    "mama": ("mother", "f", "f", ("mama", "mamy", "mamie", "mamę", "mamą", "mamie", "mamo"), ("mamy", "mam", "mamom", "mamy", "mamami", "mamach", "mamy")),
    "woda": ("water", "f", "f", ("woda", "wody", "wodzie", "wodę", "wodą", "wodzie", "wodo"), ("wody", "wód", "wodom", "wody", "wodami", "wodach", "wody")),
}

# Common regular -y adjectives. The masculine-personal nominative/vocative
# plural is explicit because its stem often alternates.
ADJECTIVES = {
    "dobry": ("good", "dobrzy"), "nowy": ("new", "nowi"),
    "stary": ("old", "starzy"), "mały": ("small", "mali"),
    "młody": ("young", "młodzi"), "duży": ("big", "duzi"),
    "ładny": ("pretty / nice", "ładni"), "ważny": ("important", "ważni"),
    "łatwy": ("easy", "łatwi"), "trudny": ("difficult", "trudni"),
    "zimny": ("cold", "zimni"), "ciepły": ("warm", "ciepli"),
    "zielony": ("green", "zieloni"), "czerwony": ("red", "czerwoni"),
    "biały": ("white", "biali"), "czarny": ("black", "czarni"),
    "głodny": ("hungry", "głodni"), "zdrowy": ("healthy", "zdrowi"),
    "chory": ("ill", "chorzy"), "bogaty": ("rich", "bogaci"),
}

# Distinct keys preserve the meaning and case of ambiguous spellings.
PREPOSITIONS = {
    "do": ("do", "to / into", "genitive"),
    "bez": ("bez", "without", "genitive"),
    "dla": ("dla", "for / intended for", "genitive"),
    "od": ("od", "from / away from", "genitive"),
    "z_from": ("z", "from / out of", "genitive"),
    "z_with": ("z", "with / accompanied by", "instrumental"),
    "w_location": ("w", "in / at (location)", "locative"),
    "na_location": ("na", "on / at (location)", "locative"),
    "na_destination": ("na", "onto / to (destination)", "accusative"),
    "przy": ("przy", "near / beside", "locative"),
    "przed": ("przed", "in front of", "instrumental"),
    "pod": ("pod", "under (location)", "instrumental"),
    "za": ("za", "behind (location)", "instrumental"),
    "przez": ("przez", "through / across", "accusative"),
    "o": ("o", "about", "locative"),
    "u": ("u", "at / by someone", "genitive"),
    "między": ("między", "between (location)", "instrumental"),
    "nad": ("nad", "above / over (location)", "instrumental"),
}

PRESENT_SUBJECTS = ("1psing", "2psing", "3psing", "1ppl", "2ppl", "3ppl")
GENDERED_SUBJECTS = (
    "1psing_m", "1psing_f", "2psing_m", "2psing_f", "3psing_m", "3psing_f", "3psing_n",
    "1ppl_mp", "1ppl_np", "2ppl_mp", "2ppl_np", "3ppl_mp", "3ppl_np",
)
CASES = ("nominative", "genitive", "dative", "accusative", "instrumental", "locative", "vocative")
ADJECTIVE_TYPES = ("m_animate", "m_inanimate", "f", "n", "m_personal", "other")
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


def adjective_form(adjective, personal_plural, number, case, noun_type):
    stem = adjective[:-1]
    if number == "plural":
        if case in ("nominative", "vocative"):
            return personal_plural if noun_type == "m_personal" else stem + "e"
        if case == "accusative":
            return stem + "ych" if noun_type == "m_personal" else stem + "e"
        return stem + {"genitive": "ych", "dative": "ym",
                       "instrumental": "ymi", "locative": "ych"}[case]
    if noun_type == "f":
        return stem + {"nominative": "a", "genitive": "ej", "dative": "ej",
                       "accusative": "ą", "instrumental": "ą", "locative": "ej",
                       "vocative": "a"}[case]
    if noun_type == "n":
        return stem + {"nominative": "e", "genitive": "ego", "dative": "emu",
                       "accusative": "e", "instrumental": "ym", "locative": "ym",
                       "vocative": "e"}[case]
    if case in ("nominative", "vocative"):
        return adjective
    if case == "accusative":
        return stem + "ego" if noun_type == "m_animate" else adjective
    return stem + {"genitive": "ego", "dative": "emu",
                   "instrumental": "ym", "locative": "ym"}[case]


def render_polish():
    lines = ["  Polish:", "    # Starter decks: nouns, adjectives, prepositions, and imperfective verbs."]
    lines.append("    Nouns:")
    lines.extend(f"      - {noun}" for noun in NOUNS)
    emit_map(lines, "Nouns-en", ((noun, data[0]) for noun, data in NOUNS.items()))
    emit_map(lines, "Nouns-gender", ((noun, data[1]) for noun, data in NOUNS.items()))
    emit_map(lines, "Nouns-class", ((noun, data[2]) for noun, data in NOUNS.items()))
    for number, data_index in (("singular", 3), ("plural", 4)):
        for index, case in enumerate(CASES):
            emit_map(lines, f"Nouns-{number}-{case}",
                     ((noun, data[data_index][index]) for noun, data in NOUNS.items()))

    lines.append("    Adjectives:")
    lines.extend(f"      - {adjective}" for adjective in ADJECTIVES)
    emit_map(lines, "Adjectives-en", ((adjective, data[0]) for adjective, data in ADJECTIVES.items()))
    for number in ("singular", "plural"):
        types = ADJECTIVE_TYPES[:4] if number == "singular" else ADJECTIVE_TYPES[4:]
        for case in CASES:
            for noun_type in types:
                emit_map(lines, f"Adjectives-{number}-{case}-{noun_type}",
                         ((adjective, adjective_form(adjective, data[1], number, case, noun_type))
                          for adjective, data in ADJECTIVES.items()))

    lines.append("    Prepositions:")
    lines.extend(f"      - {preposition}" for preposition in PREPOSITIONS)
    emit_map(lines, "Prepositions-pl", ((key, data[0]) for key, data in PREPOSITIONS.items()))
    emit_map(lines, "Prepositions-en", ((key, data[1]) for key, data in PREPOSITIONS.items()))
    emit_map(lines, "Prepositions-case", ((key, data[2]) for key, data in PREPOSITIONS.items()))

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
