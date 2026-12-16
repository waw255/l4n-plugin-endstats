#pragma semicolon 1
#pragma newdecls required
#include <sourcemod>
#include <sdktools>

public Plugin myinfo = {
    name = "SrcStats campaign bridge", author = "SrcStats",
    description = "Survivor totals for the L4N stats crawl", version = "0.3.0"
};

#define TABLE_KEY "l4n_srcstats_v1"
#define MAX_ROWS 32
#define MAX_PACKET 15000
#define FIRED 34
#define HITS 35
#define HEADS 36
#define COUNTERS 37

// CStatCollection::StatType. Derive 1, 2, 9 and the percentages on publication.
static const int killTypes[] = {28, 22, 21, 20, 25, 24, 23, 26, 27};
static const int scalarTypes[] = {3,4,5,6,7,8,12,13,14,15,16,17,18,19,31,33};
static const char props[][] = {
    "m_checkpointReviveOtherCount", "m_checkpointDamageTaken", "m_checkpointIncaps",
    "m_checkpointDamageToTank", "m_checkpointDamageToWitch", "m_checkpointHeadshots",
    "m_checkpointDeaths", "m_checkpointMedkitsUsed", "m_checkpointPillsUsed",
    "m_checkpointMolotovsUsed", "m_checkpointPipebombsUsed", "m_checkpointBoomerBilesUsed",
    "m_checkpointAdrenalinesUsed", "m_checkpointDefibrillatorsUsed",
    "m_checkpointFirstAidShared", "m_checkpointMeleeKills"
};
ConVar enabled, debug;
StringMap history;
int previous[MAXPLAYERS+1][COUNTERS], current[MAXPLAYERS+1][COUNTERS];
int accounts[MAXPLAYERS+1];
bool gotHit[MAXPLAYERS+1], gotHead[MAXPLAYERS+1];
bool transition, inMap, published;
int epoch;

public void OnPluginStart() {
    if (GetEngineVersion() != Engine_Left4Dead2) SetFailState("Left 4 Dead 2 only");
    history = new StringMap();
    enabled = CreateConVar("sm_srcstats_enable", "1", "Publish campaign stats to L4N clients", FCVAR_NONE, true, 0.0, true, 1.0);
    debug = CreateConVar("sm_srcstats_debug", "0", "Log snapshot size and row count", FCVAR_NONE, true, 0.0, true, 1.0);
    enabled.AddChangeHook(EnableChanged);
    AutoExecConfig(true, "srcstats");
    RegServerCmd("sm_srcstats_snapshot", CommandSnapshot, "Publish and verify the current InfoPanel snapshot");
    HookEvent("round_start", RoundStart, EventHookMode_PostNoCopy);
    HookEvent("round_end", RoundEnd, EventHookMode_PostNoCopy);
    HookEvent("player_team", TeamChange, EventHookMode_Pre);
    HookEvent("map_transition", Transition, EventHookMode_PostNoCopy);
    HookEvent("finale_vehicle_leaving", Finale, EventHookMode_PostNoCopy);
    HookEvent("finale_win", Finale, EventHookMode_PostNoCopy);
    HookEvent("award_earned", Award);
    HookEvent("weapon_fire", Shot);
    HookEvent("infected_hurt", Hit);
    HookEvent("player_hurt", Hit);
    UserMsg msg = GetUserMessageId("StatsCrawlMsg");
    if (msg != INVALID_MESSAGE_ID) HookUserMessage(msg, StatsCrawl);
}

void ResetClient(int c) {
    for (int i = 0; i < COUNTERS; i++) {
        previous[c][i] = 0;
        current[c][i] = 0;
    }
    gotHit[c] = gotHead[c] = false;
    accounts[c] = 0;
}
public void OnMapStart() {
    if (!transition) history.Clear();
    transition = published = false;
    inMap = true;
    epoch++;
    for (int c = 1; c <= MaxClients; c++) ResetClient(c);
    CreateTimer(1.0, Sample, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);
}
public void OnMapEnd() {
    inMap = false;
    epoch++;
}
public void OnPluginEnd() {
    if (inMap && published) WriteTable("");
}
public void EnableChanged(ConVar convar, const char[] oldValue, const char[] newValue) {
    if (inMap && !enabled.BoolValue && published) WriteTable("");
}
public void OnClientPutInServer(int client) {
    ResetClient(client);
}
bool Survivor(int c) {
    return c > 0 && IsClientInGame(c) && GetClientTeam(c) == 2;
}
int Account(int c) {
    if (!accounts[c] && !IsFakeClient(c)) accounts[c] = GetSteamAccountID(c);
    return accounts[c];
}

// Persist only completed segments, keyed by validated Steam account. Repeated
// publication of a live segment never adds it to campaign history twice.
void Totals(int c, int values[COUNTERS]) {
    int id = Account(c);
    char key[16];
    IntToString(id, key, sizeof(key));
    bool found = id != 0 && history.GetArray(key, values, COUNTERS);
    for (int i = 0; i < COUNTERS; i++) values[i] = (found ? values[i] : 0) + current[c][i];
}
void Commit(int c) {
    int id = Account(c);
    if (id == 0) return;
    int values[COUNTERS];
    Totals(c, values);
    char key[16];
    IntToString(id, key, sizeof(key));
    history.SetArray(key, values, COUNTERS);
}
public void OnClientDisconnect(int client) {
    if (inMap && !transition && (accounts[client] || IsClientInGame(client))) {
        if (Survivor(client)) Capture(client);
        Commit(client);
    }
    ResetClient(client);
}
public void TeamChange(Event event, const char[] name, bool dontBroadcast) {
    if (!inMap || transition || event.GetInt("oldteam") != 2) return;
    int c = GetClientOfUserId(event.GetInt("userid"));
    if (c && IsClientInGame(c)) Capture(c);
}
public void RoundEnd(Event event, const char[] name, bool dontBroadcast) {
    if (inMap && !transition) CaptureAll();
}
public void Transition(Event event, const char[] name, bool dontBroadcast) {
    if (transition) return;
    for (int c = 1; c <= MaxClients; c++) {
        if (!IsClientInGame(c)) continue;
        if (Survivor(c)) Capture(c);
        Commit(c);
    }
    transition = true;
}
public void RoundStart(Event event, const char[] name, bool dontBroadcast) {
    epoch++;
    if (published) WriteTable("");
    published = false;
    if (transition) return;
    // A wipe resets checkpoint netprops. Keep the mission totals.
    for (int c = 1; c <= MaxClients; c++) {
        for (int i = 0; i < COUNTERS; i++) previous[c][i] = 0;
        gotHit[c] = gotHead[c] = false;
    }
}

void Capture(int c) {
    Account(c);
    for (int i = 0; i < sizeof(killTypes); i++) {
        int index = killTypes[i];
        int low = GetEntProp(c, Prop_Send, "m_checkpointZombieKills", 4, i) & 0xffff;
        int last = previous[c][index];
        // A drop away from the 16-bit boundary indicates a reset by the game or another mod.
        if (low < last && (last < 61440 || low >= 4096)) last = 0;
        current[c][index] += (low - last) & 0xffff;
        previous[c][index] = low;
    }
    for (int i = 0; i < sizeof(props); i++) {
        int index = scalarTypes[i];
        int value = GetEntProp(c, Prop_Send, props[i]);
        int last = previous[c][index];
        current[c][index] += value >= last ? value-last : value;
        previous[c][index] = value;
    }
}
void CaptureAll() {
    for (int c = 1; c <= MaxClients; c++) if (Survivor(c)) Capture(c);
}
public Action Sample(Handle timer) {
    if (inMap && !transition) CaptureAll();
    return Plugin_Continue;
}

// award.h. Mission award counters have only 8 network bits.
public void Award(Event event, const char[] name, bool dontBroadcast) {
    int c = GetClientOfUserId(event.GetInt("userid"));
    if (!Survivor(c) || transition) return;
    switch (event.GetInt("award")) {
        case 67: current[c][10]++;
        case 70: current[c][30]++;
        case 87: current[c][0]++;
        case 94: current[c][29]++;
    }
}
public void Shot(Event event, const char[] name, bool dontBroadcast) {
    int c = GetClientOfUserId(event.GetInt("userid"));
    if (!Survivor(c) || transition) return;
    char item[48];
    event.GetString("weapon", item, sizeof(item));
    if (StrEqual(item, "molotov") || StrEqual(item, "pipe_bomb") || StrEqual(item, "vomitjar")) return;
    current[c][FIRED]++;
    gotHit[c] = gotHead[c] = false;
}
public void Hit(Event event, const char[] name, bool dontBroadcast) {
    int c = GetClientOfUserId(event.GetInt("attacker"));
    if (!Survivor(c) || transition || !current[c][FIRED]) return;
    if ((event.GetInt("type") & ((1 << 1) | (1 << 29))) == 0) return;
    if (name[0] == 'p' && Survivor(GetClientOfUserId(event.GetInt("userid")))) return;
    if (!gotHit[c]) {
        gotHit[c] = true;
        current[c][HITS]++;
    }
    if (!gotHead[c] && event.GetInt("hitgroup") == 1) {
        gotHead[c] = true;
        current[c][HEADS]++;
    }
}

bool WriteTable(const char[] data) {
    int table = FindStringTable("InfoPanel");
    if (table == INVALID_STRING_TABLE) return false;
    int index = FindStringIndex(table, TABLE_KEY);
    if (index == INVALID_STRING_INDEX && (data[0] == 0 || GetStringTableNumStrings(table) >= GetStringTableMaxStrings(table))) return false;
    int size = strlen(data)+1;
    bool lock = LockStringTables(false);
    if (index == INVALID_STRING_INDEX) AddToStringTable(table, TABLE_KEY, data, size);
    else SetStringTableData(table, index, data, size);
    LockStringTables(lock);
    index = FindStringIndex(table, TABLE_KEY);
    if (index == INVALID_STRING_INDEX || GetStringTableDataLength(table, index) != size) return false;
    static char check[MAX_PACKET];
    GetStringTableData(table, index, check, sizeof(check));
    return StrEqual(data, check);
}

bool Publish(bool verbose = false) {
    if (!inMap || !enabled.BoolValue || transition) return false;
    int roster[MAX_ROWS], count;
    for (int c = 1; c <= MaxClients && count < MAX_ROWS; c++) {
        if (Survivor(c)) roster[count++] = c;
    }
    if (!count) return false;
    char map[256];
    GetCurrentMap(map, sizeof(map));
    static char data[MAX_PACKET];
    int pos = FormatEx(data, sizeof(data), "SS1|%s|%d\n", map, count);
    for (int r = 0; r < count; r++) {
        int c = roster[r], owner = c;
        bool bot = IsFakeClient(c);
        if (bot && HasEntProp(c, Prop_Send, "m_humanSpectatorUserID")) {
            int idle = GetClientOfUserId(GetEntProp(c, Prop_Send, "m_humanSpectatorUserID"));
            if (idle && IsClientInGame(idle) && GetClientTeam(idle) == 1 && !IsFakeClient(idle)) owner = idle;
        }
        Capture(c);
        int v[COUNTERS];
        Totals(owner, v);
        for (int i = 20; i <= 27; i++) v[2] += v[i];
        v[1] = v[9] = v[28] + v[2];
        v[11] = v[FIRED] ? (v[HITS]*100)/v[FIRED] : 0;
        v[32] = v[HITS] ? (v[HEADS]*100)/v[HITS] : 0;
        if (sizeof(data)-pos < 12*39+1) return false;
        pos += FormatEx(data[pos], sizeof(data)-pos, "%d,%d,%u,%d,%d", c, GetClientUserId(c), Account(owner), bot, GetEntProp(c, Prop_Send, "m_survivorCharacter"));
        for (int i = 0; i < 34; i++) pos += FormatEx(data[pos], sizeof(data)-pos, ",%d", v[i]);
        data[pos++] = '\n';
        data[pos] = 0;
    }
    bool ok = WriteTable(data);
    if (ok) published = true;
    if (verbose || debug.BoolValue) PrintToServer("[SrcStats] InfoPanel verified=%d rows=%d bytes=%d", ok, count, pos+1);
    return ok;
}
public Action CommandSnapshot(int args) {
    if (!Publish(true)) PrintToServer("[SrcStats] No snapshot (disabled, transitioning, empty roster or table unavailable)");
    return Plugin_Handled;
}
public void Finale(Event event, const char[] name, bool dontBroadcast) {
    Publish();
    RequestFrame(AfterFinale, epoch);
}
public void AfterFinale(int generation) {
    if (generation == epoch) Publish();
}
public Action StatsCrawl(UserMsg msg, BfRead buffer, const int[] players, int count, bool reliable, bool init) {
    // Earlier finale events give the string table time to reach clients before the crawl.
    Publish();
    return Plugin_Continue;
}
