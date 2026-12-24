#pragma once
#include "paint.h"

namespace kedu {
using Tick=ULONGLONG;
// Pointer state is independent of UI Automation and window ownership. This
// lets the very same gestures drive the local test conversation.
struct Controls {
    Snapshot snap;
    Deck deck;
    Style st;
    Layout layout;
    double scale=1.;
    bool dirty=false,menuBlocked=false;
    bool capture=false,thumbDrag=false,firstSeek=false;
    int thumbOffset=0,delta=0;
    uint64_t pressedId=0;
    wstring pressedChat;
    Affiliation downFolder{};
    wstring pressedProject;
    wstring middleChat;
    Affiliation middleFolder{};
    Hit down{};
    POINT pressed{};
    double dragStart=0;
    Tick hoverAt=0,leaveAt=0,hintUntil=0,nextPoll=0,nextIndex=0;
    bool openedAfterClick=false;
    virtual ~Controls() = default;
    virtual void post(Task t,uint64_t id=0,double pct=0,bool begin=true,bool transient=false)=0;
    virtual bool canHandle() const=0;
    virtual void capturePointer(bool) {}
    virtual void selectChat(const wstring&) {}
    virtual void newHere(const Session&) {}
    virtual void associate(const Session&,const wstring&) {}

    void notify(const wchar_t* msg,int duration=1200) {
        st.notice=msg;hintUntil=GetTickCount64()+duration;dirty=true;
    }
    void closePanel() {
        if(st.open){st.open=false;st.switching=false;dirty=true;}
        st.choosing.clear();
        if(st.hot.zone==Zone::Menu || st.hot.zone==Zone::Badge) menuBlocked=true;
        leaveAt=0;openedAfterClick=false;
    }
    void cancelPress() {
        capture=thumbDrag=st.dragging=false;down={};pressedId=0;pressedChat.clear();downFolder={};pressedProject.clear();
        middleChat.clear();middleFolder={};
        capturePointer(false);
    }
    void travel(Task t,uint64_t id=0) {
        if(t==Task::Back && !snap.returnable){notify(L"跳转后可右键返回");return;}
        closePanel();st.hint=false;st.notice.clear();dirty=true;
        post(t,id);
        nextPoll=GetTickCount64()+340;
    }
    void centerList(){
        int maxRows=std::clamp((height(snap.view.bounds)-units(scale,57))/std::max(1,units(scale,35)),1,7);
        st.start=listStart(int(snap.marks.size()),maxRows,snap.current);
    }
    void openList(bool click=false) {
        if(st.open && !st.switching) {if(click)openedAfterClick=true;return;}
        st.switching=false;
        st.choosing.clear();
        centerList();st.open=true;st.notice.clear();st.hint=false;dirty=true;
        openedAfterClick=click;leaveAt=0;
        post(Task::Index);
        nextIndex=GetTickCount64()+2300;
    }
    void openChats(bool click=false){
        if(!deck.show())return;
        if(st.open && st.switching){ if(click){openedAfterClick=true;backToChats();}return; }
        st.choosing.clear();
        st.open=true;st.switching=true;st.hint=false;st.start=0;
        st.notice.clear();openedAfterClick=click;leaveAt=0;dirty=true;
    }
    void switchTo(wstring id) {
        if(!canHandle() || id.empty() || !deck.get(id))return;
        closePanel();st.notice.clear();st.hint=false;dirty=true;
        if(id!=deck.current)selectChat(id);
    }
    void chooseFor(const Session& chat){
        if(chat.folder.native){
            if(chat.folder.root.empty()){closePanel();notify(L"项目目录不可用");}
            return;
        }
        if(deck.projects.empty() && !chat.folder.custom){closePanel();notify(L"尚无本地项目");return;}
        st.choosing=chat.id;st.savedStart=layout.start;st.start=0;st.hot={};
        openedAfterClick=true;leaveAt=0;dirty=true;
    }
    void backToChats(){
        if(st.choosing.empty())return;
        st.choosing.clear();st.start=st.savedStart;st.hot={};leaveAt=0;dirty=true;
    }
    int itemCount()const{
        return layout.picking?st.choices(deck):st.switching?int(deck.rows.size()):int(snap.marks.size());
    }
    void projectAction(const Session& row){
        if(row.folder.root.empty()){openChats(true);chooseFor(row);return;}
        closePanel();st.notice.clear();st.hint=false;dirty=true;
        newHere(row);
    }
    // A direct single click for the current project, even when many tasks
    // are running. Never reuse the press if the client changed views.
    void middleButton(POINT pt,bool downNow){
        auto row=deck.get(deck.current);
        if(!canHandle() || capture || !inside(layout.badge,pt) || !row){
            middleChat.clear();middleFolder={};return;
        }
        if(downNow){middleChat=row->id;middleFolder=row->folder;return;}
        bool same=middleChat==row->id && middleFolder==row->folder;
        middleChat.clear();middleFolder={};
        if(same)projectAction(*row);
    }
    void secondary(POINT pt) {
        if(!canHandle() || capture)return;
        auto hit=layout.hit(pt);
        if(layout.picking && inside(layout.panel,pt)){backToChats();return;}
        if(hit.zone==Zone::Project && hit.row>=0 && hit.row<int(deck.rows.size())){
            chooseFor(deck.rows[hit.row]);return;
        }
        if(inside(layout.badge,pt) || (st.switching && inside(layout.panel,pt))) {
            if(deck.get(deck.previous))switchTo(deck.previous);
            else openChats(true);
        }else{closePanel();travel(Task::Back);}
    }
    void hover(POINT pt,Tick now) {
        auto hit=layout.hit(pt);
        if(hit!=st.hot){
            st.hot=hit;hoverAt=now;st.hint=false;dirty=true;delta=0;
            menuBlocked=false;
        }
        bool active=hit.zone!=Zone::None;
        if(st.active!=active){st.active=active;dirty=true;}
        if(st.open){
            RECT bridge=layout.panel;
            if(!IsRectEmpty(&bridge)){bridge.right=(st.switching?layout.badge.left:layout.bar.left)+2;InflateRect(&bridge,4,3);}
            if(inside(bridge,pt) || hit.zone==(st.switching?Zone::Badge:Zone::Menu))leaveAt=0;
            else {
                if(!leaveAt)leaveAt=now;
                if(now-leaveAt>Tick(openedAfterClick?360:185)) closePanel();
            }
        }
        if(!menuBlocked && now-hoverAt>=145){
            if(hit.zone==Zone::Menu && (!st.open || st.switching))openList();
            if(hit.zone==Zone::Badge && (!st.open || !st.switching))openChats();
        }
        if(!st.hint && !st.open && (hit.zone==Zone::Top || hit.zone==Zone::Bottom) && now-hoverAt>=270) {
            st.hint=true;dirty=true;
        }
    }
    void moveThumb(POINT pt){
        auto track=layout.gutter;
        int distance=height(track)-height(layout.thumb);
        if(distance<=0)return;
        double fraction=double(pt.y-track.top-thumbOffset)/distance;
        int n=std::max(0,itemCount()-int(layout.rows.size()));
        int pos=std::clamp(pixel(fraction*n),0,n);
        if(pos!=st.start){st.start=pos;dirty=true;}
    }
    void drag(POINT pt) {
        if(thumbDrag){moveThumb(pt);return;}
        if(down.zone!=Zone::Menu)return;
        int dy=pt.y-pressed.y;
        if(!st.dragging && std::abs(dy)<units(scale,5))return;
        if(!st.dragging){
            closePanel();st.dragging=true;st.notice.clear();firstSeek=true;
        }
        double len=std::max(1.,std::min(225*scale,height(snap.view.bounds)*.41));
        double pct=limit(dragStart+100*dy/len);
        if(!firstSeek && std::abs(pct-st.dragPercent)<0.12)return;
        st.dragPercent=pct;dirty=true;
        post(Task::Seek,0,pct,firstSeek,true);
        firstSeek=false;
    }
    void press(POINT pt) {
        if(!canHandle())return;
        down=layout.hit(pt);
        if(down.zone==Zone::None || down.zone==Zone::Panel)return;
        if(down.zone==Zone::Row && down.row<int(snap.marks.size()))pressedId=snap.marks[down.row].id;
        if(down.zone==Zone::Session && down.row<int(deck.rows.size()))pressedChat=deck.rows[down.row].id;
        if(down.zone==Zone::Project && down.row>=0 && down.row<int(deck.rows.size())){
            auto& row=deck.rows[down.row];pressedChat=row.id;downFolder=row.folder;
        }
        if(down.zone==Zone::Choice){
            auto row=deck.get(st.choosing);
            if(!row)return;
            pressedChat=row->id;downFolder=row->folder;
            if(down.row>=0 && down.row<int(deck.projects.size()))pressedProject=deck.projects[down.row].id;
        }
        if(down.zone==Zone::Badge)pressedChat=deck.shortcut();
        capture=true; pressed=pt;dragStart=snap.view.percent;capturePointer(true);
        if(down.zone==Zone::Thumb){
            thumbDrag=true;
            thumbOffset=inside(layout.thumb,pt)?pt.y-layout.thumb.top:height(layout.thumb)/2;
            moveThumb(pt);
        }
    }
    void release(POINT pt){
        if(!capture)return;
        auto old=down;
        auto id=pressedId;
        auto chat=pressedChat;
        auto folder=downFolder;auto project=pressedProject;
        bool moved=thumbDrag || st.dragging;
        bool scrub=st.dragging;
        if(scrub)drag(pt);
        auto hit=layout.hit(pt);
        cancelPress();dirty=true;
        if(scrub){
            post(Task::Seek,0,st.dragPercent,false,false);
            menuBlocked=true;hoverAt=GetTickCount64();return;
        }
        if(moved || old!=hit || !canHandle())return;
        switch(old.zone){
            case Zone::Top:travel(Task::Start);break;
            case Zone::Menu:openList(true);break;
            case Zone::Bottom:travel(Task::End);break;
            case Zone::Return:travel(Task::Back);break;
            case Zone::Row:if(id)travel(Task::Go,id);break;
            case Zone::Session:
                if(hit.row>=0 && hit.row<int(deck.rows.size()) && deck.rows[hit.row].id==chat)
                    switchTo(chat);
                break;
            case Zone::Project:
                if(hit.row>=0 && hit.row<int(deck.rows.size())){
                    const auto& row=deck.rows[hit.row];
                    if(row.id!=chat || !(folder==row.folder))break;
                    projectAction(row);
                }
                break;
            case Zone::CancelChoice:backToChats();break;
            case Zone::Choice:{
                auto row=deck.get(chat);
                if(!row || st.choosing!=chat || row->folder.native || !(folder==row->folder))break;
                if(project.empty()){
                    if(!row->folder.custom || hit.row!=int(deck.projects.size()))break;
                }else if(hit.row<0 || hit.row>=int(deck.projects.size()) ||
                         deck.projects[hit.row].id!=project)break;
                backToChats();
                associate(*row,project);
                break;
            }
            case Zone::Badge:
                if(!chat.empty() && chat==deck.shortcut())switchTo(chat);
                else openChats(true);
                break;
            default:break;
        }
    }
    void wheel(POINT pt,int amount) {
        if(!canHandle() || capture)return;
        delta+=amount;
        int count=delta/WHEEL_DELTA;
        if(!count)return;
        delta%=WHEEL_DELTA;
        if(st.open && inside(layout.panel,pt)) {
            int size=itemCount();
            st.start=firstVisible(layout.start,size,int(layout.rows.size()),-count*3);
            dirty=true;
        }else if(inside(layout.badge,pt)) {
            openChats();
        }else if(inside(layout.bar,pt)) {
            travel(count>0?Task::Previous:Task::Next);
        }
    }
};
}
