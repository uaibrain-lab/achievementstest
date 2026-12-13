#include "arara/achievements/hub.hpp"
#include <algorithm>
#include <utility>
namespace arara::achievements {
std::string HubPage::focused_id()const{
    if(focus_>=filtered_.size())return {};
    auto i=filtered_[focus_];
    return detail_?rows_[i].id:snapshot_.games[i].game.game_id;
}
void HubPage::rebuild(const std::string& preserve){
    filtered_.clear();focus_=first_=0;
    if(detail_){
        for(std::size_t i=0;i<rows_.size();++i){
            const auto& r=rows_[i];
            bool show=tf_==TrophyFilter::all||(tf_==TrophyFilter::earned&&r.earned)||
                (tf_==TrophyFilter::locked&&r.enabled&&!r.earned)||
                (tf_==TrophyFilter::catalog_only&&!r.enabled&&!r.earned);
            if(show)filtered_.push_back(i);
        }
    }else{
        for(std::size_t i=0;i<snapshot_.games.size();++i){
            const auto& g=snapshot_.games[i];
            bool show=gf_==GameFilter::all||(gf_==GameFilter::installed&&g.game.installed)||
                (gf_==GameFilter::history&&!g.game.installed)||
                (gf_==GameFilter::completed&&g.eligible>0&&g.eligible_earned==g.eligible&&g.metadata_only==0);
            if(show)filtered_.push_back(i);
        }
    }
    if(!preserve.empty())for(std::size_t i=0;i<filtered_.size();++i){
        auto k=filtered_[i];
        if((detail_?rows_[k].id:snapshot_.games[k].game.game_id)==preserve){focus_=i;break;}
    }
    if(focus_>=visible_rows)first_=focus_-visible_rows+1;
}
void HubPage::replace(HubSnapshot snapshot){
    auto old=focused_id();
    if(snapshot.profile.id!=snapshot_.profile.id){detail_=false;rows_.clear();game_.clear();old.clear();gf_=GameFilter::all;tf_=TrophyFilter::all;}
    snapshot_=std::move(snapshot);
    if(detail_&&!std::any_of(snapshot_.games.begin(),snapshot_.games.end(),[&](const auto& g){return g.game.game_id==game_;})){
        detail_=false;rows_.clear();game_.clear();old.clear();
    }
    rebuild(old);
}
void HubPage::show_game(std::string game,std::vector<AchievementRow> rows){
    if(!std::any_of(snapshot_.games.begin(),snapshot_.games.end(),[&](const auto& g){return g.game.game_id==game;}))return;
    game_=std::move(game);rows_=std::move(rows);detail_=true;tf_=TrophyFilter::all;rebuild();
}
void HubPage::refresh_rows(std::vector<AchievementRow> rows){
    if(!detail_)return;auto id=focused_id();rows_=std::move(rows);rebuild(id);
}
HubEffect HubPage::input(HubInput in){
    if(in==HubInput::back){
        if(!detail_)return HubEffect::close_hub;
        auto id=game_;detail_=false;rows_.clear();game_.clear();rebuild(id);return HubEffect::close_game;
    }
    if(in==HubInput::next_filter||in==HubInput::previous_filter||in==HubInput::left||in==HubInput::right){
        auto forward=in==HubInput::next_filter||in==HubInput::right;
        auto id=focused_id();
        if(detail_)tf_=static_cast<TrophyFilter>((static_cast<unsigned>(tf_)+(forward?1:3))%4);
        else gf_=static_cast<GameFilter>((static_cast<unsigned>(gf_)+(forward?1:3))%4);
        rebuild(id);return HubEffect::none;
    }
    if(filtered_.empty())return HubEffect::none;
    if(in==HubInput::up&&focus_)--focus_;
    if(in==HubInput::down&&focus_+1<filtered_.size())++focus_;
    if(focus_<first_)first_=focus_;
    if(focus_>=first_+visible_rows)first_=focus_-visible_rows+1;
    if(in==HubInput::confirm&&!detail_){game_=focused_id();return HubEffect::open_game;}
    return HubEffect::none;
}
}
