#pragma once
#define UNICODE
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <memory>

namespace kedu {
using std::wstring;
using std::vector;
inline int width(RECT r) { return int(r.right - r.left); }
inline int height(RECT r) { return int(r.bottom - r.top); }
inline int pixel(double v) { return (int)std::lround(v); }
inline double limit(double value) { return std::clamp(value, 0., 100.); }
inline int units(double scale, double v) { return pixel(v * scale); }
inline bool inside(RECT r, POINT p) { return PtInRect(&r, p) != 0; }
inline bool sameRect(RECT a, RECT b) { return EqualRect(&a,&b) != 0; }
inline bool isBlank(wchar_t c) { return c <= L' ' || c == 0xa0 || c == 0x200b || c == 0x3000 || c == 0xfeff; }
// Only display a compact excerpt. Never split a UTF-16 surrogate pair.
inline wstring snippet(const wstring& raw, size_t maxLength = 96) {
    wstring s;
    bool breakBefore = false;
    for (wchar_t c : raw) {
        if (isBlank(c)) { breakBefore = true; continue; }
        if ((c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069)) continue;
        if (breakBefore && !s.empty()) s += L' ';
        breakBefore = false;
        s += c;
        if (s.size() > maxLength) {
            s.resize(maxLength);
            while (!s.empty() && (s.back() == L' ' || (s.back()>=0xd800 && s.back()<=0xdbff))) s.pop_back();
            return s + L"…";
        }
    }
    return s;
}

struct View {
    RECT bounds{};
    double percent = 0;
    double visible = 100;
    double range() const {
        return visible > 0 && visible < 100 ? height(bounds) * (100.0 / visible - 1.0) : 0;
    }
    double offset() const { return range() * limit(percent) / 100; }
    double at(double y) const { return range()>0 ? limit(y * 100 / range()) : 0; }
    bool canScroll() const { return range() >= 2 && height(bounds) > 0 && std::isfinite(percent); }
};
struct Mark {
    wstring title;
    double y = -1;
    uint64_t id = 0;
};
struct Snapshot {
    HWND owner = nullptr;
    uint64_t session = 0;
    View view;
    vector<Mark> marks;
    int current = -1;
    bool returnable = false;
    bool dark = false;
    bool pending = false;
    bool failed = false;
};
enum class Task { Poll, Index, Start, End, Previous, Next, Go, Back, Seek };
inline bool isMove(Task t) { return t!=Task::Poll && t!=Task::Index; }
struct Request {
    HWND owner = nullptr;
    Task task = Task::Poll;
    uint64_t session = 0;
    uint64_t target = 0;
    double percent = 0;
    bool newDrag = true;
    bool transient = false;
};
inline int readingMark(const vector<Mark>& marks, const View& view, double inset) {
    if (marks.empty()) return -1;
    if (view.range() - view.offset() <= 2) return (int)marks.size()-1;
    double target = view.offset() + inset;
    int found = -1;
    for (size_t i = 0; i < marks.size(); ++i)
        if (marks[i].y >= 0 && marks[i].y <= target) found = (int)i;
    return std::max(0,found);
}
// Wheel motion chooses the previous/next actual question, or a viewport when
// no corresponding anchor is loaded. This also handles a single long answer.
inline int stepMark(const vector<Mark>& marks, const View& view, bool forward, double inset) {
    double base = view.offset();
    for (size_t n = 0; n < marks.size(); ++n) {
        size_t i = forward ? n : marks.size() - n - 1;
        if (marks[i].y < 0) continue;
        // At the top, small CSS padding before the first bubble is not a turn.
        if (forward && i==0 && base<2 && marks[i].y<height(view.bounds)*.18) continue;
        double pos = std::clamp(marks[i].y - inset, 0., view.range());
        if (forward ? pos > base + 6 : pos < base - 6) return int(i);
    }
    return -1;
}
inline int listStart(int count, int page, int center) {
    return std::clamp(center - page/2, 0, std::max(0,count - page));
}
inline int firstVisible(int start, int count, int page, int wheel) {
    return std::clamp(start + wheel, 0, std::max(0,count - page));
}
struct Bookmark {
    double y = 0;
    double percent = 0;
    int width = 0;
    double span = 0;
    uint64_t anchor = 0;
    double delta = 0;
    bool valid = false;
    void capture(const View& v, const vector<Mark>& marks) {
        valid = true; y = v.offset(); percent = v.percent; span = v.range();
        width = kedu::width(v.bounds); anchor = 0; delta = 0;
        for (auto& m : marks) {
            if (m.y >= 0 && m.y <= y + 4) { anchor = m.id; delta = y - m.y; }
        }
    }
    double resolve(const View& v, const vector<Mark>& marks) const {
        if (percent <= 0.001) return 0;
        if (percent >= 99.999) return 100;
        bool reflow = std::abs(kedu::width(v.bounds)-width)>3;
        if (anchor && !reflow) {
            for (auto& m : marks)
                if (m.id==anchor && m.y>=0) return v.at(m.y + delta);
        }
        return reflow ? percent : v.at(y);
    }
};
}
