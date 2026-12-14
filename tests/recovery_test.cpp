#include "arara/achievements/session.hpp"
#include <stdexcept>
using namespace arara::achievements;
using namespace std::chrono;
void check(bool b){if(!b)throw std::runtime_error("recovery fixture failed");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.upsert_game({"switch:A","switch","Game",""});
    SessionService::Clock::time_point now{};
    {
        SessionService service(db,[&]{return now;});
        auto token=service.start("old","p","switch:A","",100);
        check(service.unlock(token,"fake",101)==EventResult::unsupported);
        now+=seconds(15);check(service.checkpoint(token));
        now+=seconds(15);check(service.checkpoint(token));
        now+=seconds(7);check(service.pause(token));
        now+=hours(5);check(service.resume(token));
        now+=seconds(15);check(service.checkpoint(token));
        now+=seconds(5); // unsaved tail: simulate unexpected process termination
    }
    now+=hours(10);
    {
        SessionService service(db,[&]{return now;});
        auto r=db.recap("p");check(r.seconds==52&&r.sessions==1);
        check(!db.recover_live_session());
        auto token=service.start("new","p","switch:A","",200);
        now+=seconds(10);check(service.checkpoint(token));
        now+=hours(2);check(service.checkpoint(token)); // suspend gap discarded
        now+=seconds(8);check(service.finish(token));
    }
    auto r=db.recap("p");check(r.seconds==70&&r.sessions==2&&r.longest_session==52);
    check(!db.recover_live_session());
    bool refused=false;try{db.begin_live_session({"old","p","switch:A",100,0});}
    catch(const std::invalid_argument&){refused=true;}check(refused);
    db.begin_live_session({"crash","p","switch:A",300,0});
    db.checkpoint_live_session({"crash","p","switch:A",300,20});
    check(db.recover_live_session()&&!db.recover_live_session());
    check(db.recap("p").seconds==90);
}
