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

// --- Custom Fonts ---
static ImFont* g_FontRegular = nullptr;
static ImFont* g_FontBold = nullptr;

// --- Rocket Mod Settings ---
static bool   g_MenuOpen = true;
static int    g_ActiveTab = 0;

static bool   g_ShowFPS = true;
static bool   g_ShowInputOverlay = true;
static float  g_OverlayOpacity = 0.85f;
static ImVec4 g_AccentColor = ImVec4(0.18f, 0.55f, 1.0f, 1.0f); // Rocket Blue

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

// Makes the Rocket Mod menu look sleek and modern
void ApplyRocketModTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding    = 10.0f;
    style.ChildRounding     = 8.0f;
    style.FrameRounding     = 6.0f;
    style.GrabRounding      = 4.0f;
    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 0.0f;
    style.WindowPadding     = ImVec2(14, 14);
    style.ItemSpacing       = ImVec2(10, 10);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]         = ImVec4(0.07f, 0.08f, 0.11f, 0.96f);
    colors[ImGuiCol_ChildBg]          = ImVec4(0.10f, 0.11f, 0.15f, 0.95f);
    colors[ImGuiCol_Border]           = ImVec4(0.20f, 0.23f, 0.30f, 0.70f);
    colors[ImGuiCol_FrameBg]          = ImVec4(0.15f, 0.17f, 0.23f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]   = ImVec4(0.20f, 0.22f, 0.30f, 1.00f);
    colors[ImGuiCol_Button]           = ImVec4(0.14f, 0.16f, 0.22f, 1.00f);
    colors[ImGuiCol_ButtonHovered]    = ImVec4(0.20f, 0.23f, 0.32f, 1.00f);
    colors[ImGuiCol_ButtonActive]     = g_AccentColor;
    colors[ImGuiCol_CheckMark]        = g_AccentColor;
    colors[ImGuiCol_SliderGrab]       = g_AccentColor;
    colors[ImGuiCol_SliderGrabActive] = g_AccentColor;
}

// Draws a sidebar navigation button with active accent highlight
bool SidebarTab(const char* label, bool isActive, ImVec2 size) {
    if (isActive) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.25f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.35f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.20f, 0.28f, 0.60f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.68f, 0.75f, 1.0f));
    }

    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

// Draws a glowing pill-shaped mode badge
void DrawModeBadge(const char* text, ImVec4 bgColor, ImVec4 textColor) {
    ImGui::PushStyleColor(ImGuiCol_Button, bgColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgColor);
    ImGui::PushStyleColor(ImGuiCol_Text, textColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 4));
    ImGui::Button(text);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
}

// Draws a single glowing key box for the Input Visualizer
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

    // Load Windows built-in Segoe UI fonts (falls back safely if missing)
    ImGuiIO& io = ImGui::GetIO();
    g_FontRegular = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f);
    g_FontBold    = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", 22.0f);
    if (!g_FontRegular) g_FontRegular = io.Fonts->AddFontDefault();
    if (!g_FontBold)    g_FontBold = g_FontRegular;

    ApplyRocketModTheme();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    SetClickThrough(hwnd, !g_MenuOpen);

    bool wasF2Pressed = false;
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

        // Clean F2 toggle
        bool isF2Pressed = (GetAsyncKeyState(VK_F2) & 0x8000) != 0;
        if (isF2Pressed && !wasF2Pressed) {
            g_MenuOpen = !g_MenuOpen;
            SetClickThrough(hwnd, !g_MenuOpen);
        }
        wasF2Pressed = isF2Pressed;

        ApplyRocketModTheme();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // 1. FPS Widget
        if (g_ShowFPS) {
            ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
            ImGui::Begin("FPS_Widget", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
            ImGui::TextColored(g_AccentColor, "ROCKET MOD");
            ImGui::SameLine();
            ImGui::Text("| %.0f FPS", ImGui::GetIO().Framerate);
            ImGui::End();
        }

        // 2. Live Input Visualizer
        if (g_ShowInputOverlay) {
            ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
            ImGui::Begin("Input_Overlay", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);

            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 50.0f);
            DrawKeyBox("W", 'W', ImVec2(40, 40));

            DrawKeyBox("A", 'A', ImVec2(40, 40));
            ImGui::SameLine();
            DrawKeyBox("S", 'S', ImVec2(40, 40));
            ImGui::SameLine();
            DrawKeyBox("D", 'D', ImVec2(40, 40));

            DrawKeyBox("SHIFT", VK_LSHIFT, ImVec2(65, 30));
            ImGui::SameLine();
            DrawKeyBox("SPACE", VK_SPACE, ImVec2(65, 30));

            DrawKeyBox("LMB", VK_LBUTTON, ImVec2(65, 26));
            ImGui::SameLine();
            DrawKeyBox("RMB", VK_RBUTTON, ImVec2(65, 26));

            ImGui::End();
        }

        // 3. Upgraded Main F2 Mod Menu
        if (g_MenuOpen) {
            ImGui::SetNextWindowSize(ImVec2(620, 400), ImGuiCond_FirstUseEver);
            ImGui::Begin("RocketModMain", &g_MenuOpen, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);

            // --- Custom Top Header Bar ---
            ImGui::PushFont(g_FontBold);
            ImGui::TextColored(g_AccentColor, "ROCKET");
            ImGui::SameLine(0, 4);
            ImGui::Text("MOD");
            ImGui::PopFont();

            ImGui::SameLine(0, 14);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1);
            DrawModeBadge("ONLINE SAFE", ImVec4(0.10f, 0.36f, 0.22f, 0.90f), ImVec4(0.32f, 0.92f, 0.56f, 1.0f));

            // Close button aligned to the far right
            ImGui::SameLine(ImGui::GetWindowWidth() - 46);
            if (ImGui::Button("X", ImVec2(28, 28))) {
                g_MenuOpen = false;
                SetClickThrough(hwnd, true);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            // --- Left Sidebar ---
            ImGui::BeginChild("Sidebar", ImVec2(150, -34), true);
            ImGui::Spacing();
            if (SidebarTab("  Overlay", g_ActiveTab == 0, ImVec2(-1, 36)))    g_ActiveTab = 0;
            if (SidebarTab("  Appearance", g_ActiveTab == 1, ImVec2(-1, 36))) g_ActiveTab = 1;
            if (SidebarTab("  Keybinds", g_ActiveTab == 2, ImVec2(-1, 36)))   g_ActiveTab = 2;
            ImGui::EndChild();

            ImGui::SameLine();

            // --- Right Content Area ---
            ImGui::BeginChild("Content", ImVec2(0, -34), true);
            if (g_ActiveTab == 0) {
                ImGui::PushFont(g_FontBold);
                ImGui::Text("Overlay Modules");
                ImGui::PopFont();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::Checkbox("Show FPS Widget", &g_ShowFPS);
                ImGui::Checkbox("Show Input Visualizer", &g_ShowInputOverlay);
                ImGui::Spacing();
                ImGui::SliderFloat("Widget Opacity", &g_OverlayOpacity, 0.2f, 1.0f, "%.2f");
                ImGui::Spacing();
                ImGui::TextDisabled("Drag the FPS and Input boxes anywhere while this menu is open.");
            } else if (g_ActiveTab == 1) {
                ImGui::PushFont(g_FontBold);
                ImGui::Text("Appearance");
                ImGui::PopFont();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::ColorEdit3("Accent Color", (float*)&g_AccentColor);
                ImGui::Spacing();
                ImGui::TextDisabled("Updates the logo, highlights, and glowing keys live.");
            } else if (g_ActiveTab == 2) {
                ImGui::PushFont(g_FontBold);
                ImGui::Text("Keybinds & Status");
                ImGui::PopFont();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::Text("Toggle Menu:   F2");
                ImGui::Text("Mode Status:   External Desktop Overlay (EAC-Safe)");
                ImGui::TextDisabled("No game memory edits or DLL injection used.");
            }
            ImGui::EndChild();

            // --- Bottom Status Bar ---
            ImGui::Spacing();
            ImGui::TextDisabled("Rocket Mod v0.2  |  Press F2 to hide or show");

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
