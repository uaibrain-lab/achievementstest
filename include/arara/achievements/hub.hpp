#pragma once
#include "arara/achievements/store.hpp"
#include <cstddef>
namespace arara::achievements {
enum class GameFilter { all, installed, history, completed };
enum class TrophyFilter { all, earned, locked, catalog_only };
enum class HubInput { up,down,left,right,confirm,back,next_filter,previous_filter };
enum class HubEffect { none, open_game, close_game, close_hub };
// Pure controller navigation. Database work is requested as effects, not done
// by the renderer. Stable IDs preserve focus across asynchronous refreshes.
class HubPage {
public:
    static constexpr std::size_t visible_rows=5;
    void replace(HubSnapshot snapshot);
    void show_game(std::string game,std::vector<AchievementRow> rows);
    void refresh_rows(std::vector<AchievementRow> rows);
    HubEffect input(HubInput input);
    const HubSnapshot& snapshot()const{return snapshot_;}
    const std::vector<AchievementRow>& rows()const{return rows_;}
    const std::vector<std::size_t>& visible()const{return filtered_;}
    const std::string& selected_game()const{return game_;}
    bool detail()const{return detail_;}
    std::size_t focus()const{return focus_;}
    std::size_t first()const{return first_;}
    GameFilter game_filter()const{return gf_;}
    TrophyFilter trophy_filter()const{return tf_;}
private:
    void rebuild(const std::string& preserve={});
    std::string focused_id()const;
    HubSnapshot snapshot_;
    std::vector<AchievementRow> rows_;
    std::vector<std::size_t> filtered_;
    std::string game_;
    bool detail_=false;
    std::size_t focus_=0,first_=0;
    GameFilter gf_=GameFilter::all;
    TrophyFilter tf_=TrophyFilter::all;
};
}
