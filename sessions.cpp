#include "sessions.h"
#include <winsqlite/winsqlite3.h>
#include <unordered_map>
#include <unordered_set>
#include <cstdlib>
#include <stdexcept>
#pragma comment(lib,"winsqlite3.lib")

namespace kedu {
namespace fs=std::filesystem;
namespace {
struct SqlError { int code; };
std::string utf8(const wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.c_str(),-1,nullptr,0,nullptr,nullptr);
    if(n<1)throw SqlError{1};
    std::string b(n,'\0');
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.c_str(),-1,b.data(),n,nullptr,nullptr);
    return b;
}
// One refresh owns only short-lived read connections. SQLite's normal WAL
// reader sees committed changes without copying an entire history database.
class Reader {
    sqlite3* db=nullptr;
public:
    explicit Reader(const fs::path& path) {
        auto p=utf8(path.native());
        int code=sqlite3_open_v2(p.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX|SQLITE_OPEN_PRIVATECACHE,nullptr);
        if(code!=SQLITE_OK || sqlite3_db_readonly(db,"main")!=1 ||
            sqlite3_busy_timeout(db,70)!=SQLITE_OK ||
            sqlite3_exec(db,"pragma query_only=on;pragma trusted_schema=off;pragma temp_store=memory;begin",
                           nullptr,nullptr,nullptr)!=SQLITE_OK) {
            if(db)sqlite3_close(db);
            throw SqlError{2};
        }
    }
    Reader(const Reader&)=delete;
    ~Reader(){sqlite3_close(db);}
    sqlite3* handle()const{return db;}
};
class Query {
    sqlite3_stmt* stmt=nullptr;
public:
    Query(const Reader& db,const char* sql){
        int rc=sqlite3_prepare_v2(db.handle(),sql,-1,&stmt,nullptr);
        if(rc!=SQLITE_OK || !stmt || !sqlite3_stmt_readonly(stmt)) {
            if(stmt)sqlite3_finalize(stmt);throw SqlError{3};
        }
    }
    Query(const Query&)=delete;
    ~Query(){sqlite3_finalize(stmt);}
    void reset(){sqlite3_reset(stmt);sqlite3_clear_bindings(stmt);}
    void bind(int n,const wstring& value) {
        if(sqlite3_bind_text16(stmt,n,value.c_str(),-1,SQLITE_TRANSIENT)!=SQLITE_OK)throw SqlError{4};
    }
    bool next(){
        int rc=sqlite3_step(stmt);
        if(rc==SQLITE_ROW)return true;
        if(rc==SQLITE_DONE)return false;
        throw SqlError{5};
    }
    wstring str(int n)const{
        auto raw=static_cast<const wchar_t*>(sqlite3_column_text16(stmt,n));
        if(!raw)return {};
        return wstring(raw,sqlite3_column_bytes16(stmt,n)/sizeof(wchar_t));
    }
    int64_t num(int n)const{return sqlite3_column_int64(stmt,n);}
};
struct Owner { wstring scope,account,user,route; };
Owner activeOwner(const Reader& db) {
    Query q(db,R"SQL(
        SELECT w.scope, json_extract(w.value,'$.accountId'),json_extract(w.value,'$.userId'),
          CASE WHEN json_type(r.value)='text' THEN json_extract(r.value,'$')
               ELSE json_extract(r.value,'$.route') END
        FROM settings a
        JOIN settings w ON w.scope='electron-owner-atoms:'||json_extract(a.value,'$')
                         AND w.key='electron:last-switched-workspace'
        LEFT JOIN settings r ON r.scope=w.scope AND r.key='desktop-last-route-v1'
        WHERE a.scope='global' AND a.key='electron-renderer-content-owner'
    )SQL");
    if(!q.next())throw SqlError{6};
    Owner o{q.str(0),q.str(1),q.str(2),q.str(3)};
    if(o.scope.empty() || o.user.empty() || o.account.empty() || q.next())throw SqlError{6};
    return o;
}

struct Meta {
    std::unordered_map<wstring,wstring> project;
    std::unordered_map<wstring,Seconds> visits;
    std::unordered_set<wstring> loose;
};
void localMeta(const Reader& db,const Owner& owner,Meta& m,Deck& deck) {
    // Read named settings only. Never load login information, drafts or messages.
    Query p(db,R"SQL(
        SELECT p.key,substr(json_extract(p.value,'$.name'),1,80),r.value
        FROM json_each((SELECT value FROM settings WHERE scope='global' AND key='local-projects')) p
        LEFT JOIN json_each(p.value,'$.rootPaths') r ON r.type='text'
        ORDER BY p.key,r.key
    )SQL");
    while(p.next()){
        auto id=p.str(0);
        if(id.empty())continue;
        if(deck.projects.empty() || deck.projects.back().id!=id){
            auto name=snippet(p.str(1),40);
            deck.projects.push_back({id,name.empty()?L"未命名项目":name,{}});
        }
        auto dir=normalizedFolder(p.str(2));
        if(!dir.empty())deck.projects.back().roots.push_back(std::move(dir));
    }
    Query a(db,R"SQL(
        SELECT a.key,json_extract(a.value,'$.projectId') FROM json_each(
            (SELECT value FROM settings WHERE scope='global' AND key='thread-project-assignments')) a
        WHERE json_extract(a.value,'$.projectKind')='local'
    )SQL");
    while(a.next())m.project[a.str(0)]=a.str(1);
    Query blank(db,"select value from json_each((select value from settings where scope='global' and key='projectless-thread-ids'))");
    while(blank.next())m.loose.insert(blank.str(0));
    Query recent(db,R"SQL(
        SELECT json_extract(x.key,'$[1]'),x.value FROM json_each(
           (SELECT value FROM settings WHERE key='thread-user-activity-times-v1' AND scope=?)) x
        WHERE json_valid(x.key) AND json_extract(x.key,'$[0]')='local'
    )SQL");
    recent.bind(1,owner.scope);
    while(recent.next())m.visits[recent.str(0)]=recent.num(1)/1000;
}
wstring variable(const wchar_t* key) {
    DWORD n=GetEnvironmentVariableW(key,nullptr,0);
    if(!n)return {};
    wstring path(n,L'\0');
    auto len=GetEnvironmentVariableW(key,path.data(),n);
    if(!len || len>=n)return {};
    path.resize(len);
    return path;
}
}
fs::path codexHome() {
    auto path=variable(L"CODEX_HOME");
    if(path.empty()) {
        auto user=variable(L"USERPROFILE");if(user.empty())return {};
        return fs::path(user)/L".codex";
    }
    return fs::path(path);
}
Deck readSessions(const fs::path& home,Seconds now,const fs::path& storage){
    try {
        if(!home.is_absolute())throw SqlError{1};
        Reader preferences(home/L".codex-global-state.sqlite");
        auto o=activeOwner(preferences);
        Deck d;d.now=now;d.route=routeId(o.route);d.current=d.route;
        d.ownerKey=o.scope+L'\0'+o.account+L'\0'+o.user;
        Meta meta;localMeta(preferences,o,meta,d);
        Reader state(home/L"state_5.sqlite");
        Reader history(home/L"thread_history_1.sqlite");
        Query threads(state,R"SQL(
          SELECT t.id, substr(coalesce(nullif(trim(t.name),''),t.title,''),1,150),t.cwd,
                 coalesce(t.updated_at_ms/1000,t.updated_at), rr.first_unread_turn IS NOT NULL
          FROM threads t
          LEFT JOIN thread_read_receipts rr ON rr.thread_id=t.id
          WHERE t.archived=0 AND t.creator_account_id=? AND t.creator_user_id=?
            AND t.source='vscode' AND t.thread_source IN ('user','agent_created_thread')
            AND t.attached_thread_parent_id IS NULL AND t.agent_path IS NULL
            AND (t.originator IS NULL OR t.originator IN ('Codex Desktop','codex_work_desktop'))
        )SQL");
        threads.bind(1,o.account);threads.bind(2,o.user);
        // One index seek per eligible top-level chat. No age or sidebar-page
        // limit: a long-running chat may be months down the history list.
        Query latest(history,"SELECT status,started_at,completed_at FROM thread_turns "
                            "WHERE thread_id=? ORDER BY rollout_ordinal DESC LIMIT 1");
        while(threads.next()){
            auto id=threads.str(0);
            if(!threadKey(id))continue;
            latest.reset();latest.bind(1,id);
            if(!latest.next())continue;
            Session x;
            x.id=id;x.start=latest.num(1);x.end=latest.num(2);x.updated=threads.num(3);x.unread=threads.num(4)!=0;
            auto status=latest.str(0);
            bool writer=false;
            if(x.end<=0 && now-std::max(x.start,x.updated)>1200) {
                auto file=home/L"thread-writer-locks"/(x.id+L".lock");
                auto attr=GetFileAttributesW(file.c_str());
                writer=attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY);
            }
            x.phase=classify(status,x.start,x.end,x.updated,now,writer);
            if(x.phase==Phase::Recent && now-std::max(x.start,x.updated)>1200)continue;
            auto a=meta.project.find(id);
            resolveProject(d,x,a!=meta.project.end()?a->second:L"",threads.str(2),meta.loose.count(id)!=0,storage);
            x.title=snippet(threads.str(1),105);
            if(x.title.empty())x.title=L"未命名对话";
            auto v=meta.visits.find(x.id);
            if(v!=meta.visits.end() && v->second<=now+60)x.visited=v->second;
            if(!x.folder.key.empty())for(auto& p:d.projects)if(p.id==x.folder.key){
                p.last=std::max({p.last,x.visited,x.updated});break;
            }
            d.rows.push_back(std::move(x));
        }
        d.projects.erase(std::remove_if(d.projects.begin(),d.projects.end(),
            [](const Project& project){return project.roots.empty();}),d.projects.end());
        std::sort(d.projects.begin(),d.projects.end(),[](const Project& a,const Project& b){
            if(a.last!=b.last)return a.last>b.last;
            if(a.name!=b.name)return a.name<b.name;
            return a.id<b.id;
        });
        if(!d.get(d.current))d.current.clear();
        d.ready=true;
        return d;
    } catch(SqlError e){ Deck d;d.error=e.code;return d; }
    catch(...){ Deck d;d.error=7;return d; }
}
}
