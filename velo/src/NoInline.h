#pragma once

// Keeps a function out of its callers, so a rarely taken slow path doesn't
// bloat a fast one that runs for every event or measure: MinGW's SJLJ
// exceptions cost every call of a function with objects to destroy, and a
// large inlined path makes the caller save more registers on every call. GCC
// inlines a function of the same file even when it is large and called from
// a few places, so splitting the slow path out isn't enough on its own.
#if defined(__GNUC__)
#define VELO_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define VELO_NOINLINE __declspec(noinline)
#else
#define VELO_NOINLINE
#endif
