#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace arara::achievements {
// Host supplies decoded, normalized RGBA8 pixels (row-major, straight alpha).
// No encoded images, external URLs, filesystem paths or decoders in the store.
struct Image {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
struct ProfileInfo {
    std::string id, name, avatar;
};
// Device-local identity mapping. Never imported from portable profile backups.
// Native identifiers are exact, canonical hexadecimal strings from trusted
// engine account APIs, not generated from the display name.
struct NativeIdentity {
    std::string platform,account;
};
struct IdentitySnapshot {
    static constexpr unsigned format_version=1;
    ProfileInfo profile;
    std::int64_t revision=0;
    std::optional<Image> avatar_pixels;
    std::vector<NativeIdentity> native;
};
struct Game {
    std::string id, platform, title, artwork;
};
// Exact platform-specific identity; no fuzzy matching by display name.
struct GameAlias {
    std::string platform, kind, value, game_id;
};
struct Definition {
    std::string game_id, id, source, title, description, icon, tier;
    int points = 0;
    bool secret = false;
    // Metadata alone never authorizes execution.
    bool native_event = false;
};
struct Unlock {
    std::string game_id, achievement_id, title, tier, icon;
    std::int64_t unlocked_at;
    int points;
};
// Imported metadata cannot enable native callbacks or executable rules.
struct MetadataCatalog {
    std::vector<Game> games;
    std::vector<GameAlias> aliases;
    std::vector<Definition> definitions;
};
struct PlayedSession {
    std::string id, profile_id, game_id;
    std::int64_t started_at, active_seconds;
};
// Legacy aggregates are NOT reconstructed individual sessions.
struct LegacyPlay {
    std::string origin,game_id;
    std::int64_t seconds=0,launches=0,last_played=0;
};
struct ProfileAsset {std::string key;Image image;};
struct ProfileCounter {std::string game_id,achievement_id;std::int64_t current,target;};
// Portable snapshot contains only local progress and data-only metadata.
struct ProfileSnapshot {
    std::string profile_id, name;
    MetadataCatalog catalog;
    std::vector<Unlock> unlocks;
    std::vector<PlayedSession> sessions;
    std::vector<LegacyPlay> legacy;
    std::string avatar;
    std::vector<ProfileAsset> assets;
    std::vector<ProfileCounter> counters;
};
struct ImportSummary {
    bool created_profile = false;
    std::size_t new_unlocks = 0, new_sessions = 0;
};
struct CounterProgress {
    std::string achievement_id;
    std::int64_t current, target;
};
enum class UnlockResult { unlocked, already_unlocked, unsupported };
struct GameProgress {
    std::string game_id, title, platform, artwork;
    bool installed;
    int total, earned;
    std::int64_t played_seconds = 0;
};
// UI-facing records: no executable rule data; secrets are redacted in the query.
struct AchievementRow {
    std::string id, title, description, icon, tier, source;
    int points=0;
    bool earned=false, hidden=false, enabled=false;
    std::int64_t unlocked_at=0,current=0,target=0;
};
struct GameSummary {
    GameProgress game;
    int eligible=0, eligible_earned=0, metadata_only=0;
    std::int64_t last_activity=0;
};
struct HubSnapshot {
    ProfileInfo profile;
    std::vector<GameSummary> games;
    std::int64_t earned=0, gamerscore=0, played_seconds=0;
    std::int64_t bronze=0,silver=0,gold=0,platinum=0;
};
struct RecapGame {
    std::string id,title,platform,artwork;
    std::int64_t seconds=0,sessions=0,earned=0;
};
struct RecapPlatform {
    std::string platform;
    std::int64_t seconds=0;
};
struct Recap {
    ProfileInfo profile;
    std::int64_t seconds=0,sessions=0,games_played=0,earned=0,gamerscore=0,platinum=0;
    std::int64_t first_played=0,longest_session=0;
    std::vector<RecapGame> top_games;
    std::vector<RecapPlatform> platforms;
    std::optional<Unlock> first_unlock,last_unlock;
};
class Store {
public:
    // Host supplies an app-local persistent path, outside game/save folders.
    explicit Store(const std::string& database_path);
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    ProfileSnapshot export_profile(const std::string& profile_id) const;
    // Explicit user-confirmed restore. Only merges the same stable profile ID.
    // Existing records win; conflicting session identities reject the entire import.
    // Restore requires no live guest session, checked in the write transaction.
    // An already earned trophy supersedes every saved transient counter.
    ImportSummary import_profile(const ProfileSnapshot& snapshot);
    void create_profile(const std::string& id, const std::string& name);
    // Atomic creation and activation. Rejects any live guest session.
    void create_and_select_profile(const std::string& id,const std::string& name);
    std::vector<ProfileInfo> profiles() const;
    std::optional<std::string> active_profile() const;
    void select_profile(const std::string& id);
    std::optional<IdentitySnapshot> active_identity() const;
    // Explicitly confirmed existing account adoption or verified provisioning.
    // Idempotent exact replay; never silently reassign an account.
    // UI confirmation must pass the reviewed snapshot revision. This checks
    // the active profile and revision under the same transaction as the edit.
    // Omission is for trusted non-interactive provisioning only.
    void bind_native_identity(const std::string& profile,const NativeIdentity& native,
        std::optional<std::int64_t> expected_revision=std::nullopt);
    // Explicit undo while idle; exact expected binding required. Detaches
    // presentation without releasing the device-local account's ownership.
    // The same profile can reattach it; no save files are deleted or migrated.
    bool unbind_native_identity(const std::string& profile,const NativeIdentity& expected,
        std::optional<std::int64_t> expected_revision=std::nullopt);
    // One frozen pre-cutover snapshot per origin. A source cannot be
    // assigned to multiple profiles. Host must resolve title identity first.
    void import_legacy(const std::string& profile,const std::vector<LegacyPlay>& rows);
    // Local editor passes the revision captured when opening the keyboard.
    // Omit only for trusted non-interactive operations.
    void rename_profile(const std::string& id,const std::string& name,
        std::optional<std::int64_t> expected_revision=std::nullopt);
    // Stable opaque local asset keys; image bytes are immutable and durable.
    std::string put_image(const Image& image);
    std::optional<Image> image(const std::string& key) const;
    // Empty key clears the current reference, not historic unlock snapshots.
    void set_avatar(const std::string& profile_id,const std::string& key);
    // Local UI approval: validate the reviewed active identity and store
    // decoded pixels plus their reference in a single write transaction.
    // A stale review or live session leaves both the profile and assets unchanged.
    std::string set_reviewed_avatar(const std::string& profile_id,
        std::int64_t expected_revision,const Image& image);
    void set_game_artwork(const std::string& game_id,const std::string& key);
    void set_achievement_icon(const std::string& game_id,const std::string& achievement_id,const std::string& key);
    void upsert_game(const Game& game);
    void set_installed(const std::string& game_id, bool installed);
    void upsert_definition(const Definition& definition);
    void add_alias(const GameAlias& alias);
    std::optional<std::string> resolve_game(const std::string& platform,
        const std::string& kind, const std::string& value) const;
    // Atomic, display-only import. No network access. Caller validates source rights.
    void import_metadata(const MetadataCatalog& catalog);
    // Completed sessions are immutable, idempotent and profile-scoped.
    void record_session(const PlayedSession& session);
    // One live session per database, owned by the sole launcher coordinator.
    // Recover only at process startup, before any guest can run.
    // If a native account is supplied, it must match the durable device-local
    // binding and the game's platform in the admission transaction.
    void begin_live_session(const PlayedSession& session,
        const std::optional<NativeIdentity>& native=std::nullopt);
    void checkpoint_live_session(const PlayedSession& session);
    void finish_live_session(const PlayedSession& session);
    bool recover_live_session();
    // Validate native session context before accepting callbacks.
    bool can_start_native_session(const std::string& profile,const std::string& game,const std::string& source) const;
    // Monotonic, fixed-target counters from trusted adapters; never unlock automatically.
    bool record_native_progress(const std::string& profile,const std::string& game,const std::string& source,
        const std::string& achievement,std::int64_t current,std::int64_t target);
    std::vector<CounterProgress> progress(const std::string& profile,const std::string& game) const;
    // Only trusted engine adapters may call this; never expose it to portal clients.
    UnlockResult record_native_unlock(const std::string& profile_id,
        const std::string& game_id, const std::string& source,
        const std::string& achievement_id, std::int64_t unix_seconds, Unlock* committed = nullptr);
    // Lifetime statistics, including uninstalled titles. Completed sessions only.
    Recap recap(const std::string& profile) const;
    HubSnapshot hub(const std::string& profile_id) const;
    std::vector<AchievementRow> achievement_rows(const std::string& profile_id,
        const std::string& game_id,bool reveal_secrets=false) const;
    std::vector<Unlock> history(const std::string& profile_id) const;
    std::vector<GameProgress> games(const std::string& profile_id) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
