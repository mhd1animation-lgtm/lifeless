#pragma once

#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

enum class LogLevel
{
	Info,
	Success,
	Warn,
	Error,
	Debug
};

struct LogEntry final
{
	std::string timestamp;
	LogLevel level;
	std::string message;
};

class Logger final
{
public:
	static void Initialize();
	static void Shutdown() noexcept;
	static void Clear();
	static std::vector<LogEntry> GetEntries();

	template <typename... Args>
	static void Info(std::format_string<Args...> format, Args&&... args)
	{
		Write(LogLevel::Info, std::format(format, std::forward<Args>(args)...));
	}

	template <typename... Args>
	static void Success(std::format_string<Args...> format, Args&&... args)
	{
		Write(LogLevel::Success, std::format(format, std::forward<Args>(args)...));
	}

	template <typename... Args>
	static void Warn(std::format_string<Args...> format, Args&&... args)
	{
		Write(LogLevel::Warn, std::format(format, std::forward<Args>(args)...));
	}

	template <typename... Args>
	static void Error(std::format_string<Args...> format, Args&&... args)
	{
		Write(LogLevel::Error, std::format(format, std::forward<Args>(args)...));
	}

	template <typename... Args>
	static void Debug(std::format_string<Args...> format, Args&&... args)
	{
		Write(LogLevel::Debug, std::format(format, std::forward<Args>(args)...));
	}

private:
	static void Write(LogLevel level, std::string message);
};

#define LOG_INFO(...) Logger::Info(__VA_ARGS__)
#define LOG_SUCCESS(...) Logger::Success(__VA_ARGS__)
#define LOG_WARN(...) Logger::Warn(__VA_ARGS__)
#define LOG_ERROR(...) Logger::Error(__VA_ARGS__)
#define LOG_DEBUG(...) Logger::Debug(__VA_ARGS__)
