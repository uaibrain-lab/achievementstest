#include "arara/achievements/store.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace arara::achievements;
void check(bool ok){if(!ok)throw std::runtime_error("image test failed");}
template<class F>void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid image accepted");}
int main(){
    auto path=std::filesystem::temp_directory_path()/("arara-assets-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".sqlite");
    std::string key,other;
    try{
        {
            Store db(path.u8string());
            db.create_profile("p","Player");db.create_profile("other","Other");
            db.rename_profile("p","New name");
            Image img{1,2,{255,0,0,255,0,255,0,255}};
            key=db.put_image(img);check(key==db.put_image(img));
            auto copy=db.image(key);check(copy&&copy->width==1&&copy->height==2&&copy->rgba==img.rgba);
            img.rgba[0]=0;other=db.put_image(img);check(other!=key);
            reject([&]{db.put_image({513,1,{}});});
            reject([&]{db.put_image({1,1,{1,2,3}});});
            reject([&]{db.set_avatar("p","../../file");});
            reject([&]{db.set_avatar("p","asset:00000000000000000000000000000000");});
            db.set_avatar("p",key);
            db.upsert_game({"xbox360:1","xbox360","Game",""});
            db.set_installed("xbox360:1",true);
            db.upsert_definition({"xbox360:1","xenia:1","xenia","Trophy","","","",10,false,true});
            check(db.record_native_unlock("p","xbox360:1","xenia","xenia:1",100)==UnlockResult::unlocked);
            db.set_game_artwork("xbox360:1",key);
            db.set_achievement_icon("xbox360:1","xenia:1",key);
            check(db.history("p")[0].icon==key);
            db.set_achievement_icon("xbox360:1","xenia:1",other);
            check(db.history("p")[0].icon==key);
            MetadataCatalog c;
            c.games.push_back({"xbox360:1","xbox360","Updated",""});
            c.definitions.push_back({"xbox360:1","xenia:1","xenia","Trophy","","","",10,false,false});
            db.import_metadata(c);
            check(db.games("p")[0].artwork==key);
            check(db.record_native_unlock("other","xbox360:1","xenia","xenia:1",101)==UnlockResult::unlocked);
            check(db.history("other")[0].icon==other);
            db.set_installed("xbox360:1",false);
        }
        {
            Store db(path.u8string());
            check(db.image(key).has_value()&&db.image(other).has_value());
            check(db.games("p").size()==1&&!db.games("p")[0].installed&&db.games("p")[0].artwork==key);
            check(db.history("p")[0].icon==key);
            bool found=false;for(const auto& p:db.profiles())if(p.id=="p")found=p.name=="New name"&&p.avatar==key;
            check(found);
            db.set_avatar("p","");check(db.image(key).has_value());
        }
        std::filesystem::remove(path);std::cout<<"image persistence tests passed\n";
    }catch(const std::exception& e){std::filesystem::remove(path);std::cerr<<e.what()<<'\n';return 1;}
}
