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
static int  g_ActiveTab = 0; // 0=HUD, 1=Training, 2=Inputs, 3=Stats, 4=Crosshair, 5=Appearance, 6=Offline, 7=Misc
static bool g_HideAllHUD = false;
static bool g_OfflineMode = false;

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
static float g_DrillSecondsLeft = 300.0f;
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

// --- Tab 6: Offline Mode & Loadout Planner ---
struct CarPreset {
    char name[64];
    char body[64];
    char decal[64];
    char wheels[64];
    char boost[64];
    char goalExplosion[64];
};
static int g_SelectedPreset = 0;
static CarPreset g_Presets[5] = {
    { "Alpha Main",  "Octane (TW)",  "None (Anodized)", "Cristiano",     "Gold Rush (Alpha)", "Dueling Dragons" },
    { "Clean Fennec","Fennec",       "Ombre",           "Black Dieci",   "Standard (Yellow)", "Hellfire" },
    { "Dominus",     "Dominus",      "Suji",            "Tunica (Black)","Ion (Black)",       "Atomizer" },
    { "Custom 4",    "Octane",       "Stripe",          "OEM (Black)",   "Sparkles",          "Standard" },
    { "Custom 5",    "Fennec",       "Huntress",        "Zomba (TW)",    "Flamethrower",      "Shattered" }
};
static bool g_ShowOfflineBanner = true;

// --- Tab 7: Misc ---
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
        << g_ShowBoostTimer << "\n" << g_ShowBreakAlert << "\n" << g_BreakIntervalMin << "\n"
        << g_OfflineMode << "\n" << g_ShowOfflineBanner << "\n";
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
       >> g_ShowBoostTimer >> g_ShowBreakAlert >> g_BreakIntervalMin
       >> g_OfflineMode >> g_ShowOfflineBanner;
}

void ExportOfflinePreset(const CarPreset& p) {
    std::ofstream out("rocketmod_offline_preset.txt");
    if (!out.is_open()) return;
    out << "name=" << p.name << "\n"
        << "body=" << p.body << "\n"
        << "decal=" << p.decal << "\n"
        << "wheels=" << p.wheels << "\n"
        << "boost=" << p.boost << "\n"
        << "goalExplosion=" << p.goalExplosion << "\n";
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

bool DrawModeBadgeButton(const char* text, ImVec4 bgColor, ImVec4 textColor) {
    ImGui::PushStyleColor(ImGuiCol_Button, bgColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(bgColor.x + 0.08f, bgColor.y + 0.08f, bgColor.z + 0.08f, bgColor.w));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgColor);
    ImGui::PushStyleColor(ImGuiCol_Text, textColor);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 4));
    bool clicked = ImGui::Button(text);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    return clicked;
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
        float dx = (float)(curMouse.x - g_LastMousePos.x);
        float dy = (float)(curMouse.y - g_LastMousePos.y);
        float dist = std::sqrt(dx * dx + dy * dy);
        g_MouseSpeed = g_MouseSpeed * 0.85f + dist * 0.15f;
        g_LastMousePos = curMouse;

        ApplyRocketModTheme();
        io.FontGlobalScale = g_UIScale;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // Update drill countdown & boost hold timers
        if (g_DrillTimerRunning && g_DrillSecondsLeft > 0.0f) {
            g_DrillSecondsLeft -= io.DeltaTime;
            if (g_DrillSecondsLeft < 0.0f) g_DrillSecondsLeft = 0.0f;
        }
        if ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0) {
            g_BoostHoldTime += io.DeltaTime;
        } else {
            g_BoostHoldTime = 0.0f;
        }

        // Update frametime graph
        float frameMs = (io.Framerate > 0.0f) ? (1000.0f / io.Framerate) : 0.0f;
        g_FrametimeHistory[g_FrametimeOffset] = frameMs;
        g_FrametimeOffset = (g_FrametimeOffset + 1) % IM_ARRAYSIZE(g_FrametimeHistory);

        ImGuiWindowFlags hudFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
        if (g_LockHUD) hudFlags |= ImGuiWindowFlags_NoMove;

        // --- ON-SCREEN HUD WIDGETS ---
        if (!g_HideAllHUD) {
            // 1. Performance & Time HUD
            if (g_ShowFPS || g_ShowFrametime || g_ShowGraph || g_ShowClock || g_ShowSessionTimer) {
                ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
                ImGui::Begin("HUD_Main", nullptr, hudFlags);
                ImGui::TextColored(g_AccentColor, "ROCKET MOD");
                if (g_ShowFPS)       { ImGui::SameLine(); ImGui::Text("| %.0f FPS", io.Framerate); }
                if (g_ShowFrametime) { ImGui::SameLine(); ImGui::Text("| %.1f ms", frameMs); }
                if (g_ShowGraph)     { ImGui::PlotLines("##FT", g_FrametimeHistory, IM_ARRAYSIZE(g_FrametimeHistory), g_FrametimeOffset, nullptr, 0.0f, 33.3f, ImVec2(190, 30)); }
                if (g_ShowClock) {
                    std::time_t now = std::time(nullptr);
                    std::tm localTm;
                    localtime_s(&localTm, &now);
                    char timeBuf[32];
                    if (g_Clock24Hour) std::strftime(timeBuf, sizeof(timeBuf), "%H:%M:%S", &localTm);
                    else               std::strftime(timeBuf, sizeof(timeBuf), "%I:%M:%S %p", &localTm);
                    ImGui::Text("Time: %s", timeBuf);
                }
                if (g_ShowSessionTimer) {
                    ULONGLONG elapsedSec = (GetTickCount64() - g_SessionStartTick) / 1000;
                    ImGui::Text("Session: %02d:%02d:%02d", (int)(elapsedSec / 3600), (int)((elapsedSec % 3600) / 60), (int)(elapsedSec % 60));
                }
                if (g_ShowBoostTimer && g_BoostHoldTime > 0.01f) {
                    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Boost Hold: %.2fs", g_BoostHoldTime);
                }
                ImGui::End();
            }

            // 2. Win / Loss Stats HUD
            if (g_ShowStats) {
                ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
                ImGui::Begin("HUD_Stats", nullptr, hudFlags);
                int total = g_Wins + g_Losses;
                float winRate = (total > 0) ? ((float)g_Wins / (float)total * 100.0f) : 0.0f;
                ImGui::TextColored(g_AccentColor, "SESSION STATS");
                ImGui::Text("W: %d  |  L: %d  |  %.0f%%", g_Wins, g_Losses, winRate);
                ImGui::Text("Streak: %d", g_Streak);
                ImGui::End();
            }

            // 3. Input Visualizer HUD
            if (g_ShowInputOverlay) {
                ImGui::SetNextWindowBgAlpha(g_OverlayOpacity);
                ImGui::Begin("HUD_Input", nullptr, hudFlags);
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 50.0f);
                DrawKeyBox("W", 'W', ImVec2(40, 40));
                DrawKeyBox("A", 'A', ImVec2(40, 40)); ImGui::SameLine();
                DrawKeyBox("S", 'S', ImVec2(40, 40)); ImGui::SameLine();
                DrawKeyBox("D", 'D', ImVec2(40, 40));
                DrawKeyBox("SHIFT", VK_LSHIFT, ImVec2(65, 30)); ImGui::SameLine();
                DrawKeyBox("SPACE", VK_SPACE, ImVec2(65, 30));
                DrawKeyBox("LMB", VK_LBUTTON, ImVec2(65, 26)); ImGui::SameLine();
                DrawKeyBox("RMB", VK_RBUTTON, ImVec2(65, 26));
                if (g_ShowMouseMeter) {
                    float barFrac = g_MouseSpeed / 40.0f;
                    if (barFrac > 1.0f) barFrac = 1.0f;
                    ImGui::TextDisabled("Mouse Activity");
                    ImGui::ProgressBar(barFrac, ImVec2(140, 8), "");
                }
                ImGui::End();
            }

            // 4. Break Reminder Banner
            if (g_ShowBreakAlert) {
                ULONGLONG breakElapsedMin = (GetTickCount64() - g_LastBreakReset) / 60000;
                if ((float)breakElapsedMin >= g_BreakIntervalMin) {
                    ImGui::SetNextWindowBgAlpha(0.92f);
                    ImGui::Begin("HUD_Break", nullptr, hudFlags);
                    ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.2f, 1.0f), "Time for a quick stretch & water break!");
                    ImGui::End();
                }
            }

            // 5. Center Crosshair Overlay
            if (g_ShowCrosshair) {
                ImDrawList* draw = ImGui::GetBackgroundDrawList();
                ImVec2 center(screenW * 0.5f, screenH * 0.5f);
                ImU32 col = ImGui::ColorConvertFloat4ToU32(g_CrosshairColor);
                if (g_CrosshairShape == 0) {
                    draw->AddLine(ImVec2(center.x - g_CrosshairSize, center.y), ImVec2(center.x + g_CrosshairSize, center.y), col, 2.0f);
                    draw->AddLine(ImVec2(center.x, center.y - g_CrosshairSize), ImVec2(center.x, center.y + g_CrosshairSize), col, 2.0f);
                } else if (g_CrosshairShape == 1) {
                    draw->AddCircleFilled(center, g_CrosshairSize * 0.45f, col);
                } else {
                    draw->AddCircle(center, g_CrosshairSize, col, 24, 2.0f);
                }
            }
        }

        // --- BAKKESMOD-STYLE TOP-TABBED MENU ---
        if (g_MenuOpen) {
            ImGui::SetNextWindowSize(ImVec2(720, 480), ImGuiCond_FirstUseEver);
            ImGui::Begin("RocketModMain", &g_MenuOpen, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);

            // Header Bar
            ImGui::PushFont(g_FontBold);
            ImGui::TextColored(g_AccentColor, "ROCKET");
            ImGui::SameLine(0, 4);
            ImGui::Text("MOD");
            ImGui::PopFont();

            ImGui::SameLine(0, 12);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1);
            if (!g_OfflineMode) {
                if (DrawModeBadgeButton("ONLINE SAFE", ImVec4(0.10f, 0.36f, 0.22f, 0.90f), ImVec4(0.32f, 0.92f, 0.56f, 1.0f))) {
                    g_OfflineMode = true;
                }
            } else {
                if (DrawModeBadgeButton("OFFLINE PRESETS", ImVec4(0.45f, 0.28f, 0.08f, 0.92f), ImVec4(1.0f, 0.78f, 0.25f, 1.0f))) {
                    g_OfflineMode = false;
                }
            }

            ImGui::SameLine(ImGui::GetWindowWidth() - 44);
            if (ImGui::Button("X", ImVec2(28, 28))) {
                g_MenuOpen = false;
                SetClickThrough(hwnd, true);
            }

            ImGui::Spacing();

            // Top Horizontal Tabs
            if (TopTabButton(" HUD ", g_ActiveTab == 0))        g_ActiveTab = 0; ImGui::SameLine();
            if (TopTabButton(" Training ", g_ActiveTab == 1))   g_ActiveTab = 1; ImGui::SameLine();
            if (TopTabButton(" Inputs ", g_ActiveTab == 2))     g_ActiveTab = 2; ImGui::SameLine();
            if (TopTabButton(" Stats ", g_ActiveTab == 3))      g_ActiveTab = 3; ImGui::SameLine();
            if (TopTabButton(" Crosshair ", g_ActiveTab == 4))  g_ActiveTab = 4; ImGui::SameLine();
            if (TopTabButton(" Appearance ", g_ActiveTab == 5)) g_ActiveTab = 5; ImGui::SameLine();
            if (TopTabButton(" Offline ", g_ActiveTab == 6))    g_ActiveTab = 6; ImGui::SameLine();
            if (TopTabButton(" Misc ", g_ActiveTab == 7))       g_ActiveTab = 7;

            ImGui::Separator();
            ImGui::Spacing();

            // Main Content Card
            ImGui::BeginChild("MainContent", ImVec2(0, -34), true);

            if (g_ActiveTab == 0) {
                ImGui::PushFont(g_FontBold); ImGui::Text("HUD & Performance"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Checkbox("Show FPS Counter", &g_ShowFPS);
                ImGui::Checkbox("Show Frametime (ms)", &g_ShowFrametime);
                ImGui::Checkbox("Show Frametime Graph", &g_ShowGraph);
                ImGui::Checkbox("Show Live Clock", &g_ShowClock);
                ImGui::Checkbox("Use 24-Hour Clock", &g_Clock24Hour);
                ImGui::Checkbox("Show Session Timer", &g_ShowSessionTimer);
                if (ImGui::Button("Reset Session Timer")) g_SessionStartTick = GetTickCount64();
                ImGui::Checkbox("Lock HUD Positions", &g_LockHUD);
            } else if (g_ActiveTab == 1) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Training & Warmup Drills"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Checkbox("Show Boost-Hold Timer (RMB)", &g_ShowBoostTimer);
                ImGui::Spacing();
                ImGui::Text("Warmup Drill Checklist:");
                for (int i = 0; i < 5; i++) {
                    ImGui::Checkbox(g_DrillNames[i], &g_DrillDone[i]);
                }
                ImGui::Spacing();
                int dMin = (int)(g_DrillSecondsLeft / 60.0f);
                int dSec = (int)g_DrillSecondsLeft % 60;
                ImGui::Text("Drill Timer: %02d:%02d", dMin, dSec);
                if (ImGui::Button(g_DrillTimerRunning ? "Pause Timer" : "Start Timer", ImVec2(110, 30))) g_DrillTimerRunning = !g_DrillTimerRunning;
                ImGui::SameLine();
                if (ImGui::Button("Reset 5m", ImVec2(90, 30))) { g_DrillTimerRunning = false; g_DrillSecondsLeft = 300.0f; }
            } else if (g_ActiveTab == 2) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Input Visualizer"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Checkbox("Show Keyboard & Mouse Overlay", &g_ShowInputOverlay);
                ImGui::Checkbox("Show Mouse Activity Meter", &g_ShowMouseMeter);
            } else if (g_ActiveTab == 3) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Session Win / Loss Tracker"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Checkbox("Show Stats Widget on Screen", &g_ShowStats);
                ImGui::Spacing();
                if (ImGui::Button("+1 Win", ImVec2(100, 34)))  { g_Wins++; g_Streak = (g_Streak >= 0) ? g_Streak + 1 : 1; }
                ImGui::SameLine();
                if (ImGui::Button("+1 Loss", ImVec2(100, 34))) { g_Losses++; g_Streak = (g_Streak <= 0) ? g_Streak - 1 : -1; }
                ImGui::SameLine();
                if (ImGui::Button("Reset Stats", ImVec2(105, 34))) { g_Wins = 0; g_Losses = 0; g_Streak = 0; }
                ImGui::Spacing();
                ImGui::Text("Record: %d W - %d L  |  Streak: %d", g_Wins, g_Losses, g_Streak);
            } else if (g_ActiveTab == 4) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Center Crosshair"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Checkbox("Enable Center Crosshair", &g_ShowCrosshair);
                ImGui::Combo("Crosshair Shape", &g_CrosshairShape, g_CrosshairShapes, IM_ARRAYSIZE(g_CrosshairShapes));
                ImGui::SliderFloat("Crosshair Size", &g_CrosshairSize, 4.0f, 24.0f, "%.0f px");
                ImGui::ColorEdit3("Crosshair Color", (float*)&g_CrosshairColor);
            } else if (g_ActiveTab == 5) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Appearance & Themes"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::ColorEdit3("Accent Color", (float*)&g_AccentColor);
                ImGui::TextDisabled("Theme Presets:");
                if (ImGui::Button("Blue"))   g_AccentColor = ImVec4(0.18f, 0.55f, 1.0f, 1.0f); ImGui::SameLine();
                if (ImGui::Button("Red"))    g_AccentColor = ImVec4(0.95f, 0.25f, 0.30f, 1.0f); ImGui::SameLine();
                if (ImGui::Button("Green"))  g_AccentColor = ImVec4(0.20f, 0.88f, 0.50f, 1.0f); ImGui::SameLine();
                if (ImGui::Button("Purple")) g_AccentColor = ImVec4(0.65f, 0.35f, 1.0f, 1.0f); ImGui::SameLine();
                if (ImGui::Button("Gold"))   g_AccentColor = ImVec4(1.0f, 0.78f, 0.18f, 1.0f);
                ImGui::SliderFloat("HUD Opacity", &g_OverlayOpacity, 0.2f, 1.0f, "%.2f");
                ImGui::SliderFloat("Corner Rounding", &g_CornerRounding, 0.0f, 16.0f, "%.0f px");
                ImGui::SliderFloat("UI Scale", &g_UIScale, 0.8f, 1.3f, "%.2fx");
            } else if (g_ActiveTab == 6) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Offline Mode & Car Preset Planner"); ImGui::PopFont();
                ImGui::Separator();

                ImGui::Checkbox("Enable Offline Presets Mode Badge", &g_OfflineMode);
                ImGui::Checkbox("Show Offline Safety Reminder", &g_ShowOfflineBanner);

                if (g_ShowOfflineBanner) {
                    ImGui::Spacing();
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.26f, 0.18f, 0.06f, 0.90f));
                    ImGui::BeginChild("OfflineNotice", ImVec2(0, 44), true);
                    ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.25f, 1.0f),
                        "OFFLINE ONLY: This planner tracks setups safely without injecting DLLs.");
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                }

                ImGui::Spacing();
                ImGui::Text("Select Loadout Preset Slot:");
                for (int i = 0; i < 5; i++) {
                    char slotBtn[32];
                    std::snprintf(slotBtn, sizeof(slotBtn), "Slot %d", i + 1);
                    if (TopTabButton(slotBtn, g_SelectedPreset == i)) g_SelectedPreset = i;
                    if (i < 4) ImGui::SameLine();
                }

                ImGui::Spacing();
                CarPreset& p = g_Presets[g_SelectedPreset];
                ImGui::InputText("Preset Name", p.name, IM_ARRAYSIZE(p.name));
                ImGui::InputText("Car Body", p.body, IM_ARRAYSIZE(p.body));
                ImGui::InputText("Decal", p.decal, IM_ARRAYSIZE(p.decal));
                ImGui::InputText("Wheels", p.wheels, IM_ARRAYSIZE(p.wheels));
                ImGui::InputText("Boost", p.boost, IM_ARRAYSIZE(p.boost));
                ImGui::InputText("Goal Explosion", p.goalExplosion, IM_ARRAYSIZE(p.goalExplosion));

                ImGui::Spacing();
                if (ImGui::Button("Send Preset to Offline Plugin", ImVec2(240, 32))) {
                    ExportOfflinePreset(p);
                }
            
            } else if (g_ActiveTab == 7) {
                ImGui::PushFont(g_FontBold); ImGui::Text("Miscellaneous Utilities"); ImGui::PopFont();
                ImGui::Separator();
                ImGui::Combo("Menu Toggle Key", &g_MenuKeyIndex, g_MenuKeyNames, IM_ARRAYSIZE(g_MenuKeyNames));
                ImGui::Text("Panic Hide-All-HUD Key:  F6");
                ImGui::Spacing();
                ImGui::Checkbox("Enable Break / Hydration Reminder", &g_ShowBreakAlert);
                ImGui::SliderFloat("Break Interval (min)", &g_BreakIntervalMin, 15.0f, 90.0f, "%.0f min");
                if (ImGui::Button("Reset Break Timer")) g_LastBreakReset = GetTickCount64();
                ImGui::Spacing();
                ImGui::Text("Quick Notes / Scrim Callouts:");
                ImGui::InputTextMultiline("##Notes", g_QuickNotes, IM_ARRAYSIZE(g_QuickNotes), ImVec2(-1, 60));
                ImGui::Spacing();
                if (ImGui::Button("Save Settings", ImVec2(140, 32))) SaveConfig();
                ImGui::SameLine();
                if (ImGui::Button("Reload Settings", ImVec2(140, 32))) LoadConfig();
            }

            ImGui::EndChild();

            // Bottom Footer
            ImGui::Spacing();
            ImGui::TextDisabled("Rocket Mod v0.4.5  |  Mode: %s  |  Menu: %s  |  Hide HUD: F6",
                g_OfflineMode ? "OFFLINE PRESETS" : "ONLINE SAFE",
                g_MenuKeyNames[g_MenuKeyIndex]);
            ImGui::End();
        }

        ImGui::Render();
        const float clear_color[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_pSwapChain->Present(1, 0);
    }

    SaveConfig();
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
