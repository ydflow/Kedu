#pragma once
#include "common.h"
#include <string_view>
#include <ctime>
#include <filesystem>

namespace kedu {
using Seconds = int64_t;
inline bool threadKey(std::wstring_view id) {
    if(id.size()!=36)return false;
    for(size_t i=0;i<id.size();++i) {
        wchar_t c=id[i];
        if(i==8 || i==13 || i==18 || i==23) { if(c!=L'-')return false; }
        else if(!(c>=L'0' && c<=L'9') && !(c>=L'a' && c<=L'f') && !(c>=L'A' && c<=L'F'))return false;
    }
    return true;
}
inline wstring routeId(const wstring& route){
    for(std::wstring_view prefix : {L"/local/",L"/threads/",L"codex://threads/"}) {
        if(route.compare(0,prefix.size(),prefix)==0) {
            auto id=route.substr(prefix.size(),36);
            if(!threadKey(id))return {};
            auto rest=route.substr(prefix.size()+id.size());
            if(rest.empty() || rest[0]==L'?' || rest[0]==L'#' || rest==L"/")return id;
        }
    }
    return {};
}
inline wstring threadLink(const wstring& id) {
    return threadKey(id)?L"codex://threads/"+id:L"";
}
enum class Phase { Active, Waiting, Done, Failed, Stopped, Recent };
inline bool underway(Phase p){return p==Phase::Active || p==Phase::Waiting;}
struct Project {
    wstring id,name;
    vector<wstring> roots;
    Seconds last=0;
};
struct Affiliation {
    wstring key,root;
    bool native=false,custom=false;
    bool operator==(const Affiliation& b)const{
        return key==b.key && root==b.root && native==b.native && custom==b.custom;
    }
};
struct Session {
    wstring id,title,project;
    Phase phase=Phase::Recent;
    Seconds start=0,end=0,updated=0,visited=0;
    bool unread=false;
    Affiliation folder{};
    bool live()const{return underway(phase);}
    bool justEnded(Seconds now)const{
        return !live() && end>0 && end<=now+60 && now-end<=1800 && phase!=Phase::Recent;
    }
};
inline Phase classify(const wstring& status,Seconds start,Seconds end,Seconds changed,
                      Seconds now,bool writer) {
    if(status==L"failed")return Phase::Failed;
    if(status==L"interrupted" || status==L"cancelled")return Phase::Stopped;
    if(status==L"completed" || end>0)return Phase::Done;
    // An unfinished record left by a crash must not look like a live job forever.
    if(start>now+120 || start<=0 || (!writer && now-std::max(start,changed)>1200))return Phase::Recent;
    if(status==L"waitingForInput" || status==L"waitingForApproval" ||
       status==L"waitingOnApproval" || status==L"waitingOnUserInput")return Phase::Waiting;
    return status==L"inProgress"?Phase::Active:Phase::Recent;
}
struct Deck {
    vector<Session> rows;
    vector<Project> projects;
    wstring current,previous,ownerKey,route;
    // Keep the observed route only as a guard. An ineligible route must
    // never turn into a row, a shortcut or a previous-session destination.
    const wstring& location()const{return route.empty()?current:route;}
    int active=0,waiting=0;
    Seconds now=0;
    int error=0;
    bool ready=false;
    bool show()const{return ready && !rows.empty();}
    const Session* get(const wstring& id) const {
        if(id.empty())return nullptr;
        for(const auto& row:rows)if(row.id==id)return &row;
        return nullptr;
    }
    const Project* project(const wstring& id)const{
        if(!id.empty())for(auto& p:projects)if(p.id==id)return &p;
        return nullptr;
    }
    // Only shortcut when the destination is unambiguous. Never cycle blind.
    wstring shortcut() const {
        wstring other;
        for(const auto& row:rows)if(row.live() && row.id!=current) {
            if(!other.empty())return {};
            other=row.id;
        }
        return other;
    }
    bool attention()const{
        for(auto& row:rows) if(row.id!=current && row.unread && row.justEnded(now))return true;
        return false;
    }
};
inline wstring timeLabel(Seconds duration) {
    if(duration<60)return L"刚刚";
    if(duration<3600)return std::to_wstring(duration/60)+L" 分钟";
    if(duration<86400)return std::to_wstring(duration/3600)+L" 小时";
    return std::to_wstring(duration/86400)+L" 天";
}
inline wstring stateLabel(const Session& x,Seconds now) {
    if(x.phase==Phase::Waiting)return L"待确认";
    if(x.live())return now-x.start<60?L"运行中":L"已运行 "+timeLabel(now-x.start);
    if(x.justEnded(now)) {
        if(x.phase==Phase::Failed)return L"运行失败";
        if(x.phase==Phase::Stopped)return L"已停止";
        if(now-x.end<60)return L"刚刚完成";
        return timeLabel(now-x.end)+L"前完成";
    }
    Seconds dt=now-std::max(x.visited,x.updated);
    return dt<60?L"刚刚":timeLabel(dt)+L"前";
}
inline void prioritize(Deck& d, const wstring& last) {
    d.active=d.waiting=0;
    if(d.get(last) && last!=d.current)d.previous=last;
    if(!d.get(d.previous) || d.previous==d.current)d.previous.clear();
    Seconds newest=0;
    if(d.previous.empty()){
        for(auto& x:d.rows)if(x.id!=d.current && x.visited>newest){
            newest=x.visited;d.previous=x.id;
        }
    }
    auto group=[&](const Session& x){
        if(x.phase==Phase::Waiting)return 0;
        if(x.live())return 1;
        if(x.id==d.previous)return 2;
        if(x.justEnded(d.now) && x.unread)return 3;
        if(x.justEnded(d.now))return 4;
        if(x.id==d.current)return 5;
        return 6;
    };
    std::sort(d.rows.begin(),d.rows.end(),[&](const Session& a,const Session& b){
        int x=group(a),y=group(b);
        if(x!=y)return x<y;
        if(a.live() && (a.id==d.current)!=(b.id==d.current))return b.id==d.current;
        auto key=[](const Session& row){return row.live()?row.start:std::max({row.visited,row.end,row.updated});};
        if(key(a)!=key(b))return key(a)>key(b);
        return a.id<b.id;
    });
    int older=0;
    d.rows.erase(std::remove_if(d.rows.begin(),d.rows.end(),[&](const Session& x){
        if(x.live()){++d.active;if(x.phase==Phase::Waiting)++d.waiting;return false;}
        if(x.justEnded(d.now) || x.id==d.previous || x.id==d.current)return false;
        return ++older>4;
    }),d.rows.end());
}
std::filesystem::path codexHome();
std::filesystem::path projectStore();
wstring normalizedFolder(wstring path);
wstring projectLink(const wstring& path);
bool accessibleFolder(const wstring& path);
wstring pickRoot(const Project& project,const wstring& cwd);
void resolveProject(const Deck&,Session&,const wstring& assigned,const wstring& cwd,bool detached,
                    const std::filesystem::path& store);
bool saveChoice(const std::filesystem::path& store,const Deck&,const Session&,const wstring& key);
bool attachSource(const std::filesystem::path& store,const Deck&,const Session&,const wstring& path);
Deck readSessions(const std::filesystem::path& home,Seconds now,const std::filesystem::path& storage={});
class VisitTrail {
    wstring current,previous,owner;
public:
    void clear(){current.clear();previous.clear();owner.clear();}
    void update(Deck& d) {
        if(!d.ready || owner!=d.ownerKey)clear();
        if(!d.ready)return;
        owner=d.ownerKey;
        if(!d.current.empty() && d.current!=current) {
            if(!current.empty())previous=current;
            current=d.current;
        }
        prioritize(d,d.current.empty()?current:previous);
    }
};
}
