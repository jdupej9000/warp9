#include "cpu_info.h"
#include <memory.h>

#if defined(WCORE_X64)
#include <intrin.h>
#elif defined(WCORE_ARM64)
#include <Windows.h>
#endif

#if defined(WCORE_CUDA)
#include <cuda_runtime.h>
#endif

namespace warpcore::impl
{
	static WCORE_OPTPATH g_optpath, g_platform_optpath;
	static char g_cpuname[48];

	static bool g_isCudaAvail;

#if defined(WCORE_X64)
	constexpr static bool is_bit(int v, int i)
	{
		return v & (1 << i);
	}
#endif

	void init_cpuinfo(void)
	{
		int features = 0;

#if defined(WCORE_X64)
		int regs[4];
		__cpuidex(regs, 7, 0);
		if (is_bit(regs[1], 5))
			features |= (int)WCORE_OPTPATH::AVX2;

#if defined(WCORE_AVX512)
		if (is_bit(regs[1], 16)) // TODO: check more than avx512.f
			features |= (int)WCORE_OPTPATH::AVX512;
#endif

		if (is_bit(regs[3], 15))
			features |= (int)WCORE_OPTPATH::HYBRID;
#elif defined(WCORE_ARM64)
		// NEON is a mandatory part of ARMv8-A on Windows.
		features |= (int)WCORE_OPTPATH::NEON;
#endif

		g_platform_optpath = (WCORE_OPTPATH)features;
		g_optpath = (WCORE_OPTPATH)features;

#if defined(WCORE_X64)
		// Extract brand string
		__cpuid(regs, 0x80000002);
		memcpy(g_cpuname, regs, sizeof(regs));
		__cpuid(regs, 0x80000003);
		memcpy(g_cpuname + 16, regs, sizeof(regs));
		__cpuid(regs, 0x80000004);
		memcpy(g_cpuname + 32, regs, sizeof(regs));
#endif
	}

	void init_sysinfo(void)
	{
		g_isCudaAvail = false;

#if defined(WCORE_CUDA)
		int device = 0;
		if (cudaGetDevice(&device) == cudaSuccess)
			g_isCudaAvail = true;
#endif
	}

	bool has_cuda(void)
	{
		return g_isCudaAvail;
	}



	WCORE_OPTPATH get_optpath(void)
	{
		return g_optpath;
	}

	bool has_feature(WCORE_OPTPATH f)
	{
		return ((int)g_optpath & (int)f) == (int)f;
	}

	WCORE_OPTPATH restrict_optpath(WCORE_OPTPATH path)
	{
		g_optpath = (WCORE_OPTPATH)((int)path & (int)g_platform_optpath);

		return g_optpath;
	}

	const char* get_cpuname(void)
	{
#if defined(WCORE_ARM64)
		// This is not in init_cpuinfo, because the registry must not be used from DllMain.
		DWORD size = sizeof(g_cpuname);
		if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
			"ProcessorNameString", RRF_RT_REG_SZ, nullptr, g_cpuname, &size) != ERROR_SUCCESS)
			return "unknown";
#endif

		return g_cpuname;
	}
};