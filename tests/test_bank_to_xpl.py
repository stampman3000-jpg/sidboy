"""bank_to_xpl writes a made-up bank as NNN-Pack-Name.xpl and keeps the JSON values."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ["MPC_SDK"])
sys.path.insert(0, str(SDK / "tools"))
import presets


def main():
    bank = {
        "title": "Ignored Title",
        "presets": [
            {"name": "Kept", "category": "Lead", "params": {"cutoff": 1450}},
            {"name": "Spare", "pick": False, "params": {"cutoff": 200}},
        ],
    }
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        src = work / "bank.json"
        src.write_text(json.dumps(bank))
        out = work / "out"
        subprocess.run([sys.executable, ROOT / "tools/bank_to_xpl", src, out,
                        "--pack", "Demo"], check=True)
        files = sorted(out.glob("*.xpl"))
        assert [p.name for p in files] == ["033-Demo-Kept.xpl"]
        parts = presets.parse_preset_filename(files[0].stem)
        assert parts["number"] == 33 and parts["folder"] == "Demo" and parts["group"] == "" and parts["name"] == "Kept"
        values, _ = presets.parse_chunk(presets.fxb_unwrap(presets.read_xpl(files[0])["state"])[3])
        assert abs(values["cutoff"] - 1450) < 1e-2
        out2 = work / "out2"
        subprocess.run([sys.executable, ROOT / "tools/bank_to_xpl", src, out2,
                        "--start", "57", "--pack", "Second"], check=True)
        assert [p.name for p in sorted(out2.glob("*.xpl"))] == ["057-Second-Kept.xpl"]
    print("PASS  bank_to_xpl names the pack, skips pick:false, starts at 033, and supports --start")


if __name__ == "__main__":
    main()
