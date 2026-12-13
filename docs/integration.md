# Integration contract (draft v1)
The host owns one Store at a durable app-local path outside game, cache and save directories. Do not use a ROM path, filename or display title as identity. Catalog IDs must be canonical and source-scoped; the future identity resolver maps verified platform identifiers and hashes to those IDs. Do not merge different regional sets without explicit evidence.
 
Native definitions are provisioned by trusted adapters. Native event ingestion is internal, not an HTTP endpoint. A host session must bind the immutable profile ID, game ID and adapter source, reject stale callbacks after exit, and dispatch disk I/O outside the render thread. A newly committed unlock (UnlockResult::unlocked) is the only trigger for a notification. Duplicate or unsupported events never notify. Current store has no session token; the session binding is a required integration gate.
 
Removal only calls set_installed(false); the host separately removes game files. Never delete definitions or profile history as a side effect of uninstall. Asset references must be durable local cache keys; actual asset copy and validation remain open. Store currently lists installed games and uninstalled games with unlocks; zero-unlock played history is a later gate.
 
The RetroAchievements catalog pipeline is developer-side, not a player login. Metadata imports are display-only by default. Executable rules and images require separate documented reuse rights before collection/distribution; no official RA unlock or ranking submission. Use independent rule sets where needed. Native event support in the store does not mean any emulator adapter is connected yet.
 
CMake requires SQLite >= 3.24 (UPSERT); use a UWP-compatible SQLite build for the Xbox host. Host tests can be run with cmake -S . -B build, cmake --build build --config Release, ctest --test-dir build -C Release --output-on-failure. No Xbox packaging in this milestone.

## Schema v2
Migration from v1 executes in one immediate transaction. Aliases are exact and platform-scoped; hashes are normalized ASCII hex, and release keys are supplied by adapters with verified region and revision. A conflicting alias rejects the entire typed metadata import. Metadata batches cannot grant native event capability. Existing trusted native capability survives a metadata refresh. No package parser or developer-side data collector is implemented yet.

Completed played sessions are recorded independently of unlocks, with stable profile-scoped IDs, start time and active duration. The host must measure monotonic active time excluding pauses and avoid reusing IDs; repeated identical session commits are idempotent. Live crash recovery remains open. A played title survives uninstall even with zero unlocked achievements.

## Offline metadata package v1
See docs/catalog.md for the developer-side workflow. The bounded parser returns typed metadata; it never enables native events. Package provenance is an assertion, not cryptographic verification. The launcher must accept only approved packages and enforce revision/integrity before calling Store::import_metadata. No player credentials or network are needed to parse/import a package.

## Portable profiles v1
See docs/profile.md. Restore is explicit and local-only, never an engine unlock event, and never enqueues achievement toasts. Existing records and trusted native definitions win; profile alias records are advisory and are not installed by restore. Do not expose import as an unauthenticated portal endpoint.

## Persistent images (schema v3)
See docs/images.md. Images are app-local database blobs independent of game installation. Host decodes approved images to bounded RGBA8 before insertion, uses opaque asset keys only, and loads through Store::image. Catalog refreshes with empty artwork/icon preserve existing references. Current profile backup v1 is still text-only; image transfer remains pending.

## Native session service (schema v4)
See docs/sessions.md. Use one long-lived SessionService, not a new instance per game. Native callbacks must be serialized on an I/O worker, carry the captured token and stable definition ID, and be drained before pause/finish. The notification consumer only receives newly committed unlock snapshots. No emulator/launcher is wired yet.

## Xenia native adapter
See docs/xenia.md. Optional engine ABI is implemented in a separate Xenia branch, not yet in launcher production. Adapter owns a bounded callback ingress and drains on the worker; the host must supply exact guest XUID/title binding and keep context alive until successful engine release.

## GoW III trophy bridge
The actual port targets PS4 Remastered, so use ps4-native and verified NPWR trophy-set identity. See docs/playstation.md. No host wiring yet.

## PS2 offline rule adapter
See docs/ps2.md. Uses independently authored or explicitly licensed trusted rules, not RA trigger data. Host binds exact ELF hash and CRC, then uses optional engine sample ABI. Imported RA metadata remains display-only.

## Eden save observation
See docs/eden.md. Switch has no universal native trophy service. Optional account-save observation and bounded game-specific rule adapter are implemented separately; no verified real title rules or launcher binding yet.

## Achievement hub view model
Store::hub supplies a consistent profile snapshot with installed/history titles and statistics; achievement_rows redacts secret details by default. HubPage is a controller-only state machine with stable IDs and async effects. Do all DB reads on worker, replace snapshots on UI thread; discard delayed responses from old profile/game. Catalog-only definitions are not counted as eligible until enabled or already earned. Completed requires zero metadata-only definitions and all eligible earned. No actual launcher route is connected yet.

## Lifetime recap and toast presentation
Store::recap is all-time, not annual; completed positive-duration sessions only, including uninstalled games. No estimates or external rankings. RecapPage omits unavailable slides. ToastPresenter is UI-thread-only; select profile before appending, discard async batches from stale profiles including overflow summaries, call frame with steady clock, play cue once on transition, never capture controller input. Settings persistence, renderer/audio hookup, legacy play history migration and tests remain pending.

## Legacy history and active profile (schema v5)
LegacyPlay is an aggregate from a frozen pre-cutover source, not a synthetic session. The host assigns a stable unique origin to the frozen snapshot once, resolves exact title identities, confirms destination profile, and stops legacy accumulation into that snapshot before enabling new session tracking. Never generate a new origin on retry. Same origin is immutable and belongs to one profile; duplicate backup restores do not add hours. Multiple independent origins may coexist; host must not import overlapping snapshots under different IDs. Recap totals and launches include legacy history, longest session and earliest known individual session do not. Backup v2 includes aggregates and reads v1; avatar/image transfer still pending. Actual cutover and validation remain open.
