#!/usr/bin/env python3
"""Maintainer-only PS2 catalog acquisition via the documented RA Web API."""
import argparse
import json
import os
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path
from build_catalog import (MAX_BYTES, alias, encode_package, identifier,
                           normalize_ra, number, positive_id, read_json)

API = "https://retroachievements.org/API/"
PAGE = 100
MAX_GAMES = 10000
SOURCE = "retroachievements"

def atomic_write(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
            temp = Path(stream.name)
            stream.write(data)
        os.replace(temp, path)
    finally:
        if temp is not None:
            temp.unlink(missing_ok=True)

def write_json(path, obj):
    data = json.dumps(obj, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")
    if len(data) > MAX_BYTES:
        raise ValueError("cache exceeds size limit")
    atomic_write(path, data)

class StopCollection(Exception):
    pass

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        # Never forward the key to another origin.
        return None

class Client:
    def __init__(self, key, budget, interval, contact):
        self.key = key
        self.remaining = budget
        self.interval = interval
        self.last = None
        self.agent = "AraraCatalogMaintainer/0.1 (" + contact + ")"
        self.opener = urllib.request.build_opener(NoRedirect())

    def get(self, endpoint, **params):
        if not self.key:
            raise StopCollection("maintainer API key missing; set RA_WEB_API_KEY locally")
        if self.remaining <= 0:
            raise StopCollection("request budget exhausted; resume with the same cache")
        if self.last is not None:
            time.sleep(max(0, self.interval - (time.monotonic() - self.last)))
        self.remaining -= 1
        self.last = time.monotonic()
        url = API + endpoint + "?" + urllib.parse.urlencode(dict(params, y=self.key))
        request = urllib.request.Request(url, headers={"User-Agent": self.agent, "Accept": "application/json"})
        try:
            with self.opener.open(request, timeout=30) as response:
                raw = response.read(MAX_BYTES + 1)
            if len(raw) > MAX_BYTES:
                raise StopCollection("oversized API response")
            return json.loads(raw)
        except urllib.error.HTTPError as err:
            # Never include URL, response body, or exception repr (may contain key).
            if err.code == 429:
                raise StopCollection("RA rate limit reached; stop and respect Retry-After before resuming") from None
            raise StopCollection("RA HTTP status " + str(err.code)) from None
        except (OSError, ValueError):
            raise StopCollection("RA network or JSON error; resume later") from None

def list_games(client):
    games, seen = [], set()
    offset = 0
    while True:
        page = client.get("API_GetGameList.php", i=21, h=1, f=1, c=PAGE, o=offset)
        if not isinstance(page, list) or len(page) > PAGE:
            raise ValueError("unexpected RA game page")
        for item in page:
            gid = positive_id(item["ID"])
            if item.get("ConsoleID") not in (21, "21") or gid in seen:
                raise ValueError("duplicate or wrong-console game in page")
            seen.add(gid)
            count = number(item["NumAchievements"])
            hashes = item["Hashes"]
            if not count or not isinstance(hashes, list) or not hashes:
                raise ValueError("missing achievement count or supported hashes")
            normalized = sorted({alias("ra-hash", h)[1] for h in hashes})
            games.append({"id": gid, "title": identifier(item["Title"]),
                          "hashes": normalized, "count": count,
                          "modified": identifier(item["DateModified"])})
            if len(games) > MAX_GAMES:
                raise ValueError("game index limit exceeded")
        if len(page) < PAGE:
            if not games:
                raise ValueError("empty game index")
            return sorted(games, key=lambda g: int(g["id"]))
        offset += len(page)

def detail(client, item):
    raw = client.get("API_GetGameExtended.php", i=item["id"], f=3)
    if not isinstance(raw, dict) or positive_id(raw["ID"]) != item["id"]:
        raise ValueError("wrong game detail")
    game = normalize_ra(raw, "ps2")
    if len(game["definitions"]) != item["count"]:
        raise ValueError("achievement count changed; refresh index explicitly")
    game["aliases"] = [{"kind": "ra-hash", "value": h} for h in item["hashes"]]
    # Validate the same strict package contract before caching.
    encode_package([game], SOURCE, "cache validation", "1")
    return game

def collect(client, cache, output, evidence, revision, refresh=False):
    cache = Path(cache)
    index_path = cache / "index.json"
    # No raw response bodies or executable data are saved.
    if refresh or not index_path.exists():
        index = list_games(client)
        write_json(index_path, index)
    else:
        index = read_json(index_path)
    if not isinstance(index, list) or not 0 < len(index) <= MAX_GAMES:
        raise ValueError("invalid cached index")
    games = []
    seen = set()
    for item in index:
        gid = positive_id(item["id"])
        if gid in seen:
            raise ValueError("duplicate cached game ID")
        seen.add(gid)
        path = cache / "games" / (gid + ".json")
        cached = read_json(path) if path.exists() else None
        if isinstance(cached, dict) and cached.get("index") == item:
            game = cached["game"]
            if game["id"] != "ps2:ra:" + gid or game["platform"] != "ps2" or len(game["definitions"]) != item["count"]:
                raise ValueError("invalid cached game detail")
            if game["aliases"] != [{"kind": "ra-hash", "value": h} for h in item["hashes"]]:
                raise ValueError("cached hash mismatch")
        else:
            game = detail(client, item)
            write_json(path, {"index": item, "game": game})
        games.append(game)
    data = encode_package(games, SOURCE, evidence, revision)
    atomic_write(output, data)
    return len(games), sum(len(g["definitions"]) for g in games)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--cache", type=Path, default=Path("out/ra-cache"))
    p.add_argument("--revision", required=True)
    p.add_argument("--reuse-evidence", required=True)
    p.add_argument("--confirm-reuse", required=True, action="store_true")
    p.add_argument("--contact", required=True, help="public maintainer contact or project URL, never a secret")
    p.add_argument("--budget", type=int, default=30)
    p.add_argument("--interval", type=float, default=3)
    p.add_argument("--refresh-index", action="store_true")
    a = p.parse_args()
    if not 0 <= a.budget <= 200 or not 3 <= a.interval <= 3600:
        p.error("budget must be 0..200 and interval 3..3600 seconds")
    if not a.contact or len(a.contact) > 256 or any(ord(c)<32 or ord(c)>126 for c in a.contact):
        p.error("invalid contact")
    if a.output.resolve() == a.cache.resolve() or a.cache.resolve() in a.output.resolve().parents:
        p.error("output must be outside the cache")
    try:
        count, achievements = collect(Client(os.environ.get("RA_WEB_API_KEY"), a.budget, a.interval, a.contact),
                                      a.cache, a.output, a.reuse_evidence, a.revision, a.refresh_index)
    except StopCollection as err:
        print(str(err), file=sys.stderr)
        return 2
    except (ValueError, KeyError, TypeError, OSError):
        print("catalog validation or local I/O failed; no new final package published", file=sys.stderr)
        return 1
    print(f"{count} games; {achievements} achievements; metadata only")
    return 0

if __name__ == "__main__":
    sys.exit(main())
