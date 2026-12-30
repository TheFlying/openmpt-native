// Found before common/stdafx.h: the original header, plus what OpenMPT only
// declares when building for Windows although the tracker needs it everywhere.
#pragma once

#define MPT_BUILD_ENABLE_PCH
#include "../../common/stdafx.h"
#include "../../build/pch/PCH.h"

#include "trackercompat.h"

// The original sources write folders with backslashes
namespace mpt
{
inline PathString NativeLiteral(PathString path)
{
	std::string text = path.ToUTF8();
	for(char &c : text)
	{
		if(c == '\\')
			c = '/';
	}
	return PathString::FromUTF8(text);
}
}  // namespace mpt
#undef P_
#define P_(x) mpt::NativeLiteral(MPT_PATHSTRING(x))
