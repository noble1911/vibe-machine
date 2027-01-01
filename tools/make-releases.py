"""Turn the site's release notes into a small, immutable in-app table."""
import json
from pathlib import Path
import re
import sys

source = Path(__file__).resolve().parents[1] / "docs" / "_data" / "releases.json"


def compile_notes(entries):
    if not entries:
        raise ValueError("Missing release history")
    rows = ["// Generated from docs/_data/releases.json by tools/make-releases.py."]
    last = None
    for entry in entries:
        version, title, notes = entry["version"], entry["title"], entry["notes"]
        if not re.fullmatch(r"\d+\.\d+\.\d+", version):
            raise ValueError(f"Expected a numeric release version, got {version}")
        key = tuple(map(int, version.split(".")))
        if last is not None and key >= last:
            raise ValueError(f"{version} is repeated or out of order")
        last = key
        if not isinstance(notes, list) or not 1 <= len(notes) <= 4:
            raise ValueError(f"{version} needs one to four highlights")
        for text, limit in [(title, 24), *((line, 42) for line in notes)]:
            if not text.strip() or not text.isascii() or not text.isprintable() or len(text) > limit:
                raise ValueError(f"{version} needs printable ASCII up to {limit} characters in {text!r}")
        lines = ", ".join(map(json.dumps, notes))
        rows.append('    {%s, %s, {%s}},' % (json.dumps(version), json.dumps(title), lines))
    return "\n".join(rows) + "\n"


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    generated = compile_notes(json.loads(source.read_text(encoding="utf-8"))).encode("ascii")
    if not dest.exists() or dest.read_bytes() != generated:
        dest.write_bytes(generated)
