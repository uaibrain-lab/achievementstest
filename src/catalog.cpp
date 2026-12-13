#include "arara/achievements/catalog.hpp"
#include <set>
#include <tuple>
#include <stdexcept>
#include <charconv>
namespace arara::achievements {
namespace {
constexpr std::size_t max_bytes=64*1024*1024, max_rows=500000, max_field=16384;
[[noreturn]] void invalid(){throw std::invalid_argument("invalid or oversized catalog package");}
std::string line(std::istream& in,std::size_t& total){
    std::string result; char c;
    while(in.get(c)){
        if(++total>max_bytes)invalid();
        if(c=='\n')return result;
        if(result.size()>=9*max_field*2+16)invalid();
        result.push_back(c);
    }
    invalid();
}
int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;invalid();}
bool utf8(const std::string& s){
    std::size_t i=0;
    while(i<s.size()){
        unsigned char c=s[i++];
        if(c==0)return false;
        if(c<128)continue;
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
std::string decode(const std::string& s,std::size_t start,std::size_t end){
    if((end-start)%2||(end-start)/2>max_field)invalid();
    std::string out;out.reserve((end-start)/2);
    for(auto i=start;i<end;i+=2)out.push_back(static_cast<char>((hex(s[i])<<4)|hex(s[i+1])));
    if(!utf8(out))invalid();
    return out;
}
std::vector<std::string> fields(const std::string& row,std::size_t count){
    if(row.size()<2||row[1]!='\t')invalid();
    std::vector<std::string> f;std::size_t start=2;
    for(std::size_t i=2;i<=row.size();++i){
        if(i==row.size()||row[i]=='\t'){
            if(f.size()>=count)invalid();
            f.push_back(decode(row,start,i));start=i+1;
        }
    }
    if(f.size()!=count)invalid();
    return f;
}
void id(const std::string& s){if(s.empty()||s.size()>512)invalid();}
int points(const std::string& s){
    int n=0;auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    if(r.ec!=std::errc()||r.ptr!=s.data()+s.size()||n<0)invalid();
    return n;
}
}
CatalogPackage read_catalog(std::istream& in){
    std::size_t total=0,rows=0;
    if(line(in,total)!="ARARA-CATALOG-1")invalid();
    auto m=line(in,total);
    if(m.empty()||m[0]!='M')invalid();
    auto mf=fields(m,3);id(mf[0]);id(mf[2]);if(mf[1].empty())invalid();
    CatalogPackage pkg{mf[0],mf[1],mf[2],{}};
    std::set<std::string> games;
    std::set<std::tuple<std::string,std::string,std::string>> aliases;
    std::set<std::pair<std::string,std::string>> defs;
    for(;;){
        auto row=line(in,total);
        if(row=="END"){
            if(in.peek()!=std::char_traits<char>::eof()||in.bad())invalid();
            return pkg;
        }
        if(++rows>=max_rows||row.empty())invalid();
        if(row[0]=='G'){
            auto f=fields(row,4);id(f[0]);id(f[1]);id(f[2]);
            if(f[1]!="ps2"&&f[1]!="xbox360"&&f[1]!="ps3"&&f[1]!="ps4"&&f[1]!="switch")invalid();
            if(f[0].rfind(f[1]+":",0)!=0||!f[3].empty()||!games.insert(f[0]).second)invalid();
            pkg.metadata.games.push_back({f[0],f[1],f[2],f[3]});
        }else if(row[0]=='A'){
            auto f=fields(row,4);for(auto& v:f)id(v);
            if(!games.count(f[3])||f[3].rfind(f[0]+":",0)!=0)invalid();
            if(f[1]=="md5"||f[1]=="ra-hash"||f[1]=="sha256"){
                if(f[2].size()!=(f[1]=="sha256"?64u:32u))invalid();
                for(char c:f[2])hex(c);
            }else if(f[1]!="release"&&f[1]!="native-title"&&f[1]!="native-set")invalid();
            if(!aliases.emplace(f[0],f[1],f[2]).second)invalid();
            pkg.metadata.aliases.push_back({f[0],f[1],f[2],f[3]});
        }else if(row[0]=='D'){
            auto f=fields(row,9);for(int i=0;i<4;++i)id(f[i]);
            if(!games.count(f[0])||f[2]!=pkg.source||!f[5].empty()||(f[8]!="0"&&f[8]!="1")||!defs.emplace(f[0],f[1]).second)invalid();
            pkg.metadata.definitions.push_back({f[0],f[1],f[2],f[3],f[4],f[5],f[6],points(f[7]),f[8]=="1",false});
        }else invalid();
    }
}
}
