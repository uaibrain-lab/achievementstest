#include "arara/achievements/profile.hpp"
#include <limits>
#include <stdexcept>
#include <sstream>
namespace arara::achievements {
namespace {
constexpr std::size_t max_bytes=64*1024*1024,max_text=16384,max_records=500000;
[[noreturn]] void invalid(){throw std::invalid_argument("invalid or oversized profile");}
bool valid_text(const std::string& s){
    std::size_t i=0;
    while(i<s.size()){
        unsigned char c=s[i++];if(!c)return false;if(c<128)continue;
        unsigned n=0,cp=0,min=0;
        if(c>=0xc2&&c<=0xdf){n=1;cp=c&31;min=0x80;}
        else if(c>=0xe0&&c<=0xef){n=2;cp=c&15;min=0x800;}
        else if(c>=0xf0&&c<=0xf4){n=3;cp=c&7;min=0x10000;}
        else return false;
        if(i+n>s.size())return false;
        while(n--){unsigned char k=s[i++];if((k&0xc0)!=0x80)return false;cp=(cp<<6)|(k&63);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
    }
    return true;
}
class Writer {
    std::ostream& out;std::size_t bytes=0,records=0;
public:
    explicit Writer(std::ostream& o):out(o){}
    void raw(const char* data,std::size_t size){
        if(size>max_bytes-bytes)invalid();bytes+=size;
        out.write(data,static_cast<std::streamsize>(size));
        if(!out)throw std::runtime_error("profile write failed");
    }
    void num(std::uint64_t v){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>((v>>(8*i))&255);raw(b,8);}
    void count(std::size_t v){if(v>max_records-records)invalid();records+=v;num(v);}
    void text(const std::string& s){if(s.size()>max_text||!valid_text(s))invalid();num(s.size());raw(s.data(),s.size());}
    void positive(std::int64_t v){if(v<0)invalid();num(static_cast<std::uint64_t>(v));}
};
class Reader {
    std::istream& in;std::size_t bytes=0,records=0;
public:
    explicit Reader(std::istream& i):in(i){}
    void raw(char* data,std::size_t size){if(size>max_bytes-bytes)invalid();bytes+=size;in.read(data,static_cast<std::streamsize>(size));if(!in)invalid();}
    std::uint64_t num(){char b[8];raw(b,8);std::uint64_t v=0;for(unsigned i=0;i<8;++i)v|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[i]))<<(8*i);return v;}
    std::size_t count(){auto v=num();if(v>max_records-records)invalid();records+=static_cast<std::size_t>(v);return static_cast<std::size_t>(v);}
    std::string text(){auto n=num();if(n>max_text)invalid();std::string s(static_cast<std::size_t>(n),'\0');raw(s.data(),s.size());if(!valid_text(s))invalid();return s;}
    std::int64_t positive(){auto v=num();if(v>static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))invalid();return static_cast<std::int64_t>(v);}
    int points(){auto v=positive();if(v>std::numeric_limits<int>::max())invalid();return static_cast<int>(v);}
    bool flag(){auto v=num();if(v>1)invalid();return v!=0;}
    void end(){if(in.peek()!=std::char_traits<char>::eof()||in.bad())invalid();}
};
constexpr char magic[]="ARARAPROFILE-2\n";
}
void write_profile(std::ostream& out,const ProfileSnapshot& p){
    Writer w(out);w.raw(magic,sizeof(magic)-1);w.text(p.profile_id);w.text(p.name);
    w.count(p.catalog.games.size());
    for(const auto& g:p.catalog.games){if(!g.artwork.empty())invalid();w.text(g.id);w.text(g.platform);w.text(g.title);}
    // Alias records are advisory only; they are never applied by profile restore.
    w.count(p.catalog.aliases.size());
    for(const auto& a:p.catalog.aliases){w.text(a.platform);w.text(a.kind);w.text(a.value);w.text(a.game_id);}
    w.count(p.catalog.definitions.size());
    for(const auto& d:p.catalog.definitions){
        if(d.native_event||!d.icon.empty())invalid();
        w.text(d.game_id);w.text(d.id);w.text(d.source);w.text(d.title);w.text(d.description);w.text(d.tier);w.positive(d.points);w.num(d.secret?1:0);
    }
    w.count(p.unlocks.size());
    for(const auto& u:p.unlocks){if(!u.icon.empty())invalid();w.text(u.game_id);w.text(u.achievement_id);w.text(u.title);w.text(u.tier);w.positive(u.unlocked_at);w.positive(u.points);}
    w.count(p.sessions.size());
    for(const auto& s:p.sessions){if(s.profile_id!=p.profile_id)invalid();w.text(s.id);w.text(s.game_id);w.positive(s.started_at);w.positive(s.active_seconds);}
    w.count(p.legacy.size());
    for(const auto& l:p.legacy){w.text(l.origin);w.text(l.game_id);w.positive(l.seconds);w.positive(l.launches);w.positive(l.last_played);}
}
ProfileSnapshot read_profile(std::istream& in){
    Reader r(in);char header[sizeof(magic)-1];r.raw(header,sizeof(header));const std::string version(header,sizeof(header));if(version!=magic&&version!="ARARAPROFILE-1\n")invalid();
    ProfileSnapshot p;p.profile_id=r.text();p.name=r.text();
    for(auto n=r.count();n--;){p.catalog.games.push_back({r.text(),r.text(),r.text(),""});}
    for(auto n=r.count();n--;){p.catalog.aliases.push_back({r.text(),r.text(),r.text(),r.text()});}
    for(auto n=r.count();n--;){p.catalog.definitions.push_back({r.text(),r.text(),r.text(),r.text(),r.text(),"",r.text(),r.points(),r.flag(),false});}
    for(auto n=r.count();n--;){p.unlocks.push_back({r.text(),r.text(),r.text(),r.text(),"",r.positive(),r.points()});}
    for(auto n=r.count();n--;){p.sessions.push_back({r.text(),p.profile_id,r.text(),r.positive(),r.positive()});}
    if(version==magic)for(auto n=r.count();n--;){p.legacy.push_back({r.text(),r.text(),r.positive(),r.positive(),r.positive()});}
    r.end();return p;
}
}
