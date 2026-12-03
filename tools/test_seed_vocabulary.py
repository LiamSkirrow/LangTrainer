"""Check that the seed audit catches missing SQLite form data."""

import shutil
import sqlite3
import tempfile
import unittest
from pathlib import Path

from check_seed_vocabulary import audit


ROOT = Path(__file__).resolve().parents[1]


class SeedVocabularyAuditTests(unittest.TestCase):
    def test_missing_form_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            pack_dir = Path(folder) / "es-MX"
            pack_dir.mkdir()
            source = ROOT / "language-packs" / "es-MX"
            shutil.copy2(source / "pack.yaml", pack_dir / "pack.yaml")
            shutil.copy2(source / "vocabulary.sqlite", pack_dir / "vocabulary.sqlite")
            self.assertEqual(audit(pack_dir / "pack.yaml"), (31, 1890))
            with sqlite3.connect(pack_dir / "vocabulary.sqlite") as db:
                db.execute("DELETE FROM forms WHERE rowid = (SELECT rowid FROM forms LIMIT 1)")
            with self.assertRaisesRegex(ValueError, "missing slots"):
                audit(pack_dir / "pack.yaml")


if __name__ == "__main__":
    unittest.main()
