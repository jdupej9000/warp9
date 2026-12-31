#include "misc.h"
#include <sstream>
#include <cstring>
#include <string.h>
#include <omp.h>
#include "impl/kmeans.h"
#include "impl/pcl_utils.h"
#include "impl/cpu_info.h"
#include "impl/eigs.h"
#include "defs.h"
#include "git_version.g.h"
#include <Eigen/Core>
#include <Spectra/Util/Version.h>

#if defined(WCORE_CUDA)
#include <cuda_runtime.h>
#endif

#if defined(WCORE_AVX512) != defined(EIGEN_VECTORIZE_AVX512)
#error Eigen and WarpCore must be compiled for the same instruction set.
#endif

using namespace std;
using namespace warpcore::impl;
using namespace Eigen;

extern "C" int wcore_get_info(int index, char* buffer, int bufferSize)
{
    stringstream ss{};
#if defined(WCORE_CUDA)
    int device, version = 0;
#endif

    switch (index) {
    case WCINFO_VERSION:
        ss << "warpcore " << (WCORE_VER / 100) % 100 << "." << WCORE_VER % 100;
        break;
    case WCINFO_COMPILER:
#if defined(__INTEL_LLVM_COMPILER)
        ss << "Intel(R) oneAPI DPC++/C++ Compiler " <<
            (__INTEL_LLVM_COMPILER / 10000) << "." <<
            (__INTEL_LLVM_COMPILER / 100) % 100 << "." <<
            __INTEL_LLVM_COMPILER % 100;
#elif defined(_MSC_FULL_VER)
        ss << "MSVC++ " << ((_MSC_FULL_VER / 10000000) % 100) << "." << 
            ((_MSC_FULL_VER / 100000) % 100) << "."
            << (_MSC_FULL_VER % 100000);
#else
        ss << "unknown";
#endif
        break;

    case WCINFO_OPT_PATH:
        if (has_feature(WCORE_OPTPATH::AVX2)) ss << "avx2 ";        
        if (has_feature(WCORE_OPTPATH::AVX512)) ss << "avx512 ";
        if (has_feature(WCORE_OPTPATH::HYBRID)) ss << "hybrid ";
        if (has_feature(WCORE_OPTPATH::NEON)) ss << "neon ";
        break;

    case WCINFO_CPU_NAME: 
        ss << get_cpuname();
        break;

    case WCINFO_BUILD_DATE:
        ss << __DATE__ << " " << __TIME__;
        break;

    case WCINFO_GIT_HASH:
#if defined(GIT_HASH)
        ss << GIT_HASH;
#endif
        break;

    case WCINFO_PLATFORM:
#if defined(WCORE_AVX2)
        ss << "x64.avx2";
#elif defined(WCORE_AVX512)
        ss << "x64.avx512";
#elif defined(WCORE_ARM64)
        ss << "arm64";
#else
        ss << "unknown";
#endif
        break;

    case WCINFO_OPENMP_THREADS:
        ss << omp_get_max_threads();
        break;

    case WCINFO_EIGEN_VERSION:
        ss << EIGEN_VERSION_STRING;
        #if defined(EIGEN_VECTORIZE_SSE)
                ss << " sse";
        #endif
        #if defined(EIGEN_VECTORIZE_SSE2)
                ss << " sse2";
        #endif
        #if defined(EIGEN_VECTORIZE_SSE3)
                ss << " sse3";
        #endif
        #if defined(EIGEN_VECTORIZE_SSSE3)
                ss << " ssse3";
        #endif
        #if defined(EIGEN_VECTORIZE_SSE4_1)
                ss << " sse4.1";
        #endif
        #if defined(EIGEN_VECTORIZE_SSE4_2)
                ss << " sse4.2";
        #endif
        #if defined(EIGEN_VECTORIZE_AVX)
                ss << " avx";
        #endif
        #if defined(EIGEN_VECTORIZE_AVX2)
                ss << " avx2";
        #endif
        #if defined(EIGEN_VECTORIZE_FMA)
                ss << " fma3";
        #endif
        #if defined(EIGEN_VECTORIZE_AVX512)
                ss << " avx512";
        #endif        
        #if defined(EIGEN_VECTORIZE_NEON)
                ss << " neon";
        #endif
        #if defined(EIGEN_VECTORIZE_SVE)
                ss << " sve";
        #endif
        #if defined(EIGEN_HAS_OPENMP)
                ss << " openmp";
        #endif         
        break;

    case WCINFO_SPECTRA_VERSION:
        ss << SPECTRA_MAJOR_VERSION << "." << SPECTRA_MINOR_VERSION << "." << SPECTRA_PATCH_VERSION;
        break;

#if defined(WCORE_CUDA)
    case WCINFO_CUDA_DEVICE: 
    case WCINFO_CUDA_DEVICE_SM_COUNT:
    case WCINFO_CUDA_DEVICE_MEMORY:
    case WCINFO_CUDA_DEVICE_COMPUTE_CAP:
        if (cudaGetDevice(&device) != cudaSuccess) {
            ss << "Cannot get a CUDA device.";
        } else {
            cudaDeviceProp props;
            cudaGetDeviceProperties(&props, device);

            if (index == WCINFO_CUDA_DEVICE) {
                ss << props.name;
            } else if (index == WCINFO_CUDA_DEVICE_SM_COUNT) {
                ss << props.multiProcessorCount;
            } else if (index == WCINFO_CUDA_DEVICE_MEMORY) {
                ss << props.totalGlobalMem / 1048576 << " MB RAM, @ " <<
                    props.memoryBusWidth << " bits " << 
                    (props.ECCEnabled ? " ECC" : "");
            } else if (index == WCINFO_CUDA_DEVICE_COMPUTE_CAP) {
                ss << props.major << "." << props.minor;
            }
        }
        break;
    
    case WCINFO_CUDA_RUNTIME_VERSION:
        if (cudaRuntimeGetVersion(&version) == cudaSuccess && version != 0) {
            ss << version / 1000 << "." << (version / 10) % 100;
        } else {
            ss << "Cannot get version.";
        }
        break;

    case WCINFO_CUDA_DRIVER_VERSION:
        if (cudaDriverGetVersion(&version) == cudaSuccess && version != 0) {
            ss << version / 1000 << "." << (version / 10) % 100;;
        } else {
            ss << "Cannot get version.";
        }
        break;
#else
    case WCINFO_CUDA_DEVICE:
    case WCINFO_CUDA_DEVICE_SM_COUNT:
    case WCINFO_CUDA_DEVICE_MEMORY:
    case WCINFO_CUDA_DEVICE_COMPUTE_CAP:
    case WCINFO_CUDA_RUNTIME_VERSION:
    case WCINFO_CUDA_DRIVER_VERSION:
        ss << "WarpCore was built without CUDA.";
        break;
#endif

    default:
        ss << "Invalid index.";
        break;
    }

    size_t sslen = ss.tellp();
    
    if(bufferSize > 0)
        strncpy_s(buffer, bufferSize, ss.str().c_str(), std::min(sslen, (size_t)bufferSize));
    
    return (int)sslen;
}

extern "C" int set_optpath(int path)
{
    restrict_optpath((WCORE_OPTPATH)path);
    return (int)get_optpath();
}

extern "C" int clust_fit(const float* x, int d, int n, int k, float* cent, int* label, int method)
{
    if (x == nullptr || d != 3 || cent == nullptr)
        return WCORE_INVALID_ARGUMENT;

    switch (method) {
    case WCCLUST_KMEANS:
        if (label == nullptr)
            return WCORE_INVALID_ARGUMENT;

        warpcore::impl::kmeans<3>(x, n, k, cent, label, nullptr);
        break;

    case WCCLUST_GRIDSEL: 
    case WCCLUST_GRIDSEL_CENTRAL: {
        vector<int> indices;
        if(method == WCCLUST_GRIDSEL_CENTRAL)
            warpcore::impl::grid_select_central(indices, x, n, k, nullptr, false);
        else
            warpcore::impl::grid_select(indices, x, n, k, nullptr, false);

        for (size_t i = 0; i < indices.size(); i++) {
            for (int j = 0; j < d; j++)
                cent[i * d + j] = x[indices[i] * d + j];
        }
        return indices.size();

        break;
    }

    default:
        return WCORE_INVALID_ARGUMENT;
    }

    return WCORE_OK;
}

extern "C" int get_eigs_cormat(const float* x, int dim, int obs, int numeigs, float* eigs)
{
    return warpcore::impl::cormat_eigenvalues(x, dim, obs, numeigs, eigs);
}
