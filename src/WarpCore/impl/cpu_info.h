#pragma once

#include "../defs.h"

namespace warpcore::impl
{
	void init_cpuinfo(void);
	void init_sysinfo(void);
	WCORE_OPTPATH get_optpath(void);
	bool has_feature(WCORE_OPTPATH f);
	bool has_cuda(void);
	WCORE_OPTPATH restrict_optpath(WCORE_OPTPATH path);
	const char* get_cpuname(void);
}