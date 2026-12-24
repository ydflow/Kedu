#include "paint.h"
#include <cwchar>

namespace kedu {
using namespace Gdiplus;
namespace {
RECT box(int x,int y,int w,int h) {return RECT{x,y,x+w,y+h};}
RECT inset(RECT r,int n){InflateRect(&r,-n,-n);return r;}
void include(RECT& dst,RECT r) { RECT t{};UnionRect(&t,&dst,&r);dst=t;}
int centerY(RECT r) {return (r.top+r.bottom)/2;}
int centerX(RECT r) {return (r.left+r.right)/2;}
Color ink(bool dark,UINT light,UINT night,BYTE opacity=255) {
    return Color((dark?night:light)|(UINT(opacity)<<24));
}
void roundPath(GraphicsPath& p,REAL x,REAL y,REAL w,REAL h,REAL r) {
    REAL d=std::min({r*2,w,h});
    if(d<0.2f){p.AddRectangle(RectF(x,y,w,h));return;}
    p.AddArc(x,y,d,d,180,90);
    p.AddArc(x+w-d,y,d,d,270,90);
    p.AddArc(x+w-d,y+h-d,d,d,0,90);
    p.AddArc(x,y+h-d,d,d,90,90);
    p.CloseFigure();
}
void round(Graphics& g,RECT r,REAL radius,Color color) {
    if(IsRectEmpty(&r))return;
    GraphicsPath p;
    roundPath(p,REAL(r.left),REAL(r.top),REAL(width(r)),REAL(height(r)),radius);
    SolidBrush brush(color); g.FillPath(&brush,&p);
}
void floating(Graphics& g,RECT r,REAL rad,double scale,bool dark, bool faint=false) {
    int spread=units(scale,9);
    for(int s=spread;s>=1;--s) {
        auto shadow=inset(r,-s);
        OffsetRect(&shadow,0,units(scale,2));
        double t=1.-s/(spread+1.);
        BYTE alpha=BYTE(std::max(1.,(faint?5:10)*t*t/scale));
        round(g,shadow,rad+s,Color(alpha,8,16,20));
    }
    round(g,r,rad,ink(dark,0xDCE1E2,0x515455,faint?195:252));
    round(g,inset(r,1),rad-1,ink(dark,0xFFFFFF,0x262829,faint?245:255));
}
void label(Graphics& g,RECT r,const wstring& str,REAL size,Color c,
           StringAlignment align=StringAlignmentNear,bool bold=false,bool number=false) {
    Font f(number?L"Segoe UI":L"Microsoft YaHei UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(c);StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetAlignment(align);fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap|StringFormatFlagsLineLimit);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    RectF area(REAL(r.left),REAL(r.top),REAL(width(r)),REAL(height(r)));
    g.DrawString(str.c_str(),int(str.size()),&f,area,&fmt,&brush);
}
void arrow(Graphics& g,RECT rect,bool top,double scale,Color c) {
    REAL x=REAL(centerX(rect)),y=REAL(centerY(rect)),s=REAL(scale),dir=top?1.f:-1.f;
    Pen p(c,1.6f*s);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);p.SetLineJoin(LineJoinRound);
    auto line=[&](float x1,float y1,float x2,float y2){
        g.DrawLine(&p,x+x1*s,y+y1*s*dir,x+x2*s,y+y2*s*dir);
    };
    line(-5,-5.4f,5,-5.4f);
    line(-4.6f,2.2f,0,-2.1f);line(0,-2.1f,4.6f,2.2f);
    line(0,-1.6f,0,6);
}
void bars(Graphics& g,RECT rect,double scale,Color c,Color active) {
    float x=float(centerX(rect)),y=float(centerY(rect)),s=float(scale);
    for(int i=-1;i<=1;++i) {
        Pen pen(i?c:active,1.8f*s);
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        g.DrawLine(&pen,x-(i?3.2f:6.2f)*s,y+4.4f*s*i,x+6.2f*s,y+4.4f*s*i);
    }
}
}

Hit Layout::hit(POINT pt) const {
    if(inside(badge,pt))return {Zone::Badge};
    if(inside(top,pt))return {Zone::Top};
    if(inside(middle,pt))return {Zone::Menu};
    if(inside(bottom,pt))return {Zone::Bottom};
    if(inside(back,pt))return {picking?Zone::CancelChoice:Zone::Return};
    if(inside(gutter,pt))return {Zone::Thumb};
    for(int i=0;i<int(actions.size());++i) if(inside(actions[i],pt))return {Zone::Project,start+i};
    for(int i=0;i<int(rows.size());++i) if(inside(rows[i],pt))return {picking?Zone::Choice:sessions?Zone::Session:Zone::Row,start+i};
    if(inside(panel,pt))return {Zone::Panel};
    return {};
}
Layout arrange(const Snapshot& snap,RECT work,double scale,const Style& style,const Deck& deck) {
    Layout l;l.scale=scale;
    auto u=[&](double n){return units(scale,n);};
    RECT area{};
    if(!IntersectRect(&area,&work,&snap.view.bounds))return l;
    if(width(area)<u(138) || height(area)<u(114))return l;
    int w=u(32),h=u(106);
    bool rail=snap.view.canScroll();
    bool activity=deck.show();
    int y=centerY(area)-h/2;
    int x=area.right-u(16)-w;
    if(activity) {
        int by=std::max(int(area.top)+u(6),y-u(41));
        if(rail && height(area)<u(156))l.badge=box(x-w-u(8),y,w,w);
        else {
            l.badge=box(x,by,w,w);
            if(rail)y=std::max(y,by+u(40));
        }
        l.frame=l.badge;
    }
    if(rail){
        l.bar=box(x,y,w,h);
        l.top=box(x,y,w,u(36));
        l.middle=box(x,l.top.bottom,w,u(34));
        l.bottom=box(x,l.middle.bottom,w,l.bar.bottom-l.middle.bottom);
        include(l.frame,l.bar);
    }
    int gap=u(8),maxwidth=x-gap-area.left-u(9);
    auto count=int(snap.marks.size());
    if(style.open && style.switching && activity){
        l.picking=style.choices(deck)>0;
        int n=l.picking?style.choices(deck):int(deck.rows.size());
        int row=u(l.picking?48:56), header=u(38), pad=u(7);
        int extra=!l.picking && deck.active>0 && deck.active<n ? u(28):0;
        int phMax=height(work)-u(32);
        int page=std::clamp((phMax-header-pad-extra)/row,1,std::min(6,n));
        int pw=std::min(u(316),int(l.badge.left-work.left)-gap-u(12));
        if (pw>=u(150) && phMax>=row+header+pad+extra) {
            int ph=header+page*row+pad+extra;
            int px=l.badge.left-gap-pw;
            int py=std::clamp(int(l.badge.top)-u(14)-row*(std::min(page,3)-1)/2,
                              int(work.top)+u(14),int(work.bottom)-ph-u(14));
            l.sessions=true;
            l.panel=box(px,py,pw,ph);
            if(l.picking)l.back=box(px+pad,py+u(3),u(104),u(32));
            include(l.frame,l.panel);
            l.start=std::clamp(style.start,0,n-page);
            int right=n>page?u(13):pad;
            int ry=py+header;
            for(int i=0;i<page;++i) {
                if(i && i+l.start==deck.active && extra){
                    l.subhead=box(px+u(15),ry,pw-u(30),extra);
                    ry+=extra;
                }
                l.rows.push_back(box(px+pad,ry,pw-pad-right,row));
                if(!l.picking){
                    auto& entry=deck.rows[l.start+i];
                    const bool empty=entry.folder.root.empty();
                    auto name=empty?wstring(L"选择项目"):entry.project;
                    double span=29;
                    for(auto ch:name)span+=ch<=127?7.5:12.5;
                    auto& line=l.rows.back();
                    int room=width(line)-u(31);
                    int reserved=std::min(room/2,u(12*int(stateLabel(entry,deck.now).size())+4));
                    int chip=std::min(room-reserved-u(7),std::max(u(60),u(span)));
                    RECT areaChip=box(line.left+u(19),ry+u(29),chip,u(23));
                    l.actions.push_back(areaChip);
                }
                ry+=row;
            }
            if(extra && IsRectEmpty(&l.subhead)) l.panel.bottom-=extra;
            if(n>page){
                l.gutter=box(px+pw-right,py+header,right,ry-py-header);
                int th=std::max(u(20),height(l.gutter)*page/n);
                int ty=l.gutter.top+(height(l.gutter)-th)*l.start/(n-page);
                l.thumb=box(l.gutter.left+u(4),ty,std::max(3,u(3)),th);
            }
        }
    } else if(rail && style.open && !style.dragging && (count || snap.returnable) && maxwidth>u(122)) {
        int row=u(35),header=u(37),pad=u(6);
        int room=std::max(0,height(area)-u(14)-header-pad);
        int page=std::min({7,count,room/row});
        int pw=std::min(u(303),maxwidth);
        int ph=header+page*row+pad;
        int px=x-gap-pw,py=centerY(area)-ph/2;
        l.panel=box(px,py,pw,ph);
        include(l.frame,l.panel);
        l.start=std::clamp(style.start,0,std::max(0,count-page));
        if (snap.returnable) l.back=box(px+pw-u(90),py+u(3),u(81),header-u(5));
        int right=count>page ? u(12):pad;
        for (int i=0;i<page;i++) l.rows.push_back(box(px+pad,py+header+i*row,pw-pad-right,row));
        if (count>page && page>0) {
            l.gutter=box(px+pw-right,py+header,right,row*page);
            int th=std::max(u(18),height(l.gutter)*page/count);
            int ty=l.gutter.top+(height(l.gutter)-th)*l.start/(count-page);
            l.thumb=box(l.gutter.left+u(4),ty,std::max(3,u(3)),th);
        }
    }
    bool notice=!style.notice.empty();
    RECT anchor=rail?l.middle:l.badge;
    if(notice) l.label=style.notice;
    else if(style.dragging) l.label=std::to_wstring(pixel(limit(style.dragPercent)))+L"%";
    else if(style.hint && style.hot.zone==Zone::Top) {l.label=L"回到开头";anchor=l.top;}
    else if(style.hint && style.hot.zone==Zone::Bottom) {l.label=L"回到最新";anchor=l.bottom;}
    else if(rail && style.open && !style.switching && !count && !snap.returnable) l.label=L"按住拖动定位";
    if (!l.label.empty() && IsRectEmpty(&l.panel)) {
        int total=style.dragging ? u(66) : u(22+13*int(l.label.size()));
        int tw=std::min(maxwidth,total),th=u(31);
        l.tip=box(x-gap-tw,centerY(anchor)-th/2,tw,th);
        include(l.frame,l.tip);
    }
    InflateRect(&l.frame,u(12),u(13));
    return l;
}

void draw(Graphics& canvas,const Layout& l,const Snapshot& snap,const Style& st,const Deck& deck) {
    auto saved=canvas.Save();
    canvas.SetSmoothingMode(SmoothingModeAntiAlias);
    canvas.SetPixelOffsetMode(PixelOffsetModeHalf);
    canvas.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    auto u=[&](double n){return units(l.scale,n);};
    const bool d=st.dark;
    float s=float(l.scale);
    Color normal=ink(d,0x596165,0xCFD2D4);
    Color faded=ink(d,0xA4ADB0,0x777C7F);
    Color active=ink(d,0x007D70,0x55D6BC);
    Color activeBg=ink(d,0xE7F6F2,0x1B443D);
    Color hover=ink(d,0xF0F2F3,0x383B3D);
    Color text=ink(d,0x22292C,0xEFF2F3);
    Color muted=ink(d,0x70787B,0xA5ADB1);
    Color waiting=ink(d,0xA65A0A,0xFFBA70);
    Color recent=ink(d,0x2B70D0,0x7DB1FF);
    bool navOpen=st.open && !st.switching;
    if(!IsRectEmpty(&l.badge)) {
        auto b=l.badge;
        bool focus=st.hot.zone==Zone::Badge || st.switching;
        Color live=deck.waiting>0?waiting:active;
        floating(canvas,b,width(b)*.5f,l.scale,d,!focus);
        if(focus)round(canvas,inset(b,u(2)),15*s,activeBg);
        int cx=centerX(b),cy=centerY(b);
        if(deck.active>0) {
            Pen tone(live,2*s); tone.SetStartCap(LineCapRound);tone.SetEndCap(LineCapRound);
            REAL r=11*s;
            canvas.DrawArc(&tone,cx-r,cy-r,2*r,2*r,-39.f,289.f);
            round(canvas,box(cx+u(3.4),cy-u(11.5),u(3.2),u(3.2)),2*s,live);
            wstring labelCount=deck.active>99?L"99+":std::to_wstring(deck.active);
            label(canvas,b,labelCount,(deck.active>99?9.5f:deck.active>9?11.5f:13.5f)*s,live,StringAlignmentCenter,true,true);
        }else{
            Pen stack(focus?active:normal,s*1.6f);
            GraphicsPath front,outer;
            roundPath(outer,cx-4*s,cy-7*s,11*s,11*s,2.6f*s);
            roundPath(front,cx-7*s,cy-4*s,11*s,11*s,2.6f*s);
            canvas.DrawPath(&stack,&outer);
            SolidBrush filler(focus?activeBg:ink(d,0xFFFFFF,0x262829));
            canvas.FillPath(&filler,&front);canvas.DrawPath(&stack,&front);
        }
        if(deck.attention()){
            int diam=u(8);
            auto spot=box(b.right-u(8),b.top,diam,diam);
            round(canvas,inset(spot,-u(1.3)),6*s,ink(d,0xFFFFFF,0x262829));
            round(canvas,spot,5*s,recent);
        }
    }
    if(!IsRectEmpty(&l.bar)) {
    floating(canvas,l.bar,width(l.bar)*.5f,l.scale,d,!st.active && !navOpen);
    if(st.hot.zone==Zone::Top || st.hot.zone==Zone::Bottom || st.hot.zone==Zone::Menu || navOpen || st.dragging) {
        RECT a=navOpen || st.dragging?l.middle :st.hot.zone==Zone::Top?l.top:st.hot.zone==Zone::Bottom?l.bottom:l.middle;
        int dim=u(26); round(canvas,box(centerX(a)-dim/2,centerY(a)-dim/2,dim,dim),dim*.5f,activeBg);
    }
    bool isHome=snap.view.offset()<2;
    bool isEnd=snap.view.range()-snap.view.offset()<2;
    arrow(canvas,l.top,true,s,st.hot.zone==Zone::Top?active:isHome?faded:normal);
    bars(canvas,l.middle,s,(navOpen || st.dragging || st.hot.zone==Zone::Menu)?active:normal,active);
    arrow(canvas,l.bottom,false,s,st.hot.zone==Zone::Bottom?active:isEnd?faded:normal);
    }
    if(l.picking && l.sessions && !IsRectEmpty(&l.panel)) {
        auto p=l.panel;
        floating(canvas,p,14*s,l.scale,d);
        auto* session=deck.get(st.choosing);
        if(st.hot.zone==Zone::CancelChoice)round(canvas,l.back,8*s,hover);
        label(canvas,l.back,L"‹   选择项目",13*s,active,StringAlignmentCenter,true);
        if(width(p)>=u(242)){
            auto head=box(p.left+u(112),p.top+u(1),width(p)-u(127),u(36));
            label(canvas,head,L"仅在刻度中关联",12*s,muted,StringAlignmentFar);
        }
        int idx=l.start;
        for(auto row:l.rows){
            bool high=st.hot.zone==Zone::Choice && st.hot.row==idx;
            if(idx==int(deck.projects.size())){
                if(high)round(canvas,inset(row,1),9*s,hover);
                label(canvas,inset(row,u(9)),L"恢复自动归属",13*s,muted);
                break;
            }
            auto& item=deck.projects[idx];
            bool picked=session && item.id==session->folder.key;
            if(picked || high)round(canvas,inset(row,1),9*s,picked?activeBg:hover);
            auto name=box(row.left+u(10),row.top+u(3),width(row)-u(20),u(22));
            auto detail=box(row.left+u(10),row.top+u(24),width(row)-u(20),u(20));
            if(picked){
                label(canvas,name,L"已选",12*s,active,StringAlignmentFar);
                name.right-=u(32);
            }
            label(canvas,name,item.name,14*s,picked?active:text);
            if(!item.roots.empty())label(canvas,detail,item.roots.front(),11.6f*s,muted);
            ++idx;
        }
        if(!IsRectEmpty(&l.thumb))round(canvas,l.thumb,2*s,st.hot.zone==Zone::Thumb?active:ink(d,0xCED4D6,0x646A6E));
    } else if(l.sessions && !IsRectEmpty(&l.panel)) {
        auto p=l.panel;
        floating(canvas,p,14*s,l.scale,d);
        auto head=box(p.left+u(15),p.top+u(2),width(p)-u(30),u(34));
        bool running=l.start<deck.active;
        wstring header=running?L"运行中  "+std::to_wstring(deck.active):L"最近会话";
        label(canvas,head,header,13*s,running?active:normal,StringAlignmentNear,true);
        if(width(p)>=u(252)) {
            wstring help=!deck.shortcut().empty()?L"点击数字直接切换":!deck.previous.empty()?L"右键回到上个会话":L"";
            if(st.hot.zone==Zone::Project && st.hot.row>=0 && st.hot.row<int(deck.rows.size())){
                auto& folder=deck.rows[st.hot.row].folder;
                if(folder.root.empty())help=folder.native?L"目录不可用":L"为此会话选择项目";
                else help=folder.native?L"在项目中新建会话":L"点击新建 · 右键换项目";
            }
            label(canvas,head,help,12*s,muted,StringAlignmentFar);
        }
        if(!IsRectEmpty(&l.subhead))label(canvas,l.subhead,L"最近会话",12*s,muted);
        int idx=l.start;
        for(auto row:l.rows){
            if(idx>=int(deck.rows.size()))break;
            const auto& item=deck.rows[idx];
            bool selected=item.id==deck.current;
            bool high=st.hot.zone==Zone::Session && st.hot.row==idx;
            if(selected || high)round(canvas,inset(row,1),9*s,high && !selected?hover:activeBg);
            Color point=item.phase==Phase::Waiting?waiting:item.live()?active:
                item.unread && item.justEnded(deck.now)?recent:ink(d,0xC3CBCD,0x676E73);
            int cy=row.top+u(16);
            round(canvas,box(row.left+u(9),cy-u(3),u(6),u(6)),4*s,point);
            auto titleRow=box(row.left+u(23),row.top+u(4),width(row)-u(31),u(23));
            auto meta=box(row.left+u(23),row.top+u(30),width(row)-u(31),u(21));
            if(selected || (item.id==deck.previous && !item.live())){
                label(canvas,titleRow,selected?L"当前":L"上一个",12*s,selected?active:muted,StringAlignmentFar);
                titleRow.right-=u(selected?37:49);
            }
            label(canvas,titleRow,item.title,14*s,selected?active:text);
            wstring info=stateLabel(item,deck.now);
            int span=std::min(width(meta)/2,u(12*int(info.size())+4));
            RECT time=meta;time.left=meta.right-span;
            RECT chip=l.actions[idx-l.start];
            bool enabled=!item.folder.root.empty(),pick=!enabled && !item.folder.native;
            bool hoverChip=st.hot.zone==Zone::Project && st.hot.row==idx;
            Color tone=hoverChip || selected?active:ink(d,0x246D65,0xA4D8CE);
            if(hoverChip && (enabled || pick))round(canvas,chip,6*s,selected?ink(d,0xCCEEE7,0x255B51):activeBg);
            RECT projectName=chip;projectName.left+=u(4);
            if(enabled){
                float cx=float(chip.left+u(10)),y=float(centerY(chip));
                Pen plus(tone,1.45f*s);
                plus.SetStartCap(LineCapRound);plus.SetEndCap(LineCapRound);
                canvas.DrawLine(&plus,cx-4*s,y,cx+4*s,y);
                canvas.DrawLine(&plus,cx,y-4*s,cx,y+4*s);
                projectName.left+=u(17);
            }
            label(canvas,projectName,enabled?item.project:pick?L"选择项目  ›":L"目录不可用",12*s,enabled || hoverChip?tone:muted);
            Color stat=item.phase==Phase::Waiting || (item.justEnded(deck.now) && item.phase==Phase::Failed)
                ?waiting:item.live()?active:muted;
            label(canvas,time,info,12*s,stat,StringAlignmentFar);
            ++idx;
        }
        if(!IsRectEmpty(&l.thumb)) round(canvas,l.thumb,2*s,st.hot.zone==Zone::Thumb?active:ink(d,0xCED4D6,0x646A6E));
    } else if (!IsRectEmpty(&l.panel)) {
        floating(canvas,l.panel,14.f*s,l.scale,d);
        auto p=l.panel;
        int gap=u(15);
        RECT titleRow=box(p.left+gap,p.top+u(2),width(p)-2*gap,u(34));
        int count=int(snap.marks.size());
        if (width(p)>=u(172) || !snap.returnable) {
            label(canvas,titleRow,L"提问目录",12.2f*s,muted);
            if (width(p)>=u(209) && count>0) {
                auto num=titleRow;num.left+=u(59);
                label(canvas,num,std::to_wstring(count),12.6f*s,muted,StringAlignmentNear,false,true);
            }
        }
        if (snap.returnable) {
            if(st.hot.zone==Zone::Return) round(canvas,inset(l.back,u(2)),7*s,activeBg);
            label(canvas,l.back,L"回到刚才",12.4f*s,active,StringAlignmentCenter);
        } else if (width(p)>=u(245)) {
            label(canvas,titleRow,L"拖动中间图标定位",12.f*s,muted,StringAlignmentFar);
        }
        int idx=l.start;
        for (auto row:l.rows) {
            if (idx>=int(snap.marks.size()))break;
            bool selected=idx==snap.current,high=st.hot.zone==Zone::Row && st.hot.row==idx;
            if(selected || high)round(canvas,inset(row,1),7*s,selected?activeBg:hover);
            wstring num=std::to_wstring(idx+1);
            if(num.size()<2)num=L"0"+num;
            auto r=row;r.left+=u(9);
            label(canvas,r,num,12.5f*s,selected?active:muted,StringAlignmentNear,selected,true);
            r.left+=u(count>999?39:count>99?32:26);r.right-=u(7);
            label(canvas,r,snap.marks[idx].title,14.f*s,selected?active:text);
            idx++;
        }
        if (!IsRectEmpty(&l.thumb)) round(canvas,l.thumb,2*s,st.hot.zone==Zone::Thumb?active:ink(d,0xCED4D6,0x646A6E));
    }
    if (!IsRectEmpty(&l.tip)) {
        floating(canvas,l.tip,10*s,l.scale,d);
        label(canvas,l.tip,l.label,12.5f*s,text,StringAlignmentCenter,false,st.dragging);
    }
    canvas.Restore(saved);
}
void drawIcon(Graphics& canvas,int size) {
    auto state=canvas.Save();
    canvas.SetSmoothingMode(SmoothingModeAntiAlias);canvas.SetPixelOffsetMode(PixelOffsetModeHalf);
    REAL s=size/32.f;
    round(canvas,box(0,0,size,size),9*s,Color(255,9,114,102));
    for (int n=-1;n<=1;n++) {
        Pen pen(n?Color(255,208,249,240):Color(255,255,255,255),3.2f*s);
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        canvas.DrawLine(&pen,(n?13.f:7.f)*s,(16+7*n)*s,24.f*s,(16+7*n)*s);
    }
    canvas.Restore(state);
}
}
