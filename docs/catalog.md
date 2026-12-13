# Offline catalog preparation
Developer tool: Python 3.8+ standard library. The player never runs it. Input is an authorized local JSON snapshot. The local converter requires no credentials. The separate maintainer collector below uses the documented authenticated Web API; neither tool redistributes rules. Confirm source terms and rights separately before using actual data; the evidence string is not an authorization check.

For a reviewed RA PS2 export with API_GetGameExtended-style fields (ID, ConsoleID=21, Title, Achievements containing ID/Title/Description/Points) and verified hash map JSON keyed by RA game ID with a list of exact RA hashes:
```
python tools/build_catalog.py reviewed_games.json ps2.araracatalog --format ra-ps2 --source retroachievements --revision 2026-12-13 --reuse-evidence "reviewed permission reference" --confirm-reuse --hash-map reviewed_hashes.json
```
Do not substitute generic whole-ROM MD5 for the platform-specific RA hash. Input shape is a proposed converter contract, not yet validated against a real response. RA secret/type semantics are not inferred. Images and executable rules are intentionally excluded.

For other sources use --format normalized with a list of games, each having id (platform-prefixed), platform, title, aliases [{kind,value}], definitions [{id,title,description,points,tier,secret}]. Source-scoped IDs must be assigned upstream. Use exact revision or native title/set IDs; do not guess equivalence.

Wire format: ARARA-CATALOG-1 newline, one M record (source, reuse evidence, revision), G/A/D records, END newline. Fields are tab-separated lowercase hex-encoded UTF-8. Limits: 64 MiB, 500k records, 16 KiB per field. Deterministic sort, atomic output replacement. Reader rejects trailing data, unsupported record kinds, malformed UTF-8, duplicate IDs and conflicting aliases; no native-event flags exist. Package contains no profile data.

Host pipeline: approve and verify package integrity/version externally, read_catalog(stream), Store::import_metadata(pkg.metadata). Asset handling, signature/pinned digest, revision rollback protection, live acquisition execution and real coverage remain open. Tests use synthetic records only. This format does not claim any official RA achievement unlocks.


## Maintainer acquisition (PS2)
Official documentation: https://api-docs.retroachievements.org/v1/get-game-list and https://api-docs.retroachievements.org/v1/get-game-extended . Review https://retroachievements.org/terms and https://api-docs.retroachievements.org/ before collection. Metadata reuse is distinct from proprietary trigger logic and individual artwork rights.

Set RA_WEB_API_KEY in the maintainer's local environment (never commit it, never embed it in the UWP app, never request it from the player). Example after review:
```
python tools/collect_ra.py out/ps2.araracatalog --revision 2026-12-13 --reuse-evidence "RA terms reviewed 2026-12-13; metadata only" --confirm-reuse --contact "https://github.com/uaibrain-lab/achievementstest" --budget 30
```
Repeat the same command to resume after budget exhaustion. Uses paged PS2 index (21, core sets with achievements and supported hashes), then core extended details (f=3). Only allowlisted fields are cached. No raw response, MemAddr, badge downloads, player data or API key is written to cache. Default three seconds between requests; no parallel fetching, no automatic retry after HTTP 429. Respect service limits and coordinate large catalog imports with RA. The index is reused by default; explicit --refresh-index rebuilds it, invalidating detail entries when their indexed revision/count/hashes change. Cache is local and must be trusted; do not download an arbitrary third-party cache. --budget 0 permits offline packaging when the complete cache already exists. Previous output is preserved if collection fails or is incomplete. Tests use synthetic fixtures; live API run has not been performed. Image acquisition remains separate and requires confirmed rights.
