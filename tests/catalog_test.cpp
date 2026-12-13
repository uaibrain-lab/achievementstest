#include "arara/achievements/catalog.hpp"
#include <sstream>
#include <stdexcept>
#include <iostream>
using namespace arara::achievements;
std::string hex(const std::string& s){
    std::string out;const char* chars="0123456789abcdef";
    for(unsigned char c:s){out+=chars[c>>4];out+=chars[c&15];}
    return out;
}
std::string row(char kind,std::initializer_list<std::string> fields){
    std::string out(1,kind);for(const auto& f:fields)out+="\t"+hex(f);return out+"\n";
}
void check(bool b){if(!b)throw std::runtime_error("catalog test failed");}
void reject(const std::string& data){std::istringstream in(data);try{read_catalog(in);}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid package accepted");}
int main(){
    const auto header="ARARA-CATALOG-1\n"+row('M',{"retroachievements","test permission fixture","1"});
    const auto game=row('G',{"ps2:ra:1","ps2","Test",""});
    const auto alias=row('A',{"ps2","ra-hash",std::string(32,'a'),"ps2:ra:1"});
    const auto def=row('D',{"ps2:ra:1","ra:2","retroachievements","Test trophy","Description","","","5","0"});
    const auto good=header+game+alias+def+"END\n";
    std::istringstream in(good);
    auto pkg=read_catalog(in);
    check(pkg.metadata.games.size()==1&&pkg.metadata.aliases.size()==1&&pkg.metadata.definitions.size()==1);
    check(!pkg.metadata.definitions[0].native_event&&pkg.metadata.definitions[0].points==5);
    reject(good+"junk");reject(header+game+def);reject(header+game+alias+alias+"END\n");
    reject(header+game+row('R',{"unauthorized rule"})+"END\n");
    reject(header+game+row('D',{"ps2:ra:1","ra:2","xenia","test","","","","1","0"})+"END\n");
    reject(header+game+row('G',{"ps2:other","ps2",std::string("\xc0\x80",2),""})+"END\n");
    Store db(":memory:");db.create_profile("p","Player");
    db.import_metadata(pkg.metadata);
    check(db.resolve_game("ps2","ra-hash",std::string(32,'a'))=="ps2:ra:1");
    check(db.record_native_unlock("p","ps2:ra:1","retroachievements","ra:2",1)==UnlockResult::unsupported);
    std::cout<<"catalog tests passed\n";
}
