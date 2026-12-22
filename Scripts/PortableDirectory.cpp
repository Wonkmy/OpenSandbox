#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <filesystem>

// 从快捷方式或其他目录启动时，也以程序所在目录查找着色器和贴图。
bool UsePortableDirectory()
{
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (length == 0 || length >= 32768 ||
        !SetCurrentDirectoryW(std::filesystem::path(path).parent_path().c_str()))
    {
        MessageBoxW(nullptr, L"Cannot open the application folder.", L"OpenSandbox", MB_ICONERROR);
        return false;
    }
    return true;
}
