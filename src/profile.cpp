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
// CRC32 detects accidental corruption; not authentication or official proof.
void crc_bytes(std::uint32_t& crc,const char* data,std::size_t size){
    for(std::size_t i=0;i<size;++i){
        crc^=static_cast<unsigned char>(data[i]);
        for(unsigned bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));
    }
}
class Writer {
    std::ostream& out;std::size_t bytes=0,records=0;std::uint32_t crc=0xffffffffu;
public:
    explicit Writer(std::ostream& o):out(o){}
    void raw(const char* data,std::size_t size){
        if(size>max_bytes-bytes)invalid();bytes+=size;
        crc_bytes(crc,data,size);out.write(data,static_cast<std::streamsize>(size));
        if(!out)throw std::runtime_error("profile write failed");
    }
    void num(std::uint64_t v){char b[8];for(unsigned i=0;i<8;++i)b[i]=static_cast<char>((v>>(8*i))&255);raw(b,8);}
    void count(std::size_t v){if(v>max_records-records)invalid();records+=v;num(v);}
    void text(const std::string& s){if(s.size()>max_text||!valid_text(s))invalid();num(s.size());raw(s.data(),s.size());}
    void checksum(){num(crc^0xffffffffu);}
    void positive(std::int64_t v){if(v<0)invalid();num(static_cast<std::uint64_t>(v));}
};
class Reader {
    std::istream& in;std::size_t bytes=0,records=0;std::uint32_t crc=0xffffffffu;
public:
    explicit Reader(std::istream& i):in(i){}
    void raw(char* data,std::size_t size){if(size>max_bytes-bytes)invalid();bytes+=size;in.read(data,static_cast<std::streamsize>(size));if(!in)invalid();crc_bytes(crc,data,size);}
    std::uint64_t num(){char b[8];raw(b,8);std::uint64_t v=0;for(unsigned i=0;i<8;++i)v|=static_cast<std::uint64_t>(static_cast<unsigned char>(b[i]))<<(8*i);return v;}
    std::size_t count(){auto v=num();if(v>max_records-records)invalid();records+=static_cast<std::size_t>(v);return static_cast<std::size_t>(v);}
    std::string text(){auto n=num();if(n>max_text)invalid();std::string s(static_cast<std::size_t>(n),'\0');raw(s.data(),s.size());if(!valid_text(s))invalid();return s;}
    std::int64_t positive(){auto v=num();if(v>static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))invalid();return static_cast<std::int64_t>(v);}
    int points(){auto v=positive();if(v>std::numeric_limits<int>::max())invalid();return static_cast<int>(v);}
    bool flag(){auto v=num();if(v>1)invalid();return v!=0;}
    void checksum(){const auto expected=crc^0xffffffffu;if(num()!=expected)invalid();}
    void end(){if(in.peek()!=std::char_traits<char>::eof()||in.bad())invalid();}
};
constexpr char magic[]="ARARAPROFILE-3\n";
}
void write_profile(std::ostream& out,const ProfileSnapshot& p){
    Writer w(out);w.raw(magic,sizeof(magic)-1);w.text(p.profile_id);w.text(p.name);
    w.count(p.catalog.games.size());
    for(const auto& g:p.catalog.games){w.text(g.id);w.text(g.platform);w.text(g.title);w.text(g.artwork);}
    // Alias records are advisory only; they are never applied by profile restore.
    w.count(p.catalog.aliases.size());
    for(const auto& a:p.catalog.aliases){w.text(a.platform);w.text(a.kind);w.text(a.value);w.text(a.game_id);}
    w.count(p.catalog.definitions.size());
    for(const auto& d:p.catalog.definitions){
        if(d.native_event)invalid();
        w.text(d.game_id);w.text(d.id);w.text(d.source);w.text(d.title);w.text(d.description);w.text(d.icon);w.text(d.tier);w.positive(d.points);w.num(d.secret?1:0);
    }
    w.count(p.unlocks.size());
    for(const auto& u:p.unlocks){w.text(u.game_id);w.text(u.achievement_id);w.text(u.title);w.text(u.tier);w.text(u.icon);w.positive(u.unlocked_at);w.positive(u.points);}
    w.count(p.sessions.size());
    for(const auto& s:p.sessions){if(s.profile_id!=p.profile_id)invalid();w.text(s.id);w.text(s.game_id);w.positive(s.started_at);w.positive(s.active_seconds);}
    w.count(p.legacy.size());
    for(const auto& l:p.legacy){w.text(l.origin);w.text(l.game_id);w.positive(l.seconds);w.positive(l.launches);w.positive(l.last_played);}
    w.text(p.avatar);w.count(p.assets.size());
    std::size_t total=0;
    for(const auto& a:p.assets){
        const auto& i=a.image;
        if(i.width<1||i.width>512||i.height<1||i.height>512||i.rgba.size()!=std::size_t(i.width)*i.height*4||
           i.rgba.size()>48u*1024u*1024u-total)invalid();
        total+=i.rgba.size();w.text(a.key);w.positive(i.width);w.positive(i.height);
        w.raw(reinterpret_cast<const char*>(i.rgba.data()),i.rgba.size());
    }
    w.count(p.counters.size());
    for(const auto& c:p.counters){w.text(c.game_id);w.text(c.achievement_id);w.positive(c.current);w.positive(c.target);}
    w.checksum();
}
ProfileSnapshot read_profile(std::istream& in){
    Reader r(in);char header[sizeof(magic)-1];r.raw(header,sizeof(header));const std::string version(header,sizeof(header));const bool v3=version==magic;const bool v2=version=="ARARAPROFILE-2\n";if(!v3&&!v2&&version!="ARARAPROFILE-1\n")invalid();
    ProfileSnapshot p;p.profile_id=r.text();p.name=r.text();
    for(auto n=r.count();n--;){p.catalog.games.push_back({r.text(),r.text(),r.text(),v3?r.text():std::string{}});}
    for(auto n=r.count();n--;){p.catalog.aliases.push_back({r.text(),r.text(),r.text(),r.text()});}
    for(auto n=r.count();n--;){p.catalog.definitions.push_back({r.text(),r.text(),r.text(),r.text(),r.text(),v3?r.text():std::string{},r.text(),r.points(),r.flag(),false});}
    for(auto n=r.count();n--;){p.unlocks.push_back({r.text(),r.text(),r.text(),r.text(),v3?r.text():std::string{},r.positive(),r.points()});}
    for(auto n=r.count();n--;){p.sessions.push_back({r.text(),p.profile_id,r.text(),r.positive(),r.positive()});}
    if(v3||v2)for(auto n=r.count();n--;){p.legacy.push_back({r.text(),r.text(),r.positive(),r.positive(),r.positive()});}
    if(v3){
        p.avatar=r.text();std::size_t total=0;
        for(auto n=r.count();n--;){
            auto key=r.text();auto w=r.positive(),h=r.positive();
            if(w<1||w>512||h<1||h>512)invalid();
            auto size=static_cast<std::size_t>(w*h*4);
            if(size>48u*1024u*1024u-total)invalid();total+=size;
            Image i{static_cast<int>(w),static_cast<int>(h),std::vector<std::uint8_t>(size)};
            r.raw(reinterpret_cast<char*>(i.rgba.data()),size);p.assets.push_back({std::move(key),std::move(i)});
        }
        for(auto n=r.count();n--;)p.counters.push_back({r.text(),r.text(),r.positive(),r.positive()});
        r.checksum();
    }
    r.end();return p;
}
}
