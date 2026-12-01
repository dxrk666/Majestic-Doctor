#include "app/win_dialogs.hpp"
#include "core/text_utils.hpp"

#include <ShObjIdl.h>
#include <shellapi.h>

#include <cstring>
#include <vector>

namespace md::ui {

namespace {

void set_dialog_initial_folder(IFileDialog* dlg, const std::filesystem::path& dir) {
    if (dlg == nullptr || dir.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::path target = dir;
    if (std::filesystem::is_regular_file(target, ec) && !ec) {
        target = target.parent_path();
    }
    ec.clear();
    if (!std::filesystem::is_directory(target, ec) || ec) {
        return;
    }
    IShellItem* item = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(target.c_str(), nullptr, IID_PPV_ARGS(&item))) &&
        item != nullptr) {
        dlg->SetFolder(item);
        item->Release();
    }
}

bool write_utf8_file_exact(const std::filesystem::path& path, std::string_view content) {
    HANDLE file = CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE || file == nullptr) {
        return false;
    }

    const char* ptr = content.data();
    std::size_t remaining = content.size();
    bool ok = true;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(remaining > 0x100000u ? 0x100000u : remaining);
        DWORD written = 0;
        if (WriteFile(file, ptr, chunk, &written, nullptr) == 0 || written != chunk) {
            ok = false;
            break;
        }
        ptr += written;
        remaining -= written;
    }

    CloseHandle(file);
    return ok;
}

} // namespace

std::optional<std::filesystem::path> pick_folder_dialog(
    HWND owner,
    std::string_view title_utf8,
    const std::filesystem::path& initial_dir) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) ||
        dlg == nullptr) {
        return std::nullopt;
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    }
    const std::wstring wtitle = utf8_to_wide(title_utf8);
    if (!wtitle.empty()) {
        dlg->SetTitle(wtitle.c_str());
    }
    set_dialog_initial_folder(dlg, initial_dir);

    std::optional<std::filesystem::path> chosen;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item != nullptr) {
            PWSTR raw = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) && raw != nullptr) {
                chosen = std::filesystem::path(raw);
                CoTaskMemFree(raw);
            }
            item->Release();
        }
    }
    dlg->Release();
    return chosen;
}

std::optional<std::filesystem::path> pick_xml_file_dialog(
    HWND owner,
    std::string_view title_utf8,
    const std::filesystem::path& initial_file) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) ||
        dlg == nullptr) {
        return std::nullopt;
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    }
    constexpr COMDLG_FILTERSPEC kFilters[] = {
        {L"GTA V Settings (settings.xml)", L"*.xml"},
        {L"All Files (*.*)", L"*.*"}
    };
    dlg->SetFileTypes(2, kFilters);
    dlg->SetFileTypeIndex(1);

    const std::wstring wtitle = utf8_to_wide(title_utf8);
    if (!wtitle.empty()) {
        dlg->SetTitle(wtitle.c_str());
    }
    set_dialog_initial_folder(dlg, initial_file);

    std::optional<std::filesystem::path> chosen;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item != nullptr) {
            PWSTR raw = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) && raw != nullptr) {
                chosen = std::filesystem::path(raw);
                CoTaskMemFree(raw);
            }
            item->Release();
        }
    }
    dlg->Release();
    return chosen;
}

SaveReportOutcome save_text_report_dialog(
    HWND owner,
    std::string_view title_utf8,
    std::string_view default_filename_utf8,
    std::string_view utf8_content) {
    SaveReportOutcome outcome;
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) ||
        dlg == nullptr) {
        return outcome;
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
    }
    constexpr COMDLG_FILTERSPEC kFilters[] = {
        {L"Text Report (*.txt)", L"*.txt"},
        {L"Markdown Report (*.md)", L"*.md"}
    };
    dlg->SetFileTypes(2, kFilters);
    dlg->SetFileTypeIndex(1);
    dlg->SetDefaultExtension(L"txt");

    const std::wstring wtitle = utf8_to_wide(title_utf8);
    if (!wtitle.empty()) {
        dlg->SetTitle(wtitle.c_str());
    }
    const std::wstring wdefault = utf8_to_wide(default_filename_utf8);
    if (!wdefault.empty()) {
        dlg->SetFileName(wdefault.c_str());
    }

    const HRESULT show_hr = dlg->Show(owner);
    if (show_hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        outcome.cancelled = true;
        dlg->Release();
        return outcome;
    }

    if (SUCCEEDED(show_hr)) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item != nullptr) {
            PWSTR raw = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) && raw != nullptr) {
                outcome.saved_path = std::filesystem::path(raw);
                CoTaskMemFree(raw);
                outcome.ok = write_utf8_file_exact(outcome.saved_path, utf8_content);
            }
            item->Release();
        }
    }
    dlg->Release();
    return outcome;
}

bool copy_utf8_to_clipboard(HWND owner, std::string_view utf8_text) {
    const std::wstring wide = utf8_to_wide(utf8_text);
    const std::size_t bytes = (wide.size() + 1u) * sizeof(wchar_t);

    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hmem == nullptr) {
        return false;
    }
    void* locked = GlobalLock(hmem);
    if (locked == nullptr) {
        GlobalFree(hmem);
        return false;
    }
    std::memcpy(locked, wide.c_str(), bytes);
    GlobalUnlock(hmem);

    if (OpenClipboard(owner) == 0) {
        GlobalFree(hmem);
        return false;
    }
    EmptyClipboard();
    if (SetClipboardData(CF_UNICODETEXT, hmem) == nullptr) {
        CloseClipboard();
        GlobalFree(hmem);
        return false;
    }
    CloseClipboard();
    return true;
}

bool open_folder_in_explorer(HWND owner, const std::filesystem::path& dir) {
    std::error_code ec;
    if (dir.empty() || !std::filesystem::exists(dir, ec) || ec ||
        !std::filesystem::is_directory(dir, ec) || ec) {
        return false;
    }
    const std::wstring wdir = dir.wstring();
    const HINSTANCE res = ShellExecuteW(owner, L"open", wdir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<std::intptr_t>(res) > 32;
}

} // namespace md::ui
