// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>

namespace YR::Display {
struct BuildingDepth {
    int x{}, y{}, width{}, height{};
    const unsigned char* pixels{};

    int Height(int u,int v) const
    {
        if (u<x || v<y || u>=x+width || v>=y+height) return -1;
        return int(pixels[(v-y)*width+u-x])-1;
    }

    // Some cropped depth exports include a pedestal below the visible slab.
    // Require a broad, nearly level high floor below the sprite origin and
    // real relief above it. A partial roof or a single high edge is not ground.
    int FoundationOffset() const noexcept
    {
        if (!pixels || width<32 || height<32 || y>=0 || y+height*3/4<0) return 0;
        int low=255, count=0;
        unsigned char bins[257]{};
        for (int row=12;row<16;++row) {
            const auto* line=pixels+(height*row/16)*width;
            for (int col=1;col<16;++col) {
                const int z=int(line[width*col/16])-1;
                if (z<0) continue;
                if (z<32) return 0;
                low=(std::min)(low,z);
                ++count;
                ++bins[z];
            }
        }
        if (count<12 || (bins[low]+bins[low+1]+bins[low+2])*3<count*2) return 0;
        for (int row=1;row<=2;++row)
            for (int col=1;col<8;++col)
                if (int(pixels[(height*row/4)*width+width*col/8])-1>=low+16) return low;
        return 0;
    }

    // YRD1 is an offline, little-endian index and byte height atlas.
    // Do not reinterpret file bytes as aligned structs or trusted strings.
    static BuildingDepth Find(std::span<const unsigned char> bytes,const char* id)
    {
        if (!id || bytes.size()<8 || std::memcmp(bytes.data(),"YRD1",4)!=0) return {};
        char key[16]{};
        size_t n=0;
        for (;id[n];++n) {
            if (n>=sizeof(key)-1) return {};
            key[n]=id[n]>='a' && id[n]<='z' ? char(id[n]-32) : id[n];
        }
        auto read=[&]<typename T>(size_t offset) {
            T result;
            std::memcpy(&result,bytes.data()+offset,sizeof(T));
            return result;
        };
        const unsigned count=read.operator()<uint32_t>(4);
        if (!n || count>65536 || bytes.size()<8+28*count) return {};
        unsigned lo=0,hi=count;
        while (lo<hi) {
            const unsigned mid=lo+(hi-lo)/2;
            const unsigned at=8+28*mid;
            const int cmp=std::memcmp(key,bytes.data()+at,16);
            if (cmp<0) hi=mid;
            else if (cmp>0) lo=mid+1;
            else {
                const unsigned begin=read.operator()<uint32_t>(at+24);
                const int w=read.operator()<uint16_t>(at+20), h=read.operator()<uint16_t>(at+22);
                if (w<=0 || h<=0 || w>2048 || h>2048 || begin<8+28*count ||
                    begin>bytes.size() || size_t(w*h)>bytes.size()-begin) return {};
                return {read.operator()<int16_t>(at+16),read.operator()<int16_t>(at+18),
                    w,h,bytes.data()+begin};
            }
        }
        return {};
    }
};
} // namespace YR::Display
