#include "input.h"
#include "switcher.h"
#include <iostream>
#include <cassert>
#include <fstream>
#include <winsqlite/winsqlite3.h>
#pragma comment(lib,"winsqlite3.lib")

using namespace kedu;
namespace fs=std::filesystem;
namespace {
const Seconds tick=1800000000;
const wstring one=L"00000000-0000-7000-8000-000000000001";
const wstring two=L"00000000-0000-7000-8000-000000000002";
const wstring three=L"00000000-0000-7000-8000-000000000003";
const wstring four=L"00000000-0000-7000-8000-000000000004";
const wstring five=L"00000000-0000-7000-8000-000000000005";
void check(bool ok,const char* what){
    if(!ok) {std::cerr<<"FAILED "<<what<<std::endl;std::exit(1);}
    std::cout<<"ok "<<what<<"\n";
}
struct Sample:Controls {
    vector<wstring> calls;
    vector<wstring> newLinks;
    vector<std::pair<wstring,wstring>> associated;
    bool foreground=true;
    void post(Task,uint64_t,double,bool,bool) override {}
    bool canHandle()const override{return foreground;}
    void selectChat(const wstring& id)override{calls.push_back(id);}
    void newHere(const Session& s)override{newLinks.push_back(projectLink(s.folder.root));}
    void associate(const Session& s,const wstring& key)override{associated.emplace_back(s.id,key);}
    void redraw() {layout=arrange(snap,snap.view.bounds,scale,st,deck);}
    void click(RECT r){auto mid=at(r);press(mid);release(mid);redraw();}
    POINT at(RECT r)const{return {(r.left+r.right)/2,(r.top+r.bottom)/2};}
    Sample(){
        snap.view={{0,0,534,652},52,18};snap.session=2;
        snap.marks={{L"如何改进目录？",92.,1},{L"再试一试",400.,2}};
        deck.ready=true;deck.now=tick;deck.ownerKey=L"owner";deck.current=one;
        deck.rows={
          {one,L"检查待合并的 PR",L"Orbit",Phase::Active,tick-480,0,tick},
          {two,L"检查待合并的 PR",L"Note App",Phase::Active,tick-281,0,tick-2},
          {three,L"更新安装说明",L"文档站",Phase::Done,tick-620,tick-43,tick-43},
          {four,L"检查打包流程",L"Note App",Phase::Done,tick-2500,tick-1620,tick-1620},
          {five,L"整理快捷键",L"独立对话",Phase::Done,tick-5000,tick-3600,tick-3600}
        };
        deck.projects={
            {L"alpha",L"Orbit",{L"D:\\code\\Orbit"}},
            {L"beta",L"Note App",{L"D:\\code\\Note App"}},
            {L"kb",L"文档站",{L"E:\\文档站"}}
        };
        for(int j=0;j<4;++j){
            auto& proj=deck.projects[j==3?1:j];
            deck.rows[j].folder={proj.id,proj.roots.front(),true,false};
        }
        prioritize(deck,two);redraw();
    }
};
void navigation(){
    Sample u;
    check(u.deck.active==2 && u.deck.shortcut()==two,"exactly two concurrent projects");
    u.click(u.layout.badge);
    check(u.calls.size()==1 && u.calls.back()==two,"single click to other running chat");
    u.deck.current=two;
    prioritize(u.deck,one);u.redraw();
    u.click(u.layout.badge);
    check(u.calls.size()==2 && u.calls.back()==one,"same button switches back");
    u.deck.rows[2].phase=Phase::Active;
    prioritize(u.deck,one);u.redraw();
    u.click(u.layout.badge);
    check(u.st.switching && u.calls.size()==2 && u.layout.sessions,"multiple destinations open list without guessing");
    auto p=u.at(u.layout.rows[0]);auto selectedId=u.deck.rows[0].id;
    u.press(p);std::swap(u.deck.rows[0],u.deck.rows[1]);u.release(p);
    check(u.calls.size()==2,"list reorder during press cannot open wrong project");
    u.click(u.layout.rows[1]);
    check(u.calls.back()==selectedId && u.calls.size()==3,"select by thread ID even with identical titles");
    u.secondary(u.at(u.layout.badge));
    check(u.calls.size()==4 && u.calls.back()==one,"right-click returns to previous project");
    u.deck.rows[0].phase=Phase::Done;u.deck.rows[0].end=tick;
    u.deck.rows[0].unread=true;
    prioritize(u.deck,one);u.redraw();
    check(u.deck.active==2 && u.deck.attention(),"new completion remains visible with unread signal");
    u.foreground=false;u.click(u.layout.badge);u.secondary(u.at(u.layout.badge));
    check(u.calls.size()==4,"disabled outside foreground window");
    Sample v;v.snap.view.visible=100;v.redraw();
    check(IsRectEmpty(&v.layout.bar) && !IsRectEmpty(&v.layout.badge),"switcher also works without a scrolling conversation");
    ChatArea kept{{0,0,1280,840},{238,48,1280,690}};
    RECT moved{-1280,30,0,870},expected{-1042,78,0,720},smaller{0,0,700,700};
    check(sameRect(kept.whenShort(moved,moved),expected) &&
          sameRect(kept.whenShort(smaller,smaller),smaller),
          "the badge holds its position on short chats and follows window moves");
    auto mark=v.at(v.layout.badge);
    v.hover(mark,100);v.hover(mark,275);v.redraw();
    check(v.st.switching && v.layout.rows.size()==5,"hover preview in short thread");
    v.hover({v.layout.panel.right+2,mark.y},330);
    v.hover({v.layout.panel.right+2,mark.y},740);
    check(v.st.switching,"can cross the gap to the session list");
    v.hover({1,1},800);v.hover({1,1},1100);
    check(!v.st.open,"hover exit");
    for(auto& r:v.deck.rows)r.phase=Phase::Done;
    prioritize(v.deck,one);v.redraw();v.click(v.layout.badge);
    check(v.st.switching && v.calls.empty(),"when idle, the button only shows recent sessions");
    Sample z;auto pt=z.at(z.layout.badge);z.press(pt);
    z.deck.rows[0].phase=Phase::Done;z.deck.rows[0].end=tick;
    prioritize(z.deck,one);z.release(pt);
    check(z.calls.empty() && z.st.switching,"finishing during a shortcut click opens the list");
    z.closePanel();z.redraw();
    z.click(z.layout.middle);
    check(z.st.open && !z.st.switching,"original prompt index remains available");
    check(threadLink(one)==L"codex://threads/"+one && threadLink(L"new").empty() &&
          threadLink(one+L"?prompt=x").empty() && !threadKey(L"../"+one) &&
          routeId(L"/local/"+one)==one && routeId(L"/local/"+one+L"/other").empty(),"strict local UUID routing");
    check(!matches({L"other",z.deck.current,two},z.deck) &&
          !matches({z.deck.ownerKey,three,two},z.deck) && !matches({z.deck.ownerKey,one,one},z.deck) &&
          matches({z.deck.ownerKey,one,two},z.deck),"revalidate current session, account and target");
    VisitTrail trail;
    Sample t;
    trail.update(t.deck);t.deck.current=two;trail.update(t.deck);
    check(t.deck.previous==one,"record previous visit");
    t.deck.ownerKey=L"other";t.deck.previous.clear();trail.update(t.deck);
    check(t.deck.previous.empty(),"no visit history crosses account boundary");
    Sample many;
    for(int i=0;i<40;++i) {
        auto id=one;id[0]=L'1';id[33]=wchar_t('0'+i/10);id[34]=wchar_t('0'+i%10);
        many.deck.rows.push_back({id,L"长队列",L"项目",Phase::Active,tick-i-300,0,tick});
    }
    prioritize(many.deck,one);many.openChats();many.redraw();
    int n=0;
    for(double dpi:{1.,1.25,1.5,2.,2.5})
    for(int x:{-1770,0,1490})
    for(int w:{235,319,575,1024})
    for(int h:{146,176,284,419,807}){
        many.scale=dpi;
        auto& r=many.snap.view.bounds;
        r={x,20,x+units(dpi,w),20+units(dpi,h)};
        many.st.start=0;many.redraw();auto& l=many.layout;
        assert(!IsRectEmpty(&l.badge));
        assert(l.hit(many.at(l.badge)).zone==Zone::Badge);
        RECT cross{};assert(!IntersectRect(&cross,&l.badge,&l.bar));
        if(l.sessions){
            assert(l.panel.left>=r.left && l.panel.right<l.badge.left);
            assert(l.panel.top>=r.top && l.panel.bottom<=r.bottom);
            for(int j=0;j<int(l.rows.size());j++){
                auto hit=l.hit(many.at(l.rows[j]));
                assert(hit.zone==Zone::Session && hit.row==j);
                auto chip=l.hit(many.at(l.actions[j]));
                assert(chip.zone==Zone::Project && chip.row==j);
                assert(l.actions[j].left>=l.rows[j].left && l.actions[j].right<l.rows[j].right);
            }
            many.wheel(many.at(l.rows[0]),-WHEEL_DELTA*20);many.redraw();
            assert(many.layout.start+many.layout.rows.size()==many.deck.rows.size());
        }
        ++n;
    }
    std::cout<<n<<" additional session layout checks\n";
}

void makeDb(const fs::path& path,const char* sql) {
    sqlite3* db=nullptr;
    assert(sqlite3_open16(path.c_str(),&db)==SQLITE_OK);
    char* err=nullptr;
    if(sqlite3_exec(db,sql,nullptr,nullptr,&err)!=SQLITE_OK) {
        std::cerr<<(err?err:"test DB")<<'\n';std::exit(5);
    }
    sqlite3_close(db);
}
void dataTests(){
    fs::path home=fs::absolute(L"build")/(L"case-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(home);
    auto store=home/L"state_5.sqlite",global=home/L".codex-global-state.sqlite",history=home/L"thread_history_1.sqlite";
    check(!readSessions(home,tick).ready && fs::is_empty(home),"missing databases never created");
    makeDb(global,R"SQL(
      create table settings(scope text, key text,value text);
      insert into settings values
      ('global','electron-renderer-content-owner','"local-a"'),
      ('electron-owner-atoms:local-a','electron:last-switched-workspace','{"userId":"alice","accountId":"A"}'),
      ('electron-owner-atoms:local-a','desktop-last-route-v1','{"route":"/local/00000000-0000-7000-8000-000000000001"}'),
      ('global','local-projects','{"a":{"name":"甲项目","rootPaths":["D:\\甲","C:\\projects"]},"b":{"name":"乙项目","rootPaths":["E:\\B & C#"]}}'),
      ('global','thread-project-assignments','{"00000000-0000-7000-8000-000000000001":{"projectKind":"local","projectId":"a"},"00000000-0000-7000-8000-000000000002":{"projectKind":"local","projectId":"b"}}'),
      ('global','projectless-thread-ids','["00000000-0000-7000-8000-000000000003"]'),
      ('electron-owner-atoms:local-b','electron:last-switched-workspace','{"userId":"beth","accountId":"B"}');
    )SQL");
    makeDb(store,R"SQL(
      create table threads(id text primary key, archived integer default 0, name text default '同名',title text, cwd text default 'C:\projects\test',updated_at_ms integer,updated_at integer default 1799999998,
      creator_account_id text default 'A',creator_user_id text default 'alice',source text default 'vscode',thread_source text default 'user',attached_thread_parent_id text,agent_path text,originator text default 'Codex Desktop');
      create table thread_read_receipts(thread_id text,first_unread_turn text);
      with recursive n(v) as (select 1 union all select v+1 from n where v<360)
      insert into threads(id) select printf('00000000-0000-7000-8000-%012d',v) from n;
      update threads set archived=1 where id like '%004';
      update threads set creator_account_id='B', creator_user_id='beth' where id like '%005';
      update threads set thread_source='subagent' where id like '%006';
      update threads set thread_source='guardian_review' where id like '%007';
      update threads set attached_thread_parent_id='parent' where id like '%008';
      update threads set updated_at=1799978000 where id like '%009' or id like '%360';
      update threads set originator='another-app' where id like '%010';
      insert into thread_read_receipts values ('00000000-0000-7000-8000-000000000003','x');
    )SQL");
    makeDb(history,R"SQL(
      create table thread_turns(thread_id text,status text,started_at integer,completed_at integer,rollout_ordinal integer,unique(thread_id,rollout_ordinal));
      with recursive n(v) as (select 1 union all select v+1 from n where v<360)
      insert into thread_turns select printf('00000000-0000-7000-8000-%012d',v),
        case when v<11 or v=360 then 'inProgress' else 'completed' end,
        case when v=9 or v=360 then 1799976000 else 1799999260 end,
        case when v<11 or v=360 then null else 1799999400 end,10 from n;
      insert into thread_turns values ('00000000-0000-7000-8000-000000000003','completed',1799999750,1799999990,20);
    )SQL");
    fs::create_directories(home/L"thread-writer-locks");
    std::ofstream(home/L"thread-writer-locks"/L"00000000-0000-7000-8000-000000000360.lock")<<"";
    auto before=fs::last_write_time(history);
    VisitTrail trail;
    auto d=readSessions(home,tick);trail.update(d);
    check(d.ready && d.active==3 && d.current==one,"only eligible latest turns count across 360 threads");
    check(d.get(one) && d.get(two) && d.get(one)->project==L"甲项目" && d.get(two)->project==L"乙项目","project labels and identical titles");
    check(d.get(one)->folder.native && d.get(one)->folder.root==L"C:\\projects" &&
          d.get(two)->folder.root==L"E:\\B & C#" && d.get(three)->folder.root.empty(),
          "native multi-root path, worktree fallback, detached chat");
    auto prefs=home/L"local-prefs";
    check(!saveChoice(prefs,d,*d.get(one),L"b") && !saveChoice(prefs,d,*d.get(three),L"missing") &&
          !fs::exists(prefs),"no overwrite of a native project or binding to an unknown project");
    check(saveChoice(prefs,d,*d.get(three),L"b"),"choose an existing project");
    auto assigned=readSessions(home,tick,prefs);
    check(assigned.get(three)->project==L"乙项目" && assigned.get(three)->folder.custom &&
          assigned.get(three)->folder.root==L"E:\\B & C#","choice persists across independent reads");
    check(saveChoice(prefs,assigned,*assigned.get(three),L"") &&
          readSessions(home,tick,prefs).get(three)->folder.root.empty(),"restore the independent conversation");
    auto code=home/L"刻度 + #&%";
    fs::create_directories(code);
    check(attachSource(prefs,d,*d.get(three),code.native()),"bind an extracted project folder");
    auto source=readSessions(home,tick,prefs);
    check(source.get(three)->folder.root==code.native() && source.get(three)->project==code.filename().native() &&
          !accessibleFolder((code/L"absent").native()),"standalone project path and missing directory detection");
    source.ownerKey+=L"-other";Session isolated;isolated.id=three;
    resolveProject(source,isolated,L"",L"",true,prefs);
    check(!isolated.folder.custom && isolated.folder.root.empty(),"local association stays inside account and workspace");
    check(!readSessions(home,tick).get(three)->folder.custom,"Codex's own records are unchanged by association");
    check(!d.get(four) && !d.get(five) && d.get(three) && !d.get(three)->live() && d.attention(),"archive, other account, prior unfinished turn and unread");
    check(d.get(L"00000000-0000-7000-8000-000000000360")!=nullptr,"long-running older task beyond the recent list");
    check(fs::last_write_time(history)==before,"read does not modify turn database");
    makeDb(history,"UPDATE thread_turns SET status='completed',completed_at=1799999998 WHERE thread_id LIKE '%360'");
    d=readSessions(home,tick);trail.update(d);
    check(d.active==2 && d.shortcut()==two,"active to finished transition");
    makeDb(history,"UPDATE thread_turns SET status='waitingOnUserInput' WHERE thread_id LIKE '%002'");
    d=readSessions(home,tick);trail.update(d);
    check(d.waiting==1 && d.active==2,"explicit wait signal only");
    auto key=d.ownerKey;
    makeDb(global,R"SQL(update settings set value='"/local/00000000-0000-7000-8000-000000000005"' where key='desktop-last-route-v1')SQL");
    d=readSessions(home,tick);trail.update(d);
    check(d.current.empty() && !d.get(five) && d.previous==one && d.location()==five &&
          !matches({key,L"",one},d) && matches({key,five,one},d) && !matches({key,five,five},d),
          "an external route invalidates old clicks but cannot expose another account");
    makeDb(global,R"SQL(update settings set value='{"userId":"beth","accountId":"B"}'
      where key='electron:last-switched-workspace' and scope='electron-owner-atoms:local-a')SQL");
    d=readSessions(home,tick);trail.update(d);
    check(d.current==five && d.ownerKey!=key && !d.get(one) && d.previous.empty(),
          "switching workspace in one renderer drops previous-account rows");
    makeDb(global,R"SQL(update settings set value='"local-b"' where key='electron-renderer-content-owner')SQL");
    d=readSessions(home,tick);trail.update(d);
    check(d.ready && d.rows.size()==1 && d.get(five) && !d.get(one) && d.previous.empty(),"workspace change drops previous-account rows");
    makeDb(global,R"SQL(update settings set value='"signed-out"' where key='electron-renderer-content-owner')SQL");
    d=readSessions(home,tick);
    check(!d.ready && d.rows.empty(),"unresolved owner hides data");
}

void projectActions(){
    Sample direct;
    auto badgePoint=direct.at(direct.layout.badge);
    direct.middleButton(badgePoint,true);direct.middleButton(badgePoint,false);
    check(direct.newLinks.size()==1 && direct.newLinks.back()==projectLink(L"D:\\code\\Orbit") &&
          direct.calls.empty() && !direct.st.open,"middle click opens the current project without expanding anything");
    direct.middleButton(badgePoint,true);direct.deck.current=two;direct.middleButton(badgePoint,false);
    direct.middleButton(badgePoint,true);direct.middleButton({1,1},false);
    check(direct.newLinks.size()==1,"a changed chat or release off the badge cannot open a project");
    direct.deck.current=five;
    direct.middleButton(badgePoint,true);direct.middleButton(badgePoint,false);direct.redraw();
    check(direct.layout.picking && direct.st.choosing==five && direct.newLinks.size()==1,
          "middle click asks for a project when none is assigned");
    check(projectLink(L"\\\\?\\D:\\项目 + #&%\\").compare(
            L"codex://threads/new?path=D%3A%5C%E9%A1%B9%E7%9B%AE%20%2B%20%23%26%25")==0,
          "encoded Unicode, drive, space and reserved characters");
    check(projectLink(L"D:/my repo/a&prompt=hi#x")==
        L"codex://threads/new?path=D%3A%5Cmy%20repo%5Ca%26prompt%3Dhi%23x",
        "project link cannot carry a prompt or second parameter");
    for(auto bad:{L"",L"\\\\server\\share",L"https://example.org",L"X:\\",L"c:drive-relative",L".",
                  L"C:\\..\\wrong",L"file:///C:/",L"C:\\project\\invalid\n",L"\\\\.\\pipe\\x",L"C:\\foo:bar"})
        assert(projectLink(bad).empty());
    Project suite{L"test",L"Suite",{L"D:\\suite",L"D:\\suite\\web",L"C:\\prod"}};
    check(pickRoot(suite,L"d:\\SUITE\\web\\lib")==suite.roots[1] &&
          pickRoot(suite,L"D:\\suite\\website")==suite.roots[0] &&
          pickRoot(suite,L"D:\\else")==suite.roots[0],"longest directory match on component boundaries");
    Sample u;u.openChats();u.redraw();
    u.click(u.layout.actions[0]);
    check(u.newLinks.size()==1 && u.calls.empty() && u.newLinks[0]==projectLink(L"D:\\code\\Note App") &&
          !u.st.open,"one tap creates a clean composer in the other project");
    u.openChats();u.redraw();
    u.click(u.layout.actions[1]);
    check(u.newLinks.size()==2 && u.newLinks[1]==projectLink(L"D:\\code\\Orbit") &&
          u.calls.empty(),"current project's new-chat action is independent of title navigation");
    u.openChats();u.redraw();
    auto p=u.at(u.layout.actions[1]);
    u.press(p);u.deck.rows[1].folder.root=L"D:\\moved";u.release(p);
    check(u.newLinks.size()==2,"changed directory while pressing cancels a launch");
    auto intent=Intent{u.deck.ownerKey,one,one,Action::NewHere,u.deck.get(one)->folder};
    check(matches(intent,u.deck),"same chat can start a new session");
    intent.original.root=L"E:\\other";
    check(!matches(intent,u.deck),"new chat checks the directory again on dispatch");
    u.click(u.layout.actions[4]);
    check(u.layout.picking && u.st.choosing==five && u.calls.empty(),"unassigned chat shows project picker");
    p=u.at(u.layout.rows[1]);u.press(p);std::swap(u.deck.projects[0],u.deck.projects[1]);u.release(p);
    check(u.associated.empty(),"project list reordering cannot apply the wrong choice");
    u.click(u.layout.rows[0]);
    check(u.associated.size()==1 && u.associated[0]==std::make_pair(five,wstring(L"beta")) &&
          !u.layout.picking && u.newLinks.size()==2,"choice changes only the local label, without opening a new thread");
    u.deck.rows[4].folder={L"beta",L"D:\\code\\Note App",false,true};
    u.secondary(u.at(u.layout.actions[4]));u.redraw();
    check(u.layout.picking && u.layout.rows.size()==4 && u.calls.empty(),"right-click changes local project");
    u.click(u.layout.back);
    check(!u.layout.picking && u.associated.size()==1,"cancel picker without changing a project");
    for(int i=0;i<34;++i){
        u.deck.projects.push_back({std::to_wstring(i),L"项目",{L"C:\\project"}});
    }
    u.secondary(u.at(u.layout.actions[4]));u.redraw();
    u.wheel(u.at(u.layout.rows[0]),-20*WHEEL_DELTA);u.redraw();
    u.click(u.layout.rows.back());
    check(u.associated.size()==2 && u.associated.back().second.empty() && !u.layout.picking,
          "can scroll through a large project list and restore automatic selection");
}
void samples(){
    using namespace Gdiplus;
    const int w=1296,h=534;
    Bitmap b(w,h,PixelFormat32bppARGB);
    {
        Graphics g(&b);g.Clear(Color(255,248,248,248));
        for(int i=0;i<3;++i){
            Sample u;int x=432*i;
            u.snap.view.bounds={x,0,x+432,h};
            u.st.dark=i!=2;
            SolidBrush bg(u.st.dark?Color(255,26,26,26):Color(255,252,252,252));
            g.FillRectangle(&bg,x,0,432,h);
            if(i==2){for(auto& item:u.deck.rows)item.phase=Phase::Done;prioritize(u.deck,two);u.deck.rows[1].unread=true;}
            if(i!=0)u.openChats();
            u.redraw();
            draw(g,u.layout,u.snap,u.st,u.deck);
        }
    }
    CLSID png{};CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
    check(b.Save(L"build\\chats.png",&png,nullptr)==Ok,"render switcher preview");
    // Render the exact controls at 125% scaling. Never take a screenshot of the client.
    Sample demo;
    demo.scale=1.25;
    demo.st.dark=true;
    demo.deck.rows[0].title=L"修复窗口缩放时的布局";
    demo.deck.rows[1].title=L"添加高分屏支持";
    demo.deck.rows[1].project=L"刻度";
    demo.deck.rows[1].folder={L"",L"D:\\代码\\刻度",false,true};
    demo.deck.rows[2].unread=true;
    demo.snap.view.bounds={0,0,490,490};
    demo.openChats();demo.redraw();
    demo.st.hot={Zone::Project,1};
    Bitmap compact(490,490,PixelFormat32bppARGB);
    {
        Graphics g(&compact);g.Clear(Color(255,26,26,26));
        draw(g,demo.layout,demo.snap,demo.st,demo.deck);
    }
    check(compact.Save(L"build\\Kedu-preview.png",&png,nullptr)==Ok,"render compact two-project example");
    // The project page uses the production renderer and entirely synthetic data.
    Sample reading;
    reading.scale=demo.scale;
    reading.snap.view.bounds={490,0,980,490};
    reading.snap.marks={
        {L"整理桌面端的功能清单",20.,1},
        {L"给我两个布局方案",180.,2},
        {L"让侧栏支持收起",320.,3},
        {L"切换项目时保留当前阅读位置",500.,4},
        {L"怎么减少对正文的遮挡？",780.,5},
        {L"加入深色模式",1130.,6},
        {L"补一组高分屏测试",1310.,7},
        {L"检查最新的打包结果",1590.,8},
    };
    reading.snap.current=3;reading.snap.returnable=true;
    reading.openList();reading.redraw();
    Bitmap overview(980,490,PixelFormat32bppARGB);
    {
        Graphics g(&overview);
        g.Clear(Color(255,250,251,251));
        SolidBrush night(Color(255,26,26,26));
        g.FillRectangle(&night,0,0,490,490);
        draw(g,demo.layout,demo.snap,demo.st,demo.deck);
        draw(g,reading.layout,reading.snap,reading.st,reading.deck);
    }
    check(overview.Save(L"build\\overview.png",&png,nullptr)==Ok,"render README overview");
}
}
int main(){
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput startup;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok)return 1;
    navigation();dataTests();projectActions();samples();Gdiplus::GdiplusShutdown(token);
}
