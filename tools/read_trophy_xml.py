#!/usr/bin/env python3
"""Normalize an already available, authorized PS4 TROP.XML (no extraction or decryption)."""
import argparse
import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path

TIERS = {"B": "bronze", "S": "silver", "G": "gold", "P": "platinum"}

def parse(path, set_id, required_ids):
    if not re.fullmatch(r"NPWR[0-9]{5}_[0-9]{2}", set_id):
        raise ValueError("invalid trophy set ID")
    with Path(path).open("rb") as stream:
        raw = stream.read(2 * 1024 * 1024 + 1)
    if len(raw) > 2 * 1024 * 1024:
        raise ValueError("oversized trophy XML")
    # Deliberately accept UTF-8 only; reject DTD/entities.
    text = raw.decode("utf-8-sig")
    if "<!DOCTYPE" in text.upper() or "<!ENTITY" in text.upper():
        raise ValueError("DTD/entity definitions are not supported")
    root = ET.fromstring(text)
    if root.tag != "trophyconf":
        raise ValueError("wrong trophy root")
    title = root.findtext("title-name")
    if not title or not title.strip():
        raise ValueError("missing title")
    definitions, seen = [], set()
    for node in root.findall("trophy"):
        value = node.attrib["id"]
        if not re.fullmatch(r"[0-9]{1,3}", value):
            raise ValueError("invalid trophy ID")
        aid = int(value)
        tier = TIERS[node.attrib["ttype"]]
        name = node.findtext("name")
        hidden = node.attrib.get("hidden", "no").lower()
        if aid >= 128 or aid in seen or not name or not name.strip() or hidden not in ("yes","no","true","false","1","0"):
            raise ValueError("invalid trophy metadata")
        seen.add(aid)
        definitions.append({"id": aid, "title": name, "description": node.findtext("detail", ""),
                            "tier": tier, "secret": hidden in ("yes","true","1"),
                            "required_for_platinum": aid in required_ids})
    platinum = [d for d in definitions if d["tier"] == "platinum"]
    if not definitions or len(platinum) > 1 or not required_ids <= seen:
        raise ValueError("invalid set")
    if bool(platinum) != bool(required_ids) or any(d["required_for_platinum"] for d in platinum):
        raise ValueError("explicit verified platinum prerequisites required")
    return {"set_id": set_id, "title": title, "definitions": sorted(definitions,key=lambda d:d["id"])}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("xml", type=Path)
    p.add_argument("--set", required=True)
    p.add_argument("--required", default="", help="comma-separated IDs verified to be required for platinum; never guessed")
    args = p.parse_args()
    ids = set(int(x) for x in args.required.split(",") if x)
    print(json.dumps(parse(args.xml, args.set, ids), ensure_ascii=False, indent=2))

if __name__ == "__main__":
    main()
