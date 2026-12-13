#include "arara/achievements/store.hpp"
#include <filesystem>
#include <chrono>
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
void check(bool ok){if(!ok)throw std::runtime_error("check failed");}
int main(){
    auto path=std::filesystem::temp_directory_path()/("arara-achievements-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".sqlite");
    try{
        {
            Store db(path.u8string());
            db.create_profile("p1","Player 1");db.create_profile("p2","Player 2");
            db.upsert_game({"x360:12345678","xbox360","Test game","cover"});
            db.set_installed("x360:12345678",true);
            Definition a{"x360:12345678","xenia:1","xenia","Original","Description","badge","",10,false,true};
            db.upsert_definition(a);
            check(db.record_native_unlock("p1",a.game_id,a.source,a.id,100)==UnlockResult::unlocked);
            check(db.record_native_unlock("p1",a.game_id,a.source,a.id,200)==UnlockResult::already_unlocked);
            check(db.record_native_unlock("p1",a.game_id,"wrong",a.id,200)==UnlockResult::unsupported);
            check(db.history("p2").empty());
            a.title="Updated";db.upsert_definition(a);
            db.set_installed(a.game_id,false);
            check(db.games("p1").size()==1&&!db.games("p1")[0].installed);
            check(db.games("p2").empty());
            db.upsert_game({"ps2:fixture","ps2","Metadata only",""});
            db.upsert_definition({"ps2:fixture","ra:1","retroachievements","Catalog entry","","","",5,false,false});
            check(db.record_native_unlock("p1","ps2:fixture","retroachievements","ra:1",300)==UnlockResult::unsupported);
        }
        {
            Store db(path.u8string());
            auto h=db.history("p1");
            check(h.size()==1&&h[0].unlocked_at==100&&h[0].title=="Original"&&h[0].points==10);
            db.set_installed("x360:12345678",true);
            auto games=db.games("p1");
            check(games.size()==1&&games[0].installed&&games[0].earned==1&&games[0].total==1);
            check(db.history("p2").empty());
        }
        std::filesystem::remove(path);
        std::cout<<"Achievement persistence checks passed\n";
        return 0;
    }catch(const std::exception& e){std::filesystem::remove(path);std::cerr<<e.what()<<'\n';return 1;}
}
