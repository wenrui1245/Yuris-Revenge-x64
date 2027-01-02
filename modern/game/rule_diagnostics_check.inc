// SPDX-License-Identifier: GPL-3.0-or-later
// Included by native_ares_check.cpp before any game objects are created.
static void CheckRuleDiagnostics() {
    namespace Log = YR::DebugLog;
    namespace Diag = YR::RuleDiagnostics;
    wchar_t temp[MAX_PATH]{}, file[MAX_PATH]{}, saved[MAX_PATH]{};
    const auto length = GetTempPathW(MAX_PATH,temp);
    if (!length || length >= MAX_PATH || !GetTempFileNameW(temp,L"yrd",0,file)) {
        Check(false,"create rule diagnostics test log");
        return;
    }
    wcscpy_s(saved,Log::path);
    wcscpy_s(Log::path,file);
    const bool enabled = Log::enabled, initialized = Log::initialized;
    const auto matches = Log::matches;
    const auto loaded = StringTable::IsLoaded;
    Log::initialized = true;
    Log::enabled = false;
    CCINIClass rules, map, art;
    rules.Put_String("Test","BadFlag","perhaps");
    {
        Diag::Report off(rules,map);
        Diag::Layer layer(rules);
        Check(!Diag::reading,"disabled log does not capture rules");
        rules.Get_Bool("Test","BadFlag",false);
    }
    Log::enabled = true;
    StringTable::IsLoaded = 1;
    {
        SuperWeaponTypeClass nuke("TestNuke");
        rules.Put_String("TestNuke","Type","MultiMissile");
        rules.Put_String("Test","UIName","Name:DiagMissing");
        rules.Put_String("Test","Hex","$FF");
        rules.Put_String("Test","Hex2","FFh");
        rules.Put_String("Test","Flag","0");
        rules.Put_String("Test","Scale","25%");
        rules.Put_String("Test","Survivor.Pilots","2%");
        rules.Put_String("Test","Survivor.RookiePilotChance","75%");
        art.Put_String("Test","Ignored","bad");
        map.Put_String("Test","Count","9wrong");
        Diag::Report report(rules,map);
        {
            Diag::Layer layer(rules);
            rules.Get_Bool("Test","BadFlag",true);
            rules.Get_Bool("Test","BadFlag",false);
            rules.Get_Int("Test","Hex",0);
            rules.Get_Int("Test","Hex2",0);
            rules.Get_Bool("Test","Flag",true);
            rules.Get_Float("Test","Scale",0);
            rules.Get_Int("Test","Survivor.Pilots",0);
            rules.Get_Int("Test","Survivor.RookiePilotChance",0);
            art.Get_Int("Test","Ignored",1);
            wchar_t value[64]{};
            rules.ReadStringtableEntry("Test","UIName",value,64);
            nuke.Read_INI(rules);
            Diag::Missing(rules,"Test","Skipped","<none>","unresolved object");
        }
        {
            Diag::Layer layer(map);
            Check(map.Get_Int("Test","Count",0)==9,"diagnostic preserves numeric prefix behavior");
        }
        report.Finish();
    }
    auto lookup=[](const char* label){ return StringTable::LoadString(label,nullptr,__FILE__,__LINE__); };
    lookup("NAME:DIAGMISSING");
    lookup("NOSTR:Test");
    const auto* first=lookup("TXT_DIAG_RUNTIME");
    lookup("txt_diag_runtime");
    ++Log::matches;
    Check(first==lookup("TXT_DIAG_RUNTIME"),"cached CSF fallback stays valid across matches");
    Log::matches=matches;
    StringTable::IsLoaded=loaded;
    Log::enabled=enabled;
    Log::initialized=initialized;
    wcscpy_s(Log::path,saved);
    std::string output;
    if (auto* input=_wfopen(file,L"rb")) {
        char line[1024];
        while (fgets(line,sizeof(line),input)) output+=line;
        fclose(input);
    }
    DeleteFileW(file);
    const auto has=[&](const char* part){return output.find(part)!=std::string::npos;};
    Check(has("[Rule diagnostics]") && has("(rules) [Test] BadFlag=perhaps") &&
        has("(map) [Test] Count=9wrong") && has("[TestNuke] Nuke.Payload=NukePayload") &&
        has("Survivor.Pilots=2%") && has("INI warnings=4 CSF missing=1"),"rule warnings include implicit payload, distinguish layers and deduplicate");
    const std::string key="CSF missing label 'TXT_DIAG_RUNTIME'";
    Check(has("[Test] UIName=Name:DiagMissing") && !has("NAME:DIAGMISSING") && !has("NOSTR:") &&
        !has("txt_diag_runtime") && output.find(key)!=output.rfind(key) &&
        output.find(key,output.find(key)+1)==output.rfind(key),"CSF warnings deduplicate per match and ignore literal text");
}
