// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <comdef.h>

// In-memory IStream with observable failures for persistence regression tests.
class StreamFixture : public IStream {
public:
    IStreamPtr backing;
    ULONG refs = 1;
    unsigned writes = 0, commits = 0;
    unsigned shortWriteOn = 0;
    bool rejectCommit = false;
    StreamFixture() { CreateStreamOnHGlobal(nullptr, TRUE, &backing); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_IStream && id != IID_ISequentialStream) return E_NOINTERFACE;
        *out = static_cast<IStream*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE Read(void *data, ULONG size, ULONG *count) override { return backing->Read(data, size, count); }
    HRESULT STDMETHODCALLTYPE Write(const void *data, ULONG size, ULONG *count) override {
        ++writes;
        if (writes == shortWriteOn) return backing->Write(data, size ? size - 1 : 0, count);
        return backing->Write(data, size, count);
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER offset, DWORD origin, ULARGE_INTEGER *position) override { return backing->Seek(offset, origin, position); }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER size) override { return backing->SetSize(size); }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream *to, ULARGE_INTEGER size, ULARGE_INTEGER *read, ULARGE_INTEGER *written) override { return backing->CopyTo(to, size, read, written); }
    HRESULT STDMETHODCALLTYPE Commit(DWORD flags) override { ++commits; return rejectCommit ? STG_E_ACCESSDENIED : backing->Commit(flags); }
    HRESULT STDMETHODCALLTYPE Revert() override { return backing->Revert(); }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER a, ULARGE_INTEGER b, DWORD c) override { return backing->LockRegion(a, b, c); }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER a, ULARGE_INTEGER b, DWORD c) override { return backing->UnlockRegion(a, b, c); }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG *stat, DWORD flags) override { return backing->Stat(stat, flags); }
    HRESULT STDMETHODCALLTYPE Clone(IStream **stream) override { return backing->Clone(stream); }
};
