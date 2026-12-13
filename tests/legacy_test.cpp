#include "arara/achievements/profile.hpp"
#include <sstream>
#include <stdexcept>
using namespace arara::achievements;
void check(bool b){if(!b)throw std::runtime_error("legacy fixture failed");}
template<class F>void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid migration accepted");}
int main(){
    Store db(":memory:");db.create_profile("p","Player");db.create_profile("q","Other");
    check(!db.active_profile());db.select_profile("p");check(db.active_profile()=="p");
    db.upsert_game({"switch:A","switch","Old game",""});
    std::vector<LegacyPlay> rows{{"frozen-device-origin","switch:A",36000,20,100}};
    db.import_legacy("p",rows);db.import_legacy("p",rows);
    reject([&]{db.import_legacy("q",rows);});
    auto changed=rows;changed[0].seconds++;
    reject([&]{db.import_legacy("p",changed);});
    auto r=db.recap("p");check(r.seconds==36000&&r.sessions==20&&r.longest_session==0&&r.first_played==0);
    check(db.hub("p").played_seconds==36000&&db.games("p")[0].played_seconds==36000);
    check(db.recap("q").seconds==0);
    db.record_session({"new","p","switch:A",200,600});
    r=db.recap("p");check(r.seconds==36600&&r.sessions==21&&r.longest_session==600);
    std::ostringstream out;write_profile(out,db.export_profile("p"));
    std::istringstream in(out.str());Store other(":memory:");auto backup=read_profile(in);
    other.import_profile(backup);other.import_profile(backup);
    check(other.recap("p").seconds==36600&&other.recap("p").sessions==21);
}
