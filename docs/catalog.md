# Offline catalog preparation
Developer tool: Python 3.8+ standard library. The player never runs it. Input is an authorized local JSON snapshot. No authenticated request, scraping, credentials or redistribution of rules is implemented. Confirm source terms and rights separately before using actual data; the evidence string is not an authorization check.

For a reviewed RA PS2 export with API_GetGameExtended-style fields (ID, ConsoleID=21, Title, Achievements containing ID/Title/Description/Points) and verified hash map JSON keyed by RA game ID with a list of exact RA hashes:
```
python tools/build_catalog.py reviewed_games.json ps2.araracatalog --format ra-ps2 --source retroachievements --revision 2026-12-13 --reuse-evidence "reviewed permission reference" --confirm-reuse --hash-map reviewed_hashes.json
```
Do not substitute generic whole-ROM MD5 for the platform-specific RA hash. Input shape is a proposed converter contract, not yet validated against a real response. RA secret/type semantics are not inferred. Images and executable rules are intentionally excluded.

For other sources use --format normalized with a list of games, each having id (platform-prefixed), platform, title, aliases [{kind,value}], definitions [{id,title,description,points,tier,secret}]. Source-scoped IDs must be assigned upstream. Use exact revision or native title/set IDs; do not guess equivalence.

Wire format: ARARA-CATALOG-1 newline, one M record (source, reuse evidence, revision), G/A/D records, END newline. Fields are tab-separated lowercase hex-encoded UTF-8. Limits: 64 MiB, 500k records, 16 KiB per field. Deterministic sort, atomic output replacement. Reader rejects trailing data, unsupported record kinds, malformed UTF-8, duplicate IDs and conflicting aliases; no native-event flags exist. Package contains no profile data.

Host pipeline: approve and verify package integrity/version externally, read_catalog(stream), Store::import_metadata(pkg.metadata). Asset handling, signature/pinned digest, revision rollback protection, automated live acquisition and real coverage remain open. Tests use synthetic records only. This format does not claim any official RA achievement unlocks.
