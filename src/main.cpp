#include <windows.h>
#include <d3d11.h>
#include <tchar.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#pragma comment(lib, "d3d11.lib")

// --- DirectX 11 Setup ---
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;

// --- Rocket Mod Settings ---
static bool   g_MenuOpen = true;
static int    g_ActiveTab = 0;

static bool   g_ShowFPS = true;
static bool   g_ShowInputOverlay = true;
static float  g_OverlayOpacity = 0.85f;
static ImVec4 g_AccentColor = ImVec4(0.18f, 0.55f, 1.0f, 1.0f); // Cool Rocket Blue

// Forward declarations
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Lets mouse clicks pass through when the menu is closed
void SetClickThrough(HWND hWnd, bool clickThrough) {
    LONG exStyle = GetWindowLong(hWnd, GWL_EXSTYLE);
    if (clickThrough) {
        exStyle |= WS_EX_TRANSPARENT;
    } else {
        exStyle &= ~WS_EX_TRANSPARENT;
    }
    SetWindowLong(hWnd, GWL_EXSTYLE, exStyle);
}

// Makes the Rocket Mod menu look sleek and rounded
void ApplyRocketModTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.ItemSpacing = ImVec2(10, 8);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]         = ImVec4(0.08f, 0.09f, 0.12f, 0.94f);
    colors[ImGuiCol_ChildBg]          = ImVec4(0.11f, 0.12f, 0.16f, 0.90f);
    colors[ImGuiCol_TitleBg]          = ImVec4(0.06f, 0.07f, 0.10f, 1.00f);
    colors[ImGuiCol_TitleBgActive]    = ImVec4(0.10f, 0.12f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBg]          = ImVec4(0.16f, 0.18f, 0.24f, 1.00f);
    colors[ImGuiCol_Button]           = ImVec4(0.18f, 0.20f, 0.28f, 1.00f);
    colors[ImGuiCol_Header]           = ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.35f);
    colors[ImGuiCol_HeaderHovered]    = ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.55f);
    colors[ImGuiCol_HeaderActive]     = g_AccentColor;
    colors[ImGuiCol_CheckMark]        = g_AccentColor;
    colors[ImGuiCol_SliderGrab]       = g_AccentColor;
    colors[ImGuiCol_SliderGrabActive] = g_AccentColor;
}

// Helper function to draw a single glowing key box
void DrawKeyBox(const char* label, int virtualKey, ImVec2 size) {
    bool isPressed = (GetAsyncKeyState(virtualKey) & 0x8000) != 0;

    if (isPressed) {
        ImGui::PushStyleColor(ImGuiCol_Button, g_AccentColor);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.15f, 0.20f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.72f, 0.78f, 1.0f));
    }

    ImGui::Button(label, size);
    ImGui::PopStyleColor(2);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L, hInstance, nullptr, nullptr, nullptr, nullptr, _T("RocketModClass"), nullptr };
    ::RegisterClassEx(&wc);

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);

    HWND hwnd = ::CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        wc.lpszClassName,
        _T("Rocket Mod Overlay"),
        WS_POPUP,
        0, 0, screenW, screenH,
        nullptr, nullptr, wc.hInstance, nullptr
    );

    // Pure black becomes invisible
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255, LWA_COLORKEY);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        ::UnregisterClass(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ApplyRocketModTheme();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    SetClickThrough(hwnd, !g_MenuOpen);

    bool done = false;
    while (!done) {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done) break;

        // Press F2 to open/close the mod menu
        if (GetAsyncKeyState(VK_F2) & 1) {
            g_MenuOpen = !g_MenuOpen;
            SetClickThrough(hwnd, !g_MenuOpen);
        }

        // Update theme color live if the user changes it
        ApplyRocketModTheme();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // 1. FPS Widget (Always visible when turned on)
        if (g_ShowFPS) {
            ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
            ImGui::Begin("FPS_Widget", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
            ImGui::TextColored(g_AccentColor, "ROCKET MOD");
            ImGui::SameLine();
            ImGui::Text("| %.0f FPS", ImGui::GetIO().Framerate);
            ImGui::End();
        }

        // 2. Live Input Visualizer (Lights up when you press keys!)
        if (g_ShowInputOverlay) {
            ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
            ImGui::Begin("Input_Overlay", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);

            // Top row: W centered
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 48.0f);
            DrawKeyBox("W", 'W', ImVec2(40, 40));

            // Middle row: A S D
            DrawKeyBox("A", 'A', ImVec2(40, 40));
            ImGui::SameLine();
            DrawKeyBox("S", 'S', ImVec2(40, 40));
            ImGui::SameLine();
            DrawKeyBox("D", 'D', ImVec2(40, 40));

            // Bottom row: Shift & Space
            DrawKeyBox("SHIFT", VK_LSHIFT, ImVec2(64, 30));
            ImGui::SameLine();
            DrawKeyBox("SPACE", VK_SPACE, ImVec2(64, 30));

            // Mouse buttons
            DrawKeyBox("LMB", VK_LBUTTON, ImVec2(64, 26));
            ImGui::SameLine();
            DrawKeyBox("RMB", VK_RBUTTON, ImVec2(64, 26));

            ImGui::End();
        }

        // 3. Main F2 Mod Menu
        if (g_MenuOpen) {
            ImGui::SetNextWindowSize(ImVec2(560, 350), ImGuiCond_FirstUseEver);
            ImGui::Begin("ROCKET MOD  [ONLINE SAFE]", &g_MenuOpen, ImGuiWindowFlags_NoCollapse);

            if (!g_MenuOpen) {
                SetClickThrough(hwnd, true);
            }

            // Left Sidebar Tabs
            ImGui::BeginChild("Sidebar", ImVec2(140, 0), true);
            if (ImGui::Selectable("Overlay", g_ActiveTab == 0))    g_ActiveTab = 0;
            if (ImGui::Selectable("Appearance", g_ActiveTab == 1)) g_ActiveTab = 1;
            if (ImGui::Selectable("Keybinds", g_ActiveTab == 2))   g_ActiveTab = 2;
            ImGui::EndChild();

            ImGui::SameLine();

            // Right Side Content
            ImGui::BeginChild("Content", ImVec2(0, 0), true);
            if (g_ActiveTab == 0) {
                ImGui::TextColored(g_AccentColor, "Overlay Modules");
                ImGui::Separator();
                ImGui::Checkbox("Show FPS Widget", &g_ShowFPS);
                ImGui::Checkbox("Show Input Visualizer", &g_ShowInputOverlay);
                ImGui::SliderFloat("Widget Opacity", &g_OverlayOpacity, 0.2f, 1.0f, "%.2f");
                ImGui::Spacing();
                ImGui::TextDisabled("Tip: Drag the FPS and Input boxes anywhere on screen");
                ImGui::TextDisabled("while this menu is open!");
            } else if (g_ActiveTab == 1) {
                ImGui::TextColored(g_AccentColor, "Appearance");
                ImGui::Separator();
                ImGui::ColorEdit3("Accent Color", (float*)&g_AccentColor);
                ImGui::TextDisabled("Changes the glowing color of your menu and keys.");
            } else if (g_ActiveTab == 2) {
                ImGui::TextColored(g_AccentColor, "Keybinds");
                ImGui::Separator();
                ImGui::Text("Open / Close Menu:  F2");
                ImGui::Text("Safe Mode Status:   ONLINE SAFE (No Memory Edits)");
            }
            ImGui::EndChild();

            ImGui::End();
        }

        // Render frame
        ImGui::Render();
        const float clear_color[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClass(wc.lpszClassName, wc.hInstance);

    return 0;
}

// --- DirectX 11 Boilerplate ---
bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    if (D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext) != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProc(hWnd, msg, wParam, lParam);
}