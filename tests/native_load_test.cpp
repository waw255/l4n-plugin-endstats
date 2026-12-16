#include <windows.h>
#include <cstdio>
#include <cstring>
#include "l4n_plugin.h"
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) return 2;
    auto module=LoadLibraryW(argv[1]);
    if(!module) {printf("LoadLibrary failed %lu\n",GetLastError());return 1;}
    auto get=reinterpret_cast<GetL4NPluginInstanceFunc>(GetProcAddress(module,"GetL4NPluginInstance"));
    if(!get) return 1;
    auto plugin=get();
    if(!plugin || plugin->GetInterfaceVersion()!=1 || strcmp(plugin->GetName(),"l4n_srcstats")!=0 || strcmp(plugin->GetVersion(),"0.2.1")!=0 || plugin!=get()) return 1;
    plugin->OnModuleLoaded("unrelated",0);plugin->OnGameLaunch();
    FreeLibrary(module);puts("native load / export / L4N ABI: PASS");return 0;
}
