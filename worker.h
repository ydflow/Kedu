#pragma once
#include "bridge.h"
#include <atomic>
#include <thread>
#include <mutex>
#include <optional>
#include <condition_variable>
#include <deque>
#include <objbase.h>

namespace kedu {
constexpr UINT resultMessage=WM_APP+42;
struct Result { HWND owner{}; Snapshot snapshot; Health health{}; };

// Last refresh wins. Actions remain ordered, except successive seek positions
// on the same drag, for which only the latest position matters.
class Queue {
    std::deque<Request> moves;
    std::optional<Request> refresh;
public:
    bool empty()const{return moves.empty() && !refresh;}
    void clear(){moves.clear();refresh.reset();}
    void push(Request r){
        if (!isMove(r.task)) {
            if (!refresh || r.task==Task::Index) refresh=r;
            return;
        }
        if (r.task==Task::Seek && !r.newDrag && !moves.empty() && moves.back().task==Task::Seek
            && moves.back().owner==r.owner && moves.back().session==r.session) {
            r.newDrag=moves.back().newDrag;
            moves.back()=r;
            return;
        }
        if (moves.size()>=5) moves.pop_front();
        moves.push_back(r);
    }
    Request pop(){
        if (!moves.empty()) {auto r=moves.front();moves.pop_front();return r;}
        auto r=*refresh;refresh.reset();return r;
    }
};

inline std::atomic<HWND> target{nullptr};
inline bool stillActive(HWND w) {
    return w && w==target.load(std::memory_order_acquire) && GetForegroundWindow()==w &&
        IsWindowVisible(w) && !IsIconic(w);
}

class Worker {
    std::mutex lock;
    std::condition_variable changed;
    bool stopping=false;
    // Different chats can reuse the very same native window and scroll node.
    // Invalidate both in-flight UIA moves and results across a rebind.
    std::atomic<uint64_t> generation{0};
    Queue todo;
    std::optional<Result> result;
    std::thread thread;
    void loop(HWND notify) {
        HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        {
            uint64_t bound=0;
            Bridge bridge([&](HWND w){return bound==generation.load() && stillActive(w);});
            while(true){
                Request r;
                uint64_t requested;
                {
                    std::unique_lock<std::mutex> hold(lock);
                    changed.wait(hold,[&]{return stopping || !todo.empty();});
                    if (stopping)break;
                    r=todo.pop();
                    requested=generation.load();
                }
                Result latest;latest.owner=r.owner;
                try {
                    if(bound!=requested){
                        bridge.run({});
                        bound=requested;
                    }
                    latest.snapshot=bridge.run(r);
                    latest.health=bridge.health();
                } catch(...) { latest.health.result=9; }
                {
                    std::lock_guard<std::mutex> hold(lock);
                    if (stopping)break;
                    if (requested!=generation.load() || r.owner!=target.load())continue;
                    if (result && result->snapshot.failed && !isMove(r.task)) latest.snapshot.failed=true;
                    result=std::move(latest);
                }
                PostMessageW(notify,resultMessage,0,0);
            }
        }
        if(SUCCEEDED(init))CoUninitialize();
    }
public:
    void start(HWND notify) {thread=std::thread([this,notify]{loop(notify);});}
    void send(Request r) {
        {
            std::lock_guard<std::mutex> hold(lock);
            if (r.owner!=target.load())return;
            todo.push(r);
        }
        changed.notify_one();
    }
    void bind(HWND next){
        {
            std::lock_guard<std::mutex> hold(lock);
            ++generation;
            target.store(next,std::memory_order_release);
            todo.clear();result.reset();todo.push({next});
        }
        changed.notify_one();
    }
    std::optional<Result> take(){
        std::lock_guard<std::mutex> hold(lock);
        auto s=std::move(result);result.reset();return s;
    }
    void stop() {
        {
            std::lock_guard<std::mutex> hold(lock);
            stopping=true;target.store(nullptr);
        }
        changed.notify_one();
        if(thread.joinable())thread.join();
    }
    ~Worker(){stop();}
};
}
