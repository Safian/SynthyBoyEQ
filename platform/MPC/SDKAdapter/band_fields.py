"""Read the same static-band registration table used by C++."""
from pathlib import Path
import re

SOURCE = Path(__file__).resolve().parents[3] / "plugin/ParameterRegistry/include/ParameterRegistry/BandFields.def"

def read_fields():
    fields = []
    for line in SOURCE.read_text().splitlines():
        if not line.strip() or line.startswith("//"):
            continue
        match = re.fullmatch(r'BAND_FIELD\((\w+),\s*(\d+),\s*(\w+),\s*"([^"]+)",\s*(\d+)\)', line)
        if not match:
            raise ValueError(f"Invalid band field: {line}")
        name, offset, key, label, qlink = match.groups()
        fields.append(dict(name=name, offset=int(offset), key=key, label=label, qlink=int(qlink)))
    if [f["offset"] for f in fields] != list(range(len(fields))) or len(fields) > 16:
        raise ValueError("Invalid registry offsets")
    keys = [f["key"] for f in fields]
    links = [f["qlink"] for f in fields if f["qlink"]]
    if len(set(keys)) != len(keys) or len(set(links)) != len(links) or any(q>16 for q in links):
        raise ValueError("Duplicate or invalid registry field")
    return fields

FIELDS = read_fields()
PRIMARY = tuple(f["key"] for f in sorted(FIELDS, key=lambda f:f["qlink"]) if f["qlink"])
