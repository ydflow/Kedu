#include "switcher.h"
#include "worker.h"
#include <appmodel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#pragma comment(lib,"windowsapp.lib")

namespace kedu {
namespace {
using namespace winrt::Windows::System;
using winrt::Windows::Foundation::Uri;
constexpr wchar_t officialFamily[]=L"OpenAI.Codex_2p2nqsd0c76g0";

bool packagedClient(HWND w) {
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!p)return false;
    wchar_t family[PACKAGE_FAMILY_NAME_MAX_LENGTH+1]{};
    UINT32 len=UINT32(std::size(family));
    LONG result=GetPackageFamilyName(p,&len,family);CloseHandle(p);
    return result==ERROR_SUCCESS && _wcsicmp(family,officialFamily)==0;
}
bool supported(HWND w) {
    if(!packagedClient(w))return false;
    try {
        Uri uri(L"codex://threads/00000000-0000-7000-8000-000000000000");
        return Launcher::QueryUriSupportAsync(uri,LaunchQuerySupportType::Uri,officialFamily).get()
            ==LaunchQuerySupportStatus::Available;
    } catch(...) {return false;}
}
// Only dispatch one of two locally constructed URIs after a user gesture.
// Neither route accepts arbitrary URI text, a prompt or shell arguments.
bool sendToApp(HWND w,const Session& targetChat,bool create) {
    const auto link=create?projectLink(targetChat.folder.root):threadLink(targetChat.id);
    if(link.empty() || !packagedClient(w))return false;
    try {
        LauncherOptions opt;
        opt.TargetApplicationPackageFamilyName(officialFamily);
        Uri uri{link};
        if (!stillActive(w))return false;
        return Launcher::LaunchUriAsync(uri,opt).get();
    } catch(...) {return false;}
}
}
void Switcher::loop(HWND notify) {
    bool initialized=false;
    try{winrt::init_apartment(winrt::apartment_type::multi_threaded);initialized=true;}catch(...){}
    VisitTrail trail; HWND last=nullptr;bool handler=false;
    auto home=codexHome(),store=projectStore();
    for(;;) {
        HWND w=nullptr;Intent click;unsigned serial;
        {
            std::unique_lock<std::mutex> held(lock);
            signal.wait(held,[&]{return due || stop;});
            if(stop)break;
            w=owner;serial=sequence;click=std::move(action);action={};due=false;
        }
        if(!w || !stillActive(w)){last=nullptr;continue;}
        if(w!=last) {handler=initialized && supported(w);last=w;}
        Round result;result.window=w;result.handler=handler;
        result.data=readSessions(home,std::time(nullptr),store);
        trail.update(result.data);
        if(!click.to.empty()) {
            bool valid=false;
            {std::lock_guard<std::mutex> held(lock); valid=!stop && owner==w && sequence==serial;}
            auto entry=result.data.get(click.to);
            if(!valid || !entry || !stillActive(w) || !matches(click,result.data))result.outcome=Round::Expired;
            else if(click.kind==Action::Associate){
                if(saveChoice(store,result.data,*entry,click.key)){
                    result.outcome=Round::Bound;
                    result.data=readSessions(home,std::time(nullptr),store);
                    trail.update(result.data);
                }else result.outcome=Round::StoreFailed;
            }else if(click.kind==Action::NewHere && !accessibleFolder(entry->folder.root))
                result.outcome=Round::FolderMissing;
            else if(handler && sendToApp(w,*entry,click.kind==Action::NewHere))result.outcome=Round::Sent;
            else result.outcome=Round::Failed;
        }
        {
            std::lock_guard<std::mutex> held(lock);
            if(stop)break;
            if(sequence!=serial || owner!=w)continue;
            if(latest && result.outcome==Round::Read)result.outcome=latest->outcome;
            latest=std::move(result);
        }
        PostMessageW(notify,deckMessage,0,0);
    }
    if(initialized)winrt::uninit_apartment();
}
}
