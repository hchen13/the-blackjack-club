#define MOCK_BUILD
#include "api.h"

namespace {
Driver driver;
UINT64 args[32]{}, hash{}, result[4]{};
int pos{};
}

// Supply just the ABI imported by the shipping ASI, inside the test process only.
Driver& Interface() { return driver; }
MOCK_API void scriptRegister(HMODULE, void(*callback)()) { driver.main = callback; }
MOCK_API void scriptUnregister(HMODULE) { driver.main = nullptr; }
MOCK_API void scriptWait(DWORD time) { driver.frame(time); }
MOCK_API void nativeInit(UINT64 id) { hash = id; pos = 0; }
MOCK_API void nativePush64(UINT64 value) { if (pos < 32) args[pos++] = value; }
MOCK_API UINT64* nativeCall() { result[0] = driver.invoke(hash, args); return result; }
MOCK_API UINT64* getGlobalPtr(int index) { return driver.global(index); }
MOCK_API BYTE* getScriptHandleBaseAddress(int handle) {
    return handle == 222 ? reinterpret_cast<BYTE*>(&driver) : nullptr;
}
