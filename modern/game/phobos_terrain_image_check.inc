// SPDX-License-Identifier: GPL-3.0-or-later
// Include at file scope before the native fixture's anonymous namespace.
#include "terrtype.h"
#include "filesystem.h"
#include "globals.h"
#include "msanim.h"
#include <string>

extern void Uncache_Shape(char const *name);
extern int SHPReferenceCount;

namespace YR::Tests {
struct TerrainImageOwnership {
    static void Run(void (*check)(bool, char const *))
    {
        const std::string name = "F04IMG" + std::to_string(GetCurrentProcessId());
        const auto shp = name + ".shp", tem = name + ".tem";
        const unsigned short header[] = {0, 3, 2, 0};
        auto write = [&](std::string const &path) {
            HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            DWORD length = 0;
            bool ok = WriteFile(file, header, sizeof(header), &length, nullptr) && length == sizeof(header);
            CloseHandle(file);
            if (!ok) DeleteFileA(path.c_str());
            return ok;
        };
        const bool madeShape = write(shp), madeTheater = write(tem);
        check(madeShape && madeTheater, "Phobos F04 terrain ownership creates isolated image fixtures");
        if (!madeShape || !madeTheater) {
            if (madeShape) DeleteFileA(shp.c_str());
            if (madeTheater) DeleteFileA(tem.c_str());
            return;
        }
        const int registrations = TerrainTypes.Count();
        const int referenceCount = SHPReferenceCount;
        auto *reference = static_cast<SHPReference const *>(FileSystem::LoadFile(shp.c_str(), false));
        check(reference && reference->Flags == -1, "Phobos F04 SHP load uses the actual shared reference cache");
        if (reference) {
            auto *first = new TerrainTypeClass(name.c_str());
            first->ImageData = reference;
            first->ImageAllocated = false;
            delete first;
            check(FileSystem::LoadFile(shp.c_str(), false) == reference &&
                !strcmp(reference->Filename, shp.c_str()) && reference->Flags == -1,
                "Phobos F04 destroying a terrain type preserves the cached SHP reference");
            {
                TerrainTypeClass terrain(name.c_str());
                terrain.ImageData = reference;
                terrain.ImageAllocated = false;
                terrain.IsTheater = true;
                TerrainTypeClass::Init(THEATER_TEMPERATE);
                check(terrain.ImageAllocated && terrain.ImageData &&
                    !memcmp(terrain.ImageData, header, sizeof(header)) && reference->Flags == -1,
                    "Phobos F04 theater initialization owns raw bytes and leaves borrowed references intact");
                TerrainTypeClass::Init(THEATER_TEMPERATE);
                check(terrain.ImageAllocated && terrain.ImageData &&
                    !memcmp(terrain.ImageData, header, sizeof(header)),
                    "Phobos F04 repeated theater initialization replaces owned image arrays");
                check(DeleteFileA(tem.c_str()), "Phobos F04 terrain fixture closes the loaded theater file");
                TerrainTypeClass::Init(THEATER_TEMPERATE);
                check(!terrain.ImageData && !terrain.ImageAllocated,
                    "Phobos F04 missing replacement clears image ownership");
            }
            // Free only this fixture's cache reference, preserving other cached images.
            auto *ref = const_cast<SHPReference *>(reference);
            Uncache_Shape(shp.c_str());
            delete ref;
            SHPReferenceCount = referenceCount;
        } else DeleteFileA(tem.c_str());
        check(TerrainTypes.Count() == registrations && DeleteFileA(shp.c_str()),
            "Phobos F04 terrain ownership releases test registrations and files");
    }
};
}
