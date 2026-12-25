// 单独编译 Windows 文件对话框，避免与 raylib 的 Rectangle、CloseWindow 同名。
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <filesystem>
#include <string>

std::string PickUiLayout(void* owner,bool save,const std::string& current)
{
    auto file=std::filesystem::u8path(current);
    auto folder=file.parent_path().wstring();
    wchar_t path[32768]{};
    if (save) { wcscpy_s(path,file.filename().c_str()); }
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=static_cast<HWND>(owner);
    dialog.lpstrTitle=save ? L"保存界面布局" : L"打开界面布局";
    dialog.lpstrFilter=L"界面布局 (*.json)\0*.json\0";
    dialog.lpstrDefExt=L"json";
    dialog.lpstrInitialDir=folder.c_str();
    dialog.lpstrFile=path;
    dialog.nMaxFile=_countof(path);
    dialog.Flags=OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                 (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) { return {}; }
    auto utf8=std::filesystem::path(path).generic_u8string();
    return std::string(utf8.begin(),utf8.end());
}

std::string PickUiAsset(void* owner,bool font)
{
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=static_cast<HWND>(owner);
    dialog.lpstrTitle=font ? L"选择字体" : L"选择图片";
    dialog.lpstrFilter=font ? L"字体文件 (*.ttf;*.otf)\0*.ttf;*.otf\0"
                            : L"图片文件 (*.png;*.bmp;*.gif;*.qoi)\0*.png;*.bmp;*.gif;*.qoi\0";
    dialog.lpstrFile=path;
    dialog.nMaxFile=_countof(path);
    dialog.Flags=OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) { return {}; }
    auto utf8=std::filesystem::path(path).generic_u8string();
    return std::string(utf8.begin(),utf8.end());
}
