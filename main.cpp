// language: C++, file: main.cpp, target: FiveM b2944 - Premium UI
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dwmapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <random>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// OFFSETS CRAVADOS PARA A BUILD 2944
namespace off {
    inline constexpr uintptr_t World           = 0x25B8A20;
    inline constexpr uintptr_t LocalPlayer     = 0x8;
    inline constexpr uintptr_t ViewMatrix      = 0x20;

    inline constexpr uintptr_t ReplayInterface = 0x1F5B2C8;
    inline constexpr uintptr_t PedInterface    = 0x18;
    inline constexpr uintptr_t PedList         = 0x100;
    inline constexpr uintptr_t PedCount        = 0x108;
    inline constexpr uintptr_t PedStride       = 0x10;

    inline constexpr uintptr_t Health          = 0x280;
    inline constexpr uintptr_t MaxHealth       = 0x2A4; // Ajustado para a 2944
    inline constexpr uintptr_t Position        = 0x90;  // Ajustado para a 2944
}

struct Settings {
    bool espOn = true;
    bool aimOn = true;
    bool drawFov = true;
    float aimFov = 60.0f;
    float smoothH = 36.0f;
    float smoothV = 36.0f;
    float aimGain = 0.5f;
    int aimKey = VK_XBUTTON2; 
    int aimBone = 0; 
    int boxStyle = 0; 
    int healthStyle = 0; 
    int currentTab = 0;
    bool menuOpen = true;
} g_cfg;

struct Vec3 { float x, y, z; };

class Process {
public:
    HANDLE handle = nullptr;
    uintptr_t base = 0;
    DWORD pid = 0;

    bool Attach(const wchar_t* exeSubstr) {
        if (handle) return true;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe)) {
            do {
                if (wcsstr(pe.szExeFile, exeSubstr)) { pid = pe.th32ProcessID; break; }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        if (!pid) return false;

        handle = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
        if (!handle) return false;

        HANDLE modSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (modSnap == INVALID_HANDLE_VALUE) { CloseHandle(handle); handle = nullptr; return false; }
        MODULEENTRY32W me{ sizeof(me) };
        if (Module32FirstW(modSnap, &me)) { base = reinterpret_cast<uintptr_t>(me.modBaseAddr); }
        CloseHandle(modSnap);
        if (!base) { CloseHandle(handle); handle = nullptr; return false; }
        return true;
    }

    template <typename T> T Read(uintptr_t addr) const {
        T value{};
        if (!handle || !addr) return value;
        SIZE_T read = 0;
        ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(addr), &value, sizeof(T), &read);
        return value;
    }
    ~Process() { if (handle) CloseHandle(handle); }
};

static bool W2S(const Vec3& world, ImVec2& out, const float m[16], const ImVec2& display) {
    const float cx = world.x * m[0] + world.y * m[4] + world.z * m[8]  + m[12];
    const float cy = world.x * m[1] + world.y * m[5] + world.z * m[9]  + m[13];
    const float cw = world.x * m[3] + world.y * m[7] + world.z * m[11] + m[15];
    if (cw < 0.1f) return false;
    out.x = (cx / cw + 1.0f) * 0.5f * display.x;
    out.y = (1.0f - cy / cw) * 0.5f * display.y;
    return out.x > -4000.0f && out.x < display.x + 4000.0f && out.y > -4000.0f && out.y < display.y + 4000.0f;
}

static void MoveMouse(int dx, int dy) {
    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dx = dx; in.mi.dy = dy; in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(in));
}

// ESTILO PROFISSIONAL SKRIPT
static void SetupStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.ChildRounding = 4.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.WindowPadding = ImVec2(0, 0);
    style.FramePadding = ImVec2(6, 4);
    style.ItemSpacing = ImVec2(10, 10);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]       = ImVec4(0.06f, 0.05f, 0.08f, 0.98f);
    colors[ImGuiCol_Border]         = ImVec4(0.40f, 0.15f, 0.65f, 1.00f);
    colors[ImGuiCol_FrameBg]        = ImVec4(0.12f, 0.10f, 0.15f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.15f, 0.25f, 1.00f);
    colors[ImGuiCol_CheckMark]      = ImVec4(0.65f, 0.25f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab]     = ImVec4(0.65f, 0.25f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]= ImVec4(0.75f, 0.35f, 1.00f, 1.00f);
    colors[ImGuiCol_Button]         = ImVec4(0.65f, 0.25f, 1.00f, 0.20f);
    colors[ImGuiCol_ButtonHovered]  = ImVec4(0.65f, 0.25f, 1.00f, 0.40f);
    colors[ImGuiCol_ButtonActive]   = ImVec4(0.65f, 0.25f, 1.00f, 0.60f);
    colors[ImGuiCol_Text]           = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
}

static float accX = 0.0f, accY = 0.0f;

static void DrawAndTick(Process& mem) {
    auto* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const ImVec2 cross = { display.x * 0.5f, display.y * 0.5f };

    const uintptr_t world = mem.Read<uintptr_t>(mem.base + off::World);
    const uintptr_t replay = mem.Read<uintptr_t>(mem.base + off::ReplayInterface);

    if (!world || !replay) return;

    float vm[16]{};
    SIZE_T r; ReadProcessMemory(mem.handle, (LPCVOID)(world + off::ViewMatrix), vm, sizeof(vm), &r);

    const uintptr_t localPed = mem.Read<uintptr_t>(world + off::LocalPlayer);
    const uintptr_t pedIf = mem.Read<uintptr_t>(replay + off::PedInterface);
    if (!pedIf) return;
    
    const uintptr_t pedList = mem.Read<uintptr_t>(pedIf + off::PedList);
    const int count = mem.Read<int>(pedIf + off::PedCount);

    if (!pedList || count <= 0 || count > 1024) return;

    ImVec2 bestScreen{};
    float bestDist = g_cfg.aimFov;
    bool found = false;

    for (int i = 0; i < count; ++i) {
        const uintptr_t ped = mem.Read<uintptr_t>(pedList + (uintptr_t)i * off::PedStride);
        if (!ped || ped == localPed) continue;

        const float hp = mem.Read<float>(ped + off::Health);
        const float hpMax = mem.Read<float>(ped + off::MaxHealth);
        if (!(hp > 0.0f) || !(hpMax > 0.0f) || hp > hpMax + 100.0f) continue;

        Vec3 feet = mem.Read<Vec3>(ped + off::Position);
        Vec3 head = feet; head.z += (g_cfg.aimBone == 0 ? 0.75f : 0.45f);

        ImVec2 feetI, headI;
        if (!W2S(feet, feetI, vm, display) || !W2S(head, headI, vm, display)) continue;

        if (g_cfg.espOn) {
            float h = feetI.y - headI.y;
            if (h > 6.0f && h < 1200.0f) {
                float w = h * 0.45f;
                float x = headI.x - w * 0.5f;
                float y = headI.y;

                if (g_cfg.boxStyle == 0) {
                    draw->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(166, 64, 255, 255), 0.0f, 0, 1.5f);
                } else {
                    float cx = w * 0.25f; float cy = h * 0.25f;
                    draw->AddLine(ImVec2(x, y), ImVec2(x + cx, y), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x, y), ImVec2(x, y + cy), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x + w, y), ImVec2(x + w - cx, y), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x + w, y), ImVec2(x + w, y + cy), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x, y + h), ImVec2(x + cx, y + h), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x, y + h), ImVec2(x, y + h - cy), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x + w, y + h), ImVec2(x + w - cx, y + h), IM_COL32(166, 64, 255, 255), 1.5f);
                    draw->AddLine(ImVec2(x + w, y + h), ImVec2(x + w, y + h - cy), IM_COL32(166, 64, 255, 255), 1.5f);
                }

                float hpFrac = std::clamp(hp / hpMax, 0.0f, 1.0f);
                if (g_cfg.healthStyle == 0) {
                    draw->AddRectFilled(ImVec2(x - 4, y), ImVec2(x - 2, y + h), IM_COL32(0, 0, 0, 200));
                    draw->AddRectFilled(ImVec2(x - 4, y + h * (1.0f - hpFrac)), ImVec2(x - 2, y + h), IM_COL32(166, 64, 255, 255));
                } else {
                    draw->AddRectFilled(ImVec2(x, y + h + 2), ImVec2(x + w, y + h + 5), IM_COL32(0, 0, 0, 200));
                    draw->AddRectFilled(ImVec2(x, y + h + 2), ImVec2(x + w * hpFrac, y + h + 5), IM_COL32(166, 64, 255, 255));
                }
            }
        }

        if (g_cfg.aimOn && (GetAsyncKeyState(g_cfg.aimKey) & 0x8000)) {
            float dx = headI.x - cross.x;
            float dy = headI.y - cross.y;
            float d2 = std::sqrt(dx * dx + dy * dy);
            if (d2 < bestDist) {
                bestDist = d2;
                bestScreen = headI;
                found = true;
            }
        }
    }

    if (g_cfg.aimOn && g_cfg.drawFov) {
        draw->AddCircle(cross, g_cfg.aimFov, IM_COL32(166, 64, 255, 100), 64, 1.0f);
    }

    if (found) {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        std::uniform_real_distribution<float> jitterDist(-1.0f, 1.0f);
        
        float dxPx = (bestScreen.x + jitterDist(gen)) - cross.x;
        float dyPx = (bestScreen.y + jitterDist(gen)) - cross.y;

        accX += dxPx * g_cfg.aimGain / (std::max)(1.0f, g_cfg.smoothH);
        accY += dyPx * g_cfg.aimGain / (std::max)(1.0f, g_cfg.smoothV);
        
        int mx = (int)accX; int my = (int)accY;
        accX -= (float)mx; accY -= (float)my;
        if (mx || my) MoveMouse(mx, my);
    } else {
        accX = accY = 0.0f;
    }
}

static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void CreateRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (backBuffer) { g_device->CreateRenderTargetView(backBuffer, nullptr, &g_rtv); backBuffer->Release(); }
}

static bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL level{};
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

    const HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_device, &level, &g_context);
    if (FAILED(hr)) return false;
    CreateRenderTarget();
    return true;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"WindowsMediaPlayer";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Spotify", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, wc.hInstance, nullptr);
    
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255, LWA_ALPHA);
    MARGINS margins = { -1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
    ShowWindow(hwnd, SW_SHOWDEFAULT);

    if (!CreateDeviceD3D(hwnd)) return 1;

    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); 
    io.IniFilename = nullptr; 
    io.LogFilename = nullptr;
    
    SetupStyle();

    ImGui_ImplWin32_Init(hwnd); ImGui_ImplDX11_Init(g_device, g_context);

    Process mem;
    bool attached = false;
    bool prevInsert = false;

    MSG msg{};
    while (msg.message != WM_QUIT) {
        if (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) { 
            TranslateMessage(&msg); DispatchMessageW(&msg); continue; 
        }

        bool toggleKey = (GetAsyncKeyState(0x58) & 0x8000) != 0; // Tecla X
        if (toggleKey && !prevInsert) {
            g_cfg.menuOpen = !g_cfg.menuOpen;
            LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if (g_cfg.menuOpen) exStyle &= ~WS_EX_TRANSPARENT;
            else exStyle |= WS_EX_TRANSPARENT;
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        }
        prevInsert = toggleKey;
        
        io.MouseDrawCursor = g_cfg.menuOpen;
        if (!attached) attached = mem.Attach(L"GTAProcess");

        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();

        if (g_cfg.menuOpen) {
            ImGui::SetNextWindowSize(ImVec2(550, 450), ImGuiCond_FirstUseEver);
            ImGui::Begin("SKRIPT.gg v3 - GTA 5", nullptr, ImGuiWindowFlags_NoCollapse);
            
            // SIDEBAR
            ImGui::BeginChild("Sidebar", ImVec2(130, 0), true);
            ImGui::Spacing(); ImGui::Spacing();
            
            if (ImGui::Button("Visuals", ImVec2(115, 35))) g_cfg.currentTab = 0;
            if (ImGui::Button("Aimbot", ImVec2(115, 35))) g_cfg.currentTab = 1;
            if (ImGui::Button("Settings", ImVec2(115, 35))) g_cfg.currentTab = 2;
            
            ImGui::EndChild();
            
            ImGui::SameLine();
            
            // CONTEÚDO
            ImGui::BeginChild("Content", ImVec2(0, 0), true);
            ImGui::Spacing();
            
            if (g_cfg.currentTab == 0) {
                ImGui::TextColored(ImVec4(0.65f, 0.25f, 1.0f, 1.0f), "VISUALS");
                ImGui::Separator(); ImGui::Spacing();
                ImGui::Checkbox("Habilitado", &g_cfg.espOn);
                ImGui::Spacing();
                const char* boxStyles[] = { "Estático", "Cantos" };
                ImGui::Combo("Estilo do Box", &g_cfg.boxStyle, boxStyles, IM_ARRAYSIZE(boxStyles));
                const char* hpStyles[] = { "Lateral", "Fundo" };
                ImGui::Combo("Estilo da Vida", &g_cfg.healthStyle, hpStyles, IM_ARRAYSIZE(hpStyles));
            }
            else if (g_cfg.currentTab == 1) {
                ImGui::TextColored(ImVec4(0.65f, 0.25f, 1.0f, 1.0f), "AIMBOT");
                ImGui::Separator(); ImGui::Spacing();
                ImGui::Checkbox("Habilitado", &g_cfg.aimOn);
                ImGui::Checkbox("Mostrar FOV", &g_cfg.drawFov);
                ImGui::Spacing();
                ImGui::SliderFloat("Smooth H", &g_cfg.smoothH, 1.0f, 100.0f, "%.0f");
                ImGui::SliderFloat("Smooth V", &g_cfg.smoothV, 1.0f, 100.0f, "%.0f");
                ImGui::SliderFloat("FOV", &g_cfg.aimFov, 10.0f, 400.0f, "%.0f");
                const char* bones[] = { "Cabeça", "Peito" };
                ImGui::Combo("Bone Alvo", &g_cfg.aimBone, bones, IM_ARRAYSIZE(bones));
            }
            else if (g_cfg.currentTab == 2) {
                ImGui::TextColored(ImVec4(0.65f, 0.25f, 1.0f, 1.0f), "SETTINGS");
                ImGui::Separator(); ImGui::Spacing();
                ImGui::Text("Status: %s", attached ? "Conectado (b2944)" : "Aguardando Jogo");
                ImGui::Text("Menu: X | Mira: Mouse 5");
            }
            
            ImGui::EndChild();
            ImGui::End();
        }

        if (attached) DrawAndTick(mem);

        ImGui::Render();
        const float clear[4] = { 0,0,0,0 };
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    return 0;
}
