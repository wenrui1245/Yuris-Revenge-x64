// SPDX-License-Identifier: GPL-3.0-or-later

static void PhobosLightSaveChecks()
{
    auto *building = new (new unsigned char[sizeof(BuildingClass)]{}) BuildingClass(NoInitClass());
    BuildingTypeClass type("PHOBOSLIGHTSAVE");
    building->Class = &type;
    LightSourceClass original, restored;
    const int lights = LightSources.Count();
    building->LightSource = &original;
    IStream *stream = nullptr;
    Swizzler.Discard();
    bool ok = SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
        SUCCEEDED(building->Save(stream, FALSE));
    building->LightSource = nullptr;
    ok = ok && SUCCEEDED(stream->Seek({}, STREAM_SEEK_SET, nullptr)) &&
        SUCCEEDED(building->Load(stream)) && building->LightSource == nullptr &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&type), &type)) &&
        SUCCEEDED(Swizzler.Here_I_Am(reinterpret_cast<SwizzleID>(&original), &restored)) &&
        SUCCEEDED(Swizzler.Reset());
    Check(ok && building->LightSource == &restored && LightSources.Count() == lights,
        "building load relocates its saved light without creating a duplicate source");
    Swizzler.Discard();
    if (stream) stream->Release();
    building->Detach(&restored, true);
    Check(!building->LightSource, "destroyed restored light clears its building reference");
    // NoInit registers Technos, and Load registers the target ID. Remove both
    // before freeing the zero-world fixture without its map-dependent destructor.
    Technos.Delete(building);
    TargetTracker.Remove_Index(building->Fetch_ID());
    delete [] reinterpret_cast<unsigned char *>(building);
}
