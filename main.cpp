#include "input.h"
#include "worker.h"
#include "switcher.h"
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <cwchar>
#include <string_view>

namespace kedu {
constexpr wchar_t controlClass[]=L"Kedu.Tray.109";
constexpr wchar_t overlayClass[]=L"Kedu.Float.109";
constexpr wchar_t program[]=L"刻度";
constexpr UINT trayMessage=WM_APP+45,restoreMessage=WM_APP+46,infoMessage=WM_APP+47,detailMessage=WM_APP+48;
constexpr UINT sessionsInfo=WM_APP+50;
constexpr UINT projectInfo=WM_APP+51;
constexpr UINT_PTR clockId=7;
constexpr UINT trayId=101;

bool allowedWindow(HWND w) {
    if(!w || !IsWindowVisible(w) || IsIconic(w))return false;
    wchar_t cls[124]{};
    GetClassNameW(w,cls,124);
    if(wcsncmp(cls,L"Chrome_WidgetWin_",17)!=0)return false;
    DWORD pid=0;
    GetWindowThreadProcessId(w,&pid);
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!p)return false;
    wchar_t path[3000]{}; DWORD n=DWORD(std::size(path));
    bool got=QueryFullProcessImageNameW(p,0,path,&n)!=0;
    CloseHandle(p);
    if(!got)return false;
    const wchar_t* name=wcsrchr(path,L'\\');
    if(!name)return false;
    if(_wcsicmp(name,L"\\Codex.exe")==0)return true;
    return _wcsicmp(name,L"\\ChatGPT.exe")==0 && wcsstr(path,L"\\OpenAI.Codex_")!=nullptr;
}
bool usesDarkChrome(HWND owner) {
    BOOL dark=FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(owner,20,&dark,sizeof(dark))) && dark) return true;
    DWORD val=1,sz=sizeof(val);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&val,&sz);
    return val==0;
}

// The native panel is a separate per-pixel-alpha window. It never activates,
// takes keyboard focus, injects code, or owns a handle to the client's input.
bool present(HWND hwnd,const Layout& l,const Snapshot& snap,const Style& style,const Deck& deck) {
    int w=width(l.frame), h=height(l.frame);
    if(w<1 || h<1 || w>4096 || h>4096) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;
    info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    info.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    if (!dc)return false;
    HBITMAP dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dib || !pixels){DeleteDC(dc);return false;}
    HGDIOBJ old=SelectObject(dc,dib);
    {
        Gdiplus::Bitmap b(w,h,w*4,PixelFormat32bppPARGB,static_cast<BYTE*>(pixels));
        Gdiplus::Graphics g(&b);
        g.Clear(Gdiplus::Color(0,0,0,0));
        g.TranslateTransform(float(-l.frame.left),float(-l.frame.top));
        draw(g,l,snap,style,deck);
    }
    POINT dest{l.frame.left,l.frame.top},src{};
    SIZE sz{w,h};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    bool success=UpdateLayeredWindow(hwnd,nullptr,&dest,&sz,dc,&src,0,&blend,ULW_ALPHA)!=0;
    SelectObject(dc,old);DeleteObject(dib);DeleteDC(dc);
    return success;
}

struct Desktop final : Controls {
    HWND controller=nullptr,panel=nullptr;
    HWND lastFg=nullptr,owner=nullptr;
    HINSTANCE module=nullptr;
    HICON icon=nullptr;
    Worker worker;
    Switcher switcher;
    bool handler=false;
    Tick nextRefresh=0,checkUntil=0;
    wstring desired;
    Action pending=Action::Open;
    Tick lastOpen=0;
    Health health{};
    ChatArea chatArea{};
    RECT ownerRect{},work{};
    UINT taskbarCreated=0;
    int timerPeriod=0,misses=0;
    bool paused=false,shown=false,clickedOnce=false;
    Tick nextOwnerCheck=0;
    bool canHandle() const override { return shown && stillActive(owner); }
    void capturePointer(bool on) override {
        if(on){SetCapture(panel);timer(16);}
        else if(GetCapture()==panel)ReleaseCapture();
    }

    void timer(int ms) {
        if(timerPeriod!=ms) {SetTimer(controller,clockId,ms,nullptr);timerPeriod=ms;}
    }
    void installTray(bool remove=false) {
        NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=controller;n.uID=trayId;
        n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;
        n.uCallbackMessage=trayMessage;n.hIcon=icon;
        wcscpy_s(n.szTip,L"刻度 · 会话切换与阅读导航");
        if(remove) {Shell_NotifyIconW(NIM_DELETE,&n);return;}
        if(Shell_NotifyIconW(NIM_ADD,&n)) {
            n.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&n);
        }
    }
    void hide(){
        cancelPress();
        if(shown)ShowWindow(panel,SW_HIDE);
        shown=false;st={};layout={};snap={};dirty=false;
        hoverAt=leaveAt=hintUntil=0;menuBlocked=false;openedAfterClick=false;delta=0;
    }
    void rebind(HWND w) {
        hide(); owner=w;health={};chatArea={};misses=0;deck={};handler=false;
        desired.clear();checkUntil=0;
        if (w) {
            GetWindowRect(w,&ownerRect);
            st.dark=usesDarkChrome(w);
        }
        worker.bind(w);
        switcher.bind(w);
        auto now=GetTickCount64();
        nextPoll=now+500;nextIndex=now+1400;nextRefresh=now+1350;
    }
    void badgeOnly(){
        if(!owner || !deck.show())return;
        if(snap.view.canScroll() && !st.switching){closePanel();cancelPress();}
        RECT r{};
        if(!GetClientRect(owner,&r))return;
        POINT pt{};ClientToScreen(owner,&pt);OffsetRect(&r,pt.x,pt.y);
        r=chatArea.whenShort(ownerRect,r);
        if(!snap.owner || !sameRect(r,snap.view.bounds) || snap.view.canScroll()){
            snap={};snap.owner=owner;snap.view.bounds=r;
            st.dark=usesDarkChrome(owner);dirty=true;
        }
    }
    void repaint() {
        if(!dirty || !snap.owner || snap.owner!=owner || !stillActive(owner))return;
        dirty=false;
        MONITORINFO info{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromRect(&snap.view.bounds,MONITOR_DEFAULTTONEAREST),&info);
        work=info.rcWork;
        scale=std::max(96u,GetDpiForWindow(owner))/96.;
        layout=arrange(snap,work,scale,st,deck);
        if(IsRectEmpty(&layout.bar) && IsRectEmpty(&layout.badge)){hide();return;}
        if(!present(panel,layout,snap,st,deck))return;
        if (!shown) {
            SetWindowPos(panel,HWND_TOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
            shown=true;
        }
    }
    void post(Task t,uint64_t id=0,double pct=0,bool begin=true,bool transient=false) override {
        if (!stillActive(owner)) return;
        worker.send({owner,t,snap.session,id,pct,begin,transient});
    }
    void submit(Intent input){
        if(!canHandle() || !desired.empty() || !matches(input,deck))return;
        if(!handler && input.kind!=Action::Associate){notify(L"会话链接不可用");return;}
        auto now=GetTickCount64();
        if(input.kind==Action::NewHere){
            if(lastOpen && now-lastOpen<700)return;
            lastOpen=now;
        }
        desired=input.to;pending=input.kind;checkUntil=now+5500;
        switcher.refresh(std::move(input));
        nextRefresh=now+160;
    }
    void selectChat(const wstring& id)override{
        submit({deck.ownerKey,deck.location(),id});
    }
    void newHere(const Session& row)override{
        submit({deck.ownerKey,deck.location(),row.id,Action::NewHere,row.folder});
    }
    void associate(const Session& row,const wstring& key)override{
        submit({deck.ownerKey,deck.location(),row.id,Action::Associate,row.folder,key});
    }
    void onSessions(){
        auto result=switcher.take();
        if(!result || result->window!=owner || !stillActive(owner))return;
        handler=result->handler;
        Deck incoming=std::move(result->data);
        auto now=GetTickCount64();
        bool account=incoming.ownerKey!=deck.ownerKey;
        bool changed=deck.location()!=incoming.location() || deck.current!=incoming.current;
        bool readyBefore=deck.ready;
        if(account || changed) {
            if(st.switching || readyBefore){closePanel();cancelPress();}
            if(readyBefore || deck.error) {
                // A reused Electron viewport can still report the old scroll position.
                // Discard old anchors and the old return point before the next gesture.
                worker.bind(owner);snap={};health={};nextPoll=now+200;
            }
        }
        if(!desired.empty()){
            if(pending==Action::Open && desired==incoming.current) {
                desired.clear();nextPoll=now+110;
            }else if(pending==Action::NewHere && result->outcome==Round::Sent){
                desired.clear();nextPoll=now+100;nextRefresh=now+230;
            }else if(pending==Action::Associate && result->outcome==Round::Bound){
                desired.clear();dirty=true;
            }else if(result->outcome==Round::FolderMissing || result->outcome==Round::StoreFailed){
                desired.clear();closePanel();
                notify(result->outcome==Round::FolderMissing?L"项目目录不可用":L"未能保存项目",1950);
            }else if(result->outcome==Round::Expired || result->outcome==Round::Failed ||
                     account || (changed && !incoming.current.empty()) || now>=checkUntil) {
                desired.clear();closePanel();
                notify(result->outcome==Round::Expired?L"会话已变化，请重选":
                       pending==Action::NewHere?L"未能打开项目":L"未确认切换，请重试",1850);
            }
        }
        bool update=changed || account || st.switching || deck.active!=incoming.active ||
            deck.waiting!=incoming.waiting || deck.show()!=incoming.show() ||
            deck.attention()!=incoming.attention();
        deck=std::move(incoming);
        if(!st.choosing.empty() && !st.choices(deck)){backToChats();cancelPress();}
        if(!deck.show() && st.switching)closePanel();
        if(!snap.view.canScroll()){
            if(!deck.show()){if(shown)hide();return;}
            badgeOnly();
        }
        dirty=dirty || update; repaint();
    }
    void ready() {
        auto result=worker.take();
        if(!result || result->owner!=owner || !stillActive(owner))return;
        health=result->health;
        auto& s=result->snapshot;
        auto now=GetTickCount64();
        if(!s.owner) {
            if(deck.show()){badgeOnly();repaint();}
            else if(shown)hide();
            ++misses;
            nextPoll=now+ (misses<3?360:misses<6?900:1700);
            return;
        }
        misses=0;
        if(s.view.canScroll())chatArea={ownerRect,s.view.bounds};
        bool reset=s.session!=snap.session;
        if(reset) {
            if(!st.switching){
                bool keepClosed=menuBlocked && st.hot.zone==Zone::Badge;
                closePanel();cancelPress();st={};menuBlocked=keepClosed;
                if(keepClosed)st.hot.zone=Zone::Badge;
            }
            st.dark=usesDarkChrome(owner);dirty=true;
        }
        bool newList=reset || s.marks.size()!=snap.marks.size();
        if(!newList && st.open && !st.switching) {
            for(size_t i=0;i<s.marks.size();++i) {
                if(s.marks[i].id!=snap.marks[i].id || s.marks[i].title!=snap.marks[i].title) {newList=true;break;}
            }
        }
        bool changed=!sameRect(s.view.bounds,snap.view.bounds) ||
            (s.view.offset()<2)!=(snap.view.offset()<2) ||
            (s.view.range()-s.view.offset()<2)!=(snap.view.range()-snap.view.offset()<2) ||
            (st.open && s.current!=snap.current) || s.returnable!=snap.returnable;
        if(newList || changed || !shown)dirty=true;
        bool learned=!snap.returnable && s.returnable && !clickedOnce && !st.dragging;
        snap=std::move(s);
        if(newList && st.open && !st.switching) centerList();
        if (snap.failed) {
            closePanel();notify(L"位置已变化，请重试",1650);
            post(Task::Index);
        } else if(learned) {
            clickedOnce=true;notify(L"右键回到刚才",1650);
        }
        repaint();
    }
    void tick() {
        auto now=GetTickCount64();
        HWND fg=GetForegroundWindow();
        if(fg!=lastFg || now>=nextOwnerCheck) {
            lastFg=fg;nextOwnerCheck=now+3200;
            HWND next=(!paused && allowedWindow(fg))?fg:nullptr;
            if(next!=owner)rebind(next);
        }
        if(!owner || !stillActive(owner)){
            if(shown)hide();
            timer(230);return;
        }
        RECT cur{};
        if(GetWindowRect(owner,&cur) && !sameRect(cur,ownerRect)) {
            if(shown){
                OffsetRect(&snap.view.bounds,cur.left-ownerRect.left,cur.top-ownerRect.top);
                dirty=true;closePanel();
            }
            ownerRect=cur;nextPoll=now;
        }
        if(shown) {
            POINT p{};GetCursorPos(&p);
            if(capture) {
                if(GetAsyncKeyState(VK_LBUTTON)&0x8000)drag(p);
                else release(p);
            }else hover(p,now);
            if(!st.notice.empty() && now>=hintUntil){st.notice.clear();dirty=true;}
            if(st.open && !st.switching && now>=nextIndex && !capture) {
                post(Task::Index);nextIndex=now+3100;
            }
        }
        if(now>=nextPoll && !capture) {
            post(Task::Poll);
            nextPoll=now+(snap.view.canScroll()?st.open && !st.switching?270:520:1300);
        }
        if(now>=nextRefresh){
            switcher.refresh();
            nextRefresh=now+(!desired.empty()?240:st.switching?900:1600);
        }
        timer(capture?16:st.active || st.open?36:90);
        repaint();
    }
    void trayPopup(){
        HMENU menu=CreatePopupMenu();if(!menu)return;
        AppendMenuW(menu,MF_STRING|MF_DISABLED,0,L"刻度   ·   对话导航");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,1,paused?L"恢复显示":L"暂停显示");
        AppendMenuW(menu,MF_STRING,2,L"退出刻度");
        POINT pt{};GetCursorPos(&pt);
        SetForegroundWindow(controller);
        int cmd=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_BOTTOMALIGN,
            pt.x,pt.y,controller,nullptr);
        DestroyMenu(menu);
        PostMessageW(controller,WM_NULL,0,0);
        if(cmd==1){paused=!paused;nextOwnerCheck=0;tick();}
        if(cmd==2)PostMessageW(controller,WM_CLOSE,0,0);
    }
    void finish(){
        timerPeriod=0; KillTimer(controller,clockId);worker.bind(nullptr);switcher.bind(nullptr);
        installTray(true);hide();
        if(panel)DestroyWindow(panel);
        if(icon)DestroyIcon(icon);
        DestroyWindow(controller);PostQuitMessage(0);
    }

    LRESULT message(HWND h,UINT msg,WPARAM w,LPARAM lp) {
        if(msg==taskbarCreated && taskbarCreated && h==controller){installTray();return 0;}
        if(h==panel){
            POINT pt{};GetCursorPos(&pt);
            switch(msg){
                case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
                case WM_NCHITTEST:{
                    POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                    return layout.hit(at).zone==Zone::None?HTTRANSPARENT:HTCLIENT;
                }
                case WM_SETCURSOR:{
                    auto hit=layout.hit(pt);
                    SetCursor(LoadCursorW(nullptr,st.dragging || hit.zone==Zone::Thumb?IDC_SIZENS:
                              hit.zone==Zone::Panel?IDC_ARROW:IDC_HAND));
                    return TRUE;
                }
                case WM_MOUSEMOVE:
                    if(capture)drag(pt);else hover(pt,GetTickCount64());
                    repaint();return 0;
                case WM_LBUTTONDOWN:press(pt);repaint();return 0;
                case WM_LBUTTONUP:release(pt);repaint();return 0;
                case WM_MBUTTONDOWN:middleButton(pt,true);return 0;
                case WM_MBUTTONUP:middleButton(pt,false);repaint();return 0;
                case WM_RBUTTONUP:secondary(pt);repaint();return 0;
                case WM_MOUSEWHEEL:wheel(pt,GET_WHEEL_DELTA_WPARAM(w));repaint();return 0;
                case WM_CANCELMODE:cancelPress();dirty=true;return 0;
                case WM_DPICHANGED:case WM_DISPLAYCHANGE:dirty=true;nextPoll=0;return 0;
                case WM_CLOSE:return 0;
            }
        } else {
            switch(msg){
                case WM_TIMER:tick();return 0;
                case resultMessage:ready();return 0;
                case deckMessage:onSessions();return 0;
                case WM_SETTINGCHANGE:case WM_THEMECHANGED:
                    if(owner){st.dark=usesDarkChrome(owner);dirty=true;}return 0;
                case trayMessage:{
                    auto kind=LOWORD(lp);
                    if(kind==WM_CONTEXTMENU || kind==NIN_SELECT || kind==NIN_KEYSELECT)trayPopup();
                    return 0;
                }
                case restoreMessage:paused=false;nextOwnerCheck=0;if(shown)notify(L"刻度已在运行");tick();return 0;
                case infoMessage:
                    // Numerical status only. Never export text, window names, or chat identity.
                    return (shown?1:0)|(owner?2:0)|(paused?4:0)|(health.byClass?8:0)|
                        (std::min(255,health.result)<<4)|(std::min(4095u,health.indexed)<<12)|
                        (std::min(127u,health.scrolls)<<24);
                case detailMessage:{
                    unsigned live=0,located=0,named=0;
                    if(shown && IsWindowVisible(panel) && stillActive(owner)) {
                        for(auto r:{layout.top,layout.middle,layout.bottom}) {
                            POINT center{(r.left+r.right)/2,(r.top+r.bottom)/2};
                            if(WindowFromPoint(center)==panel) ++live;
                        }
                        for(auto& m:snap.marks){
                            if(m.y>=0) ++located;
                            if(!m.title.empty() && m.title!=L"图片或附件") ++named;
                        }
                    }
                    return live|(std::min(located,4095u)<<2)|(std::min(named,4095u)<<14);
                }
                case sessionsInfo:{
                    auto r=layout.badge;
                    POINT center{(r.left+r.right)/2,(r.top+r.bottom)/2};
                    bool inFront=shown && !IsRectEmpty(&r) && stillActive(owner) && WindowFromPoint(center)==panel;
                    return (inFront?1u:0u)|(handler?2u:0u)|(!deck.current.empty()?4u:0u)|
                           (!deck.previous.empty()?8u:0u)|(std::min(4095,deck.active)<<4)|
                           (std::min(255u,unsigned(deck.rows.size()))<<16)|(unsigned(deck.error&15)<<24);
                }
                case projectInfo:{
                    auto selected=deck.get(deck.current);
                    unsigned count=0;
                    for(const auto& row:deck.rows)if(!row.folder.root.empty())++count;
                    return std::min(4095u,unsigned(deck.projects.size())) |
                        (std::min(4095u,count)<<12) |
                        (selected && !selected->folder.root.empty()?1u<<24:0) |
                        (selected && selected->folder.custom?1u<<25:0);
                }
                case WM_CLOSE:finish();return 0;
                case WM_ENDSESSION:if(w)finish();return 0;
            }
        }
        return DefWindowProcW(h,msg,w,lp);
    }
    static LRESULT CALLBACK route(HWND h,UINT m,WPARAM wp,LPARAM lp){
        auto self=reinterpret_cast<Desktop*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(m==WM_NCCREATE) {
            self=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        return self?self->message(h,m,wp,lp):DefWindowProcW(h,m,wp,lp);
    }
    int run(HINSTANCE inst){
        module=inst;
        WNDCLASSW wc{};wc.hInstance=module;wc.lpfnWndProc=route;
        wc.lpszClassName=controlClass;
        if(!RegisterClassW(&wc))return 2;
        wc.lpszClassName=overlayClass;
        if(!RegisterClassW(&wc))return 3;
        controller=CreateWindowExW(WS_EX_TOOLWINDOW,controlClass,program,WS_POPUP,
            0,0,0,0,nullptr,nullptr,module,this);
        panel=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TOPMOST,
            overlayClass,L"刻度 · 对话导航",WS_POPUP,0,0,1,1,nullptr,nullptr,module,this);
        if(!controller || !panel)return 4;
        taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
        icon=static_cast<HICON>(LoadImageW(inst,MAKEINTRESOURCEW(101),IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
        installTray();
        worker.start(controller);switcher.start(controller);timer(100);tick();
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
        worker.stop();switcher.finish();
        return 0;
    }
};

int status(HWND h) {
    DWORD_PTR value=0,details=0,chats=0,projects=0;
    if(!h || !SendMessageTimeoutW(h,infoMessage,0,0,SMTO_ABORTIFHUNG,1000,&value))return 1;
    SendMessageTimeoutW(h,detailMessage,0,0,SMTO_ABORTIFHUNG,1000,&details);
    SendMessageTimeoutW(h,sessionsInfo,0,0,SMTO_ABORTIFHUNG,1000,&chats);
    SendMessageTimeoutW(h,projectInfo,0,0,SMTO_ABORTIFHUNG,1000,&projects);
    auto z=uint32_t(value);
    auto q=uint32_t(details);
    auto c=uint32_t(chats);
    auto p=uint32_t(projects);
    char s[420]{};
    int n=sprintf_s(s,"visible=%u attached=%u paused=%u named=%u state=%u prompts=%u candidates=%u controls=%u anchors=%u titles=%u badge=%u links=%u current=%u previous=%u active=%u list=%u error=%u projects=%u bound=%u here=%u custom=%u\r\n",
        z&1,(z>>1)&1,(z>>2)&1,(z>>3)&1,(z>>4)&255,(z>>12)&4095,(z>>24)&127,q&3,(q>>2)&4095,(q>>14)&4095,
        c&1,(c>>1)&1,(c>>2)&1,(c>>3)&1,(c>>4)&4095,(c>>16)&255,(c>>24)&15,
        p&4095,(p>>12)&4095,(p>>24)&1,(p>>25)&1);
    DWORD done=0;WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),s,DWORD(n),&done,nullptr);
    return 0;
}
}
int WINAPI wWinMain(HINSTANCE module,HINSTANCE,PWSTR args,int) {
    using namespace kedu;
    HWND old=FindWindowW(controlClass,program);
    if(!wcscmp(args,L"--status")) return status(old);
    if(!wcscmp(args,L"--exit")) {
        if(old) PostMessageW(old,WM_CLOSE,0,0);
        return old?0:1;
    }
    HANDLE single=CreateMutexW(nullptr,FALSE,L"Local\\Kedu.Navigation.x64.109");
    if(!single)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        if(old)PostMessageW(old,restoreMessage,0,0);
        CloseHandle(single);return 0;
    }
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput startup;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok){CloseHandle(single);return 2;}
    int result=0;
    { Desktop ui;result=ui.run(module); }
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(single);
    return result;
}
