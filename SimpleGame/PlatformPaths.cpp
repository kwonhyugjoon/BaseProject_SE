#include "stdafx.h"
#include "PlatformPaths.h"
#include <cstdlib>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif

std::filesystem::path ExecutableDirectory()
{
#ifdef _WIN32
	wchar_t path[32768];
	DWORD length = GetModuleFileNameW(nullptr, path, 32768);
	if (length && length < 32768)
		return std::filesystem::path(std::wstring(path, length)).parent_path();
#elif defined(__APPLE__)
	uint32_t size = 0;
	_NSGetExecutablePath(nullptr, &size);
	std::string path(size, '\0');
	if (_NSGetExecutablePath(&path[0], &size) == 0)
		return std::filesystem::path(path.c_str()).parent_path();
#else
	char path[4096];
	ssize_t length = readlink("/proc/self/exe", path, sizeof(path));
	if (length > 0 && length < static_cast<ssize_t>(sizeof(path)))
		return std::filesystem::path(std::string(path, length)).parent_path();
#endif
	return std::filesystem::current_path();
}

std::filesystem::path ResourcePath(const char* relative)
{
	const auto executableDirectory = ExecutableDirectory();
	for (const auto& root :
	     {executableDirectory, std::filesystem::path(), std::filesystem::path("SimpleGame")})
	{
		auto path = root / relative;
		std::error_code error;
		if (std::filesystem::is_regular_file(path, error))
			return path;
	}
	return executableDirectory / relative;
}

static std::filesystem::path AppDirectory(bool cache)
{
	std::filesystem::path root;
#ifdef _WIN32
	wchar_t folder[32768];
	DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, 32768);
	if (size && size < 32768)
		root = folder;
#elif defined(__APPLE__)
	if (const char* home = std::getenv("HOME"))
		root = std::filesystem::path(home) /
		       (cache ? "Library/Caches" : "Library/Application Support");
#else
	if (const char* base = std::getenv(cache ? "XDG_CACHE_HOME" : "XDG_DATA_HOME"))
		root = base;
	else if (const char* home = std::getenv("HOME"))
		root = std::filesystem::path(home) / (cache ? ".cache" : ".local/share");
#endif
	if (root.empty())
		return {};
	root /= cache ? "BaseProject_SE/Cache" : "BaseProject_SE/Saves";
	std::error_code error;
	std::filesystem::create_directories(root, error);
	return error ? std::filesystem::path() : root;
}

std::filesystem::path CacheDirectory()
{
	return AppDirectory(true);
}

std::filesystem::path SaveDirectory()
{
	return AppDirectory(false);
}
