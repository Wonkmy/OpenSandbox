// Windows 宽字符路径单独放在这里，避免 windows.h 与 raylib 同名接口冲突。
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include "raylib.h"
#endif
#include <filesystem>

std::filesystem::path UiResourceRoot()
{
    namespace fs=std::filesystem;
#ifdef _WIN32
    wchar_t module[32768]{};
    GetModuleFileNameW(nullptr,module,_countof(module));
    fs::path exe(module);
    auto dir=exe.parent_path();
    // 在工程的 build 目录内运行时读取源资源，独立发布时以 EXE 所在目录为准。
    for (auto p=dir;p.has_parent_path() && p!=p.parent_path();p=p.parent_path())
    {
        if (p.filename()!=L"build") { continue; }
        std::error_code ec;
        // 原来按根目录的同名 .vcxproj 判断。项目分目录后仍共用根目录的 Assets/UI。
        auto project=p.parent_path()/exe.stem()/(exe.stem().wstring()+L".vcxproj");
        if (fs::is_regular_file(project,ec)) { return p.parent_path(); }
        break;
    }
    return dir;
#else
    return fs::path(GetApplicationDirectory());
#endif
}
