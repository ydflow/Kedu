#include "bridge.h"
#include <objbase.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <cwctype>
#include <limits>
#include <chrono>

namespace kedu {
using Microsoft::WRL::ComPtr;
using Elem = ComPtr<IUIAutomationElement>;
using Cache = ComPtr<IUIAutomationCacheRequest>;
using Nodes = ComPtr<IUIAutomationElementArray>;
using Rule = ComPtr<IUIAutomationCondition>;
using Scroll = ComPtr<IUIAutomationScrollPattern>;
using Clock = std::chrono::steady_clock;

namespace {
struct BString {
    BSTR data = nullptr;
    ~BString() { SysFreeString(data); }
    wstring value() const { return data ? wstring(data, SysStringLen(data)) : L""; }
};
wstring css(IUIAutomationElement* el) {
    BString s;
    el->get_CachedClassName(&s.data);
    return s.value();
}
wstring accessibleName(IUIAutomationElement* el) {
    BString s;
    el->get_CachedName(&s.data);
    return s.value();
}
uint64_t identity(IUIAutomationElement* el) {
    SAFEARRAY* a = nullptr;
    uint64_t val = 0;
    if (el && SUCCEEDED(el->GetRuntimeId(&a)) && a) {
        LONG first=0, last=-1; int* it=nullptr;
        if (SUCCEEDED(SafeArrayGetLBound(a,1,&first)) && SUCCEEDED(SafeArrayGetUBound(a,1,&last))
            && SUCCEEDED(SafeArrayAccessData(a,reinterpret_cast<void**>(&it)))) {
            val = 14695981039346656037ull;
            for (LONG j=0; j<=last-first; ++j) val=(val ^ uint32_t(it[j]))*1099511628211ull;
            SafeArrayUnaccessData(a);
        }
        SafeArrayDestroy(a);
    }
    return val;
}
bool has(const wstring& x,const wchar_t* part) { return x.find(part)!=wstring::npos; }
bool isTimeline(const wstring& c) {
    return has(c,L"thread-scroll-container") || has(c,L"conversation-scroll-container") ||
           has(c,L"chat-scroll-container") || has(c,L"paragen-scroll-root") ||
           has(c,L"action-timeline-scroll") || has(c,L"conversation-turns-scroll");
}
bool isPrompt(const wstring& c) {
    return has(c,L"bg-user-message") || has(c,L"user-message-bubble") ||
           has(c,L"bg-token-message-surface") || has(c,L"markdown-user-message");
}
bool unrelated(const wstring& c) {
    return has(c,L"sidebar") || has(c,L"monaco-") || has(c,L"composer") ||
           has(c,L"terminal-") || has(c,L"diff-view") || has(c,L"file-tree") ||
           has(c,L"xterm") || has(c,L"code-block");
}
int length(const Nodes& items) {
    int n=0;
    if (items) items->get_Length(&n);
    return n;
}
Elem at(const Nodes& items,int i) {
    Elem child;
    if (items) items->GetElement(i, &child);
    return child;
}
bool readView(IUIAutomationElement* root, IUIAutomationScrollPattern* sc, View& view) {
    BOOL vertical = FALSE;
    BOOL off = FALSE;
    if (!sc || !root || FAILED(root->get_CurrentBoundingRectangle(&view.bounds))
        || (SUCCEEDED(root->get_CurrentIsOffscreen(&off)) && off)
        || FAILED(sc->get_CurrentVerticallyScrollable(&vertical)) || !vertical
        || FAILED(sc->get_CurrentVerticalViewSize(&view.visible))
        || FAILED(sc->get_CurrentVerticalScrollPercent(&view.percent))) return false;
    return width(view.bounds)>0 && view.percent >= 0 && view.percent <= 100.1 && view.canScroll();
}
double topOf(RECT bubble,const View& v) {
    if (height(bubble) < 1 || width(bubble) < 1) return -1;
    double y = v.offset() + bubble.top - v.bounds.top;
    if (y < -8 || y > v.range()+height(v.bounds)+8) return -1;
    return std::max(0.,y);
}
bool closeEnough(double a,double b) { return std::abs(a-b)<2.5; }
}

struct Bridge::Inner {
    ComPtr<IUIAutomation> automation;
    Cache scrollCache, tagCache, titleCache;
    Rule scrollables, any, textOnly;
    uint64_t epoch=0;
    Guard guard;
    Health stats{};
    HWND owner=nullptr;
    Elem root;
    Scroll scroller;
    View view{};
    vector<Mark> marks;
    vector<Elem> source;
    Bookmark saved;
    Clock::time_point lastIndex{};
    bool indexed=false;
    bool requestedDocument=false;
    double inset=16;
    bool failed=false;

    Rule equal(PROPERTYID key,VARTYPE type,LONG value) {
        VARIANT var{}; var.vt=type;
        if (type==VT_BOOL) var.boolVal=value ? VARIANT_TRUE : VARIANT_FALSE;
        else var.lVal=value;
        Rule r;
        automation->CreatePropertyCondition(key,var,&r);
        return r;
    }
    Cache props(std::initializer_list<PROPERTYID> properties) {
        Cache c;
        if (FAILED(automation->CreateCacheRequest(&c)) || !c) return c;
        c->put_TreeScope(TreeScope_Element);
        if (any) c->put_TreeFilter(any.Get());
        for(auto p:properties) c->AddProperty(p);
        return c;
    }
    explicit Inner(Guard g) : guard(g) {
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation))) &&
            FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation)))) return;
        ComPtr<IUIAutomation2> v2;
        if (SUCCEEDED(automation.As(&v2))) {
            v2->put_ConnectionTimeout(1200);
            v2->put_TransactionTimeout(2200);
        }
        automation->CreateTrueCondition(&any);
        scrollables = equal(UIA_IsScrollPatternAvailablePropertyId,VT_BOOL,TRUE);
        textOnly = equal(UIA_ControlTypePropertyId,VT_I4,UIA_TextControlTypeId);
        scrollCache=props({UIA_ClassNamePropertyId,UIA_BoundingRectanglePropertyId,UIA_IsOffscreenPropertyId});
        tagCache=props({UIA_ClassNamePropertyId,UIA_BoundingRectanglePropertyId,UIA_ControlTypePropertyId});
        titleCache=props({UIA_NamePropertyId});
    }
    void clear(HWND hwnd) {
        ++epoch; owner=hwnd; root.Reset(); scroller.Reset(); saved={};
        marks.clear(); source.clear(); indexed=false; requestedDocument=false; view={}; stats={};
    }
    bool approved() const { return owner && guard && guard(owner); }

    // The index is ephemeral. We request text only beneath question bubbles,
    // never the composer, the project list, or the assistant response.
    wstring title(IUIAutomationElement* node) {
        Nodes nodes;
        wstring raw;
        if (SUCCEEDED(node->FindAllBuildCache(TreeScope_Descendants,textOnly.Get(),titleCache.Get(),&nodes))) {
            int n=length(nodes);
            for (int i=0; i<n && raw.size()<140; ++i) {
                auto t=at(nodes,i);
                if (!t) continue;
                wstring part=accessibleName(t.Get());
                if (part.empty()) continue;
                if (!raw.empty()) raw+=L' ';
                raw.append(part,0,140);
            }
        }
        if (raw.empty()) {
            BString s;
            node->get_CurrentName(&s.data);
            raw=s.value();
        }
        auto clean=snippet(raw);
        return clean.empty()?L"图片或附件":clean;
    }

    bool index(bool requirePrompt=false) {
        if (!root || !approved()) return false;
        Nodes list;
        if (FAILED(root->FindAllBuildCache(TreeScope_Descendants,any.Get(),tagCache.Get(),&list))) return false;
        int n=length(list);
        if (!readView(root.Get(),scroller.Get(),view)) return false;
        vector<Mark> updated;
        vector<Elem> nodes;
        RECT last{},outerBox{};
        Elem outer;
        struct Pair { Elem section,text; RECT rect; };
        vector<Pair> alternatives;
        for(int i=0;i<n;++i) {
            auto e=at(list,i);
            if(!e) continue;
            auto c=css(e.Get());
            if (!isPrompt(c)) {
                // Some Chromium versions flatten unnamed wrappers. Only use
                // this structural fallback inside a positively identified chat:
                // a wide section whose first paragraph is a right-aligned inset.
                if (updated.empty() && !requirePrompt) {
                    CONTROLTYPEID type=0; e->get_CachedControlType(&type);
                    RECT box{}; e->get_CachedBoundingRectangle(&box);
                    if (outer && type==UIA_GroupControlTypeId && height(box)>0 &&
                        box.top>=outerBox.top && box.top-outerBox.top<=inset*2 &&
                        box.left-outerBox.left>=width(outerBox)/7 && outerBox.right>=box.right &&
                        outerBox.right-box.right<=inset*2 && height(box)<height(outerBox)-inset*2) {
                        alternatives.push_back({outer,e,outerBox});
                    }
                    outer.Reset();
                    if (type==UIA_GroupControlTypeId && width(box)>=width(view.bounds)/3 && height(box)>inset*5) {
                        outer=e;outerBox=box;
                    }
                }
                continue;
            }
            RECT box{}; e->get_CachedBoundingRectangle(&box);
            if (height(box)>0 && height(last)>0 && box.top>=last.top && box.bottom<=last.bottom &&
                box.left>=last.left && box.right<=last.right) continue;
            if (!approved()) return false;
            uint64_t id=identity(e.Get());
            if (!id) id=uint64_t(i)+1;
            auto name=title(e.Get());
            updated.push_back({std::move(name),topOf(box,view),id});
            nodes.push_back(std::move(e));
            last=box;
        }
        if (updated.empty() && !alternatives.empty()) {
            for(auto& alt:alternatives) {
                if(!approved()) return false;
                updated.push_back({title(alt.text.Get()),topOf(alt.rect,view),identity(alt.section.Get())});
                nodes.push_back(alt.section);
            }
        }
        if (requirePrompt && updated.empty()) return false;
        if (indexed && !marks.empty() && !updated.empty() &&
            marks.front().id!=updated.front().id && marks.back().id!=updated.back().id) {
            // Different document in a reused viewport. Never return to an old chat.
            saved={}; ++epoch;
        }
        marks=std::move(updated); source=std::move(nodes);
        lastIndex=Clock::now(); indexed=true;
        stats.indexed=unsigned(marks.size()); stats.available=unsigned(n);
        return true;
    }

    bool locate() {
        stats={};
        if (!automation || !scrollCache || !tagCache || !scrollables || !titleCache || !any || !textOnly) {
            stats.result=1; return false;
        }
        if (!approved()) { stats.result=2; return false; }
        Elem window;
        if (FAILED(automation->ElementFromHandle(owner,&window)) || !window) {stats.result=3;return false;}
        Nodes list;
        if (FAILED(window->FindAllBuildCache(TreeScope_Descendants,scrollables.Get(),scrollCache.Get(),&list))) {
            stats.result=4;return false;
        }
        RECT outer{};GetWindowRect(owner,&outer);
        int n=length(list); stats.scrolls=n;
        double scale=std::max(96u,GetDpiForWindow(owner))/96.;
        inset=units(scale,18);
        struct Candidate {Elem el; bool strong; double area;};
        vector<Candidate> candidates;
        for (int i=0;i<n;++i) {
            auto e=at(list,i);
            if(!e) continue;
            RECT r{}, joined{};e->get_CachedBoundingRectangle(&r);
            BOOL hidden=FALSE;e->get_CachedIsOffscreen(&hidden);
            if (hidden || !IntersectRect(&joined,&outer,&r) ||
                width(joined)<units(scale,180) || height(joined)<units(scale,115)) continue;
            auto c=css(e.Get());
            bool strong=isTimeline(c);
            if(!strong && (unrelated(c) || width(r)<units(scale,258) ||
                height(r)<std::max(units(scale,150),height(outer)/5) || width(r)>width(outer)+30)) continue;
            candidates.push_back({e,strong,double(width(joined))*height(joined)});
            if(strong) ++stats.matches;
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){
            return a.strong!=b.strong ? a.strong : a.area>b.area;
        });
        // Be conservative if a future version changes the class names: only
        // accept a large scrolling container when it contains a real question.
        int weak=0;
        for(auto& c:candidates) {
            if (!approved()) break;
            if (!c.strong && (stats.matches || ++weak>3)) break;
            Scroll scroll;
            if (FAILED(c.el->GetCurrentPatternAs(UIA_ScrollPatternId,IID_PPV_ARGS(&scroll)))) continue;
            View v;
            if(!readView(c.el.Get(),scroll.Get(),v)) continue;
            root=c.el; scroller=scroll; view=v;
            if (!c.strong && !index(true)) {root.Reset();scroller.Reset();continue;}
            stats.byClass=c.strong;
            stats.result=0;
            return true;
        }
        if (!requestedDocument && !stats.matches && n<=2 && approved()) {
            // Chromium initializes its accessibility tree lazily. Ask only
            // the chosen window for its document; no system settings change.
            requestedDocument=true;
            Nodes info;
            window->FindAllBuildCache(TreeScope_Descendants,any.Get(),scrollCache.Get(),&info);
        }
        stats.result=5;
        return false;
    }
    bool move(double percent, bool transient=false) {
        if (!approved() || !scroller || !std::isfinite(percent)) return false;
        // UIA_ScrollPatternNoScroll in the first dimension leaves horizontal
        // scroll, code blocks, and the sidebar alone.
        auto target=limit(percent);
        if (FAILED(scroller->SetScrollPercent(UIA_ScrollPatternNoScroll,target))) return false;
        // Do not wait for Chromium's delayed accessibility update in the
        // middle of a drag. Mouse-up always commits a verified final seek.
        if (transient) { view.percent=target;return true; }
        auto start=GetTickCount64();
        do {
            if (!approved()) return false;
            Sleep(20);
            View fresh;
            if(!readView(root.Get(),scroller.Get(),fresh)) return false;
            view=fresh;
            if (closeEnough(view.range()*target/100,view.offset())) return true;
        } while(GetTickCount64()-start<520);
        return false;
    }
    bool gotoMark(int i) {
        if(i<0 || i>=int(source.size()) || !approved()) return false;
        auto& e=source[i];
        if (!e) return false;
        auto liveId=identity(e.Get());
        if(liveId && liveId!=marks[i].id) return false;
        RECT b{};
        if (FAILED(e->get_CurrentBoundingRectangle(&b))) return false;
        double pos=topOf(b,view);
        if(pos<0) {
            ComPtr<IUIAutomationScrollItemPattern> item;
            if (FAILED(e->GetCurrentPatternAs(UIA_ScrollItemPatternId,IID_PPV_ARGS(&item))) ||
                !item || !approved() || FAILED(item->ScrollIntoView())) return false;
            Sleep(60);
            if (!readView(root.Get(),scroller.Get(),view) || FAILED(e->get_CurrentBoundingRectangle(&b))) return false;
            pos=topOf(b,view);
            if (pos<0) return false;
        }
        if (!move(view.at(pos-inset))) return false;
        // Re-check once in case a virtualized row changed height while materializing.
        Sleep(56);
        if (approved() && readView(root.Get(),scroller.Get(),view) &&
            SUCCEEDED(e->get_CurrentBoundingRectangle(&b))) {
            pos=topOf(b,view);
            if (pos>=0) {
                auto want=std::clamp(pos-inset,0.,view.range());
                if (!closeEnough(want,view.offset())) return move(view.at(want));
            }
        }
        return true;
    }

    bool navigate(const Request& r) {
        if (!approved() || r.session!=epoch) return false;
        auto old=view;
        Bookmark prior;prior.capture(old,marks);
        bool ok=false;
        switch (r.task) {
            case Task::Go:
                for (int i=0;i<int(marks.size());++i)
                    if (marks[i].id==r.target) {ok=gotoMark(i);break;}
                break;
            case Task::Start: ok=move(0); break;
            case Task::End: ok=move(100); break;
            case Task::Seek: ok=move(r.percent,r.transient); break;
            case Task::Back:
                if (saved.valid) ok=move(saved.resolve(view,marks));
                break;
            case Task::Previous:case Task::Next:{
                bool forward=r.task==Task::Next;
                int i=stepMark(marks,view,forward,inset);
                if (i>=0) ok=gotoMark(i);
                else ok=move(view.at(view.offset() + (forward?1:-1)*height(view.bounds)*0.88));
                break;
            }
            default:break;
        }
        if (ok) {
            if (r.transient) {
                if(r.newDrag) saved=prior;
                return true;
            }
            View latest;
            if (readView(root.Get(),scroller.Get(),latest)) {
                view=latest;
                if ((r.task!=Task::Seek || r.newDrag) &&
                    (!closeEnough(view.offset(),old.offset()) || r.task==Task::Seek)) saved=prior;
            }
        }
        return ok;
    }

    Snapshot run(const Request& r) {
        failed=false;
        if (r.owner!=owner) clear(r.owner);
        if (!owner || !approved()) return {};
        if (root && !readView(root.Get(),scroller.Get(),view)) clear(r.owner);
        if (!root && !locate()) return {};
        if (isMove(r.task) && r.session==epoch) {
            if ((r.task==Task::Next || r.task==Task::Previous) && !indexed) index();
            if (r.task!=Task::Back || saved.valid) failed=!navigate(r);
        } else if ((r.task==Task::Index || !indexed) && !isMove(r.task)) {
            if (!indexed || Clock::now()-lastIndex>std::chrono::milliseconds(420)) index();
        }
        if(!approved()) return {};
        Snapshot s;
        s.owner=owner; s.session=epoch; s.view=view; s.marks=marks; s.returnable=saved.valid;
        s.current=readingMark(marks,view,inset+6); s.failed=failed;
        return s;
    }
};
Bridge::Bridge(Guard guard):d(new Inner(guard)) {}
Bridge::~Bridge()=default;
Snapshot Bridge::run(const Request& r) {return d->run(r);}
Health Bridge::health() const {return d->stats;}
}
