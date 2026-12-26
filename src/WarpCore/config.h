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

    #define WCORE_VECCALL __vectorcall

    #ifdef _M_AMD64
        #define WCORE_X64
    #elif _M_ARM64
        #define WCORE_ARM64
    #endif // DEBUG

#else

    #define STACK_ALLOC(T,N) (T*)alloca((N) * sizeof(T))
    #define WCEXPORT

    #define WCORE_VECCALL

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