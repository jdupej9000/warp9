#pragma once

#include <stdint.h>
#include <assert.h>

// Set to have CPD use double accumulators in some cases, instead of float. This should
// address some numerical stability issues.
#define WCORE_CPD_DOUBLE_ACCUM

#ifdef _MSC_VER

    #define STACK_ALLOC(T,N) (T*)_malloca((N) * sizeof(T))
    
    #ifdef WARPCORE_IMPORTS
    #define WCEXPORT __declspec(dllimport)
    #else
    #define WCEXPORT __declspec(dllexport)
    #endif

    #if defined(_M_ARM64)
        #define WCORE_ARM64
        #define WCORE_NEON
        #define WCORE_VECCALL
    #elif defined(_M_AMD64)
        #define WCORE_X64
        #define WCORE_VECCALL __vectorcall
    #endif

#else

    #define STACK_ALLOC(T,N) (T*)alloca((N) * sizeof(T))
    #define WCEXPORT

    #define WCORE_VECCALL

#endif

// Set when compiling for x64 with at least /arch:AVX2. All code that uses AVX2 or FMA3 must be gated
// by this and have a scalar C++ alternative, which is what other platforms use. The exception is p3f,
// which is implemented for each platform (WCORE_X64, WCORE_ARM64).
#if defined(WCORE_X64) && defined(__AVX2__)
    #define WCORE_AVX2
#endif

// Set when compiling WarpCore-avx512.dll (/arch:AVX512). All code that uses AVX-512 must be
// gated by this, because WarpCore-avx2.dll has to run on CPUs without AVX-512.
#if defined(__AVX512F__) && defined(__AVX512CD__) && defined(__AVX512BW__) && defined(__AVX512DQ__) && defined(__AVX512VL__)
    #define WCORE_AVX512
#endif

#define WCORE_VER (0002)

#define WCORE_ASSERT(x) assert(x)

#if defined(_MSC_VER)
#define _CRT_USE_C_COMPLEX_H
#include <complex.h>
#define LAPACK_COMPLEX_CUSTOM
#define lapack_complex_float _Fcomplex
#define lapack_complex_double _Dcomplex
#endif