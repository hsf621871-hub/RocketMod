#include <windows.h>
#include <d3d11.h>
#include <tchar.h>
#include <cstdio>
#include <ctime>
#include <cmath>
#include <fstream>
#include <string>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#pragma comment(lib, "d3d11.lib")

// --- DirectX 11 Globals ---
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;

// --- Fonts ---
static ImFont* g_FontRegular = nullptr;
static ImFont* g_FontBold = nullptr;

// --- Core State ---
static bool g_MenuOpen = true;
static int  g_ActiveTab = 0; // 0=HUD, 1=Training, 2=Inputs, 3=Stats, 4=Crosshair, 5=Appearance, 6=Misc
static bool g_HideAllHUD = false;

// --- Tab 0: HUD & Perf ---
static bool  g_ShowFPS = true;
static bool  g_ShowFrametime = true;
static bool  g_ShowGraph = true;
static float g_FrametimeHistory[90] = { 0 };
static int   g_FrametimeOffset = 0;
static bool  g_ShowClock = true;
static bool  g_Clock24Hour = false;
static bool  g_ShowSessionTimer = true;
static ULONGLONG g_SessionStartTick = 0;
static bool  g_LockHUD = false;

// --- Tab 1: Training ---
static bool  g_DrillDone[5] = { false, false, false, false, false };
static const char* g_DrillNames[5] = { "Freeplay Ball Chase", "Fast Aerials", "Half-Flips", "Wall Clears", "Speedflips" };
static bool  g_DrillTimerRunning = false;
static float g_DrillSecondsLeft = 300.0f; // 5 min default
static float g_BoostHoldTime = 0.0f;
static bool  g_ShowBoostTimer = true;

// --- Tab 2: Inputs ---
static bool  g_ShowInputOverlay = true;
static bool  g_ShowMouseMeter = true;
static POINT g_LastMousePos = { 0, 0 };
static float g_MouseSpeed = 0.0f;

// --- Tab 3: Stats ---
static bool g_ShowStats = true;
static int  g_Wins = 0;
static int  g_Losses = 0;
static int  g_Streak = 0;

// --- Tab 4: Crosshair ---
static bool   g_ShowCrosshair = false;
static int    g_CrosshairShape = 0; // 0=Cross, 1=Dot, 2=Circle
static const char* g_CrosshairShapes[] = { "Cross", "Dot", "Circle" };
static float  g_CrosshairSize = 8.0f;
static ImVec4 g_CrosshairColor = ImVec4(0.0f, 1.0f, 0.5f, 1.0f);

// --- Tab 5: Appearance ---
static float  g_UIScale = 1.0f;
static ImVec4 g_AccentColor = ImVec4(0.18f, 0.55f, 1.0f, 1.0f);
static float  g_OverlayOpacity = 0.85f;
static float  g_CornerRounding = 8.0f;

// --- Tab 6: Misc ---
static char  g_QuickNotes[256] = "Scrim notes / mechanics to focus on...";
static bool  g_ShowBreakAlert = false;
static float g_BreakIntervalMin = 45.0f;
static ULONGLONG g_LastBreakReset = 0;
static int   g_MenuKeyIndex = 1; // 0=F1, 1=F2, 2=F3, 3=F4, 4=Insert, 5=Home
static const char* g_MenuKeyNames[] = { "F1", "F2", "F3", "F4", "Insert", "Home" };
static const int   g_MenuKeyCodes[] = { VK_F1, VK_F2, VK_F3, VK_F4, VK_INSERT, VK_HOME };
static int   g_PanicKey = VK_F6;

// Forward declarations
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

void SetClickThrough(HWND hWnd, bool clickThrough) {
    LONG exStyle = GetWindowLong(hWnd, GWL_EXSTYLE);
    if (clickThrough) exStyle |= WS_EX_TRANSPARENT;
    else              exStyle &= ~WS_EX_TRANSPARENT;
    SetWindowLong(hWnd, GWL_EXSTYLE, exStyle);
}

void SaveConfig() {
    std::ofstream out("rocketmod_config.ini");
    if (!out.is_open()) return;
    out << g_ShowFPS << "\n" << g_ShowFrametime << "\n" << g_ShowGraph << "\n"
        << g_ShowClock << "\n" << g_Clock24Hour << "\n" << g_ShowSessionTimer << "\n"
        << g_ShowInputOverlay << "\n" << g_ShowMouseMeter << "\n"
        << g_ShowCrosshair << "\n" << g_CrosshairShape << "\n" << g_CrosshairSize << "\n"
        << g_CrosshairColor.x << " " << g_CrosshairColor.y << " " << g_CrosshairColor.z << "\n"
        << g_ShowStats << "\n" << g_Wins << "\n" << g_Losses << "\n" << g_Streak << "\n"
        << g_MenuKeyIndex << "\n" << g_UIScale << "\n"
        << g_AccentColor.x << " " << g_AccentColor.y << " " << g_AccentColor.z << "\n"
        << g_OverlayOpacity << "\n" << g_CornerRounding << "\n" << g_LockHUD << "\n"
        << g_ShowBoostTimer << "\n" << g_ShowBreakAlert << "\n" << g_BreakIntervalMin << "\n";
}

void LoadConfig() {
    std::ifstream in("rocketmod_config.ini");
    if (!in.is_open()) return;
    in >> g_ShowFPS >> g_ShowFrametime >> g_ShowGraph
       >> g_ShowClock >> g_Clock24Hour >> g_ShowSessionTimer
       >> g_ShowInputOverlay >> g_ShowMouseMeter
       >> g_ShowCrosshair >> g_CrosshairShape >> g_CrosshairSize
       >> g_CrosshairColor.x >> g_CrosshairColor.y >> g_CrosshairColor.z
       >> g_ShowStats >> g_Wins >> g_Losses >> g_Streak
       >> g_MenuKeyIndex >> g_UIScale
       >> g_AccentColor.x >> g_AccentColor.y >> g_AccentColor.z
       >> g_OverlayOpacity >> g_CornerRounding >> g_LockHUD
       >> g_ShowBoostTimer >> g_ShowBreakAlert >> g_BreakIntervalMin;
}

void ApplyRocketModTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding   = g_CornerRounding;
    style.ChildRounding    = g_CornerRounding * 0.7f;
    style.FrameRounding    = g_CornerRounding * 0.5f;
    style.GrabRounding     = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize  = 0.0f;
    style.WindowPadding    = ImVec2(14, 12);
    style.ItemSpacing      = ImVec2(8, 8);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]         = ImVec4(0.08f, 0.09f, 0.12f, 0.96f);
    colors[ImGuiCol_ChildBg]          = ImVec4(0.11f, 0.12f, 0.16f, 0.95f);
    colors[ImGuiCol_Border]           = ImVec4(0.22f, 0.25f, 0.33f, 0.80f);
    colors[ImGuiCol_FrameBg]          = ImVec4(0.16f, 0.18f, 0.24f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]   = ImVec4(0.21f, 0.24f, 0.32f, 1.00f);
    colors[ImGuiCol_Button]           = ImVec4(0.15f, 0.17f, 0.23f, 1.00f);
    colors[ImGuiCol_ButtonHovered]    = ImVec4(0.22f, 0.25f, 0.34f, 1.00f);
    colors[ImGuiCol_ButtonActive]     = g_AccentColor;
    colors[ImGuiCol_CheckMark]        = g_AccentColor;
    colors[ImGuiCol_SliderGrab]       = g_AccentColor;
    colors[ImGuiCol_SliderGrabActive] = g_AccentColor;
    colors[ImGuiCol_PlotLines]        = g_AccentColor;
}

bool TopTabButton(const char* label, bool isActive) {
    if (isActive) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.28f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(g_AccentColor.x, g_AccentColor.y, g_AccentColor.z, 0.38f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.13f, 0.17f, 0.65f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.21f, 0.28f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.73f, 0.80f, 1.0f));
    }
    bool clicked = ImGui::Button(label, ImVec2(0, 30));
    ImGui::PopStyleColor(3);
    return clicked;
}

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
    LoadConfig();
    g_SessionStartTick = GetTickCount64();
    g_LastBreakReset = GetTickCount64();
    GetCursorPos(&g_LastMousePos);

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

    ImGuiIO& io = ImGui::GetIO();
    g_FontRegular = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f);
    g_FontBold    = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", 21.0f);
    if (!g_FontRegular) g_FontRegular = io.Fonts->AddFontDefault();
    if (!g_FontBold)    g_FontBold = g_FontRegular;

    ApplyRocketModTheme();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
    SetClickThrough(hwnd, !g_MenuOpen);

    bool wasMenuKeyPressed = false;
    bool wasPanicKeyPressed = false;
    bool done = false;

    while (!done) {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        // Rebindable menu toggle key
        int menuVK = g_MenuKeyCodes[g_MenuKeyIndex];
        bool isMenuKey = (GetAsyncKeyState(menuVK) & 0x8000) != 0;
        if (isMenuKey && !wasMenuKeyPressed) {
            g_MenuOpen = !g_MenuOpen;
            SetClickThrough(hwnd, !g_MenuOpen);
        }
        wasMenuKeyPressed = isMenuKey;

        // Panic quick-hide HUD hotkey (F6)
        bool isPanicKey = (GetAsyncKeyState(g_PanicKey) & 0x8000) != 0;
        if (isPanicKey && !wasPanicKeyPressed) {
            g_HideAllHUD = !g_HideAllHUD;
        }
        wasPanicKeyPressed = isPanicKey;

        // Update mouse activity speed
        POINT curMouse;
        GetCursorPos(&curMouse);
        float dx = (float)(curMouse.x - g_LastMousePos
