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
            db.add_alias({"xbox360","native-title","12345678",a.game_id});
            db.add_alias({"xbox360","native-title","12345678",a.game_id});
            check(db.resolve_game("xbox360","native-title","12345678")==a.game_id);
            check(!db.resolve_game("ps3","native-title","12345678"));
            const std::string hash(32,'A');
            MetadataCatalog c;
            c.games.push_back({"ps2:catalog","ps2","Catalog game",""});
            c.aliases.push_back({"ps2","ra-hash",hash,"ps2:catalog"});
            c.definitions.push_back({"ps2:catalog","ra:12","retroachievements","Metadata","","","",5,false,false});
            db.import_metadata(c);
            check(db.resolve_game("ps2","ra-hash",std::string(32,'a'))=="ps2:catalog");
            auto bad=c;bad.games.push_back({"ps2:other","ps2","Other",""});
            bad.aliases.push_back({"ps2","ra-hash",hash,"ps2:other"});
            bool rejected=false;try{db.import_metadata(bad);}catch(const std::invalid_argument&){rejected=true;}check(rejected);
            // Rollback includes the newly inserted game, not just the alias.
            rejected=false;try{db.set_installed("ps2:other",true);}catch(const std::invalid_argument&){rejected=true;}check(rejected);
            bad=c;bad.definitions[0].native_event=true;
            rejected=false;try{db.import_metadata(bad);}catch(const std::invalid_argument&){rejected=true;}check(rejected);
            // Metadata refresh must not disable a previously trusted native definition.
            auto display=a;display.native_event=false;
            MetadataCatalog update;update.definitions.push_back(display);db.import_metadata(update);
            check(db.record_native_unlock("p1",a.game_id,a.source,a.id,300)==UnlockResult::already_unlocked);
            PlayedSession session{"session-1","p1","ps2:catalog",300,60};
            db.record_session(session);db.record_session(session);
            session.active_seconds=61;
            rejected=false;try{db.record_session(session);}catch(const std::invalid_argument&){rejected=true;}check(rejected);
            check(db.games("p1").size()==2&&db.games("p2").empty());
        }
        {
            Store db(path.u8string());
            auto h=db.history("p1");
            check(h.size()==1&&h[0].unlocked_at==100&&h[0].title=="Original"&&h[0].points==10);
            db.set_installed("x360:12345678",true);
            auto games=db.games("p1");
            check(games.size()==2);
            bool native=false,played=false;
            for(const auto& g:games){
                if(g.game_id=="x360:12345678")native=g.installed&&g.earned==1&&g.total==1;
                if(g.game_id=="ps2:catalog")played=!g.installed&&g.earned==0&&g.total==1&&g.played_seconds==60;
            }
            check(native&&played);
            check(db.history("p2").empty());
        }
        std::filesystem::remove(path);
        std::cout<<"Achievement persistence checks passed\n";
        return 0;
    }catch(const std::exception& e){std::filesystem::remove(path);std::cerr<<e.what()<<'\n';return 1;}
}
