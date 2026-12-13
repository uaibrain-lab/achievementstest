#!/usr/bin/env python3
"""Developer-only conversion of explicitly approved local metadata exports.
No credentials, network calls, executable rules or third-party image downloads.
"""
import argparse
import json
import os
import re
import tempfile
from pathlib import Path

MAX_BYTES = 64 * 1024 * 1024
MAX_ROWS = 500_000
MAX_FIELD = 16384
PLATFORMS = {"ps2", "xbox360", "ps3", "ps4", "switch"}

def string(value, required=True):
    if not isinstance(value, str) or "\x00" in value or (required and not value):
        raise ValueError("invalid text field")
    if len(value.encode("utf-8")) > MAX_FIELD:
        raise ValueError("text field too large")
    return value

def identifier(value):
    value = string(value)
    if len(value.encode("utf-8")) > 512:
        raise ValueError("identifier too large")
    return value

def number(value):
    if type(value) is not int or not 0 <= value <= 2147483647:
        raise ValueError("invalid points or ID")
    return value

def positive_id(value):
    if type(value) is str and re.fullmatch(r"[1-9][0-9]{0,9}", value):
        value = int(value)
    if number(value) == 0:
        raise ValueError("invalid source ID")
    return str(value)

def alias(kind, value):
    kind, value = identifier(kind), identifier(value)
    if kind in ("md5", "ra-hash", "sha256"):
        size = 64 if kind == "sha256" else 32
        if not re.fullmatch(r"[a-fA-F0-9]{%d}" % size, value):
            raise ValueError("invalid hash")
        value = value.lower()
    elif kind not in ("release", "native-title", "native-set"):
        raise ValueError("unsupported identity kind")
    return kind, value

def read_json(path):
    with Path(path).open("rb") as stream:
        data = stream.read(MAX_BYTES + 1)
    if len(data) > MAX_BYTES:
        raise ValueError("input too large")
    def unique_pairs(pairs):
        result = {}
        for k, v in pairs:
            if k in result:
                raise ValueError("duplicate JSON key")
            result[k] = v
        return result
    return json.loads(data, object_pairs_hook=unique_pairs)

def normalize_ra(raw, platform):
    # Accept a saved API_GetGameExtended-style object plus a separate,
    # verified RA-hash mapping provided by the catalog maintainer.
    if platform != "ps2" or raw.get("ConsoleID") not in (21, "21"):
        raise ValueError("only verified PS2 RA exports are currently supported")
    gid = "ps2:ra:" + positive_id(raw["ID"])
    achievements = raw["Achievements"]
    if not isinstance(achievements, (dict, list)):
        raise ValueError("invalid achievement list")
    entries = achievements.values() if isinstance(achievements, dict) else achievements
    definitions = []
    for entry in entries:
        # Deliberate allowlist: MemAddr and all executable fields are discarded.
        definitions.append({
            "id": "ra:" + positive_id(entry["ID"]),
            "title": entry["Title"], "description": entry["Description"],
            "points": entry["Points"], "tier": "", "secret": False,
        })
    return {"id": gid, "platform": platform, "title": raw["Title"],
            "aliases": [], "definitions": definitions}

def encode_package(games, source, evidence, revision):
    source, evidence, revision = identifier(source), string(evidence), identifier(revision)
    if not isinstance(games, list):
        raise ValueError("games must be a list")
    seen_games, seen_aliases, seen_defs = set(), set(), set()
    records = []
    size = 0
    def record(kind, *fields):
        nonlocal size
        line = kind + "\t" + "\t".join(string(x, False).encode("utf-8").hex() for x in fields) + "\n"
        size += len(line)
        if len(records) >= MAX_ROWS or size > MAX_BYTES - 32:
            raise ValueError("package limit exceeded")
        records.append(line)
    record("M", source, evidence, revision)
    for game in sorted(games, key=lambda g: g["id"]):
        gid, platform, title = identifier(game["id"]), identifier(game["platform"]), identifier(game["title"])
        if platform not in PLATFORMS or gid in seen_games or not gid.startswith(platform + ":"):
            raise ValueError("duplicate or invalid game identity")
        seen_games.add(gid)
        # Assets intentionally omitted until rights and local cache are implemented.
        record("G", gid, platform, title, "")
        for item in sorted(game.get("aliases", []), key=lambda a: (a["kind"], a["value"])):
            kind, value = alias(item["kind"], item["value"])
            key = (platform, kind, value)
            if key in seen_aliases:
                raise ValueError("duplicate or conflicting alias")
            seen_aliases.add(key)
            record("A", platform, kind, value, gid)
        for item in sorted(game.get("definitions", []), key=lambda d: d["id"]):
            aid = identifier(item["id"])
            key = (gid, aid)
            if key in seen_defs:
                raise ValueError("duplicate achievement")
            seen_defs.add(key)
            secret = item.get("secret", False)
            if type(secret) is not bool:
                raise ValueError("invalid secret flag")
            record("D", gid, aid, source, identifier(item["title"]),
                   string(item.get("description", ""), False), "",
                   string(item.get("tier", ""), False),
                   str(number(item.get("points", 0))), "1" if secret else "0")
    return ("ARARA-CATALOG-1\n" + "".join(records) + "END\n").encode("ascii")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="local JSON export or normalized game list")
    parser.add_argument("output", type=Path)
    parser.add_argument("--format", choices=("ra-ps2", "normalized"), required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--reuse-evidence", required=True,
                        help="reviewed terms/permission reference; not automatic legal verification")
    parser.add_argument("--confirm-reuse", action="store_true", required=True)
    parser.add_argument("--hash-map", type=Path, help="verified mapping of RA game ID to RA hashes")
    args = parser.parse_args()
    if args.input.resolve() == args.output.resolve():
        parser.error("input and output must differ")
    raw = read_json(args.input)
    if args.format == "ra-ps2":
        if args.source != "retroachievements":
            parser.error("RA source must be retroachievements")
        if not args.hash_map:
            parser.error("RA import requires a verified hash mapping")
        hashes = read_json(args.hash_map)
        games = []
        for entry in raw if isinstance(raw, list) else [raw]:
            game = normalize_ra(entry, "ps2")
            values = hashes.get(positive_id(entry["ID"]))
            if not isinstance(values, list) or not values:
                raise ValueError("missing verified hashes for " + game["id"])
            game["aliases"] = [{"kind": "ra-hash", "value": v} for v in values]
            games.append(game)
    else:
        if args.hash_map:
            parser.error("--hash-map applies only to RA")
        games = raw
    package = encode_package(games, args.source, args.reuse_evidence, args.revision)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temp = None
    try:
        with tempfile.NamedTemporaryFile(dir=args.output.parent, delete=False) as stream:
            temp = Path(stream.name)
            stream.write(package)
        os.replace(temp, args.output)
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)
    print(f"{len(games)} games; {len(package)} bytes; metadata only")

if __name__ == "__main__":
    main()
