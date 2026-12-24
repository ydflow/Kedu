#include "paint.h"
#include "worker.h"
#include <iostream>
#include <cassert>
using namespace kedu;
using namespace Gdiplus;
namespace {
void testCore() {
    Queue q;
    q.push({nullptr,Task::Index});q.push({nullptr,Task::Poll});
    for(int i=0;i<70;++i)q.push({nullptr,Task::Seek,4,0,double(i),i==0,i!=69});
    q.push({nullptr,Task::Back,4});
    auto last=q.pop();
    assert(last.newDrag && last.percent==69 && !last.transient);
    assert(q.pop().task==Task::Back && q.pop().task==Task::Index && q.empty());
    assert(snippet(L"   你  好 \r\n  世界 \t")==L"你 好 世界");
    assert(snippet(L"测试你",2)==L"测试…");
    assert(snippet(L"A\U0001F496B",2)==L"A…");
    assert(listStart(13,7,0)==0 && listStart(13,7,8)==5 && listStart(13,7,12)==6);
    assert(firstVisible(33,50,7,40)==43 && firstVisible(3,6,7,-4)==0);
    View view{{-300,100,900,800},50.,10.};
    assert(view.offset()==3150 && view.at(3150)==50);
    vector<Mark> marks{{L"1",100,1},{L"2",1700,2},{L"3",3200,3},{L"4",6300,4}};
    assert(readingMark(marks,view,22)==1);
    assert(stepMark(marks,view,false,18)==1);
    assert(stepMark(marks,view,true,18)==2);
    Bookmark b;
    b.capture(view,marks);
    view.visible=8;
    assert(std::abs(b.resolve(view,marks)-view.at(3150))<0.01);
    marks[1].y+=40;
    assert(std::abs(b.resolve(view,marks)-view.at(3190))<0.01);
    view.bounds.left+=200;
    assert(b.resolve(view,marks)==50);
    view.percent=100;
    b.capture(view,marks); view.visible=7;
    assert(b.resolve(view,marks)==100);
}
Snapshot sample(){
    Snapshot s;
    s.view={{0,0,430,430},43,12};
    s.marks={{L"怎样设计一个极简的对话目录？"},{L"先看一下现有的交互"},{L"给我三种不同的布局方案"},{L"能不能让它不挡住正文？"},{L"这里的颜色再淡一点，尽量和窗口本身融在一起"},{L"确认一下 Windows 兼容性"},{L"长回答怎么快速跳到开头？"},{L"对比一下滚动前后的位置"},{L"再看一下键盘焦点和输入框"},{L"来一组很长的对话做测试"},{L"补上高分屏的测试"},{L"把预览里的数字对齐"},{L"最后检查一下"},{L"好，准备验收"}};
    s.current=3;return s;
}
void geometry() {
    auto s=sample();s.returnable=true;
    int runs=0;
    for(double scale:{1.,1.25,1.5,1.75,2.,2.5})
    for(int x:{-2800,0,1880})
    for(int w:{195,258,355,680,1180})
    for(int h:{130,160,270,470,890,1260}) {
        auto& v=s.view;
        v.bounds={x,-88,x+units(scale,w),-88+units(scale,h)};
        Style st;st.open=true;st.start=8;
        auto l=arrange(s,v.bounds,scale,st);
        auto hit=[&](RECT r){return l.hit({r.left+width(r)/2,r.top+height(r)/2});};
        assert(!IsRectEmpty(&l.bar));
        assert(hit(l.top).zone==Zone::Top && hit(l.middle).zone==Zone::Menu && hit(l.bottom).zone==Zone::Bottom);
        if(!IsRectEmpty(&l.panel)){
            assert(l.panel.bottom<=v.bounds.bottom && l.panel.top>=v.bounds.top && l.panel.left>=v.bounds.left);
            assert(l.panel.right<l.bar.left);
            assert(hit(l.back).zone==Zone::Return);
            for(int i=0;i<int(l.rows.size());++i){
                assert(hit(l.rows[i]).zone==Zone::Row);
                assert(hit(l.rows[i]).row==l.start+i);
                assert(l.start+i<int(s.marks.size()));
            }
            if(!IsRectEmpty(&l.thumb)) assert(hit(l.thumb).zone==Zone::Thumb);
        }
        ++runs;
    }
    std::cout<<runs<<" DPI / monitor / window layout cases passed\n";
}
int preview(){
    int wid=1210,hei=750;
    Bitmap canvas(wid,hei,PixelFormat32bppARGB);
    {
        Graphics g(&canvas);g.Clear(Color(255,248,249,249));
        for(int i=0;i<6;i++){
            Style st;auto s=sample();
            int x=(i%3)*404,y=(i/3)*375;
            s.view.bounds={x,y,x+400,y+375};
            st.dark=i==2 || i==5;
            SolidBrush fill(st.dark?Color(255,24,26,27):Color(255,255,255,255));
            g.FillRectangle(&fill,x,y,400,375);
            if(i==0 || i==2) {st.open=true;st.start=1;st.hot={Zone::Row,5};s.returnable=i==2;}
            if(i==3) {st.hot={Zone::Bottom};st.hint=true;}
            if(i==4) {st.dragging=true;st.dragPercent=75;}
            if(i==5) {st.hot={Zone::Top};st.hint=true;}
            auto l=arrange(s,s.view.bounds,1,st);
            draw(g,l,s,st);
        }
    }
    CLSID png;
    CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
    return canvas.Save(L"build\\preview.png",&png,nullptr)==Ok?0:1;
}
}
int main() {
    ULONG_PTR token=0;
    GdiplusStartupInput startup;
    if(GdiplusStartup(&token,&startup,nullptr)!=Ok)return 1;
    testCore();geometry();
    int rc=preview();GdiplusShutdown(token);return rc;
}
