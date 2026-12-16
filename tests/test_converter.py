"""Integration checks for the offline converter against the SDK native build."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ConverterTest(unittest.TestCase):
    def test_pack_names_and_selection(self):
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            banks = work / "Sidboy Banks"
            folder = banks / "Folder Pack"
            folder.mkdir(parents=True)
            single = folder / "One.json"
            single.write_text('{"name":"One","params":{"cutoff":99999}}')
            pack = banks / "File Pack.json"
            pack.write_text('''{"candidates":[{"name":"Skip"},
                                               {"name":"Pick","pick":true,"category":"Playful"},
                                               {"name":"Reject","pick":false}],
                                "base":{"chip":1}}''')
            (folder / "More.json").write_text('''{"pack":"Embedded Title","presets":[{"name":"Two","params":{}},
                                                {"name":"Reject","pick":false,"params":{}}]}''')

            def convert(source, output):
                target = work / output
                subprocess.run([sys.executable, ROOT / "tools/convert_banks.py",
                                source, "--out", target], cwd=ROOT, check=True)
                return sorted(path.name.split("-", 1)[1] for path in target.glob("*.xpl"))

            self.assertEqual(convert(banks, "root"),
                             ["File Pack-Misc-Pick.xpl", "Folder Pack-One.xpl", "Folder Pack-Two.xpl"])
            self.assertEqual(convert(folder, "folder"),
                             ["Folder Pack-One.xpl", "Folder Pack-Two.xpl"])
            self.assertEqual(convert(pack, "file"), ["File Pack-Misc-Pick.xpl"])
            self.assertEqual(convert(single, "single"), ["One-One.xpl"])


if __name__ == "__main__":
    if "MPC_SDK" not in os.environ:
        sys.exit("Set MPC_SDK and stage the SDK native library first.")
    unittest.main()
