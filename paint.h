#pragma once
#include "common.h"
#include "sessions.h"
#include <objidl.h>
#include <gdiplus.h>

namespace kedu {
enum class Zone { None, Top, Menu, Bottom, Return, Row, Thumb, Panel, Badge, Session,
                  Project, Choice, CancelChoice };
struct Hit {
    Zone zone=Zone::None;
    int row=-1;
    bool operator==(const Hit& b) const { return zone==b.zone && row==b.row; }
    bool operator!=(const Hit& b) const { return !(*this==b); }
};
struct Style {
    Hit hot;
    bool open=false, switching=false, dragging=false, hint=false, dark=false, active=false;
    int start=0;
    double dragPercent=0;
    wstring notice;
    wstring choosing;
    int savedStart=0;
    int choices(const Deck& d)const{
        auto row=d.get(choosing);
        if(!row || row->folder.native)return 0;
        return int(d.projects.size())+(row->folder.custom?1:0);
    }
};
// Keep the switch target still when the next conversation is short or
// the client is loading it. Store geometry only, relative to the window.
struct ChatArea {
    RECT outer{}, viewport{};
    RECT whenShort(RECT window,RECT client)const{
        if(IsRectEmpty(&viewport) || width(outer)!=width(window) || height(outer)!=height(window))
            return client;
        RECT moved=viewport,clipped{};
        OffsetRect(&moved,window.left-outer.left,window.top-outer.top);
        if(IntersectRect(&clipped,&moved,&client) && width(clipped)>0 && height(clipped)>0)return clipped;
        return client;
    }
};
struct Layout {
    double scale=1;
    RECT frame{}, bar{}, top{}, middle{}, bottom{}, panel{}, back{}, gutter{}, thumb{}, tip{}, badge{},subhead{};
    bool sessions=false,picking=false;
    vector<RECT> rows,actions;
    int start=0;
    wstring label;
    Hit hit(POINT pt) const;
};
Layout arrange(const Snapshot& snap,RECT work,double scale,const Style& style,const Deck& deck={});
void draw(Gdiplus::Graphics& canvas,const Layout& l,const Snapshot& snap,const Style& st,const Deck& deck={});
void drawIcon(Gdiplus::Graphics& canvas,int size);
}
