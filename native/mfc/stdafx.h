// Found before common/stdafx.h: the original header, plus what OpenMPT only
// declares when building for Windows although the tracker needs it everywhere.
#pragma once

#define MPT_BUILD_ENABLE_PCH
#include "../../common/stdafx.h"
#include "../../build/pch/PCH.h"

#include "trackercompat.h"

#ifdef _LIBCPP_VERSION
// Android's C++ library has no parallel algorithms
#include <future>
#include <vector>
_LIBCPP_BEGIN_NAMESPACE_STD
namespace execution { inline constexpr struct native_parallel_policy {} par; }
template <typename Iterator, typename Function>
void for_each(const execution::native_parallel_policy &, Iterator first, Iterator last, Function function)
{
	vector<future<void>> tasks;
	for(; first != last; ++first)
		tasks.push_back(async(launch::async, [&function, first] { function(*first); }));
	for(auto &task : tasks)
		task.get();
}
_LIBCPP_END_NAMESPACE_STD
#endif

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
