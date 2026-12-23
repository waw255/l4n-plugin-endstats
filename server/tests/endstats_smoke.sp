// Test-only helper for an isolated, empty local server. Do not ship in plugins/.
#pragma semicolon 1
#pragma newdecls required
#include <sourcemod>
#include <sdktools>

int extra, first;
public void OnPluginStart() {
    RegServerCmd("sm_endstats_next", Next);
    RegServerCmd("sm_endstats_dump", Dump);
    RegServerCmd("sm_endstats_smoke", RunSmoke);
}
public Action RunSmoke(int args) {
    int survivors;
    first = extra = 0;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsClientInGame(c)) continue;
        if (!IsFakeClient(c)) return Plugin_Handled;
        if (GetClientTeam(c) == 2) {
            if (!first) first = c;
            survivors++;
        }
    }
    if (!first) return Plugin_Handled;
    if (survivors < MaxClients) {
        extra = CreateFakeClient("EndStats test");
        if (extra) ChangeClientTeam(extra, 2);
    }
    // These counter values are for a disposable local bot session only.
    SetEntProp(first, Prop_Send, "m_checkpointZombieKills", 65534, 4, 0);
    ServerCommand("sm_endstats_snapshot;sm_endstats_next");
    return Plugin_Handled;
}
public Action Next(int args) {
    if (!first || !IsClientInGame(first) || !IsFakeClient(first)) return Plugin_Handled;
    SetEntProp(first, Prop_Send, "m_checkpointZombieKills", 65540, 4, 0);
    ServerCommand("sm_endstats_snapshot;sm_endstats_dump");
    return Plugin_Handled;
}
public Action Dump(int args) {
    int table = FindStringTable("InfoPanel");
    int index = FindStringIndex(table, "l4n_endstats_v1");
    if (index == INVALID_STRING_INDEX) return Plugin_Handled;
    static char data[15000];
    GetStringTableData(table, index, data, sizeof(data));
    char path[PLATFORM_MAX_PATH];
    BuildPath(Path_SM, path, sizeof(path), "data/endstats-smoke.txt");
    File file = OpenFile(path, "wb");
    if (file != null) {
        file.WriteString(data, false);
        delete file;
        PrintToServer("[EndStats test] %d bytes exported", strlen(data));
    }
    if (extra && IsClientInGame(extra) && IsFakeClient(extra)) KickClient(extra, "Smoke test complete");
    return Plugin_Handled;
}
