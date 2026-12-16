#include "platform.h"
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <string_view>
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
Settings LoadSettings(const std::filesystem::path& path) {
    Settings result;
    auto read=[&](const wchar_t* key) {
        wchar_t buf[24]{};
        GetPrivateProfileStringW(L"SrcStats",key,L"",buf,24,path.c_str());
        return std::wstring(buf);
    };
    result.autoSave=read(L"AutoSave")==L"1";
    result.log=read(L"Log")==L"1";
    result.useServerStats=read(L"UseServerStats")!=L"0";
    const auto limit=read(L"MaxRecords");
    if(!limit.empty() && limit.size()<=6 && limit.find_first_not_of(L"0123456789")==std::wstring::npos) {
        const auto n=std::stoul(limit);
        if(n>0) result.maxRecords=n;
    }
    return result;
}
const Settings& Config() {
    static const Settings settings=LoadSettings(ModuleDirectory()/L"plugin_SrcStats.ini");
    return settings;
}
std::string Timestamp() {
    SYSTEMTIME t{}; GetLocalTime(&t);
    char s[48]; sprintf_s(s,"%04u-%02u-%02uT%02u:%02u:%02u.%03u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
    return s;
}
void Log(const char* format, ...) {
    if(!Config().log) return;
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
namespace {
namespace fs=std::filesystem;
bool ReportName(std::wstring_view stem) {
    constexpr std::wstring_view pattern=L"0000-00-00T00-00-00-000_";
    if(stem.size()<=pattern.size() || stem.size()>115) return false;
    for(size_t i=0;i<pattern.size();++i) {
        if(pattern[i]==L'0' ? (stem[i]<L'0' || stem[i]>L'9') : stem[i]!=pattern[i]) return false;
    }
    return stem.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-",pattern.size())==stem.npos;
}
bool ReportFile(const fs::path& path,std::string_view prefix) {
    const DWORD attrs=GetFileAttributesW(path.c_str());
    if(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_READONLY)) return false;
    std::ifstream file(path,std::ios::binary);
    std::string bytes(prefix.size(),'\0');
    return file.read(bytes.data(),static_cast<std::streamsize>(bytes.size())) && bytes==prefix;
}
void Prune(const fs::path& dir,size_t limit) {
    struct Record {fs::path json,html;std::wstring stamp;fs::file_time_type written;};
    std::vector<Record> records;
    for(const auto& entry:fs::directory_iterator(dir)) {
        const auto& path=entry.path();
        const auto stem=path.stem().wstring();
        if(path.extension()!=L".json" || !ReportName(stem)) continue;
        auto html=path;html.replace_extension(L".html");
        if(!ReportFile(path,"{\n  \"schemaVersion\":1,\n  \"map\":") ||
           !ReportFile(html,"<!doctype html>\n<html lang=\"zh-CN\"><meta charset=\"utf-8\">"
                      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>终局统计 — ")) continue;
        records.push_back({path,html,stem.substr(0,23),entry.last_write_time()});
    }
    if(records.size()<=limit) return;
    std::sort(records.begin(),records.end(),[](const Record& a,const Record& b) {
        return std::tie(a.stamp,a.written,a.json)<std::tie(b.stamp,b.written,b.json);
    });
    for(size_t i=0;i<records.size()-limit;++i) {
        if(!DeleteFileW(records[i].html.c_str()) || !DeleteFileW(records[i].json.c_str())) {
            Log("report cleanup incomplete, Windows error %lu",GetLastError());
            break;
        }
    }
}
}
bool SaveReport(const srcstats::Snapshot& snapshot,const fs::path& dir,const Settings& settings) {
    if(!settings.autoSave || !settings.maxRecords) return false;
    fs::create_directories(dir);
    if(GetFileAttributesW(dir.c_str())&FILE_ATTRIBUTE_REPARSE_POINT) return false;
    auto stamp=snapshot.timestamp;
    for(char& c:stamp) if(c==':' || c=='.') c='-';
    auto map=snapshot.map.empty()?"unknown":snapshot.map.substr(0,80);
    for(char& c:map) if(!(c>='0'&&c<='9') && !(c>='a'&&c<='z') && !(c>='A'&&c<='Z') && c!='-'&&c!='_') c='_';
    const auto name=stamp+"_"+map;
    if(!ReportName(Wide(name.c_str()))) return false;
    const auto json=srcstats::ToJson(snapshot),html=srcstats::ToHtml(snapshot);
    for(unsigned i=0;i<10000;++i) {
        const auto stem=name+(i?"_"+std::to_string(i):"");
        const auto j=dir/(stem+".json"),h=dir/(stem+".html");
        if(fs::exists(j) || fs::exists(h)) continue;
        if(!WriteFileExclusive(j,json)) return false;
        if(!WriteFileExclusive(h,html)) {DeleteFileW(j.c_str());return false;}
        Prune(dir,settings.maxRecords);
        return true;
    }
    return false;
}
void Save(const srcstats::Snapshot& snapshot) {
    if(!Config().autoSave) return;
    try {
        const bool saved=SaveReport(snapshot,ModuleDirectory()/L"Statistical_Screen",Config());
        Log("save HTML + JSON: %s",saved?"ok":"failed");
    } catch(const std::exception& e) { Log("report save failed: %s",e.what()); }
}
}
