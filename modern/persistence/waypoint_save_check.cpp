// SPDX-License-Identifier: GPL-3.0-or-later
#define INCLUDE_COM
#include "always.h"
#include "cstream.h"
#include "classfactory.h"
#include "crc.h"
#include "persiststream.h"
#include "persistence/save_stream.h"
#include "scenario.h"
#include "tracker.h"
#include "waypoint.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

EXTERN_C const CLSID CLSID_WaypointPath = {0xF73125BA, 0x1054, 0x11D2, {0x81, 0x72, 0x00, 0x60, 0x08, 0x05, 0x5B, 0xB5}};
EXTERN_C const IID IID_IRTTITypeInfo = {0x170DAC82, 0x12E4, 0x11D2, {0x81, 0x75, 0x00, 0x60, 0x08, 0x05, 0x5B, 0xB5}};
EXTERN_C const IID IID_ILinkStream = {0x0D5CD78E, 0x6470, 0x11D2, {0x9B, 0x74, 0x00, 0x10, 0x4B, 0x97, 0x2F, 0xE8}};
EXTERN_C const IID IID_ISwizzle = {0x59D55098, 0xFDD8, 0x4806, {0xA7, 0x0C, 0x6A, 0x82, 0x15, 0x02, 0x5B, 0xDF}};
ULONG COMRefCount = 0;

// The fixture runs the real object and registry, without starting a scenario.
// These functions supply dependencies of the engine vtable and initializers.
ScenarioClass *Scen = nullptr;
int ScenarioClass::Get_Unique_ID() { std::abort(); }
void Detach_This_From_All(const AbstractClass *, bool) {}
namespace fastmath {
double sqrt(double value) { return std::sqrt(value); }
double tan(double value) { return std::tan(value); }
double atan(double value) { return std::atan(value); }
}

namespace {

void Require(bool ok, const char *message)
{
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

int Summary(const WaypointPathClass &path)
{
    CRCEngine crc;
    path.Compute_CRC(crc);
    return crc();
}

void CheckRoundTrip(WaypointPathClass &original)
{
    IStreamPtr packed;
    Require(CreateStreamOnHGlobal(nullptr, TRUE, &packed) == S_OK, "create waypoint contents");
    CStreamClass filter;
    Require(filter.Link_Stream(packed) == S_OK, "link waypoint writer");
    const int expected = Summary(original);
    const Coord first = original.Get_Waypoint(0)->Location;
    const Coord second = original.Get_Waypoint(1)->Location;

    // Queue owners' path slots before the global path record, as House::Load
    // does. The slots model owners without depending on the House runtime.
    DynamicVectorClass<WaypointPathClass *> references;
    Require(references.Add(&original) && references.Add(nullptr) && references.Add(&original), "add path reference slots");
    Require(Save_Reference_Vector(&filter, references) == S_OK, "save path references");
    Require(Save_Object_Vector(&filter, WaypointPaths) == S_OK && filter.Unlink_Stream(nullptr) == S_OK,
        "save actual global waypoint path registry");
    Require(NativeSave::ValidateCompressedContents(packed) == S_OK && filter.Link_Stream(packed) == S_OK,
        "preflight and link waypoint reader");

    DynamicVectorClass<WaypointPathClass *> restoredReferences;
    WaypointPathClass *restored;
    {
        SwizzleLoadScope scope;
        Require(Load_Reference_Vector(&filter, restoredReferences) == S_OK, "queue owners' waypoint slots");
        int count;
        Require(Read_Object_Count(&filter, count) == S_OK && count == 1, "read saved path registry count");
        IUnknownPtr object;
        Require(OleLoadFromStream(&filter, IID_IUnknown, reinterpret_cast<void **>(&object)) == S_OK,
            "load waypoint from its real class factory");
        Require(WaypointPaths.Count() == 2 && WaypointPaths[0] == &original, "factory bookkeeping");
        restored = WaypointPaths[1];
        Require(restored != &original && object.GetInterfacePtr() == static_cast<IPersistStream *>(restored),
            "COM result is the new globally registered path");
        Require(filter.Unlink_Stream(nullptr) == S_OK && Swizzler.Reset() == S_OK, "commit path reference fixups");
        Require(restoredReferences.Count() == 3 && restoredReferences[0] == restored &&
            restoredReferences[1] == nullptr && restoredReferences[2] == restored, "both owner slots alias the new path");
        Require(restored->Waypoint_Count() == 2 && restored->Current_Waypoint() == 1 && Summary(*restored) == expected,
            "restore waypoint path count, selection and engine CRC");
        Require(restored->Get_Waypoint(0)->Location == first && restored->Get_Waypoint(1)->Location == second &&
            restored->Get_Waypoint(0) != original.Get_Waypoint(0), "restore coordinates in independent storage");
    }

    delete restored;
    Require(WaypointPaths.Count() == 1 && original.Get_Waypoint(0)->Location == first,
        "deleting restored path leaves source storage intact");
}

void CheckIncompleteRecords(WaypointPathClass &original)
{
    IStreamPtr record;
    Require(CreateStreamOnHGlobal(nullptr, TRUE, &record) == S_OK, "create raw waypoint record");
    Require(OleSaveToStream(&original, record) == S_OK, "write complete raw waypoint record");
    const ULONG fixed = sizeof(CLSID) + sizeof(SwizzleID) + original.Fetch_Object_Size();
    const ULONG tail = sizeof(int) + 2 * sizeof(WaypointClass);
    LARGE_INTEGER zero{};

    // Cut across the count and both points. Each prefix has complete
    // compression framing so the object loader handles the missing bytes.
    for (ULONG extra = 0; extra < tail; ++extra) {
        std::vector<unsigned char> prefix(fixed + extra);
        Require(record->Seek(zero, STREAM_SEEK_SET, nullptr) == S_OK &&
            Read_Exact(record, prefix.data(), static_cast<ULONG>(prefix.size())) == S_OK, "read waypoint prefix");
        IStreamPtr packed;
        Require(CreateStreamOnHGlobal(nullptr, TRUE, &packed) == S_OK, "create prefix contents");
        CStreamClass filter;
        Require(filter.Link_Stream(packed) == S_OK &&
            Write_Exact(&filter, prefix.data(), static_cast<ULONG>(prefix.size())) == S_OK &&
            filter.Unlink_Stream(nullptr) == S_OK, "compress waypoint prefix");
        Require(NativeSave::ValidateCompressedContents(packed) == S_OK && filter.Link_Stream(packed) == S_OK,
            "incomplete waypoint record passes compression preflight");
        {
            SwizzleLoadScope scope;
            IUnknownPtr object;
            Require(FAILED(OleLoadFromStream(&filter, IID_IUnknown, reinterpret_cast<void **>(&object))),
                "reject incomplete waypoint array");
            Require(WaypointPaths.Count() == 2, "find the partially loaded object");
            Require(WaypointPaths[1]->Waypoint_Count() == 0 && WaypointPaths[1]->Current_Waypoint() == -1,
                "incomplete path has no saved array or unfinished waypoint list");
        }
        delete WaypointPaths[1];
        Require(WaypointPaths.Count() == 1 && original.Waypoint_Count() == 2 && original.Get_Waypoint(0) != nullptr,
            "failed object teardown preserves the original path");
    }
}

}

int main()
{
    static_assert(sizeof(void *) == 8);
    Require(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "initialize COM");
    DWORD registration;
    auto *factory = new TClassFactory<WaypointPathClass>;
    Require(CoRegisterClassObject(CLSID_WaypointPath, factory, CLSCTX_INPROC_SERVER,
        REGCLS_MULTIPLEUSE, &registration) == S_OK, "register the production waypoint factory");
    {
        WaypointPathClass original;
        original.ID = 751;
        Require(original.Add_Waypoint(Coord(384, 640, 17)) && original.Add_Waypoint(Coord(640, 896, 35)) &&
            original.Select_Waypoint(Coord(640, 896, 35)), "create two points and select the second");
        CheckIncompleteRecords(original);
        CheckRoundTrip(original);
    }
    Require(WaypointPaths.Count() == 0, "all fixture paths deleted");
    Require(CoRevokeClassObject(registration) == S_OK, "revoke waypoint factory");
    CoUninitialize();
    std::puts("x64 waypoint paths: compressed OLE roundtrip, shared references, engine CRC and incomplete record cleanup passed");
}
