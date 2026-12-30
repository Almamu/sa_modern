// The checked accessors' debug test (#6074): AsPed, AsVehicle, AsTask<T> and
// the others test, in a debug build, that what they're handed is the type the
// caller has just tested it to be. A release build tests nothing, so the
// accessors cost nothing and behave as the casts they replace. The test is on
// in an MSVC build with _DEBUG and in a CMake build without NDEBUG: the
// Windows Normal configuration defines neither, so assert() alone would have
// been on in the release exes.
#pragma once

#if (defined(_MSC_VER) && defined(_DEBUG)) ||                                  \
    (!defined(_MSC_VER) && !defined(NDEBUG))
#include <cassert>
#define GTASA_TYPE_ASSERT(cond) assert(cond)
#else
// unevaluated: the test still compiles, and costs nothing
#define GTASA_TYPE_ASSERT(cond) ((void)sizeof((cond)))
#endif
