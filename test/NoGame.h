#pragma once

// What src/PCH.h gives the sources, without the game.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace std::literals;

namespace logger
{
	template <class... Args>
	void Print(const char* a_level, std::format_string<Args...> a_format, Args&&... a_args)
	{
		std::printf("%s %s\n", a_level, std::format(a_format, std::forward<Args>(a_args)...).c_str());
	}

	template <class... Args>
	void info(std::format_string<Args...> a_format, Args&&... a_args)
	{
		Print("log ", a_format, std::forward<Args>(a_args)...);
	}

	template <class... Args>
	void warn(std::format_string<Args...> a_format, Args&&... a_args)
	{
		Print("WARN", a_format, std::forward<Args>(a_args)...);
	}

	template <class... Args>
	void error(std::format_string<Args...> a_format, Args&&... a_args)
	{
		Print("ERR ", a_format, std::forward<Args>(a_args)...);
	}
}
