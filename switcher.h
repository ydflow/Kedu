#pragma once
#include "sessions.h"
#include <mutex>
#include <thread>
#include <optional>
#include <condition_variable>

namespace kedu {
constexpr UINT deckMessage=WM_APP+49;
enum class Action { Open, NewHere, Associate };
struct Intent {
    wstring owner,from,to;
    Action kind=Action::Open;
    Affiliation original{};
    wstring key{};
};
inline bool matches(const Intent& action,const Deck& deck){
    if(!deck.ready || !threadKey(action.to) || action.owner.empty() || action.owner!=deck.ownerKey ||
       action.from!=deck.location())return false;
    auto row=deck.get(action.to);
    if(!row)return false;
    if(action.kind==Action::Open)return action.to!=deck.location();
    if(!(row->folder==action.original))return false;
    if(action.kind==Action::NewHere)return !row->folder.root.empty();
    return !row->folder.native &&
        (action.key.empty()?row->folder.custom:deck.project(action.key)!=nullptr);
}
struct Round {
    HWND window=nullptr;
    Deck data;
    bool handler=false;
    enum Outcome { Read, Sent, Failed, Expired, Bound, FolderMissing, StoreFailed } outcome=Read;
};
class Switcher {
    std::mutex lock;
    std::condition_variable signal;
    std::optional<Round> latest;
    std::thread thread;
    HWND owner=nullptr;
    bool stop=false,due=false;
    unsigned sequence=0;
    Intent action;
    void loop(HWND notify);
public:
    void start(HWND notify) { thread=std::thread([this,notify]{loop(notify);}); }
    void bind(HWND w) {
        std::lock_guard<std::mutex> guard(lock);
        owner=w; ++sequence; action={};latest.reset();due=true;signal.notify_one();
    }
    void refresh(Intent intent={}) {
        std::lock_guard<std::mutex> guard(lock);
        if (!intent.to.empty())action=std::move(intent);
        due=true;signal.notify_one();
    }
    std::optional<Round> take() {
        std::lock_guard<std::mutex> guard(lock);
        auto out=std::move(latest);latest.reset();return out;
    }
    void finish(){
        {
            std::lock_guard<std::mutex> guard(lock);
            stop=true;owner=nullptr;++sequence;signal.notify_one();
        }
        if(thread.joinable())thread.join();
    }
    ~Switcher(){finish();}
};
}
