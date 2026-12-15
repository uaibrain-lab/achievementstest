#include "arara/achievements/xenia.hpp"
#include <deque>
#include <chrono>
#include <stdexcept>
#include <limits>
#include <utility>
namespace arara::achievements {
namespace {
constexpr std::size_t max_events=2048,max_bytes=16*1024*1024,max_icon=4*1024*1024;
std::string copy_text(const char* p,std::size_t max){
    if(!p)throw std::invalid_argument("missing text");
    std::size_t n=0;while(n<=max&&p[n])++n;
    if(n>max)throw std::invalid_argument("oversized Xenia text");
    return std::string(p,n);
}
std::string title_hex(std::uint32_t id){
    const char* digits="0123456789ABCDEF";std::string out(8,'0');
    for(int i=7;i>=0;--i){out[i]=digits[id&15];id>>=4;}
    return out;
}
std::string xuid_hex(std::uint64_t id){
    const char* digits="0123456789abcdef";std::string out(16,'0');
    for(int i=15;i>=0;--i){out[i]=digits[id&15];id>>=4;}
    return out;
}
std::int64_t unix_now(){
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
struct Event {
    std::uint32_t kind,id,points,secret;
    std::string game_title,label,description;
    std::vector<std::uint8_t> icon;
    std::int64_t timestamp;
    std::size_t bytes()const{return sizeof(Event)+game_title.size()+label.size()+description.size()+icon.size();}
};
}
struct XeniaAdapter::Impl {
    Store& store;SessionService& service;
    const std::string profile,game;
    const std::uint32_t title;
    const std::uint64_t xuid;
    DecodeImage decoder;
    mutable std::mutex mutex;
    std::deque<std::shared_ptr<Event>> queue;
    std::size_t bytes=0;
    std::uint64_t rejected=0;
    SessionToken token=0;
    bool accepting=false,paused=false;
    Impl(Store& s,SessionService& v,std::string p,std::uint32_t t,std::uint64_t x,DecodeImage d)
        :store(s),service(v),profile(std::move(p)),game(XeniaAdapter::game_id(t)),title(t),xuid(x),decoder(std::move(d)){
        if(!title||!xuid||profile.empty())throw std::invalid_argument("invalid Xenia binding");
    }
};
XeniaAdapter::XeniaAdapter(Store& s,SessionService& v,std::string p,std::uint32_t t,std::uint64_t x,DecodeImage d)
    :impl_(std::make_unique<Impl>(s,v,std::move(p),t,x,std::move(d))){}
XeniaAdapter::~XeniaAdapter()=default;
std::string XeniaAdapter::game_id(std::uint32_t t){return "xbox360:"+title_hex(t);}
std::string XeniaAdapter::achievement_id(std::uint32_t id){return "xenia:"+std::to_string(id);}
void XeniaAdapter::begin(const std::string& sid,const std::string& title,std::int64_t timestamp,bool observed_clock){
    auto& a=*impl_;
    if(a.token)throw std::logic_error("already started");
    a.store.upsert_game({a.game,"xbox360",title,""});
    a.store.add_alias({"xbox360","native-title",title_hex(a.title),a.game});
    a.token=a.service.start(sid,a.profile,a.game,"xenia",timestamp,
        NativeIdentity{"xbox360",xuid_hex(a.xuid)},observed_clock);
    std::lock_guard<std::mutex> lock(a.mutex);a.accepting=true;
}
int XeniaAdapter::receive(void* ctx,std::uint32_t kind,std::uint64_t xuid,std::uint32_t title_id,
    std::uint32_t id,std::uint32_t points,std::uint32_t secret,const char* game_title,
    const char* label,const char* description,const std::uint8_t* icon,std::uint32_t icon_size) noexcept{
    if(!ctx)return 0;
    auto& a=*static_cast<XeniaAdapter*>(ctx)->impl_;
    // Catalog records are global to the title. Awards must match the guest
    // identity mapped explicitly by the host to the local Arara profile.
    if(title_id!=a.title||(kind!=1&&kind!=2)||(kind==1&&xuid!=0)||(kind==2&&xuid!=a.xuid))return 0;
    try{
        if(points>static_cast<std::uint32_t>(std::numeric_limits<int>::max())||secret>1||
           icon_size>max_icon||(icon_size&&!icon))throw std::invalid_argument("invalid native event");
        auto e=std::make_shared<Event>();
        e->kind=kind;e->id=id;e->points=points;e->secret=secret;
        e->game_title=copy_text(game_title,512);e->label=copy_text(label,512);
        e->description=copy_text(description,16384);e->timestamp=unix_now();
        if(e->game_title.empty()||e->label.empty()||e->timestamp<=0)throw std::invalid_argument("missing metadata");
        if(icon_size)e->icon.assign(icon,icon+icon_size);
        std::lock_guard<std::mutex> lock(a.mutex);
        if(!a.accepting||a.queue.size()>=max_events||e->bytes()>max_bytes-a.bytes){
            ++a.rejected;return 0;
        }
        auto size=e->bytes();
        a.queue.push_back(std::move(e));a.bytes+=size;
        return 1;
    }catch(...){
        try{std::lock_guard<std::mutex> lock(a.mutex);++a.rejected;}catch(...){}
        return 0;
    }
}
std::size_t XeniaAdapter::drain(){
    auto& a=*impl_;std::size_t processed=0;
    if(!a.token)throw std::logic_error("no active Xenia session");
    for(;;){
        std::shared_ptr<Event> e;
        {std::lock_guard<std::mutex> lock(a.mutex);if(a.queue.empty())return processed;e=a.queue.front();}
        auto id=achievement_id(e->id);
        a.store.upsert_game({a.game,"xbox360",e->game_title,""});
        a.store.upsert_definition({a.game,id,"xenia",e->label,e->description,"","",static_cast<int>(e->points),e->secret!=0,true});
        // Artwork is optional; a decoder or image budget failure must never
        // block a genuine award. Host logs decoder failures separately.
        if(a.decoder&&!e->icon.empty()){
            try{auto image=a.decoder(e->icon);if(image)a.store.set_achievement_icon(a.game,id,a.store.put_image(*image));}catch(...){}
        }
        if(e->kind==2){
            auto result=a.service.unlock(a.token,id,e->timestamp);
            if(result!=EventResult::unlocked&&result!=EventResult::duplicate)
                throw std::runtime_error("Xenia session cannot accept award");
        }
        {std::lock_guard<std::mutex> lock(a.mutex);a.bytes-=e->bytes();a.queue.pop_front();}
        ++processed;
    }
}
std::uint64_t XeniaAdapter::dropped() const{
    auto& a=*impl_;std::lock_guard<std::mutex> lock(a.mutex);return a.rejected;
}
void XeniaAdapter::pause(){
    auto& a=*impl_;if(!a.token||a.paused)return;
    {std::lock_guard<std::mutex> lock(a.mutex);a.accepting=false;}
    drain();
    if(!a.service.pause(a.token))throw std::runtime_error("Xenia session pause rejected");
    a.paused=true;
}
void XeniaAdapter::resume(){
    auto& a=*impl_;if(!a.token||!a.paused)return;
    if(!a.service.resume(a.token))throw std::runtime_error("Xenia session resume rejected");
    a.paused=false;
    std::lock_guard<std::mutex> lock(a.mutex);a.accepting=true;
}
void XeniaAdapter::observe_elapsed(std::chrono::milliseconds elapsed){
    auto& a=*impl_;
    if(!a.token||!a.service.observe_elapsed(a.token,elapsed))
        throw std::runtime_error("Xenia observed time rejected");
}
void XeniaAdapter::checkpoint(){
    auto& a=*impl_;if(!a.token)return;
    if(!a.paused)drain();
    if(!a.service.checkpoint(a.token))throw std::runtime_error("Xenia checkpoint rejected");
}
void XeniaAdapter::finish(){
    auto& a=*impl_;if(!a.token)return;
    {std::lock_guard<std::mutex> lock(a.mutex);a.accepting=false;}
    drain();
    if(!a.service.finish(a.token))throw std::runtime_error("Xenia session finish rejected");
    a.token=0;a.paused=false;
}
}
