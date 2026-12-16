#include "platform.h"
#include <bcrypt.h>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <iomanip>

namespace native {
std::filesystem::path ModuleDirectory() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&ModuleDirectory), &module);
    wchar_t path[32768]{};
    GetModuleFileNameW(module,path,32768);
    return std::filesystem::path(path).parent_path();
}
std::string Timestamp() {
    SYSTEMTIME t{}; GetLocalTime(&t);
    char s[48]; sprintf_s(s,"%04u-%02u-%02uT%02u:%02u:%02u.%03u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    return s;
}
void Log(const char* format, ...) {
    static std::mutex mutex;
    std::lock_guard<std::mutex> guard(mutex);
    char text[4096]{};
    va_list args; va_start(args,format); vsnprintf_s(text,sizeof(text),_TRUNCATE,format,args); va_end(args);
    const std::string line=Timestamp()+" "+text+"\n";
    OutputDebugStringA(line.c_str());
    std::ofstream f(ModuleDirectory()/L"l4n_srcstats.log",std::ios::app|std::ios::binary); f<<line;
}
bool Readable(const void* address,size_t bytes) {
    if (!address || bytes > 64*1024*1024) return false;
    auto pos=reinterpret_cast<std::uintptr_t>(address);
    const auto end=pos+bytes; if(end<pos) return false;
    while(pos<end) {
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(pos),&info,sizeof(info)) || info.State!=MEM_COMMIT || (info.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
        auto next=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;
        if(next<=pos) return false;
        pos=next;
    }
    return true;
}
bool MatchesClient(HMODULE module) {
    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(module)+dos->e_lfanew);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 || nt->FileHeader.TimeDateStamp!=0x6afcccab || nt->OptionalHeader.SizeOfImage!=0x963000) {
        Log("client PE profile mismatch"); return false;
    }
    wchar_t path[32768]{}; GetModuleFileNameW(module,path,32768);
    std::ifstream file(std::filesystem::path(path),std::ios::binary);
    BCRYPT_ALG_HANDLE algorithm=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    if(!file || BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    bool ok=BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0;
    std::array<char,65536> buffer{};
    while(ok && file) { file.read(buffer.data(),buffer.size()); const auto n=file.gcount(); if(n>0) ok=BCryptHashData(hash,reinterpret_cast<PUCHAR>(buffer.data()),static_cast<ULONG>(n),0)>=0; }
    unsigned char digest[32]{}; if(ok) ok=BCryptFinishHash(hash,digest,sizeof(digest),0)>=0;
    if(hash) BCryptDestroyHash(hash); BCryptCloseAlgorithmProvider(algorithm,0);
    std::ostringstream hex; for(auto b:digest) hex<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<int>(b);
    const auto value=hex.str();
    if(!ok || value!="4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d") { Log("client SHA256 mismatch: %s",value.c_str()); return false; }
    return true;
}
std::wstring Wide(const char* utf8) {
    if(!utf8 || !*utf8) return {};
    int n=MultiByteToWideChar(CP_UTF8,0,utf8,-1,nullptr,0);
    std::wstring result(static_cast<size_t>(n),0);
    MultiByteToWideChar(CP_UTF8,0,utf8,-1,result.data(),n);
    if(!result.empty()) result.pop_back(); return result;
}
static bool WriteFileExclusive(const std::filesystem::path& path,const std::string& content) {
    HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD written=0;
    bool ok=WriteFile(f,content.data(),static_cast<DWORD>(content.size()),&written,nullptr) && written==content.size();
    if(ok) ok=FlushFileBuffers(f)!=FALSE;
    CloseHandle(f); if(!ok) DeleteFileW(path.c_str()); return ok;
}
void Save(const srcstats::Snapshot& snapshot) {
    try {
        auto dir=ModuleDirectory()/L"Statistical_Screen";
        std::filesystem::create_directories(dir);
        auto stamp=snapshot.timestamp; for(char& c:stamp) if(c==':' || c=='.') c='-';
        auto map=snapshot.map; for(char& c:map) if(!(c>='0'&&c<='9') && !(c>='a'&&c<='z') && !(c>='A'&&c<='Z') && c!='-'&&c!='_') c='_';
        if(map.size()>80) map.resize(80);
        auto name=stamp+"_"+map;
        std::filesystem::path stem;
        for(unsigned i=0;;++i) {
            stem=dir/(name+(i?"_"+std::to_string(i):""));
            if(!std::filesystem::exists(stem.wstring()+L".json") && !std::filesystem::exists(stem.wstring()+L".html")) break;
        }
        // CREATE_NEW also protects against accidental overwrite by another writer.
        bool json=WriteFileExclusive(stem.wstring()+L".json",srcstats::ToJson(snapshot));
        bool html=WriteFileExclusive(stem.wstring()+L".html",srcstats::ToHtml(snapshot));
        Log("saved report pair: %s (json=%d html=%d)",srcstats::ToUtf8(stem.filename().wstring()).c_str(),json,html);
    } catch(const std::exception& e) { Log("report save failed: %s",e.what()); }
}
}
