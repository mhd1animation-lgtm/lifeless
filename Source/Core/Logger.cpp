#include "Logger.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	constexpr std::size_t MaxLogEntries = 500;
	std::mutex g_loggerMutex;
	std::ofstream g_logFile;
	std::vector<LogEntry> g_logEntries;
	bool g_initialized = false;

	const char* GetLevelName(LogLevel level) noexcept
	{
		switch (level)
		{
		case LogLevel::Info:
			return "INFO";
		case LogLevel::Success:
			return "SUCCESS";
		case LogLevel::Warn:
			return "WARN";
		case LogLevel::Error:
			return "ERROR";
		case LogLevel::Debug:
			return "DEBUG";
		default:
			return "UNKNOWN";
		}
	}

	std::string GetTimestamp()
	{
		const std::time_t currentTime = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
		std::tm localTime{};
		if (localtime_s(&localTime, &currentTime) != 0)
		{
			throw std::runtime_error("Failed to convert the log timestamp to local time.");
		}
		return std::format("{:02}:{:02}:{:02}", localTime.tm_hour, localTime.tm_min, localTime.tm_sec);
	}
}

void Logger::Initialize()
{
	std::scoped_lock lock(g_loggerMutex);
	if (g_initialized)
	{
		throw std::logic_error("Logger is already initialized.");
	}

	g_logFile.open("lifeless.log", std::ios::out | std::ios::trunc);
	if (!g_logFile.is_open())
	{
		throw std::runtime_error("Failed to open lifeless.log for writing.");
	}

	g_logEntries.clear();
	g_initialized = true;
}

void Logger::Shutdown() noexcept
{
	std::scoped_lock lock(g_loggerMutex);
	if (g_logFile.is_open())
	{
		g_logFile.flush();
		g_logFile.close();
	}
	g_initialized = false;
}

void Logger::Clear()
{
	std::scoped_lock lock(g_loggerMutex);
	g_logEntries.clear();
}

std::vector<LogEntry> Logger::GetEntries()
{
	std::scoped_lock lock(g_loggerMutex);
	return g_logEntries;
}

void Logger::Write(LogLevel level, std::string message)
{
	std::scoped_lock lock(g_loggerMutex);
	if (!g_initialized)
	{
		throw std::logic_error("Logger must be initialized before writing log entries.");
	}

	LogEntry entry{ GetTimestamp(), level, std::move(message) };
	const std::string formattedEntry = std::format("[{}] [{}] {}\n", entry.timestamp, GetLevelName(entry.level), entry.message);
	g_logFile << formattedEntry;
	g_logFile.flush();
	if (!g_logFile)
	{
		throw std::runtime_error("Failed to write to lifeless.log.");
	}

	OutputDebugStringA(formattedEntry.c_str());
	if (g_logEntries.size() == MaxLogEntries)
	{
		g_logEntries.erase(g_logEntries.begin());
	}
	g_logEntries.push_back(std::move(entry));
}
