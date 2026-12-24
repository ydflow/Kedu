#include "bridge.h"
#include "input.h"
#include <ole2.h>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cassert>
using namespace kedu;
namespace fs=std::filesystem;
namespace {
    HWND fixture=nullptr;
    bool allow=true;
    bool isFixture(HWND h){
        if(!allow || !h || h!=fixture || !IsWindow(h)) return false;
        wchar_t name[100]{};
        GetWindowTextW(h,name,100);
        DWORD pid=0; GetWindowThreadProcessId(h,&pid);
        HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!p) return false;
        wchar_t path[2048]{};DWORD size=2048;
        bool ok=QueryFullProcessImageNameW(p,0,path,&size) && _wcsicmp(fs::path(path).filename().c_str(),L"electron.exe")==0;
        CloseHandle(p);
        return ok && wstring(name)==L"Kedu sample 8C3B";
    }
    fs::path scratch;
    vector<int> state(){
        for(int i=0;i<10;++i) {
            std::ifstream s(scratch/"state.txt");
            vector<int> out;
            double a;int b,c,d;std::string draft;
            if((s>>a>>b>>c>>d>>draft) && draft=="true" && d==0) {
                out={pixel(a),b,c};int y;
                while(s>>y)out.push_back(y);
                return out;
            }
            Sleep(35);
        }
        std::cerr<<"Unexpected sidebar or draft state\n";std::exit(3);
    }
    int errors=0;
    void check(bool ok,const char* msg) {
        std::cout<<(ok?"OK    ":"FAIL  ")<<msg<<"\n";
        if (!ok) ++errors;
    }
    struct Gestures : Controls {
        Bridge& backend;
        Gestures(Bridge& b,const Snapshot& s) : backend(b) {
            snap=s;scale=GetDpiForWindow(fixture)/96.;update();
        }
        bool canHandle()const override {return isFixture(fixture);}
        void post(Task t,uint64_t id,double percent,bool first,bool transient)override{
            snap=backend.run({fixture,t,snap.session,id,percent,first,transient});
        }
        void update(){layout=arrange(snap,snap.view.bounds,scale,st);}
        static POINT mid(RECT r){return {(r.left+r.right)/2,(r.top+r.bottom)/2};}
        void tap(RECT r){auto point=mid(r);press(point);release(point);update();}
    };
}
int wmain(int argc,wchar_t** argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(argc<2) return 1;
    scratch=fs::absolute(argv[1]);
    unsigned long long n=0;
    std::ifstream(scratch/"ready.txt")>>n;
    fixture=reinterpret_cast<HWND>(n);
    if(!isFixture(fixture)){std::cerr<<"No isolated test window\n";return 4;}
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    {
        Bridge bridge(isFixture);
        Snapshot s;
        auto doIt=[&](Task task,int idx=-1,double pct=0,bool begin=true){
            Request r{fixture,task,s.session,idx>=0 && idx<int(s.marks.size())?s.marks[idx].id:0,pct,begin};
            auto t=GetTickCount64();
            s=bridge.run(r);
            auto elapsed=GetTickCount64()-t;
            std::cout<<"view "<<s.view.percent<<"% visible "<<s.view.visible<<"% h "<<height(s.view.bounds)
                <<" count "<<s.marks.size()<<" current "<<s.current<<" took "<<elapsed<<"ms\n";
            if(!s.owner){
                auto h=bridge.health();
                std::cout<<"result "<<h.result<<" scroll nodes "<<h.scrolls<<" class hits "<<h.matches<<" all "<<h.available<<"\n";
            }
        };
        auto init=state();
        for(int i=0;i<4;i++){ doIt(Task::Index);if (s.owner || init.size()==3)break;Sleep(450);}
        if(init.size()==3){check(!s.owner,"no rail on a non-scrollable page");return errors;}
        check(s.owner==fixture,"attached to the test conversation");
        if(!s.owner)return 5;
        check(s.marks.size()+3==init.size(),"every prompt is indexed");
        for(int i=0;i<std::min(4,(int)s.marks.size());++i)
            std::cout<<"prompt #"<<i+1<<" y "<<s.marks[i].y<<" preview size "<<s.marks[i].title.size()<<"\n";
        check(!s.marks.empty() && s.marks[0].title.find(L"极简")!=wstring::npos,"Unicode preview");
        doIt(Task::End);Sleep(135);doIt(Task::Poll);
        auto st=state();
        check(abs(st[1]-st[2]-st[0])<=2,"go to latest");
        doIt(Task::Back);Sleep(140);
        check(abs(state()[0]-init[0])<=3,"restore exact position after latest");
        doIt(Task::Start);Sleep(140);
        check(state()[0]<=1,"start");
        if(s.marks.size()>=6) {
            size_t i=s.marks.size()/2;
            doIt(Task::Go,(int)i);Sleep(140);
            st=state();
            double scale=GetDpiForWindow(fixture)/96.;
            double inset=18*scale*st[2]/height(s.view.bounds);
            std::cout<<"actual "<<st[0]<<" target "<<st[i+3]<<" inset "<<inset<<"\n";
            check(std::abs(st[0]-(st[i+3]-inset))<4,"specific turn aligned under header");
            doIt(Task::Previous);Sleep(140);
            check(std::abs(state()[0]-(st[i+2]-inset))<4,"previous turn");
            doIt(Task::Next);Sleep(140);
            check(std::abs(state()[0]-(st[i+3]-inset))<4,"next turn");
        }
        auto before=state();
        doIt(Task::Seek,-1,31);Sleep(100);
        doIt(Task::Seek,-1,78,false);Sleep(140);
        st=state();check(std::abs(st[0]-(st[1]-st[2])*0.78)<4,"drag to 78 percent");
        doIt(Task::Back);Sleep(140);
        check(std::abs(state()[0]-before[0])<3,"one undo for a full drag");
        ULONGLONG t=GetTickCount64();
        for(int i=0;i<16;++i) s=bridge.run({fixture,Task::Seek,s.session,0,8.+4.*i,i==0,true});
        std::cout<<"16 transient seeks in "<<GetTickCount64()-t<<"ms\n";
        doIt(Task::Seek,-1,84,false);Sleep(150);
        st=state();check(std::abs(st[0]-(st[1]-st[2])*0.84)<4,"drag with rapid moves");
        doIt(Task::Back);Sleep(150);
        check(std::abs(state()[0]-before[0])<3,"rapid drag remembers initial location");
        if(s.marks.size()>=8){
            Gestures ui(bridge,s);
            auto p=ui.mid(ui.layout.middle);
            ui.hover(p,8000);ui.hover(p,8180);ui.update();
            check(ui.st.open && !ui.layout.rows.empty(),"hover opens index");
            if(ui.layout.rows.empty())return 7;
            POINT gap{ui.layout.panel.right+2,p.y};
            ui.hover(gap,8300);ui.hover(gap,8850);
            check(ui.st.open,"cross gap without losing index");
            ui.wheel(ui.mid(ui.layout.rows[0]),-WHEEL_DELTA);
            ui.update();
            int selected=ui.layout.start+1;
            ui.tap(ui.layout.rows[1]);Sleep(140);
            auto actual=state();
            double pad=18*ui.scale*actual[2]/height(ui.snap.view.bounds);
            check(!ui.st.open && std::abs(actual[0]-actual[selected+3]+pad)<4,"choose a prompt after scrolling the index");
            ui.tap(ui.layout.bottom);Sleep(140);
            check(abs(state()[0]-actual[1]+actual[2])<3,"click bottom");
            ui.tap(ui.layout.middle);
            ui.tap(ui.layout.back);Sleep(140);
            check(abs(state()[0]-actual[0])<3,"click return");
            ui.tap(ui.layout.top);Sleep(140);
            check(state()[0]<2,"click top");
            ui.press(p);
            POINT dest{p.x,p.y+units(ui.scale,90)};
            ui.drag(dest);ui.release(dest);ui.update();Sleep(140);
            check(std::abs(state()[0]-(actual[1]-actual[2])*.40)<6,"drag past the floating bar and release");
            ui.travel(Task::Back);Sleep(140);
            check(state()[0]<2,"restore after a pointer drag");
            ui.wheel(p,-WHEEL_DELTA);Sleep(140);
            check(std::abs(state()[0]-actual[4]+pad)<4,"wheel advances to second question");
            s=ui.snap;
        }
        doIt(Task::Seek,-1,46);Sleep(130);
        auto reading=state();
        doIt(Task::End);Sleep(130);
        std::ofstream(scratch/"cmd.txt")<<"grow";Sleep(660);
        doIt(Task::Poll);
        check(state()[1]>reading[1]+400,"response got longer");
        doIt(Task::Back);Sleep(140);
        check(abs(state()[0]-reading[0])<=3,"restore reading position after response growth");
        auto prior=s.session;
        std::ofstream(scratch/"cmd.txt")<<"switch";Sleep(300);
        doIt(Task::End);Sleep(140);
        check(s.session!=prior && state()[0]==420 && !s.returnable,"ignore action for replaced chat");
        allow=false;
        doIt(Task::Start);Sleep(100);
        check(state()[0]==420,"ignore input after loss of foreground");
        check(true,"sidebar position and draft intact");
    }
    CoUninitialize();
    return errors;
}
