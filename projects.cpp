#include "sessions.h"
#include <bcrypt.h>
#include <shlobj.h>
#include <fstream>
#pragma comment(lib,"bcrypt.lib")

namespace kedu {
namespace fs=std::filesystem;
namespace {
// A project is local only. Never turn URLs, shell names or UNC paths into a workspace.
bool drive(wchar_t c){return (c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z');}
bool containsFolder(const wstring& dir,const wstring& path){
    return !dir.empty() && path.size()>=dir.size() &&
        (path.size()==dir.size() || path[dir.size()]==L'\\') &&
        CompareStringOrdinal(dir.data(),int(dir.size()),path.data(),int(dir.size()),TRUE)==CSTR_EQUAL;
}
constexpr wchar_t digits[]=L"0123456789ABCDEF";
// A separate per-user preference, outside Codex. The file name contains no
// raw account data or thread id. The only value is a project id or folder.
fs::path fileFor(const fs::path& store,const Deck& d,const Session& s){
    if(!store.is_absolute() || !threadKey(s.id) || d.ownerKey.empty())return {};
    wstring key=d.ownerKey+L'\0'+s.id;
    BYTE digest[32]{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,reinterpret_cast<PUCHAR>(key.data()),
                  ULONG(key.size()*sizeof(wchar_t)),digest,sizeof(digest))<0)return {};
    wstring file;
    for(auto x:digest){file+=digits[x/16];file+=digits[x%16];}
    return store/(file+L".pref");
}
wstring savedChoice(const fs::path& store,const Deck& d,const Session& s){
    auto file=fileFor(store,d,s);
    if(file.empty())return {};
    DWORD attr=GetFileAttributesW(file.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES || (attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return {};
    std::ifstream f(file,std::ios::in|std::ios::binary|std::ios::ate);
    if(!f)return {};
    auto bytes=std::streamoff(f.tellg());
    if(bytes<6 || bytes>65536 || bytes%sizeof(wchar_t)!=0)return {};
    wstring v(size_t(bytes)/sizeof(wchar_t),0);
    f.seekg(0);f.read(reinterpret_cast<char*>(v.data()),bytes);
    if(!f || v.find(L'\0')!=wstring::npos)return {};
    return v;
}
bool storeChoice(const fs::path& store,const Deck& d,const Session& s,const wstring& value){
    if(!d.ready || d.get(s.id)!=&s || s.folder.native)return false;
    auto file=fileFor(store,d,s);
    if(file.empty() || value.size()>32768)return false;
    if(value.empty()){
        // Only called by the explicit "恢复自动归属" action.
        return DeleteFileW(file.c_str()) || GetLastError()==ERROR_FILE_NOT_FOUND;
    }
    std::error_code error;
    fs::create_directories(store,error);
    if(error)return false;
    auto pending=file.native()+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
    HANDLE f=CreateFileW(pending.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD bytes=DWORD(value.size()*sizeof(wchar_t)),wrote=0;
    bool done=WriteFile(f,value.data(),bytes,&wrote,nullptr) && bytes==wrote;
    CloseHandle(f);
    if(done && MoveFileExW(pending.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(pending.c_str());return false;
}
}
fs::path projectStore(){
    PWSTR base=nullptr;
    fs::path store;
    if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DONT_VERIFY,nullptr,&base)) && base)
        store=fs::path(base)/L"Kedu"/L"Projects";
    CoTaskMemFree(base);return store;
}
wstring normalizedFolder(wstring path){
    if(path.empty() || path.size()>32760)return {};
    std::replace(path.begin(),path.end(),L'/',L'\\');
    if(path.compare(0,4,L"\\\\?\\")==0)path.erase(0,4);
    if(path.size()<4 || !drive(path[0]) || path[1]!=L':' || path[2]!=L'\\')return {};
    while(path.size()>3 && path.back()==L'\\')path.pop_back();
    if(path.size()<=3)return {};
    for(size_t i=3;i<path.size();++i){
        wchar_t c=path[i];
        if(c<32 || wcschr(L"<>:\"|?*",c))return {};
        if(c==L'\\' && path[i-1]==L'\\')return {};
        if((c==L'.' || c==L' ') && (i+1==path.size() || path[i+1]==L'\\'))return {};
    }
    return path;
}
bool accessibleFolder(const wstring& path){
    auto dir=normalizedFolder(path);
    if(dir.empty())return false;
    UINT type=GetDriveTypeW(dir.substr(0,3).c_str());
    if(type!=DRIVE_FIXED && type!=DRIVE_REMOVABLE && type!=DRIVE_RAMDISK)return false;
    auto flags=GetFileAttributesW((L"\\\\?\\"+dir).c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && (flags&FILE_ATTRIBUTE_DIRECTORY)!=0;
}
wstring projectLink(const wstring& path){
    wstring dir=normalizedFolder(path);
    if(dir.empty())return {};
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,dir.data(),int(dir.size()),nullptr,0,nullptr,nullptr);
    if(bytes<=0)return {};
    std::string utf(bytes,0);
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,dir.data(),int(dir.size()),utf.data(),bytes,nullptr,nullptr))return {};
    // Encode the one path parameter, including %, +, &, # and non-ASCII characters.
    // No prompt, draft or submit parameter may cross the boundary.
    wstring uri=L"codex://threads/new?path=";
    for(unsigned char c:utf){
        if(drive(c) || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.' || c=='~')uri+=wchar_t(c);
        else {uri+=L'%';uri+=digits[c/16];uri+=digits[c%16];}
    }
    return uri.size()<32760?uri:L"";
}
wstring pickRoot(const Project& project,const wstring& cwd){
    auto path=normalizedFolder(cwd);
    wstring best;
    for(const auto& r:project.roots){
        if(r.size()>best.size() && containsFolder(r,path))best=r;
    }
    // When the conversation is in a worktree, start in the project's primary root.
    if(best.empty() && !project.roots.empty())best=project.roots.front();
    return best;
}
void resolveProject(const Deck& d,Session& s,const wstring& assigned,const wstring& cwd,bool detached,
                    const fs::path& store){
    s.folder={};
    s.project=L"独立对话";
    const Project* p=nullptr;
    if(!assigned.empty()){
        s.folder.native=true;
        p=d.project(assigned);
        if(!p){s.project=L"项目不可用";return;}
    }else{
        auto local=savedChoice(store,d,s);
        if(local.compare(0,2,L"D:")==0){
            s.folder.custom=true;
            s.folder.root=normalizedFolder(local.substr(2));
            s.project=s.folder.root.empty()?L"目录不可用":snippet(fs::path(s.folder.root).filename().native(),40);
            return;
        }
        if(local.compare(0,2,L"P:")==0){
            s.folder.custom=true;
            p=d.project(local.substr(2));
            if(!p){s.project=L"重新选项目";return;}
        }else if(!detached){
            // Only infer a project when a registered root is a real path prefix.
            // Do not treat a projectless chat's generated folder as a project.
            auto path=normalizedFolder(cwd);
            size_t best=0;bool ambiguous=false;
            for(auto& item:d.projects)for(auto& r:item.roots){
                if(r.size()<best || !containsFolder(r,path))continue;
                if(r.size()==best && p!=&item){ambiguous=true;continue;}
                p=&item;best=r.size();ambiguous=false;
            }
            if(ambiguous)p=nullptr;
        }
    }
    if(!p)return;
    s.folder.key=p->id;
    s.folder.root=pickRoot(*p,cwd);
    s.project=p->name;
}
bool saveChoice(const fs::path& store,const Deck& d,const Session& s,const wstring& key){
    auto p=d.project(key);
    if(key.empty())return s.folder.custom && storeChoice(store,d,s,L"");
    if(!p || p->roots.empty() || key.find(L'\0')!=wstring::npos)return false;
    return storeChoice(store,d,s,L"P:"+key);
}
bool attachSource(const fs::path& store,const Deck& d,const Session& s,const wstring& path){
    auto local=normalizedFolder(path);
    if(local.empty() || !accessibleFolder(local))return false;
    return storeChoice(store,d,s,L"D:"+local);
}
}
