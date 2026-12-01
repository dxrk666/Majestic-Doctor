#include "app/doctor_ui.hpp"
#include "app/resource.h"
#include "app/theme.hpp"
#include "core/path_discovery.hpp"
#include "core/text_utils.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <objbase.h>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <filesystem>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swap_chain = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
UINT g_resize_width = 0;
UINT g_resize_height = 0;
bool g_swap_chain_occluded = false;

void create_render_target() {
    if (g_swap_chain == nullptr || g_device == nullptr) {
        return;
    }
    ID3D11Texture2D* back_buffer = nullptr;
    if (SUCCEEDED(g_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer))) && back_buffer != nullptr) {
        g_device->CreateRenderTargetView(back_buffer, nullptr, &g_rtv);
        back_buffer->Release();
    }
}

void cleanup_render_target() {
    if (g_rtv != nullptr) {
        g_rtv->Release();
        g_rtv = nullptr;
    }
}

bool create_device_d3d(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    constexpr D3D_FEATURE_LEVEL kLevels[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL achieved{};

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        kLevels,
        2,
        D3D11_SDK_VERSION,
        &sd,
        &g_swap_chain,
        &g_device,
        &achieved,
        &g_context);
    if (hr == DXGI_ERROR_UNSUPPORTED) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            kLevels,
            2,
            D3D11_SDK_VERSION,
            &sd,
            &g_swap_chain,
            &g_device,
            &achieved,
            &g_context);
    }
    if (FAILED(hr)) {
        return false;
    }

    create_render_target();
    return g_rtv != nullptr;
}

void cleanup_device_d3d() {
    cleanup_render_target();
    if (g_swap_chain != nullptr) {
        g_swap_chain->Release();
        g_swap_chain = nullptr;
    }
    if (g_context != nullptr) {
        g_context->Release();
        g_context = nullptr;
    }
    if (g_device != nullptr) {
        g_device->Release();
        g_device = nullptr;
    }
}

LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return 1;
    }

    switch (msg) {
        case WM_SIZE:
            if (wparam == SIZE_MINIMIZED) {
                return 0;
            }
            g_resize_width = static_cast<UINT>(LOWORD(lparam));
            g_resize_height = static_cast<UINT>(HIWORD(lparam));
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lparam);
            if (mmi != nullptr) {
                mmi->ptMinTrackSize.x = 760;
                mmi->ptMinTrackSize.y = 540;
            }
            return 0;
        }
        case WM_DPICHANGED: {
            const auto* suggested = reinterpret_cast<const RECT*>(lparam);
            if (suggested != nullptr) {
                SetWindowPos(
                    hwnd,
                    nullptr,
                    suggested->left,
                    suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        case WM_SYSCOMMAND:
            if ((wparam & 0xfff0u) == SC_KEYMENU) {
                return 0;
            }
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

struct LoadedFonts {
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
};

LoadedFonts load_system_cyrillic_fonts(ImGuiIO& io, float dpi_scale) {
    LoadedFonts out;
    const float base_size = 17.0f * dpi_scale;
    const ImWchar* cyrillic_ranges = io.Fonts->GetGlyphRangesCyrillic();

    const auto fonts_dir_opt = md::get_known_folder_path_fonts();
    if (fonts_dir_opt.has_value()) {
        const auto& fdir = *fonts_dir_opt;
        std::error_code ec;

        const wchar_t* regular_candidates[] = {L"segoeui.ttf", L"arial.ttf", L"tahoma.ttf"};
        for (const wchar_t* name : regular_candidates) {
            const auto candidate = fdir / name;
            if (std::filesystem::exists(candidate, ec) && !ec) {
                const std::string utf8_path = md::path_to_utf8(candidate);
                out.regular = io.Fonts->AddFontFromFileTTF(utf8_path.c_str(), base_size, nullptr, cyrillic_ranges);
                if (out.regular != nullptr) {
                    break;
                }
            }
            ec.clear();
        }

        const wchar_t* bold_candidates[] = {L"seguisb.ttf", L"segoeuib.ttf", L"arialbd.ttf"};
        for (const wchar_t* name : bold_candidates) {
            const auto candidate = fdir / name;
            if (std::filesystem::exists(candidate, ec) && !ec) {
                const std::string utf8_path = md::path_to_utf8(candidate);
                out.bold = io.Fonts->AddFontFromFileTTF(utf8_path.c_str(), base_size + 1.0f, nullptr, cyrillic_ranges);
                if (out.bold != nullptr) {
                    break;
                }
            }
            ec.clear();
        }
    }

    if (out.regular == nullptr) {
        out.regular = io.Fonts->AddFontDefault();
    }
    if (out.bold == nullptr) {
        out.bold = out.regular;
    }
    return out;
}

} // namespace

int WINAPI wWinMain(
    _In_ HINSTANCE hinstance,
    _In_opt_ HINSTANCE /*hprev*/,
    _In_ LPWSTR /*cmdline*/,
    _In_ int /*show_cmd*/) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool com_initialized = SUCCEEDED(com_hr);

    const int icon_cx = GetSystemMetrics(SM_CXICON);
    const int icon_cy = GetSystemMetrics(SM_CYICON);
    const int sm_icon_cx = GetSystemMetrics(SM_CXSMICON);
    const int sm_icon_cy = GetSystemMetrics(SM_CYSMICON);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hinstance;
    wc.hIcon = static_cast<HICON>(LoadImageW(
        hinstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, icon_cx, icon_cy, LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(
        hinstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, sm_icon_cx, sm_icon_cy, LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"MajesticDoctorWindowClass";

    if (RegisterClassExW(&wc) == 0) {
        if (com_initialized) {
            CoUninitialize();
        }
        return 1;
    }

    const UINT sys_dpi = GetDpiForSystem();
    const float dpi_scale = static_cast<float>(sys_dpi > 0 ? sys_dpi : 96u) / 96.0f;
    const int win_w = static_cast<int>(1080.0f * dpi_scale);
    const int win_h = static_cast<int>(780.0f * dpi_scale);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"Majestic Doctor v1.0.0",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        win_w,
        win_h,
        nullptr,
        nullptr,
        wc.hInstance,
        nullptr);
    if (hwnd == nullptr) {
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        if (com_initialized) {
            CoUninitialize();
        }
        return 1;
    }

    // Enable native Windows 10/11 immersive dark title bar
    const BOOL use_dark = TRUE;
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &use_dark, sizeof(use_dark));

    if (!create_device_d3d(hwnd)) {
        cleanup_device_d3d();
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        if (com_initialized) {
            CoUninitialize();
        }
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // STRICT READ-ONLY CONTRACT: never auto-write imgui.ini or imgui_log.txt to disk.
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    md::ui::apply_majestic_studio_theme(dpi_scale);
    const LoadedFonts fonts = load_system_cyrillic_fonts(io, dpi_scale);

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    {
        md::ui::DoctorUi app_ui(hwnd, fonts.bold);
        const ImVec4 clear_col = md::ui::palette().bg_canvas;
        const float clear_rgba[4] = {clear_col.x, clear_col.y, clear_col.z, 1.0f};

        bool done = false;
        while (!done) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                if (msg.message == WM_QUIT) {
                    done = true;
                }
            }
            if (done) {
                break;
            }

            if (g_swap_chain_occluded && g_swap_chain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
                Sleep(25);
                continue;
            }
            g_swap_chain_occluded = false;

            if (g_resize_width != 0 && g_resize_height != 0) {
                cleanup_render_target();
                g_swap_chain->ResizeBuffers(0, g_resize_width, g_resize_height, DXGI_FORMAT_UNKNOWN, 0);
                g_resize_width = 0;
                g_resize_height = 0;
                create_render_target();
            }

            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();

            app_ui.render();

            ImGui::Render();
            if (g_rtv != nullptr) {
                g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
                g_context->ClearRenderTargetView(g_rtv, clear_rgba);
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            }

            const HRESULT present_hr = g_swap_chain->Present(1, 0);
            g_swap_chain_occluded = (present_hr == DXGI_STATUS_OCCLUDED);
        }
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    cleanup_device_d3d();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    if (com_initialized) {
        CoUninitialize();
    }
    return 0;
}
