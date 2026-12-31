#pragma once
#include <windows.h>

#ifdef MOCK_BUILD
#define MOCK_API __declspec(dllexport)
#else
#define MOCK_API __declspec(dllimport)
#endif
struct Driver {
    void (*main)(){};
    void (*frame)(DWORD){};
    UINT64* (*global)(int){};
    UINT64 (*invoke)(UINT64, const UINT64*){};
};

MOCK_API Driver& Interface();
