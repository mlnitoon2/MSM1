import tempfile
import unittest
from pathlib import Path
import zipfile
from stage_apk_assets import REQUIRED, stage


class StageTests(unittest.TestCase):
    def test_layouts(self):
        for prefix, strip_data in [("assets/", False), ("", False), ("assets/", True), ("Payload/MSM.app/", False)]:
            with self.subTest(prefix=prefix, strip_data=strip_data), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                source = root / "assets.zip"
                with zipfile.ZipFile(source, "w") as archive:
                    for name in REQUIRED:
                        path = name.removeprefix("data/") if strip_data else name
                        archive.writestr(prefix + path, b"MThd" if name.endswith(".mid") else b"fixture")
                stage(source, root / "stage")
                self.assertTrue(all((root / "stage" / name).is_file() for name in REQUIRED))
                self.assertEqual(len((root / "stage/asset-index.txt").read_text().splitlines()), len(REQUIRED))

    def test_reject_traversal(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with zipfile.ZipFile(root / "bad.zip", "w") as archive:
                archive.writestr("../escape", b"x")
            with self.assertRaises(ValueError):
                stage(root / "bad.zip", root / "stage")


if __name__ == "__main__":
    unittest.main()
