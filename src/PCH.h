#pragma once

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#define DLLEXPORT __declspec(dllexport)

using namespace std::literals;

#ifdef RI_AE
// libxse/commonlibf4 logs through REX::Impl::Log; same call shape as alandtse's F4SE::log.
namespace logger
{
	template <class... T>
	struct info
	{
		explicit info(std::format_string<T...> a_fmt, T&&... a_args, std::source_location a_loc = std::source_location::current())
		{
			REX::Impl::Log(a_loc, REX::ELogLevel::Info, a_fmt, std::forward<T>(a_args)...);
		}
	};
	template <class... T>
	info(std::format_string<T...>, T&&...) -> info<T...>;
}
#else
namespace logger = F4SE::log;
#endif
