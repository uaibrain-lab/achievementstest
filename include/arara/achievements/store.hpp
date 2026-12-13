#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace arara::achievements {
struct Game {
    std::string id, platform, title, artwork;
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
enum class UnlockResult { unlocked, already_unlocked, unsupported };
struct GameProgress {
    std::string game_id, title, platform, artwork;
    bool installed;
    int total, earned;
};
class Store {
public:
    // Host supplies an app-local persistent path, outside game/save folders.
    explicit Store(const std::string& database_path);
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    void create_profile(const std::string& id, const std::string& name);
    void upsert_game(const Game& game);
    void set_installed(const std::string& game_id, bool installed);
    void upsert_definition(const Definition& definition);
    // Only trusted engine adapters may call this; never expose it to portal clients.
    UnlockResult record_native_unlock(const std::string& profile_id,
        const std::string& game_id, const std::string& source,
        const std::string& achievement_id, std::int64_t unix_seconds);
    std::vector<Unlock> history(const std::string& profile_id) const;
    std::vector<GameProgress> games(const std::string& profile_id) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
