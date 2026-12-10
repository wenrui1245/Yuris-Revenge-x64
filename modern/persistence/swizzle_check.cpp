// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "swizzle.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

EXTERN_C const IID IID_ISwizzle = {0x5FF0CA70, 0x8B12, 0x11D1, {0xB7, 0x08, 0x00, 0xA0, 0x24, 0xDD, 0xAF, 0xD1}};
static_assert(sizeof(void*) == 8);

void Require(bool result, const char* message)
{
	if (!result) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main()
{
	auto token = [](ULONG_PTR id) { return reinterpret_cast<void*>(id); };
	SwizzleManagerClass manager;
	Require(manager.Reset() == S_OK, "empty reset");
	void* empty = nullptr;
	Require(manager.Swizzle(&empty) == S_OK && manager.Reset() == S_OK, "null reference");
	for (LONG missing : {1, 20, 100}) {
		void* first = token(10);
		void* last = token(missing);
		manager.Here_I_Am(10, token(0x123400001010ULL));
		manager.Swizzle(&first);
		manager.Swizzle(&last);
		Require(FAILED(manager.Reset()), "missing mapping must fail");
		Require(first == nullptr && last == nullptr, "failure must not publish partial references");
	}
	void* absent = token(5);
	manager.Swizzle(&absent);
	Require(FAILED(manager.Reset()), "empty mapping table must fail");
	manager.Here_I_Am(5, token(99));
	Require(manager.Reset() == S_OK, "mapping-only reset");
	absent = token(5);
	manager.Swizzle(&absent);
	Require(FAILED(manager.Reset()), "mapping-only reset must discard old mappings");
	manager.Here_I_Am(5, token(99));
	manager.Here_I_Am(5, token(100));
	Require(FAILED(manager.Reset()), "conflicting mapping must fail");
	Require(manager.Swizzle(nullptr) == E_POINTER && FAILED(manager.Reset()), "registration error is latched");
	void* reference = token(5);
	manager.Swizzle(&reference);
	manager.Discard();
	reference = token(77);
	Require(manager.Reset() == S_OK && reference == token(77), "discard must not write stale slots");
	{
		SwizzleManagerClass pending;
		pending.Swizzle(&reference);
		reference = token(77);
	}
	Require(reference == token(77), "destructor must not resolve pending references");
	void* alias = token(7);
	reference = token(7);
	manager.Here_I_Am(7, token(0x123400000077ULL));
	manager.Here_I_Am(7, token(0x123400000077ULL));
	manager.Swizzle(&alias);
	manager.Swizzle(&reference);
	Require(manager.Reset() == S_OK && alias == reference && alias == token(0x123400000077ULL), "alias resolution after failure");
	std::puts("x64 swizzle bounds, aliasing, failure atomicity and discard passed");
}
