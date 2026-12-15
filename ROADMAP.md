# Arara Achievements — roadmap
Status: implementation started 2026-12-13. Code presence is not hardware validation.

## P0 — Core and catalog
- [x] Independent repository and portable C++17 core.
- [x] Initial SQLite schema, separate profiles/games/definitions/unlocks.
- [x] Native event deduplication and historical metadata snapshots.
- [x] Game removal represented separately from progress.
- [x] Host test source for persistence, reinstall, source checks, profile isolation.
- [ ] Execute tests and review DB concurrency/migrations.
- [ ] Audit launcher and each emulator; choose actual integration ABI and UWP SQLite build.
- [x] Exact platform-scoped alias storage/resolution with collision rejection (hash, release, native title/set).
- [ ] Engine-specific identity normalization, DLC/version mappings and real catalog verification.
- [x] Atomic typed metadata import; rejects executable/native flags and conflicting identities.
- [x] Developer-side deterministic package builder and bounded C++ metadata-only parser; declared source/reuse evidence/revision; fixture tests authored.
- [x] Maintainer-only RA acquisition client using documented PS2 index/hash and extended-detail endpoints; paginated index, request budget, resumable sanitized cache, atomic final package, synthetic tests authored.
- [ ] Execute real acquisition with maintainer API key, verify real response coverage, signed or pinned package integrity, revision/rollback policy and host import wiring.
- [x] Durable local RGBA image store, exact deduplication, bounded storage, avatar/game/trophy attachment and history backfill; schema v3 and test source.
- [x] Profile backup v3 transfers referenced normalized artwork, historical icons, avatars and counters, with transactional local asset remapping and CRC32 corruption check.
- [ ] Authorized artwork acquisition, host image decoding/resizing and renderer hookup.
- [ ] Precollect authorized metadata; no user login, no runtime API dependency.
- [x] Initial bounded local PS2 scalar predicate evaluator, consecutive-frame conditions and false-to-true arming; separate rule IDs and read-only memory sampling.
- [ ] Actual authorized/independently authored rule sets, verified revision mappings, richer rule semantics, save-state/reset behavior and Switch evaluator.
- [x] Played-game history without unlocks and idempotent completed-session time storage.
- [x] Profile enumeration, rename and local avatar selection APIs; atomic create-and-select and live-session guard on selection/rename; regression fixture authored.
- [x] Native fixed-target monotonic counter storage (schema v4); reaching target never awards without engine event.
- [x] Session coordinator with monotonic active time, pause/resume/finish, retryable close and stale-token rejection; test source.
- [x] Schema v6 durable live-session checkpoint, atomic finalization/startup recovery, time-only sessions and synthetic recovery tests.
- [ ] Actual host periodic checkpoint/pause/suspend integration, native counter target reconciliation and crash validation.
- [x] Versioned .araraprofile stream codec and transactional local progress restore; idempotent merge, existing records win, conflicting sessions reject, no imported engine capability.
- [ ] Portal/UI preview, atomic external-file write, save/session-Pulse packaging, stronger integrity options and actual cross-console test.

## P1 — Engine integration
- [x] Xenia SPA/GPD metadata and confirmed native earn-request hook in isolated engine branch; optional callback ABI and host-side bounded adapter with title/XUID binding, fixture test source.
- [ ] Merge/rebase Xenia bridge into active integration branch, connect actual launcher lifecycle/guest XUID mapping, decoder, overflow/recovery, and validate actual game.
- [x] GoW III audit: actual runtime uses PS4 Remastered CUSA01623, not PS3. Optional native trophy syscall/state bridge in isolated engine branch; PS4 host adapter and XML normalizer with explicit platinum dependency mapping; fixture source.
- [ ] Obtain verified actual trophy metadata/NPWR and dependency map from user-owned game, integrate launcher lifecycle and validate actual unlocks/state. Guest game/trophy-info HLE, context/handle lifecycle and crash recovery remain open.
- [ ] Future actual PS3 engine integration (not the current GoW III runtime).
- [x] XBSX2 isolated engine bridge samples bounded EE RAM addresses only on exact ELF hash/CRC and CPU-thread frames; host PS2 adapter and fixtures authored.
- [ ] Merge/rebase bridge, configure trusted rules and actual launcher lifecycle, validate correct hashes/CRC, reset/save-state behavior and genuine game unlocks.
- [x] Native session context binding and generation-based rejection in independent service.
- [ ] Wire actual trusted adapters and worker dispatch in launcher; drain accepted callbacks before pause/stop.
- [x] Durable commit-before-notify, bounded profile-scoped queue, duplicate suppression and explicit overflow count.
- [ ] Pulse/save-state host integration and real-game validation.

## P1 — UX and portal
- [x] Profile-scoped hub snapshot and per-game achievement query, installed/uninstalled history, native eligibility separated from catalog-only, trophy tiers and Xbox Gamerscore, secret redaction.
- [x] Persistent local active profile selection and legacy aggregate storage (schema v5); backup v2 includes legacy records, reads v1.
- [ ] Launcher entry point, profile selection/editor wiring and asynchronous snapshot dispatch.
- [x] Pure controller navigation model with stable focus, filtering, scrolling and per-game drill-down; synthetic tests authored.
- [ ] Actual launcher renderer and navigation wiring, asset rendering, DLC filters, translations and accessibility validation.
- [x] UI-thread toast presentation state, bounded queue, timed transition, platinum duration/cue, reduced motion and sound settings; fixture test source.
- [x] Original synthesized normal/platinum stereo PCM cues, bounded output and fixture tests.
- [ ] Actual in-game overlay, audio playback wiring, persistent settings and TV validation.
- [x] Lifetime profile recap: top five games, platform share, play time, sessions, longest session, trophy milestones and controller story-page model.
- [x] Frozen legacy aggregate import, per-origin ownership and exact replay deduplication; recap includes totals without inventing individual sessions.
- [ ] Recap renderer integration, library entry, optional share/export, verified identity mapping and actual pre-cutover history migration.
- [ ] Pulse contextual screen; library progress and history.
- [x] Bounded profile transfer staging, exact offset/owner checks, immutable review serial and local-only approval API; fixture source.
- [ ] Portal and console coordinator binding, optional saves/sessions independent of trophies, actual transfer validation.
- [ ] Accessibility, reduced motion, translations, no network/account requirement.

## P1 — Universal profile and shared navigation (user directive 2026-12-13)
- [x] Schema v7 consistent active identity snapshot with revision, validated avatar pixels and device-local unique Switch UID/Xenia XUID binding; lifecycle regression fixture authored.
- [ ] Consume single active local profile snapshot in Arara header, achievements, statistics, recap and all supported engine identities. Preserve saves/Pulse, native UID/XUID and achievements during edits and migration. No separate account, no mandatory login or substitution with Nextendo identity.
- [ ] Integrate header profile popover routes: Edit profile, Achievements, Statistics, lifetime Recap, Switch profile. Controller focus and UI navigation belong to central task; core owns Store, snapshots, profile operations and durable data. Export/import inside profile management.
- [x] Isolated launcher branch has controller avatar grid with eight original presets (9a465a1), paired portal image crop/staging and local-confirmation API (af62dc6); not yet wired or validated on Xbox.
- [ ] Complete real profile UI/portal coordinator, stable target validation, backup round-trip, asset cache and offline defaults; check Mario account/avatar and other native identity consumers with central task. Do not duplicate host routing or engine work.
- [ ] Follow shared roadmap: uaibrain-lab/jadyxtest staging/universal-hub-static-20261202 docs/arara-navigation-roadmap.md (d6318709). Central owns library + portal shortcut, settings per engine, header. The internal application updater is cancelled; preserve disabled legacy recovery and game import. Preserve G0 and existing UX/engine constraints.

## P2 — Coverage
- [x] Eden account-save observation bridge in isolated host branch; initial bounded save-field transition adapter, baseline on mount, profile binding and fixture test source.
- [ ] Actual game-specific verified save schema/rules, exact running build and user mapping, observer lifecycle, import/Pulse/mod guards, and real-game validation. No universal Switch trophy coverage.
- [ ] Optional future PS4 native integration (not part of current launcher release gate).

## Handoff — session admission (2026-12-14)
- Session admission now checks the selected profile in the same SQLite transaction that creates the durable live row; stale host snapshots are rejected for native and time-only sessions. Standalone callers without a selected profile retain explicit-profile compatibility.
- Failed admission leaves the previous notification owner and pending awards intact. Regression covers rejection before/after profile selection, unchanged time/history, reusable session ID and generation.
- Central: handle admission refusal without starting achievement callbacks for the wrong profile; preserve G0, do not treat this as proof of native account or Pulse isolation. Core CI and UWP runtime validation remain to be confirmed.

## Handoff — native identity ownership (2026-12-14)
- Schema v8 migrates all existing v7 bindings into device-local account ownership reservations. Detach removes only the active binding; same-profile reattachment is supported. Other profiles cannot claim the reserved UID/XUID, even after detach. No native save modification, account generation or transfer between people. Older already-detached v7 accounts cannot be reconstructed; any transfer/release requires a future separately verified migration.
- For local approval, central must pass the reviewed profile ID and identity revision to bind_native_identity/unbind_native_identity. Transaction rejects stale revision, wrong active profile or live session. Omitted revision is for trusted non-interactive callers only. Portable backup remains v3 and carries no native ownership.
- Previous admission candidate f21800f passed portable CI run 49208954062 (Configure, Build, Test). New ownership regression requires its own candidate validation; UWP/native provisioning remains central-owned and unverified.

## Handoff — portable restore consistency (2026-12-14)
- Schema v9 removes obsolete counters for earned trophies and clears matching counters atomically whenever a native or imported permanent unlock is inserted. Older portable v3 backups remain readable; their counters never resurrect progress on an already earned trophy. No trophy, play-time history, profile, save or Pulse is removed.
- Store now refuses every profile restore while a durable live session exists, under the same write transaction as admission. A portal approval racing gameplay fails and requires new local review; does not activate an imported profile. Central must continue to gate untracked guest/boot work and surface existing restore failure state.
- Schema v8 candidate 85fa10f passed portable Configure/Build/Test, run 49209233508. New tests cover older/newer backup merge and portal admission race; schema v9 and UWP validation remain separate.

## Handoff — atomic avatar approval (2026-12-14)
- Store::set_reviewed_avatar(id, revision, Image) checks active profile, revision and idle state within the same transaction as inserting/deduplicating validated RGBA pixels and updating the profile. Failed reviews cannot leave orphan uploads. Existing avatar setter remains for trusted asset references.
- Portal must capture active_identity at staging, retain the revision with its existing local-only review serial, and call this method on approval. This rejects stale revisions or a different active profile at commit; host still owns UI/session admission and invalidation of previews on profile switch. No engine avatar application implied.
- Regression covers rename, wrong active profile, live session, malformed image, exact replay, backup round-trip; v7 migration fixture now drops the v9 trigger when simulating the older schema.

## Handoff — reviewed profile editing (2026-12-14)
- Core a41f870 passed portable Configure/Build/Test (49210962267). The existing host branch already implements new profile creation with the shared keyboard and Store::create_and_select_profile; do not duplicate it.
- rename_profile accepts the optional reviewed revision and validates the active identity and idle state transactionally. The local editor must capture ID/revision at keyboard open, not after text entry. Preset avatars must use set_reviewed_avatar with the revision at picker open; no separate put_image/set_avatar.
- Central must reconcile the isolated UI change without losing its own portal gates, invalidate stale reviews on external profile changes, preserve five menu routes in order and test UWP controller/keyboard behavior. Engine identity and save/Pulse isolation remain separate gates.

## Handoff — native adapter lifecycle (2026-12-14)
- Existing Xenia, PS4 trophy and Eden save adapters now expose pause/resume/checkpoint, like PS2. Close admission and drain accepted events before pausing the durable session, exclude suspend duration, resume admission without deleting permanent history. Eden rebaselines on resume; no reward for a restored preexisting state, later genuine transitions still count. No hardcore/softcore.
- Central/engine tasks must wire these calls on the serial worker only after guest callback quiescence and before guest resume; periodic checkpoint while running; finish after callback stop. Never conflate a pause menu with a host suspension without verifying lifecycle. This is not evidence of engine integration or real-game coverage.
- Fixtures exercise suspended time, pre-pause awards, duplicate suppression, PS4 platinum and Eden restored baseline. Prior reviewed editor core 9f456aa passed portable CI run 49211822300; this adapter candidate requires new validation.

## Handoff — atomic native session ownership (2026-12-14)
- Xenia and Eden native adapter begin() now carry the actual callback/observer account into SessionService and Store. The same transaction that opens the durable live row checks exact profile/platform/account binding and game platform. Missing, detached or foreign identity refuses native admission; no unlock callbacks accepted, no live row or play-time record created. Do not automatically bind unknown accounts. Generic trusted explicit-profile/time-only clients remain source-compatible.
- Xenia uses 16-digit numeric XUID hex. Eden uses the 16 UUID bytes in order, matching Common::UUID::RawString() in staging 3ce1863; the observer ABI in 2b28eb9 passes SaveDataAttribute::user_id[0/1] as little-endian words on the Xbox target. Host must use verified native accounts and never derive identity from display name. No actual account provisioning or save/Pulse migration implied.
- Central should keep guest boot and time-only fallback separate from refusal of an unverified native trophy session; no automatic changes to native account or save ownership. Wire actual adapters only after native account adoption and verified title/rules. No penalty for Pulse, pause or save states.
- Prior lifecycle candidate 7e08324 passed portable CI run 49214032135. New XUID/UID fixtures cover missing, mismatched, foreign and correct identity. UWP and real-game validation remain separate.

## Handoff — PS4 permanent platinum recovery (2026-12-14)
- Native-account admission candidate e118c16 passed portable CI 49215724326.
- PS4 adapter reconciles a missing platinum on next successful session admission from the verified required trophy set and durable per-profile unlock history. Recovered timestamp is the latest required award timestamp, not boot time; no optional trophy is inferred. Repeated boots do not duplicate awards. Native earned flags include the recovered platinum before binding.
- A premature/missing engine platinum hint cannot block later ordinary awards. The host derives automatic platinum only when every verified prerequisite has a durable unlock. This repairs the previous interrupted two-insert path without rewriting saves or depending on Pulse. Actual GoW III NPWR/dependency metadata and integrated ABI validation remain required.
- New fixture covers partial prior commit, repeat boot, optional trophy exclusion and hint inconsistency. Host must retain adapter until release and handle initialization/finish failure; native runtime is unchanged.

## Release gates
- [ ] Automated tests: database failures, corruption recovery, imports, identity, updates, offline, profile isolation.
- [ ] Actual Xbox Series S UWP build, runtime testing, frame-time budget, controller-only navigation.
- [ ] Verify game deletion, reinstall, launcher update and external backup restore.
- [ ] Audit sources/permissions, actual supported title coverage; distinguish catalog-only from unlockable.
- [ ] Integrate into Arara only after agreed contract and validation. No modifications to other forks in this repository.

## Handoff — host-observed session clock (2026-12-15)
- Optional observed_clock admission accepts monotonic cumulative active milliseconds from the trusted host; worker wall time, startup and teardown do not accrue automatically. The clock is independent of native award admission, so no loss of trophies due to focus or clock pauses. Existing adapters default to the original clock. XeniaAdapter forwards observed elapsed time; stale/decreasing totals are rejected. Added deterministic SessionService fixture; execution pending. Host must supply only confirmed guest tick intervals and never infer native pause from focus alone.

## Handoff — Eden mount isolation (2026-12-15)
- Engine branch `feature/arara-achievements-eden-bridge` at 1aaea6390fae4f61126b2b4a653e65c4154ac896 now uses unique per-mount epochs and revokes old leases after Clear/rebind; failed VFS reads including exceptions break the baseline. Existing adapter never awards transitions across mount epochs. Standalone C++20 ticket test passed locally with exact remote blob hashes. Core regression fixture extended, execution pending.
- Next: verify actual loaded executable build ID and native account before binding the observer, with independently verified title-specific rules. No actual Switch unlock coverage claimed. Preserve G0, do not change saves/Pulse or enable unverified rules.
