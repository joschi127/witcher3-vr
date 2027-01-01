#include "config.h"
#include "fsr_scale_choices.h"
#include "ofxr_launch_environment.h"
#include "openxr_resolution.h"
#include "resources.h"
#include "managed_runtime.h"
#include "startup_checks.h"

#include <Windows.h>
#include <CommCtrl.h>
#include <Shellapi.h>
#include <TlHelp32.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

using w3vr::LauncherState;
using w3vr::RenderMode;
using w3vr::CinemaAspect;
using w3vr::CameraFollowPolicy;
using w3vr::FrameGenerationBackend;
using w3vr::OfxrNvidiaPreset;
using w3vr::OfxrNvidiaInputScale;
using w3vr::OfxrOverlayPosition;
using w3vr::IntegrationMode;

constexpr wchar_t kWindowClass[] = L"Witcher3VRLauncherWindow";
constexpr int kClientWidth = 1180;
constexpr int kClientHeight = 822;
constexpr DWORD kWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
    WS_MINIMIZEBOX;

enum ControlId {
    IdMode = 100,
    IdResolution,
    IdResolutionAuto,
    IdWidth,
    IdHeight,
    IdDlssQuality,
    IdIntegrationMode,
    IdOfxrBridge,
    IdOfxrNvidiaPreset,
    IdOfxrNvidiaInputScale,
    IdOfxrNvidiaBidirectional,
    IdOfxrOverlayPosition,
    IdOfxrLogging,
    IdOptiLog,
    IdConvergence,
    IdConvergenceValue,
    IdPresentationScale,
    IdPresentationScaleValue,
    IdWorldDetailRange,
    IdWorldDetailRangeValue,
    IdMenuScale,
    IdMenuScaleValue,
    IdCinemaScale,
    IdCinemaScaleValue,
    IdCinemaAspect,
    IdCinemaHudScale,
    IdCinemaHudScaleValue,
    IdCinemaHudConvergenceOffset,
    IdCinemaHudConvergenceOffsetValue,
    IdFullVrHudScale,
    IdFullVrHudScaleValue,
    IdFullVrHudConvergenceOffset,
    IdFullVrHudConvergenceOffsetValue,
    IdNearView,
    IdNearViewValue,
    IdVerticalPitch,
    IdFirstPersonGamepadHeadFollow,
    IdFirstPersonSnapTurnDegrees,
    IdFirstPersonCombatExit,
    IdFirstPersonStrafe,
    IdFirstPersonAnchorSmoothing,
    IdCameraFollow,
    IdRecenterKey,
    IdFirstPersonToggleKey,
    IdHideStaticHudOutsideCombat,
    IdHudControllerLocked,
    IdFastMovementTransitions,
    IdRemasterAa,
    IdRemasterFsrScale,
    IdCinemaFullVr,
    IdSteadyIcons,
    IdDiagnosticLogging,
    IdRouteLogging,
    IdPerformanceLogging,
    IdRenderDoc,
    IdSpectatorEnabled,
    IdSpectatorFullscreen,
    IdSpectatorEye,
    IdSpectatorHud,
    IdSpectatorFov,
    IdKofi,
    IdStatus,
    IdConfigureVr,
    IdRestoreOriginal,
    IdRestoreDefaults,
    IdSave,
    IdSaveLaunch,
    IdLoadingIcon,
    IdLoadingTitle,
    IdLoadingProgress,
    IdLoadingQuip,
};

struct ControlLayout {
    HWND window{};
    RECT design{};
};

struct App {
    HWND window{};
    HWND tooltip{};
    HFONT font{};
    HFONT small_font{};
    HFONT title_font{};
    HICON loading_icon{};
    bool launching{};
    std::vector<HWND> loading_controls;
    w3vr::ConfigPaths paths;
    LauncherState loaded;
    // Advanced INI-only option. Keep the loaded value across launcher saves
    // without exposing a UI control or silently disabling a manual opt-in.
    bool fullscreen_projection{};
    // A recenter_key from the INI that is not one of the offered keys; kept
    // as an extra choice so a save does not replace it silently.
    std::string custom_recenter_key;
    std::string custom_first_person_toggle_key;
    float custom_spectator_fov{-1.0f};
    // FSR scale values from the INI that are not one of the offered choices.
    float custom_remaster_fsr_render_scale{};
    float custom_remaster_fsr_render_scale_min{};
    float custom_remaster_fsr_render_scale_max{1.0f};
    // Detected from witcher3.exe; PDAFWPlugin.dll is optional (not shipped).
    w3vr::GameEdition edition{w3vr::GameEdition::Unknown};
    bool afw_plugin_present{};
    std::vector<ControlLayout> controls;
};

App g_app;

bool Remastered() {
    return g_app.edition == w3vr::GameEdition::Remastered;
}

// Recenter keys offered in the launcher, in combo order, as the DLL reads
// them from [openxr] recenter_key. None of them is bound by the mod or the
// game; NumpadDivide is the recenter key of Luke Ross's R.E.A.L. VR mods.
constexpr std::array<const char*, 3> kRecenterKeys{"F9", "Space", "NumpadDivide"};
constexpr std::array<const wchar_t*, 3> kRecenterKeyLabels{L"F9", L"Space", L"Numpad /"};

// First Person toggle keys offered in the launcher ([engine]
// first_person_toggle_key). F4 is free in the mod and the game, so a
// controller tool can send it, for example from a touchpad swipe.
constexpr std::array<const char*, 2> kFirstPersonToggleKeys{"F11", "F4"};
constexpr std::array<const wchar_t*, 2> kFirstPersonToggleKeyLabels{L"F11", L"F4"};

constexpr std::array<float, 8> kSpectatorFovValues{
    0.0f, 75.0f, 80.0f, 85.0f, 90.0f, 95.0f, 100.0f, 110.0f};
constexpr std::array<const wchar_t*, 8> kSpectatorFovLabels{
    L"Max (Cover)", L"75 deg", L"80 deg", L"85 deg",
    L"90 deg", L"95 deg", L"100 deg", L"110 deg"};

int SpectatorFovIndex(float fov) {
    for (size_t i = 0; i < kSpectatorFovValues.size(); ++i) {
        if (std::fabs(fov - kSpectatorFovValues[i]) < 0.25f) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int RemasterFsrScaleIndex(const LauncherState& state) {
    return w3vr::FsrScaleChoiceIndex(state.remaster_fsr_render_scale,
        state.remaster_fsr_render_scale_min, state.remaster_fsr_render_scale_max);
}

template <size_t N>
int KeyIndexIn(const std::array<const char*, N>& keys, const std::string& value) {
    std::string lower = value;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (size_t i = 0; i < keys.size(); ++i) {
        std::string key = keys[i];
        for (char& c : key) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (lower == key) return static_cast<int>(i);
    }
    return -1;
}

int RecenterKeyIndex(const std::string& value) {
    return KeyIndexIn(kRecenterKeys, value);
}

int FirstPersonToggleKeyIndex(const std::string& value) {
    return KeyIndexIn(kFirstPersonToggleKeys, value);
}

HWND Item(int id) {
    return GetDlgItem(g_app.window, id);
}

void UpdateSpectatorControls() {
    const BOOL enabled = SendMessageW(
        Item(IdSpectatorEnabled), BM_GETCHECK, 0, 0) == BST_CHECKED
        ? TRUE : FALSE;
    EnableWindow(Item(IdSpectatorFullscreen), enabled);
    EnableWindow(Item(IdSpectatorEye), enabled);
    EnableWindow(Item(IdSpectatorHud), enabled);
    EnableWindow(Item(IdSpectatorFov), enabled);
}

void ApplyFont(HWND control) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.font), TRUE);
}

void ApplySmallFont(HWND control) {
    SendMessageW(control, WM_SETFONT,
        reinterpret_cast<WPARAM>(g_app.small_font), TRUE);
}

HWND AddControl(const wchar_t* class_name, const wchar_t* text, DWORD style,
    int x, int y, int width, int height, int id = 0, DWORD ex_style = 0) {
    HWND control = CreateWindowExW(ex_style, class_name, text,
        WS_CHILD | WS_VISIBLE | style, x, y, width, height, g_app.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    ApplyFont(control);
    if (control != nullptr) {
        g_app.controls.push_back(
            ControlLayout{control, RECT{x, y, x + width, y + height}});
    }
    return control;
}

void AddTooltip(HWND control, const wchar_t* text) {
    if (control == nullptr || g_app.tooltip == nullptr || text == nullptr) {
        return;
    }
    TOOLINFOW tool{sizeof(tool)};
    tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    tool.hwnd = g_app.window;
    tool.uId = reinterpret_cast<UINT_PTR>(control);
    tool.lpszText = const_cast<wchar_t*>(text);
    SendMessageW(g_app.tooltip, TTM_ADDTOOLW, 0,
        reinterpret_cast<LPARAM>(&tool));
}

void AddTooltips(const wchar_t* text, std::initializer_list<HWND> controls) {
    for (HWND control : controls) {
        AddTooltip(control, text);
    }
}

void LayoutInterface() {
    if (g_app.window == nullptr || g_app.controls.empty()) return;

    RECT client{};
    GetClientRect(g_app.window, &client);
    const int client_width = std::max(client.right - client.left, 1L);
    const int client_height = std::max(client.bottom - client.top, 1L);
    const int layout_width = std::min(client_width, kClientWidth);
    const int layout_height = std::min(client_height, kClientHeight);

    HDWP positions = BeginDeferWindowPos(
        static_cast<int>(g_app.controls.size()));
    for (const auto& control : g_app.controls) {
        const int x = MulDiv(control.design.left, layout_width, kClientWidth);
        const int y = MulDiv(control.design.top, layout_height, kClientHeight);
        const int width = std::max(1, MulDiv(
            control.design.right - control.design.left,
            layout_width, kClientWidth));
        const int height = std::max(1, MulDiv(
            control.design.bottom - control.design.top,
            layout_height, kClientHeight));
        if (positions != nullptr) {
            positions = DeferWindowPos(
                positions, control.window, nullptr,
                x, y, width, height,
                SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        } else {
            SetWindowPos(
                control.window, nullptr, x, y, width, height,
                SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        }
    }
    if (positions != nullptr) EndDeferWindowPos(positions);
    RedrawWindow(g_app.window, nullptr, nullptr,
        RDW_INVALIDATE | RDW_ALLCHILDREN);
}

RECT FitWindowToWorkArea(RECT window_rect) {
    const HMONITOR monitor = MonitorFromRect(
        &window_rect, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return window_rect;

    const int work_width = info.rcWork.right - info.rcWork.left;
    const int work_height = info.rcWork.bottom - info.rcWork.top;
    const int requested_width = static_cast<int>(
        window_rect.right - window_rect.left);
    const int requested_height = static_cast<int>(
        window_rect.bottom - window_rect.top);
    const int width = std::min(requested_width, work_width);
    const int height = std::min(requested_height, work_height);
    const int x = info.rcWork.left + std::max(0, (work_width - width) / 2);
    const int y = info.rcWork.top + std::max(0, (work_height - height) / 2);
    return RECT{x, y, x + width, y + height};
}

HWND AddLabel(const wchar_t* text, int x, int y, int width, int height,
    int id = 0, DWORD style = SS_LEFT) {
    return AddControl(L"STATIC", text, style, x, y, width, height, id);
}

HWND AddCombo(int x, int y, int width, int id) {
    return AddControl(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP |
        WS_VSCROLL, x, y, width, 300, id);
}

HWND AddTrack(int x, int y, int width, int id, int minimum, int maximum) {
    HWND track = AddControl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS |
        WS_TABSTOP, x, y, width, 28, id);
    SendMessageW(track, TBM_SETRANGE, TRUE, MAKELONG(minimum, maximum));
    SendMessageW(track, TBM_SETLINESIZE, 0, 1);
    SendMessageW(track, TBM_SETPAGESIZE, 0, 5);
    return track;
}

void ComboAdd(HWND combo, const wchar_t* text) {
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
}

void SetStatus(const std::wstring& text) {
    SetWindowTextW(Item(IdStatus), text.c_str());
}

std::wstring FormatFloat(float value) {
    wchar_t text[32]{};
    swprintf_s(text, L"%.2f", value);
    return text;
}

std::wstring FormatConvergenceOffset(int offset, int effective_shift) {
    wchar_t text[40]{};
    swprintf_s(text, L"%+d / %d", offset, effective_shift);
    return text;
}

void UpdateTrackLabels() {
    SetWindowTextW(Item(IdConvergenceValue),
        std::to_wstring(static_cast<int>(SendMessageW(
            Item(IdConvergence), TBM_GETPOS, 0, 0))).c_str());
    SetWindowTextW(Item(IdPresentationScaleValue), FormatFloat(
        static_cast<float>(SendMessageW(Item(IdPresentationScale), TBM_GETPOS, 0, 0)) / 100.0f).c_str());
    const int world_detail_percent = static_cast<int>(SendMessageW(
        Item(IdWorldDetailRange), TBM_GETPOS, 0, 0));
    SetWindowTextW(Item(IdWorldDetailRangeValue),
        (std::to_wstring(world_detail_percent) + L"%").c_str());
    SetWindowTextW(Item(IdMenuScaleValue), FormatFloat(
        static_cast<float>(SendMessageW(Item(IdMenuScale), TBM_GETPOS, 0, 0)) / 100.0f).c_str());
    SetWindowTextW(Item(IdCinemaScaleValue), FormatFloat(
        static_cast<float>(SendMessageW(Item(IdCinemaScale), TBM_GETPOS, 0, 0)) / 100.0f).c_str());
    const float cinema_hud_scale = static_cast<float>(SendMessageW(
        Item(IdCinemaHudScale), TBM_GETPOS, 0, 0)) / 100.0f;
    const int cinema_offset = static_cast<int>(SendMessageW(
        Item(IdCinemaHudConvergenceOffset), TBM_GETPOS, 0, 0));
    SetWindowTextW(Item(IdCinemaHudScaleValue),
        FormatFloat(cinema_hud_scale).c_str());
    SetWindowTextW(Item(IdCinemaHudConvergenceOffsetValue),
        FormatConvergenceOffset(cinema_offset,
            w3vr::CinemaHudConvergenceShift(
                cinema_hud_scale, cinema_offset)).c_str());
    const float full_vr_hud_scale = static_cast<float>(SendMessageW(
        Item(IdFullVrHudScale), TBM_GETPOS, 0, 0)) / 100.0f;
    const int full_vr_offset = static_cast<int>(SendMessageW(
        Item(IdFullVrHudConvergenceOffset), TBM_GETPOS, 0, 0));
    SetWindowTextW(Item(IdFullVrHudScaleValue),
        FormatFloat(full_vr_hud_scale).c_str());
    SetWindowTextW(Item(IdFullVrHudConvergenceOffsetValue),
        FormatConvergenceOffset(full_vr_offset,
            w3vr::FullVrHudConvergenceShift(
                full_vr_hud_scale, full_vr_offset)).c_str());
    SetWindowTextW(Item(IdNearViewValue), FormatFloat(
        static_cast<float>(SendMessageW(Item(IdNearView), TBM_GETPOS, 0, 0)) / 100.0f).c_str());
}

void UpdateOfxrControls() {
    if (Remastered()) {
        // ReShade, OptiScaler and OFXR are not ported to 5.x yet.
        SendMessageW(Item(IdIntegrationMode), CB_SETCURSEL,
            static_cast<int>(IntegrationMode::Off), 0);
        SendMessageW(Item(IdOfxrBridge), CB_SETCURSEL,
            static_cast<int>(FrameGenerationBackend::Off), 0);
        EnableWindow(Item(IdIntegrationMode), FALSE);
        EnableWindow(Item(IdOfxrBridge), FALSE);
    }
    const int backend = static_cast<int>(SendMessageW(
        Item(IdOfxrBridge), CB_GETCURSEL, 0, 0));
    const bool ofxr_selected = backend >
            static_cast<int>(FrameGenerationBackend::Off) &&
        backend < static_cast<int>(FrameGenerationBackend::Count);
    const bool nvidia_selected = backend ==
        static_cast<int>(FrameGenerationBackend::Nvidia) || backend ==
        static_cast<int>(FrameGenerationBackend::NvidiaNew);
    const int integration = static_cast<int>(SendMessageW(
        Item(IdIntegrationMode), CB_GETCURSEL, 0, 0));
    const bool optiscaler_selected = integration >= 0 &&
        integration < static_cast<int>(IntegrationMode::Count) &&
        w3vr::IntegrationModeUsesOptiscaler(
            static_cast<IntegrationMode>(integration));
    EnableWindow(Item(IdOfxrOverlayPosition), ofxr_selected);
    EnableWindow(Item(IdOfxrNvidiaPreset), nvidia_selected);
    EnableWindow(Item(IdOfxrNvidiaInputScale), nvidia_selected);
    EnableWindow(Item(IdOfxrNvidiaBidirectional), nvidia_selected);
    EnableWindow(Item(IdOfxrLogging), ofxr_selected);
    EnableWindow(Item(IdOptiLog), optiscaler_selected);
}

void UpdateRemasterFsrScaleControl() {
    const auto remaster_aa = SendMessageW(
        Item(IdRemasterAa), CB_GETCURSEL, 0, 0);
    const int selected_mode = static_cast<int>(
        SendMessageW(Item(IdMode), CB_GETCURSEL, 0, 0));
    const bool stereo = selected_mode >= 0 &&
        selected_mode < static_cast<int>(RenderMode::Count) &&
        static_cast<RenderMode>(selected_mode) != RenderMode::MonoNone &&
        static_cast<RenderMode>(selected_mode) != RenderMode::MonoDlss;
    EnableWindow(Item(IdRemasterFsrScale),
        Remastered() && stereo && remaster_aa == 1);
}

void UpdateModeControls() {
    const int selected = static_cast<int>(SendMessageW(Item(IdMode), CB_GETCURSEL, 0, 0));
    const bool selected_valid = selected >= 0 &&
        selected < static_cast<int>(RenderMode::Count);
    const auto selected_mode = selected_valid
        ? static_cast<RenderMode>(selected)
        : RenderMode::StereoNone;
    const bool dlss = selected_valid && w3vr::ModeUsesDlss(selected_mode);
    EnableWindow(Item(IdDlssQuality), dlss);
    if (!dlss) {
        const int selected_integration = static_cast<int>(SendMessageW(
            Item(IdIntegrationMode), CB_GETCURSEL, 0, 0));
        auto normalized = selected_integration >= 0 &&
                selected_integration < static_cast<int>(IntegrationMode::Count)
            ? static_cast<IntegrationMode>(selected_integration)
            : IntegrationMode::Off;
        if (normalized == IntegrationMode::OptiscalerReshade) {
            normalized = IntegrationMode::Reshade;
        } else if (w3vr::IntegrationModeUsesOptiscaler(normalized)) {
            normalized = IntegrationMode::Off;
        }
        SendMessageW(Item(IdIntegrationMode), CB_SETCURSEL,
            static_cast<int>(normalized), 0);
    }
    EnableWindow(Item(IdPresentationScale), TRUE);
    UpdateOfxrControls();
    UpdateRemasterFsrScaleControl();
    UpdateTrackLabels();
}

void UpdateFirstPersonControls() {
    const bool enabled = SendMessageW(Item(IdFirstPersonGamepadHeadFollow),
        BM_GETCHECK, 0, 0) == BST_CHECKED;
    EnableWindow(Item(IdFirstPersonSnapTurnDegrees), enabled);
}

int SnapTurnIndexFor(int degrees) {
    if (degrees == 30) return 0;
    if (degrees == 60) return 2;
    return 1;
}

int SnapTurnDegreesFor(int index) {
    constexpr std::array<int, 3> degrees{{30, 45, 60}};
    return index >= 0 && index < static_cast<int>(degrees.size())
        ? degrees[static_cast<size_t>(index)]
        : 45;
}

void SetEditInteger(HWND edit, int value) {
    SetWindowTextW(edit, std::to_wstring(value).c_str());
}

bool ResolutionAutoEnabled() {
    return SendMessageW(
        Item(IdResolutionAuto), BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void UpdateResolutionControls() {
    const bool automatic = ResolutionAutoEnabled();
    const int selection = static_cast<int>(SendMessageW(
        Item(IdResolution), CB_GETCURSEL, 0, 0));
    EnableWindow(Item(IdResolution), !automatic);
    EnableWindow(Item(IdWidth), !automatic && selection == 3);
    EnableWindow(Item(IdHeight), !automatic && selection == 3);
}

void ApplyResolutionPreset(int selection) {
    constexpr std::array<std::pair<int, int>, 3> presets{{
        {2496, 2592}, {2688, 2784}, {3072, 3216}}};
    if (selection >= 0 && selection < 3) {
        SetEditInteger(Item(IdWidth), presets[selection].first);
        SetEditInteger(Item(IdHeight), presets[selection].second);
    }
    UpdateResolutionControls();
}

int ResolutionPresetFor(int width, int height) {
    if (width == 2496 && height == 2592) return 0;
    if (width == 2688 && height == 2784) return 1;
    if (width == 3072 && height == 3216) return 2;
    return 3;
}

bool ReadInteger(HWND edit, int& result) {
    wchar_t text[32]{};
    GetWindowTextW(edit, text, static_cast<int>(std::size(text)));
    wchar_t* end{};
    const long value = wcstol(text, &end, 10);
    while (end && *end == L' ') ++end;
    if (end == text || (end && *end != L'\0')) return false;
    result = static_cast<int>(value);
    return true;
}

// With auto_resolution_unavailable, a failed OpenXR AUTO query is not an
// error: the last known resolution is kept and the flag is set.
bool CaptureState(LauncherState& state, std::wstring& error,
    bool* auto_resolution_unavailable = nullptr) {
    const int mode = static_cast<int>(SendMessageW(Item(IdMode), CB_GETCURSEL, 0, 0));
    if (mode < 0 || mode >= static_cast<int>(RenderMode::Count)) {
        error = L"Select a render mode.";
        return false;
    }
    state.mode = static_cast<RenderMode>(mode);
    state.resolution_auto = ResolutionAutoEnabled();
    w3vr::OpenXrRecommendedResolution recommended{};
    if (state.resolution_auto &&
        !w3vr::QueryOpenXrRecommendedResolution(
            g_app.paths.launcher_directory, recommended, error)) {
        if (auto_resolution_unavailable == nullptr) {
            error = L"OpenXR AUTO resolution failed. " + error +
                L"\n\nStart or wake your OpenXR runtime/headset, then try again; "
                L"or disable AUTO and select a manual resolution.";
            return false;
        }
        // No headset/runtime reachable: keep AUTO and the last known
        // resolution; the next Save & Launch with the headset reads it again.
        *auto_resolution_unavailable = true;
        error.clear();
        recommended.width = g_app.loaded.width;
        recommended.height = g_app.loaded.height;
    }
    if (state.resolution_auto) {
        state.width = recommended.width;
        state.height = recommended.height;
        if (state.width <= 0 || state.width > 16384 ||
            state.height <= 0 || state.height > 16384) {
            error = L"OpenXR returned an invalid recommended resolution: " +
                std::to_wstring(state.width) + L" x " +
                std::to_wstring(state.height) + L".";
            return false;
        }
        SetEditInteger(Item(IdWidth), state.width);
        SetEditInteger(Item(IdHeight), state.height);
        SendMessageW(Item(IdResolution), CB_SETCURSEL,
            ResolutionPresetFor(state.width, state.height), 0);
        UpdateResolutionControls();
    } else if (!ReadInteger(Item(IdWidth), state.width) ||
            !ReadInteger(Item(IdHeight), state.height) ||
            state.width < 640 || state.width > 8192 ||
            state.height < 640 || state.height > 8192) {
        error = L"Resolution must contain whole numbers between 640 and 8192.";
        return false;
    }
    state.dlss_quality = std::clamp(static_cast<int>(SendMessageW(
        Item(IdDlssQuality), CB_GETCURSEL, 0, 0)), 0, 4);
    const int integration_mode = static_cast<int>(SendMessageW(
        Item(IdIntegrationMode), CB_GETCURSEL, 0, 0));
    if (integration_mode < 0 || integration_mode >=
            static_cast<int>(IntegrationMode::Count)) {
        error = L"Select an integration mode.";
        return false;
    }
    state.integration_mode = static_cast<IntegrationMode>(integration_mode);
    if (!w3vr::ModeUsesDlss(state.mode) &&
        w3vr::IntegrationModeUsesOptiscaler(state.integration_mode)) {
        error = L"The selected integration mode requires a DLSS render mode.";
        return false;
    }
    const int frame_generation_backend = static_cast<int>(SendMessageW(
        Item(IdOfxrBridge), CB_GETCURSEL, 0, 0));
    if (frame_generation_backend < 0 ||
        frame_generation_backend >=
            static_cast<int>(FrameGenerationBackend::Count)) {
        error = L"Select an OFXR Bridge backend.";
        return false;
    }
    state.frame_generation_backend =
        static_cast<FrameGenerationBackend>(frame_generation_backend);
    const int nvidia_preset = static_cast<int>(SendMessageW(
        Item(IdOfxrNvidiaPreset), CB_GETCURSEL, 0, 0));
    const int nvidia_input_scale = static_cast<int>(SendMessageW(
        Item(IdOfxrNvidiaInputScale), CB_GETCURSEL, 0, 0));
    if (nvidia_preset < 0 ||
        nvidia_preset >= static_cast<int>(OfxrNvidiaPreset::Count) ||
        nvidia_input_scale < 0 ||
        nvidia_input_scale >=
            static_cast<int>(OfxrNvidiaInputScale::Count)) {
        error = L"Select valid NVIDIA OFXR options.";
        return false;
    }
    state.ofxr_nvidia_preset =
        static_cast<OfxrNvidiaPreset>(nvidia_preset);
    state.ofxr_nvidia_input_scale =
        static_cast<OfxrNvidiaInputScale>(nvidia_input_scale);
    state.ofxr_nvidia_bidirectional = SendMessageW(
        Item(IdOfxrNvidiaBidirectional), BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (state.frame_generation_backend == FrameGenerationBackend::NvidiaNew &&
        !w3vr::IntegrationModeUsesOptiscaler(state.integration_mode)) {
        error = L"Nvidia (new) requires the OptiScaler integration. "
            L"Select OptiScaler or use Nvidia for standalone OFXR 0.2.1.";
        return false;
    }
    if (state.frame_generation_backend == FrameGenerationBackend::Fsr3 &&
        (!w3vr::ModeUsesDlss(state.mode) ||
            !w3vr::IntegrationModeUsesOptiscaler(state.integration_mode))) {
        error = L"FSR 3.1 VR Framegen requires a DLSS render mode and the "
            L"OptiScaler integration. Select both before saving or "
            L"launching the game.";
        return false;
    }
    const int overlay_position = static_cast<int>(SendMessageW(
        Item(IdOfxrOverlayPosition), CB_GETCURSEL, 0, 0));
    if (overlay_position < 0 || overlay_position >=
            static_cast<int>(OfxrOverlayPosition::Count)) {
        error = L"Select an OFXR FPS overlay position.";
        return false;
    }
    state.ofxr_overlay_position =
        static_cast<OfxrOverlayPosition>(overlay_position);
    state.ofxr_logging = SendMessageW(
        Item(IdOfxrLogging), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.optiscaler_logging = SendMessageW(
        Item(IdOptiLog), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.hud_convergence_delta = static_cast<int>(SendMessageW(
        Item(IdConvergence), TBM_GETPOS, 0, 0));
    state.presentation_scale = static_cast<float>(SendMessageW(
        Item(IdPresentationScale), TBM_GETPOS, 0, 0)) / 100.0f;
    state.world_detail_range = static_cast<float>(SendMessageW(
        Item(IdWorldDetailRange), TBM_GETPOS, 0, 0)) / 100.0f;
    state.menu_scale = static_cast<float>(SendMessageW(
        Item(IdMenuScale), TBM_GETPOS, 0, 0)) / 100.0f;
    state.cinema_scale = static_cast<float>(SendMessageW(
        Item(IdCinemaScale), TBM_GETPOS, 0, 0)) / 100.0f;
    state.cinema_aspect = static_cast<CinemaAspect>(std::clamp(
        static_cast<int>(SendMessageW(
            Item(IdCinemaAspect), CB_GETCURSEL, 0, 0)), 0,
        static_cast<int>(CinemaAspect::Count) - 1));
    state.cinema_hud_scale = static_cast<float>(SendMessageW(
        Item(IdCinemaHudScale), TBM_GETPOS, 0, 0)) / 100.0f;
    state.cinema_hud_convergence_offset = static_cast<int>(SendMessageW(
        Item(IdCinemaHudConvergenceOffset), TBM_GETPOS, 0, 0));
    state.full_vr_hud_scale = static_cast<float>(SendMessageW(
        Item(IdFullVrHudScale), TBM_GETPOS, 0, 0)) / 100.0f;
    state.full_vr_hud_convergence_offset = static_cast<int>(SendMessageW(
        Item(IdFullVrHudConvergenceOffset), TBM_GETPOS, 0, 0));
    state.near_view = static_cast<float>(SendMessageW(
        Item(IdNearView), TBM_GETPOS, 0, 0)) / 100.0f;
    state.vertical_pitch_enabled = SendMessageW(
        Item(IdVerticalPitch), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.first_person_gamepad_head_follow = SendMessageW(
        Item(IdFirstPersonGamepadHeadFollow), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.first_person_snap_turn_degrees = SnapTurnDegreesFor(
        static_cast<int>(SendMessageW(
            Item(IdFirstPersonSnapTurnDegrees), CB_GETCURSEL, 0, 0)));
    state.first_person_combat_exit = SendMessageW(
        Item(IdFirstPersonCombatExit), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.first_person_strafe = SendMessageW(
        Item(IdFirstPersonStrafe), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.first_person_anchor_smoothing = SendMessageW(
        Item(IdFirstPersonAnchorSmoothing), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.camera_follow_policy = static_cast<CameraFollowPolicy>(std::clamp(
        static_cast<int>(SendMessageW(
            Item(IdCameraFollow), CB_GETCURSEL, 0, 0)), 0, 2));
    const int recenter_index = static_cast<int>(SendMessageW(
        Item(IdRecenterKey), CB_GETCURSEL, 0, 0));
    state.recenter_key =
        recenter_index >= 0 && recenter_index < static_cast<int>(kRecenterKeys.size())
        ? std::string{kRecenterKeys[static_cast<size_t>(recenter_index)]}
        : (g_app.custom_recenter_key.empty()
            ? std::string{"F9"} : g_app.custom_recenter_key);
    const int toggle_index = static_cast<int>(SendMessageW(
        Item(IdFirstPersonToggleKey), CB_GETCURSEL, 0, 0));
    state.first_person_toggle_key =
        toggle_index >= 0 &&
            toggle_index < static_cast<int>(kFirstPersonToggleKeys.size())
        ? std::string{kFirstPersonToggleKeys[static_cast<size_t>(toggle_index)]}
        : (g_app.custom_first_person_toggle_key.empty()
            ? std::string{"F11"} : g_app.custom_first_person_toggle_key);
    state.hide_static_hud_outside_combat = SendMessageW(
        Item(IdHideStaticHudOutsideCombat), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.hud_controller_locked = SendMessageW(
        Item(IdHudControllerLocked), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.fast_movement_transitions = SendMessageW(
        Item(IdFastMovementTransitions), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.cinema_full_vr = SendMessageW(
        Item(IdCinemaFullVr), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.steady_icons = SendMessageW(
        Item(IdSteadyIcons), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.fullscreen_projection = g_app.fullscreen_projection;
    state.remastered = Remastered();
    // 5.x anti-aliasing: 0 FXAA, 1 FSR per eye, 2 DLSS per eye.
    const auto remaster_aa = SendMessageW(
        Item(IdRemasterAa), CB_GETCURSEL, 0, 0);
    state.fsr_per_eye = state.remastered && remaster_aa == 1;
    state.dlss_per_eye = state.remastered && remaster_aa == 2;
    const int fsr_scale_index = static_cast<int>(SendMessageW(
        Item(IdRemasterFsrScale), CB_GETCURSEL, 0, 0));
    if (fsr_scale_index >= 0 &&
        fsr_scale_index < static_cast<int>(w3vr::kFsrScaleChoices.size())) {
        const auto& choice =
            w3vr::kFsrScaleChoices[static_cast<size_t>(fsr_scale_index)];
        state.remaster_fsr_render_scale = choice.fixed_scale;
        state.remaster_fsr_render_scale_min = choice.dynamic_min;
        state.remaster_fsr_render_scale_max = choice.dynamic_max;
    } else {
        state.remaster_fsr_render_scale = g_app.custom_remaster_fsr_render_scale;
        state.remaster_fsr_render_scale_min = g_app.custom_remaster_fsr_render_scale_min;
        state.remaster_fsr_render_scale_max = g_app.custom_remaster_fsr_render_scale_max;
    }
    if (const auto reason = w3vr::RenderModeUnavailableReason(
            state, g_app.afw_plugin_present);
        !reason.empty()) {
        error = reason;
        return false;
    }
    state.diagnostic_logging = SendMessageW(
        Item(IdDiagnosticLogging), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.route_logging = SendMessageW(
        Item(IdRouteLogging), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.performance_logging = SendMessageW(
        Item(IdPerformanceLogging), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.renderdoc_enabled = SendMessageW(
        Item(IdRenderDoc), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.spectator_enabled = SendMessageW(
        Item(IdSpectatorEnabled), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.spectator_fullscreen = SendMessageW(
        Item(IdSpectatorFullscreen), BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.spectator_eye = std::clamp(static_cast<int>(SendMessageW(
        Item(IdSpectatorEye), CB_GETCURSEL, 0, 0)), 0, 1);
    state.spectator_hud = std::clamp(static_cast<int>(SendMessageW(
        Item(IdSpectatorHud), CB_GETCURSEL, 0, 0)), 0, 2);
    const int fov_index = static_cast<int>(SendMessageW(
        Item(IdSpectatorFov), CB_GETCURSEL, 0, 0));
    state.spectator_fov =
        fov_index >= 0 && fov_index < static_cast<int>(kSpectatorFovValues.size())
        ? kSpectatorFovValues[static_cast<size_t>(fov_index)]
        : (g_app.custom_spectator_fov >= 0.0f ? g_app.custom_spectator_fov : 90.0f);
    return true;
}

bool IsGameRunning() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{sizeof(entry)};
    bool found{};
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, L"witcher3.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

std::optional<std::filesystem::path> WriteHudEditorManualSetupGuide() {
    std::array<wchar_t, 32768> temporary_directory{};
    const DWORD length = GetTempPathW(
        static_cast<DWORD>(temporary_directory.size()),
        temporary_directory.data());
    if (length == 0 || length >= temporary_directory.size()) {
        return std::nullopt;
    }

    const auto path = std::filesystem::path(temporary_directory.data()) /
        L"Witcher3VR-HUD-Editor-Manual-Setup.txt";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }

    const std::wstring instructions =
        w3vr::HudEditorManualSetupInstructions(g_app.paths);
    const wchar_t bom = static_cast<wchar_t>(0xFEFF);
    DWORD bom_written{};
    DWORD contents_written{};
    const bool size_valid = instructions.size() <=
        MAXDWORD / sizeof(wchar_t);
    const DWORD contents_size = size_valid
        ? static_cast<DWORD>(instructions.size() * sizeof(wchar_t))
        : 0;
    const bool written = size_valid &&
        WriteFile(file, &bom, sizeof(bom), &bom_written, nullptr) &&
        bom_written == sizeof(bom) &&
        WriteFile(file, instructions.data(), contents_size,
            &contents_written, nullptr) &&
        contents_written == contents_size &&
        FlushFileBuffers(file);
    CloseHandle(file);
    if (!written) {
        DeleteFileW(path.c_str());
        return std::nullopt;
    }
    return path;
}

void ShowHudEditorSetupFailure(HWND owner, const std::wstring& error) {
    const auto guide = WriteHudEditorManualSetupGuide();
    std::wstring message = error;
    message +=
        L"\n\nAutomatic HUD Editor setup was not confirmed. Close The "
        L"Witcher 3 before retrying; the game can overwrite input.settings "
        L"when it exits.";
    if (guide) {
        message += L"\n\nA manual setup guide was created at:\n" +
            guide->wstring() + L"\n\nIt will open after this warning.";
    } else {
        message += L"\n\n" +
            w3vr::HudEditorManualSetupInstructions(g_app.paths);
    }
    MessageBoxW(owner, message.c_str(),
        L"Witcher 3 VR HUD Editor setup", MB_OK | MB_ICONWARNING);
    if (guide) {
        ShellExecuteW(owner, L"open", guide->c_str(), nullptr, nullptr,
            SW_SHOWNORMAL);
    }
}

bool EnsureHudEditorReady(HWND owner) {
    std::wstring error;
    if (IsGameRunning()) {
        error = L"The Witcher 3 is currently running. HUD Editor setup was "
            L"not attempted because the game could overwrite input.settings "
            L"when it exits.";
    } else if (w3vr::EnsureHudEditorSetup(g_app.paths, error)) {
        return true;
    }
    ShowHudEditorSetupFailure(owner, error);
    return false;
}

struct GameWindowSearch {
    DWORD process_id{};
    HWND window{};
};

BOOL CALLBACK FindGameWindowCallback(HWND window, LPARAM parameter) {
    auto* search = reinterpret_cast<GameWindowSearch*>(parameter);
    DWORD process_id{};
    GetWindowThreadProcessId(window, &process_id);
    if (process_id != search->process_id || !IsWindowVisible(window) ||
        GetWindow(window, GW_OWNER) != nullptr ||
        (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }
    search->window = window;
    return FALSE;
}

HWND FindGameWindow(DWORD process_id) {
    GameWindowSearch search{process_id, nullptr};
    EnumWindows(&FindGameWindowCallback,
        reinterpret_cast<LPARAM>(&search));
    return search.window;
}

void SetActionButtonsEnabled(bool enabled) {
    const BOOL flag = enabled ? TRUE : FALSE;
    EnableWindow(Item(IdSave), flag);
    EnableWindow(Item(IdSaveLaunch), flag);
    EnableWindow(Item(IdConfigureVr), flag);
    EnableWindow(Item(IdRestoreDefaults), flag);
    EnableWindow(Item(IdRestoreOriginal),
        enabled && w3vr::HasOriginalSettingsBackup(g_app.paths) ? TRUE : FALSE);
}

bool IsLoadingControl(HWND hwnd) {
    return std::find(g_app.loading_controls.begin(),
        g_app.loading_controls.end(), hwnd) != g_app.loading_controls.end();
}

void ShowLoadingView() {
    static constexpr std::array<const wchar_t*, 8> kWaitingQuips{
        L"Medallion's humming... OpenXR session nearby.",
        L"Wind's howling... calibrating stereo lenses.",
        L"Toss a frame to your Witcher...",
        L"Preparing Roach for stereo vision...",
        L"Brewing Swallow potion and warming up the shaders...",
        L"Place of Power - gotta be. Aligning eye cameras...",
        L"How do you like that silver? Starting REDengine...",
        L"Checking the notice board while the headset wakes up...",
    };
    g_app.launching = true;
    SetActionButtonsEnabled(false);
    const size_t idx = static_cast<size_t>(
        (GetTickCount64() ^ static_cast<ULONGLONG>(GetCurrentProcessId())) %
        kWaitingQuips.size());
    SetWindowTextW(Item(IdLoadingQuip), kWaitingQuips[idx]);
    for (const auto& control : g_app.controls) {
        ShowWindow(control.window,
            IsLoadingControl(control.window) ? SW_SHOW : SW_HIDE);
    }
    SendMessageW(Item(IdLoadingProgress), PBM_SETMARQUEE, TRUE, 30);
    RedrawWindow(g_app.window, nullptr, nullptr,
        RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void HideLoadingView() {
    g_app.launching = false;
    SendMessageW(Item(IdLoadingProgress), PBM_SETMARQUEE, FALSE, 0);
    for (const auto& control : g_app.controls) {
        ShowWindow(control.window,
            IsLoadingControl(control.window) ? SW_HIDE : SW_SHOW);
    }
    SetActionButtonsEnabled(true);
    RedrawWindow(g_app.window, nullptr, nullptr,
        RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void FocusLaunchedGame(HANDLE process, DWORD process_id) {
    // The launcher owns foreground activation at this point, so explicitly
    // grant the child permission before its window exists. Steam/VR overlays
    // can otherwise leave the new Witcher window behind another application.
    AllowSetForegroundWindow(process_id);

    constexpr ULONGLONG kWindowWaitMilliseconds = 45000;
    const ULONGLONG deadline = GetTickCount64() + kWindowWaitMilliseconds;
    while (GetTickCount64() < deadline &&
        WaitForSingleObject(process, 0) != WAIT_OBJECT_0) {
        HWND window = FindGameWindow(process_id);
        if (window != nullptr) {
            if (IsIconic(window)) {
                ShowWindowAsync(window, SW_RESTORE);
            }
            BringWindowToTop(window);
            SetWindowPos(window, HWND_TOP, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
            SetForegroundWindow(window);
            return;
        }
        MsgWaitForMultipleObjects(1, &process, FALSE, 50, QS_ALLINPUT);
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage(static_cast<int>(msg.wParam));
                return;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

bool LaunchGame(FrameGenerationBackend backend, std::wstring& error) {
    if (GetFileAttributesW(g_app.paths.game_executable.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = L"witcher3.exe was not found next to the launcher.";
        return false;
    }
    std::wstring command = L"\"" + g_app.paths.game_executable.wstring() + L"\"";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    BOOL launched{};
    if (backend == FrameGenerationBackend::Off) {
        // [FIX:OFXR-OFF-OLD-LAUNCH V1498 2/2] Preserve the historical launch
        // call exactly: no OFXR helper, no custom environment block and no
        // OpenXR API-layer creation flag.
        launched = CreateProcessW(
            g_app.paths.game_executable.c_str(), command.data(),
            nullptr, nullptr, FALSE, 0, nullptr,
            g_app.paths.launcher_directory.c_str(), &startup, &process);
    } else {
        std::vector<wchar_t> environment;
        if (!w3vr::BuildEnabledOfxrLaunchEnvironment(
                g_app.paths.launcher_directory, backend,
                environment, error)) {
            return false;
        }
        launched = CreateProcessW(
            g_app.paths.game_executable.c_str(), command.data(),
            nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT,
            environment.data(), g_app.paths.launcher_directory.c_str(),
            &startup, &process);
    }
    if (!launched) {
        error = L"Could not start witcher3.exe (Windows error " +
            std::to_wstring(GetLastError()) + L").";
        return false;
    }
    CloseHandle(process.hThread);
    FocusLaunchedGame(process.hProcess, process.dwProcessId);
    CloseHandle(process.hProcess);
    return true;
}

std::optional<std::string> LoadTextResource(int resource_id) {
    HMODULE module = GetModuleHandleW(nullptr);
    HRSRC resource = FindResourceW(
        module, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (!resource) return std::nullopt;
    HGLOBAL loaded = LoadResource(module, resource);
    if (!loaded) return std::nullopt;
    const void* data = LockResource(loaded);
    const DWORD size = SizeofResource(module, resource);
    if (!data || size == 0) return std::nullopt;
    return std::string(static_cast<const char*>(data), size);
}

std::optional<std::string> LoadVrSettingsTemplate() {
    return LoadTextResource(IDR_VR_SETTINGS);
}

void ConfigureRemasteredSettingsForVr() {
    if (IsGameRunning()) {
        MessageBoxW(g_app.window,
            L"Close The Witcher 3 before changing its settings.",
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONWARNING);
        return;
    }
    LauncherState state;
    std::wstring error;
    bool auto_unavailable{};
    if (!CaptureState(state, error, &auto_unavailable)) {
        MessageBoxW(g_app.window, error.c_str(), L"Invalid settings",
            MB_OK | MB_ICONWARNING);
        return;
    }
    // Three presets as command links; each writes complete game quality
    // levels, so nothing of the previous graphics settings carries over.
    enum : int { kPresetMedium = 101, kPresetHigh, kPresetUltra };
    const TASKDIALOG_BUTTON buttons[] = {
        {kPresetHigh, L"VR High (recommended)\n"
            L"Tested VR baseline: High textures, shadows, detail, water, "
            L"foliage and NPC count; Medium grass density; High GTAO."},
        {kPresetMedium, L"VR Medium\n"
            L"Every quality option on Medium, for GPUs that do not reach the "
            L"headset's frame rate with VR High."},
        {kPresetUltra, L"VR Ultra\n"
            L"Every quality option on the game's Ultra level; needs a very fast "
            L"GPU. An RX 7900 XTX stays smooth at 90 Hz only with dynamic FSR "
            L"down to 65%, so VR High usually looks sharper."},
    };
    TASKDIALOGCONFIG dialog{sizeof(dialog)};
    dialog.hwndParent = g_app.window;
    dialog.hInstance = GetModuleHandleW(nullptr);
    dialog.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION |
        TDF_SIZE_TO_CONTENT;
    dialog.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    dialog.pszWindowTitle = L"Configure Settings for VR (5.x)";
    dialog.pszMainIcon = TD_INFORMATION_ICON;
    dialog.pszMainInstruction = L"Choose a VR graphics preset";
    dialog.pszContent =
        L"Every preset sets the complete graphics quality levels, so the game "
        L"menu shows them as normal levels. It also applies the VR settings: "
        L"ray tracing, frame generation, HDR, bloom, motion blur, depth of "
        L"field and screen-space reflections off, borderless fullscreen, "
        L"larger subtitles. Restore Original Settings undoes everything.";
    dialog.pButtons = buttons;
    dialog.cButtons = static_cast<UINT>(std::size(buttons));
    dialog.nDefaultButton = kPresetHigh;
    int choice{};
    if (FAILED(TaskDialogIndirect(&dialog, &choice, nullptr, nullptr)) ||
        (choice != kPresetMedium && choice != kPresetHigh &&
         choice != kPresetUltra)) {
        SetStatus(L"Settings unchanged.");
        return;
    }
    const w3vr::RemasteredVrPreset preset = choice == kPresetMedium
        ? w3vr::RemasteredVrPreset::Medium
        : choice == kPresetUltra
        ? w3vr::RemasteredVrPreset::Ultra
        : w3vr::RemasteredVrPreset::High;
    if (!w3vr::ConfigureRemasteredGameSettingsForVr(g_app.paths, error, preset) ||
        !w3vr::SaveConfiguration(g_app.paths, state, error)) {
        MessageBoxW(g_app.window, error.c_str(), L"Configuration failed",
            MB_OK | MB_ICONERROR);
        return;
    }
    g_app.loaded = state;
    EnableWindow(Item(IdRestoreOriginal), TRUE);
    const std::wstring preset_label =
        preset == w3vr::RemasteredVrPreset::Medium ? L"VR Medium"
        : preset == w3vr::RemasteredVrPreset::Ultra ? L"VR Ultra"
        : L"VR High";
    SetStatus(auto_unavailable
        ? (L"Remastered VR settings (" + preset_label +
           L") applied. Headset not reachable: the AUTO resolution is read on "
           L"Save & Launch with the headset connected.")
        : state.dlss_per_eye
        ? (L"Remastered VR settings (" + preset_label +
           L", DLSS per eye) applied. Press Save & Launch to play.")
        : state.fsr_per_eye
        ? (L"Remastered VR settings (" + preset_label +
           L", FSR per eye) applied. Press Save & Launch to play.")
        : (L"Remastered VR settings (" + preset_label +
           L", FXAA) applied. Press Save & Launch to play."));
}

void ConfigureSettingsForVr() {
    if (Remastered()) {
        ConfigureRemasteredSettingsForVr();
        return;
    }
    if (IsGameRunning()) {
        MessageBoxW(g_app.window,
            L"Close The Witcher 3 before replacing its settings.",
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONWARNING);
        return;
    }
    LauncherState state;
    std::wstring error;
    bool auto_unavailable{};
    if (!CaptureState(state, error, &auto_unavailable)) {
        MessageBoxW(g_app.window, error.c_str(), L"Invalid settings",
            MB_OK | MB_ICONWARNING);
        return;
    }
    if (state.resolution_auto && !auto_unavailable &&
        w3vr::DlssNearSquareCompatibleWidth(state).has_value()) {
        MessageBoxW(g_app.window,
            L"OpenXR AUTO returned an exact square or near-square resolution, "
            L"which REDengine cannot use with scaled DLSS.\n\nSelect DLAA, "
            L"or disable AUTO and use the launcher's 48-pixel compatibility "
            L"adjustment.",
            L"DLSS resolution compatibility", MB_OK | MB_ICONWARNING);
        return;
    }
    const auto profile = LoadVrSettingsTemplate();
    if (!profile) {
        MessageBoxW(g_app.window, L"The embedded VR settings profile is missing.",
            L"Configuration failed", MB_OK | MB_ICONERROR);
        return;
    }
    if (!w3vr::ConfigureGameSettingsForVr(g_app.paths, *profile, error) ||
        !w3vr::SaveConfiguration(g_app.paths, state, error)) {
        MessageBoxW(g_app.window, error.c_str(), L"Configuration failed",
            MB_OK | MB_ICONERROR);
        return;
    }
    EnableWindow(Item(IdRestoreOriginal), TRUE);
    SetStatus(L"Complete VR baseline installed. Selected mode and resolution reapplied.");
}

void RestoreOriginalSettings() {
    if (IsGameRunning()) {
        MessageBoxW(g_app.window,
            L"Close The Witcher 3 before restoring its settings.",
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONWARNING);
        return;
    }
    std::wstring error;
    if (!w3vr::RestoreOriginalGameSettings(g_app.paths, error)) {
        MessageBoxW(g_app.window, error.c_str(), L"Restore failed",
            MB_OK | MB_ICONERROR);
        return;
    }
    EnableWindow(Item(IdRestoreOriginal), FALSE);
    SetStatus(L"Original dx12user.settings restored.");
}

void ShowCompatibilityWarnings() {
    const auto warnings = w3vr::InspectCompatibilitySettings(g_app.paths);
    if (warnings.ssr_high) {
        MessageBoxW(g_app.window,
            L"Screen Space Reflections are set to High.\n\n"
            L"SSR High has not been fixed for VR. Set Screen Space "
            L"Reflections to Low or Off in the game's graphics options "
            L"before launching.",
            L"Unsupported VR setting: SSR High",
            MB_OK | MB_ICONWARNING);
    }
}

void ShowStartupWarnings() {
    if (w3vr::IsWindowsHdrActive()) {
        MessageBoxW(g_app.window,
            L"Windows HDR is active on an attached display.\n\n"
            L"Witcher 3 VR cannot start correctly while Windows HDR is "
            L"enabled. Disable HDR in Windows Display settings before "
            L"launching the game.",
            L"Disable Windows HDR",
            MB_OK | MB_ICONWARNING);
    }

    if (w3vr::IsRivaTunerStatisticsServerRunning()) {
        MessageBoxW(g_app.window,
            L"RivaTuner Statistics Server (RTSS) is running.\n\n"
            L"Its overlay hook can prevent Witcher 3 VR from starting or "
            L"interfere with the renderer. Close RTSS before launching the game.",
            L"Close RivaTuner Statistics Server",
            MB_OK | MB_ICONWARNING);
    }

    const auto foreign_dlls = w3vr::FindForeignDx12Dlls(
        g_app.paths.launcher_directory);
    const auto signature = w3vr::ForeignDllWarningSignature(foreign_dlls);
    if (!foreign_dlls.empty() &&
        !w3vr::IsForeignDllWarningSuppressed(g_app.paths, signature)) {
        std::wstring content =
            L"DLLs not belonging to The Witcher 3 or Witcher 3 VR were "
            L"found in bin\\x64_dx12:\n\n";
        for (const auto& filename : foreign_dlls) {
            content += L"\u2022 " + filename + L"\n";
        }
        content +=
            L"\nThese files may inject into DX12 and cause startup, rendering, "
            L"or compatibility problems. Remove or relocate them unless you "
            L"know they are required.";

        TASKDIALOGCONFIG dialog{sizeof(dialog)};
        dialog.hwndParent = g_app.window;
        dialog.hInstance = GetModuleHandleW(nullptr);
        dialog.dwFlags = TDF_SIZE_TO_CONTENT;
        dialog.dwCommonButtons = TDCBF_OK_BUTTON;
        dialog.pszWindowTitle = L"Third-party DLLs detected";
        dialog.pszMainIcon = TD_WARNING_ICON;
        dialog.pszMainInstruction = L"Additional DLLs are present in the DX12 folder";
        dialog.pszContent = content.c_str();
        dialog.pszVerificationText = L"Don't show again";
        BOOL dont_show_again{};
        const HRESULT shown = TaskDialogIndirect(
            &dialog, nullptr, nullptr, &dont_show_again);
        if (SUCCEEDED(shown) && dont_show_again) {
            std::wstring error;
            if (!w3vr::SuppressForeignDllWarning(
                    g_app.paths, signature, error)) {
                MessageBoxW(g_app.window, error.c_str(),
                    L"Could not save warning preference",
                    MB_OK | MB_ICONERROR);
            }
        }
    }

    ShowCompatibilityWarnings();
}

void RestoreLauncherDefaults() {
    LauncherState defaults;
    SendMessageW(Item(IdMode), CB_SETCURSEL,
        static_cast<int>(defaults.mode), 0);
    SendMessageW(Item(IdResolution), CB_SETCURSEL, 1, 0);
    SendMessageW(Item(IdResolutionAuto), BM_SETCHECK,
        defaults.resolution_auto ? BST_CHECKED : BST_UNCHECKED, 0);
    SetEditInteger(Item(IdWidth), defaults.width);
    SetEditInteger(Item(IdHeight), defaults.height);
    UpdateResolutionControls();
    SendMessageW(Item(IdDlssQuality), CB_SETCURSEL, defaults.dlss_quality, 0);
    SendMessageW(Item(IdIntegrationMode), CB_SETCURSEL,
        static_cast<int>(defaults.integration_mode), 0);
    SendMessageW(Item(IdOfxrBridge), CB_SETCURSEL,
        static_cast<int>(defaults.frame_generation_backend), 0);
    SendMessageW(Item(IdOfxrNvidiaPreset), CB_SETCURSEL,
        static_cast<int>(defaults.ofxr_nvidia_preset), 0);
    SendMessageW(Item(IdOfxrNvidiaInputScale), CB_SETCURSEL,
        static_cast<int>(defaults.ofxr_nvidia_input_scale), 0);
    SendMessageW(Item(IdOfxrNvidiaBidirectional), BM_SETCHECK,
        defaults.ofxr_nvidia_bidirectional ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdOfxrOverlayPosition), CB_SETCURSEL,
        static_cast<int>(defaults.ofxr_overlay_position), 0);
    SendMessageW(Item(IdOfxrLogging), BM_SETCHECK,
        defaults.ofxr_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdOptiLog), BM_SETCHECK,
        defaults.optiscaler_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdConvergence), TBM_SETPOS, TRUE,
        defaults.hud_convergence_delta);
    SendMessageW(Item(IdPresentationScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.presentation_scale * 100.0f)));
    SendMessageW(Item(IdWorldDetailRange), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.world_detail_range * 100.0f)));
    SendMessageW(Item(IdMenuScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.menu_scale * 100.0f)));
    SendMessageW(Item(IdCinemaScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.cinema_scale * 100.0f)));
    SendMessageW(Item(IdCinemaAspect), CB_SETCURSEL,
        static_cast<int>(defaults.cinema_aspect), 0);
    SendMessageW(Item(IdCinemaHudScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.cinema_hud_scale * 100.0f)));
    SendMessageW(Item(IdCinemaHudConvergenceOffset), TBM_SETPOS, TRUE,
        defaults.cinema_hud_convergence_offset);
    SendMessageW(Item(IdFullVrHudScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.full_vr_hud_scale * 100.0f)));
    SendMessageW(Item(IdFullVrHudConvergenceOffset), TBM_SETPOS, TRUE,
        defaults.full_vr_hud_convergence_offset);
    SendMessageW(Item(IdNearView), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(defaults.near_view * 100.0f)));
    SendMessageW(Item(IdVerticalPitch), BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonGamepadHeadFollow), BM_SETCHECK,
        defaults.first_person_gamepad_head_follow
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonSnapTurnDegrees), CB_SETCURSEL,
        SnapTurnIndexFor(defaults.first_person_snap_turn_degrees), 0);
    SendMessageW(Item(IdFirstPersonCombatExit), BM_SETCHECK,
        defaults.first_person_combat_exit ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonStrafe), BM_SETCHECK,
        defaults.first_person_strafe ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonAnchorSmoothing), BM_SETCHECK,
        defaults.first_person_anchor_smoothing ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdCameraFollow), CB_SETCURSEL,
        static_cast<int>(defaults.camera_follow_policy), 0);
    SendMessageW(Item(IdRecenterKey), CB_SETCURSEL,
        std::max(0, RecenterKeyIndex(defaults.recenter_key)), 0);
    SendMessageW(Item(IdFirstPersonToggleKey), CB_SETCURSEL,
        std::max(0, FirstPersonToggleKeyIndex(defaults.first_person_toggle_key)), 0);
    SendMessageW(Item(IdHideStaticHudOutsideCombat), BM_SETCHECK,
        defaults.hide_static_hud_outside_combat
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdHudControllerLocked), BM_SETCHECK,
        defaults.hud_controller_locked ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFastMovementTransitions), BM_SETCHECK,
        defaults.fast_movement_transitions ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdRemasterAa), CB_SETCURSEL,
        defaults.dlss_per_eye ? 2 : (defaults.fsr_per_eye ? 1 : 0), 0);
    SendMessageW(Item(IdRemasterFsrScale), CB_SETCURSEL,
        std::max(0, RemasterFsrScaleIndex(defaults)), 0);
    UpdateRemasterFsrScaleControl();
    SendMessageW(Item(IdCinemaFullVr), BM_SETCHECK,
        defaults.cinema_full_vr ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSteadyIcons), BM_SETCHECK,
        defaults.steady_icons ? BST_CHECKED : BST_UNCHECKED, 0);
    g_app.fullscreen_projection = defaults.fullscreen_projection;
    SendMessageW(Item(IdDiagnosticLogging), BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(Item(IdRouteLogging), BM_SETCHECK,
        defaults.route_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdPerformanceLogging), BM_SETCHECK,
        defaults.performance_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdRenderDoc), BM_SETCHECK,
        defaults.renderdoc_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorEnabled), BM_SETCHECK,
        defaults.spectator_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorFullscreen), BM_SETCHECK,
        defaults.spectator_fullscreen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorEye), CB_SETCURSEL,
        std::clamp(defaults.spectator_eye, 0, 1), 0);
    SendMessageW(Item(IdSpectatorHud), CB_SETCURSEL,
        std::clamp(defaults.spectator_hud, 0, 2), 0);
    SendMessageW(Item(IdSpectatorFov), CB_SETCURSEL,
        std::max(0, SpectatorFovIndex(defaults.spectator_fov)), 0);
    UpdateSpectatorControls();
    UpdateModeControls();
    UpdateOfxrControls();
    UpdateFirstPersonControls();
    UpdateTrackLabels();
    SetStatus(L"Launcher defaults loaded. Press Save to apply them.");
}

void Save(bool launch) {
    if (IsGameRunning()) {
        MessageBoxW(g_app.window,
            L"Close The Witcher 3 before changing startup settings.",
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONWARNING);
        return;
    }
    if (!EnsureHudEditorReady(g_app.window)) {
        return;
    }
    LauncherState state;
    std::wstring error;
    bool auto_unavailable{};
    if (!CaptureState(state, error, &auto_unavailable)) {
        MessageBoxW(g_app.window, error.c_str(), L"Invalid settings",
            MB_OK | MB_ICONWARNING);
        return;
    }
    if (auto_unavailable && launch) {
        const std::wstring question =
            L"The headset or OpenXR runtime is not reachable, so the AUTO "
            L"resolution could not be read.\n\nLaunch with the last known "
            L"resolution " + std::to_wstring(state.width) + L" x " +
            std::to_wstring(state.height) + L"?\n\nChoose No to connect the "
            L"headset first and press Save & Launch again.";
        if (MessageBoxW(g_app.window, question.c_str(),
                L"Headset not reachable",
                MB_YESNO | MB_ICONQUESTION) != IDYES) {
            SetStatus(L"Nothing launched. Connect the headset and press Save & Launch.");
            return;
        }
    }
    if (const auto compatible_width =
            w3vr::DlssNearSquareCompatibleWidth(state)) {
        if (state.resolution_auto) {
            MessageBoxW(g_app.window,
                L"OpenXR AUTO returned an exact square or near-square "
                L"resolution, which REDengine cannot use with scaled DLSS."
                L"\n\nSelect DLAA, or disable AUTO and press Save again to "
                L"apply the launcher's 48-pixel compatibility adjustment.",
                L"DLSS resolution compatibility",
                MB_OK | MB_ICONWARNING);
            SetStatus(L"OpenXR AUTO resolution is incompatible with scaled DLSS.");
            return;
        }
        const std::wstring adjusted_resolution =
            std::to_wstring(*compatible_width) + L" x " +
            std::to_wstring(state.height);
        const std::wstring message =
            L"A REDengine bug prevents DLSS from working correctly with "
            L"square and near-square resolutions.\n\nThe resolution will be adjusted to " +
            adjusted_resolution +
            L".\n\nNo settings will be saved and the game will not launch yet. "
            L"Press Save or Save & Launch again to continue.";
        MessageBoxW(g_app.window, message.c_str(),
            L"DLSS resolution compatibility", MB_OK | MB_ICONINFORMATION);
        SendMessageW(Item(IdResolution), CB_SETCURSEL, 3, 0);
        SetEditInteger(Item(IdWidth), *compatible_width);
        SetEditInteger(Item(IdHeight), state.height);
        EnableWindow(Item(IdWidth), TRUE);
        EnableWindow(Item(IdHeight), TRUE);
        SetStatus(L"DLSS resolution adjusted. Nothing was saved; press Save again.");
        return;
    }
    const LauncherState previous_state = g_app.loaded;
    if (!w3vr::SaveConfiguration(g_app.paths, state, error)) {
        MessageBoxW(g_app.window, error.c_str(), L"Save failed",
            MB_OK | MB_ICONERROR);
        return;
    }
    if (!w3vr::ApplyManagedIntegrationMode(
            g_app.paths.launcher_directory,
            state.integration_mode, error)) {
        std::wstring rollback_error;
        if (!w3vr::SaveConfiguration(
                g_app.paths, previous_state, rollback_error)) {
            error += L"\n\nThe previous launcher settings also could not be "
                L"restored:\n" + rollback_error;
        }
        MessageBoxW(g_app.window, error.c_str(),
            L"Runtime integration failed", MB_OK | MB_ICONERROR);
        SetStatus(L"Integration transition failed; prior launcher settings were restored. Close the game and retry.");
        return;
    }
    g_app.loaded = state;
    g_app.fullscreen_projection = state.fullscreen_projection;
    SetStatus(auto_unavailable
        ? (L"Settings saved. Headset not reachable: kept " +
            std::to_wstring(state.width) + L" x " +
            std::to_wstring(state.height) +
            L"; AUTO is read again on the next Save & Launch.")
        : state.resolution_auto
        ? (L"Settings saved. OpenXR AUTO applied " +
            std::to_wstring(state.width) + L" x " +
            std::to_wstring(state.height) + L".")
        : L"Settings saved. Backups use the .w3vr.bak suffix.");
    if (launch) {
        if (g_app.launching) return;
        ShowLoadingView();
        if (!LaunchGame(state.frame_generation_backend, error)) {
            HideLoadingView();
            MessageBoxW(g_app.window, error.c_str(), L"Launch failed",
                MB_OK | MB_ICONERROR);
            return;
        }
        DestroyWindow(g_app.window);
    }
}

void PopulateControls() {
    HWND mode = Item(IdMode);
    for (int i = 0; i < static_cast<int>(RenderMode::Count); ++i) ComboAdd(mode,
        w3vr::ModeDisplayName(static_cast<RenderMode>(i)));

    HWND integration_mode = Item(IdIntegrationMode);
    for (int i = 0; i < static_cast<int>(IntegrationMode::Count); ++i) {
        ComboAdd(integration_mode,
            w3vr::IntegrationModeDisplayName(
                static_cast<IntegrationMode>(i)));
    }

    HWND resolution = Item(IdResolution);
    ComboAdd(resolution, L"High - 2496 x 2592");
    ComboAdd(resolution, L"Ultra - 2688 x 2784");
    ComboAdd(resolution, L"Godlike - 3072 x 3216");
    ComboAdd(resolution, L"Custom");

    HWND remaster_aa = Item(IdRemasterAa);
    ComboAdd(remaster_aa, L"FXAA (5.x)");
    ComboAdd(remaster_aa, L"FSR per eye (5.x)");
    ComboAdd(remaster_aa, L"DLSS per eye (5.x)");

    HWND remaster_fsr_scale = Item(IdRemasterFsrScale);
    for (const auto& choice : w3vr::kFsrScaleChoices) {
        ComboAdd(remaster_fsr_scale, choice.label);
    }

    HWND spectator_eye = Item(IdSpectatorEye);
    ComboAdd(spectator_eye, L"Left");
    ComboAdd(spectator_eye, L"Right");

    HWND spectator_hud = Item(IdSpectatorHud);
    ComboAdd(spectator_hud, L"Off (Clean)");
    ComboAdd(spectator_hud, L"Fixed 2D HUD");
    ComboAdd(spectator_hud, L"VR HUD");

    HWND spectator_fov = Item(IdSpectatorFov);
    for (const wchar_t* label : kSpectatorFovLabels) {
        ComboAdd(spectator_fov, label);
    }

    HWND quality = Item(IdDlssQuality);
    ComboAdd(quality, L"DLAA");
    ComboAdd(quality, L"Quality");
    ComboAdd(quality, L"Balanced");
    ComboAdd(quality, L"Performance");
    ComboAdd(quality, L"Ultra Performance");

    HWND ofxr_bridge = Item(IdOfxrBridge);
    ComboAdd(ofxr_bridge, L"Off");
    ComboAdd(ofxr_bridge, L"FidelityFX");
    ComboAdd(ofxr_bridge, L"Nvidia");
    ComboAdd(ofxr_bridge, L"Nvidia (new)");
    ComboAdd(ofxr_bridge, L"FSR 3.1 + DLSS vectors");

    HWND ofxr_nvidia_preset = Item(IdOfxrNvidiaPreset);
    ComboAdd(ofxr_nvidia_preset, L"Fast");
    ComboAdd(ofxr_nvidia_preset, L"Medium");
    ComboAdd(ofxr_nvidia_preset, L"Slow");

    HWND ofxr_nvidia_scale = Item(IdOfxrNvidiaInputScale);
    ComboAdd(ofxr_nvidia_scale, L"50%");
    ComboAdd(ofxr_nvidia_scale, L"75%");
    ComboAdd(ofxr_nvidia_scale, L"100%");

    HWND ofxr_overlay = Item(IdOfxrOverlayPosition);
    ComboAdd(ofxr_overlay, L"Off");
    ComboAdd(ofxr_overlay, L"Upper left");
    ComboAdd(ofxr_overlay, L"Upper right");
    ComboAdd(ofxr_overlay, L"Lower left");
    ComboAdd(ofxr_overlay, L"Lower right");

    HWND cinema_aspect = Item(IdCinemaAspect);
    ComboAdd(cinema_aspect, L"5:4");
    ComboAdd(cinema_aspect, L"4:3");
    ComboAdd(cinema_aspect, L"16:10");
    ComboAdd(cinema_aspect, L"16:9");

    HWND snap_turn_degrees = Item(IdFirstPersonSnapTurnDegrees);
    ComboAdd(snap_turn_degrees, L"30 degrees");
    ComboAdd(snap_turn_degrees, L"45 degrees");
    ComboAdd(snap_turn_degrees, L"60 degrees");

    HWND camera_follow = Item(IdCameraFollow);
    ComboAdd(camera_follow, L"Always On");
    ComboAdd(camera_follow, L"Only Horse/Boat");
    ComboAdd(camera_follow, L"Always Off");

    HWND recenter_key = Item(IdRecenterKey);
    for (const auto* label : kRecenterKeyLabels) ComboAdd(recenter_key, label);
    HWND toggle_key = Item(IdFirstPersonToggleKey);
    for (const auto* label : kFirstPersonToggleKeyLabels) ComboAdd(toggle_key, label);

    const auto loaded = w3vr::LoadConfiguration(g_app.paths, Remastered());
    g_app.loaded = loaded.state;
    g_app.fullscreen_projection = loaded.state.fullscreen_projection;
    SendMessageW(mode, CB_SETCURSEL, static_cast<int>(loaded.state.mode), 0);
    const int preset = ResolutionPresetFor(loaded.state.width, loaded.state.height);
    SendMessageW(resolution, CB_SETCURSEL, preset, 0);
    SendMessageW(Item(IdResolutionAuto), BM_SETCHECK,
        loaded.state.resolution_auto ? BST_CHECKED : BST_UNCHECKED, 0);
    SetEditInteger(Item(IdWidth), loaded.state.width);
    SetEditInteger(Item(IdHeight), loaded.state.height);
    UpdateResolutionControls();
    SendMessageW(quality, CB_SETCURSEL, loaded.state.dlss_quality, 0);
    SendMessageW(Item(IdIntegrationMode), CB_SETCURSEL,
        static_cast<int>(loaded.state.integration_mode), 0);
    SendMessageW(ofxr_bridge, CB_SETCURSEL,
        static_cast<int>(loaded.state.frame_generation_backend), 0);
    SendMessageW(ofxr_nvidia_preset, CB_SETCURSEL,
        static_cast<int>(loaded.state.ofxr_nvidia_preset), 0);
    SendMessageW(ofxr_nvidia_scale, CB_SETCURSEL,
        static_cast<int>(loaded.state.ofxr_nvidia_input_scale), 0);
    SendMessageW(Item(IdOfxrNvidiaBidirectional), BM_SETCHECK,
        loaded.state.ofxr_nvidia_bidirectional
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(ofxr_overlay, CB_SETCURSEL,
        static_cast<int>(loaded.state.ofxr_overlay_position), 0);
    SendMessageW(Item(IdOfxrLogging), BM_SETCHECK,
        loaded.state.ofxr_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdOptiLog), BM_SETCHECK,
        loaded.state.optiscaler_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdConvergence), TBM_SETPOS, TRUE,
        loaded.state.hud_convergence_delta);
    SendMessageW(Item(IdPresentationScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.presentation_scale * 100.0f)));
    SendMessageW(Item(IdWorldDetailRange), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(
            loaded.state.world_detail_range * 100.0f)));
    SendMessageW(Item(IdMenuScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.menu_scale * 100.0f)));
    SendMessageW(Item(IdCinemaScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.cinema_scale * 100.0f)));
    SendMessageW(cinema_aspect, CB_SETCURSEL,
        static_cast<int>(loaded.state.cinema_aspect), 0);
    SendMessageW(Item(IdCinemaHudScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.cinema_hud_scale * 100.0f)));
    SendMessageW(Item(IdCinemaHudConvergenceOffset), TBM_SETPOS, TRUE,
        loaded.state.cinema_hud_convergence_offset);
    SendMessageW(Item(IdFullVrHudScale), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.full_vr_hud_scale * 100.0f)));
    SendMessageW(Item(IdFullVrHudConvergenceOffset), TBM_SETPOS, TRUE,
        loaded.state.full_vr_hud_convergence_offset);
    SendMessageW(Item(IdNearView), TBM_SETPOS, TRUE,
        static_cast<int>(std::lround(loaded.state.near_view * 100.0f)));
    SendMessageW(Item(IdVerticalPitch), BM_SETCHECK,
        loaded.state.vertical_pitch_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonGamepadHeadFollow), BM_SETCHECK,
        loaded.state.first_person_gamepad_head_follow
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(snap_turn_degrees, CB_SETCURSEL,
        SnapTurnIndexFor(loaded.state.first_person_snap_turn_degrees), 0);
    SendMessageW(Item(IdFirstPersonCombatExit), BM_SETCHECK,
        loaded.state.first_person_combat_exit
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonStrafe), BM_SETCHECK,
        loaded.state.first_person_strafe
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFirstPersonAnchorSmoothing), BM_SETCHECK,
        loaded.state.first_person_anchor_smoothing
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(camera_follow, CB_SETCURSEL,
        static_cast<int>(loaded.state.camera_follow_policy), 0);
    // A recenter key the launcher does not offer stays selectable as it is.
    int recenter_index = RecenterKeyIndex(loaded.state.recenter_key);
    if (recenter_index < 0) {
        g_app.custom_recenter_key = loaded.state.recenter_key;
        const std::wstring label(g_app.custom_recenter_key.begin(),
            g_app.custom_recenter_key.end());
        ComboAdd(recenter_key, (label + L" (INI)").c_str());
        recenter_index = static_cast<int>(kRecenterKeys.size());
    }
    SendMessageW(recenter_key, CB_SETCURSEL, recenter_index, 0);
    int toggle_index = FirstPersonToggleKeyIndex(loaded.state.first_person_toggle_key);
    if (toggle_index < 0) {
        g_app.custom_first_person_toggle_key = loaded.state.first_person_toggle_key;
        const std::wstring label(g_app.custom_first_person_toggle_key.begin(),
            g_app.custom_first_person_toggle_key.end());
        ComboAdd(toggle_key, (label + L" (INI)").c_str());
        toggle_index = static_cast<int>(kFirstPersonToggleKeys.size());
    }
    SendMessageW(toggle_key, CB_SETCURSEL, toggle_index, 0);
    SendMessageW(Item(IdHideStaticHudOutsideCombat), BM_SETCHECK,
        loaded.state.hide_static_hud_outside_combat
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdHudControllerLocked), BM_SETCHECK,
        loaded.state.hud_controller_locked ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdFastMovementTransitions), BM_SETCHECK,
        loaded.state.fast_movement_transitions
            ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdRemasterAa), CB_SETCURSEL,
        loaded.state.dlss_per_eye ? 2 : (loaded.state.fsr_per_eye ? 1 : 0), 0);
    // Per-eye FSR and DLSS exist on Remastered 5.x only.
    EnableWindow(Item(IdRemasterAa), Remastered());
    int fsr_scale_index = RemasterFsrScaleIndex(loaded.state);
    if (fsr_scale_index < 0) {
        g_app.custom_remaster_fsr_render_scale =
            loaded.state.remaster_fsr_render_scale;
        g_app.custom_remaster_fsr_render_scale_min =
            loaded.state.remaster_fsr_render_scale_min;
        g_app.custom_remaster_fsr_render_scale_max =
            loaded.state.remaster_fsr_render_scale_max;
        const std::wstring label = w3vr::FsrScaleIniLabel(
            loaded.state.remaster_fsr_render_scale,
            loaded.state.remaster_fsr_render_scale_min,
            loaded.state.remaster_fsr_render_scale_max);
        ComboAdd(remaster_fsr_scale, label.c_str());
        fsr_scale_index = static_cast<int>(w3vr::kFsrScaleChoices.size());
    }
    SendMessageW(remaster_fsr_scale, CB_SETCURSEL, fsr_scale_index, 0);
    UpdateRemasterFsrScaleControl();
    SendMessageW(Item(IdCinemaFullVr), BM_SETCHECK,
        loaded.state.cinema_full_vr ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSteadyIcons), BM_SETCHECK,
        loaded.state.steady_icons ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdDiagnosticLogging), BM_SETCHECK,
        loaded.state.diagnostic_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdRouteLogging), BM_SETCHECK,
        loaded.state.route_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdPerformanceLogging), BM_SETCHECK,
        loaded.state.performance_logging ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdRenderDoc), BM_SETCHECK,
        loaded.state.renderdoc_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorEnabled), BM_SETCHECK,
        loaded.state.spectator_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorFullscreen), BM_SETCHECK,
        loaded.state.spectator_fullscreen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(Item(IdSpectatorEye), CB_SETCURSEL,
        std::clamp(loaded.state.spectator_eye, 0, 1), 0);
    SendMessageW(Item(IdSpectatorHud), CB_SETCURSEL,
        std::clamp(loaded.state.spectator_hud, 0, 2), 0);
    int fov_index = SpectatorFovIndex(loaded.state.spectator_fov);
    if (fov_index < 0) {
        g_app.custom_spectator_fov = loaded.state.spectator_fov;
        const std::wstring label =
            std::to_wstring(static_cast<int>(std::lround(loaded.state.spectator_fov))) +
            L" deg (INI)";
        ComboAdd(spectator_fov, label.c_str());
        fov_index = static_cast<int>(kSpectatorFovValues.size());
    }
    SendMessageW(spectator_fov, CB_SETCURSEL, fov_index, 0);
    UpdateSpectatorControls();
    UpdateModeControls();
    UpdateOfxrControls();
    UpdateFirstPersonControls();
    UpdateTrackLabels();
    EnableWindow(Item(IdRestoreOriginal),
        w3vr::HasOriginalSettingsBackup(g_app.paths));
    // The Fast Transitions DLC is optional (not in this fork's package) and
    // based on 4.04 game data.
    std::error_code dlc_error;
    const bool movement_dlc_installed = std::filesystem::is_directory(
        g_app.paths.launcher_directory.parent_path().parent_path() /
            L"dlc" / L"dlcmovementinputfix", dlc_error);
    if (Remastered() || !movement_dlc_installed) {
        SendMessageW(Item(IdFastMovementTransitions), BM_SETCHECK, BST_UNCHECKED, 0);
        EnableWindow(Item(IdFastMovementTransitions), FALSE);
    }
    // Start from a mode that works on this installation: Stereo/Mono with
    // FXAA on Remastered 5.x, and Stereo instead of AER + AFW when the
    // optional PDAFWPlugin.dll is not installed.
    const auto available_mode = w3vr::AvailableRenderMode(
        loaded.state.mode, Remastered(), g_app.afw_plugin_present);
    const bool mode_adjusted = available_mode != loaded.state.mode;
    if (mode_adjusted) {
        SendMessageW(mode, CB_SETCURSEL, static_cast<int>(available_mode), 0);
        UpdateModeControls();
    }
    const bool first_start = !w3vr::HasOriginalSettingsBackup(g_app.paths);
    std::wstring status;
    if (Remastered()) {
        status = L"The Witcher 3 Remastered (5.x) detected: Stereo or Mono with FXAA. ";
    } else if (mode_adjusted) {
        status = L"PDAFWPlugin.dll not installed: Stereo selected instead of AER + AFW. ";
    }
    if (first_start) {
        status += L"First start: press Configure Settings for VR once, then Save & Launch.";
    } else if (mode_adjusted) {
        status += L"Press Save to apply the selected mode.";
    } else {
        status += L"Ready. Changes apply on the next game launch.";
    }
    SetStatus(loaded.warning.empty() ? status : loaded.warning);
}

void CreateInterface(HWND window) {
    g_app.window = window;
    g_app.controls.clear();
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    wcscpy_s(metrics.lfMessageFont.lfFaceName, L"Segoe UI");
    metrics.lfMessageFont.lfHeight = -15;
    g_app.font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfHeight = -13;
    g_app.small_font = CreateFontIndirectW(&metrics.lfMessageFont);

    g_app.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        window, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowPos(g_app.tooltip, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SendMessageW(g_app.tooltip, TTM_SETMAXTIPWIDTH, 0, 460);
    SendMessageW(g_app.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
    SendMessageW(g_app.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 15000);

    AddTooltip(AddControl(L"BUTTON", L"Startup rendering", BS_GROUPBOX,
        20, 18, 560, 146),
        L"Select the render route, headset render resolution, DLSS quality, OptiScaler, and the optional process-scoped OFXR frame-generation bridge.");
    AddTooltips(
        L"AER + AFW uses PureDark AFW to generate the missing eye from alternating real eyes. Stereo renders both eyes. Mono uses one clean cyclopean producer for both headset views, without eye separation, stereo tick locks, or AFW.",
        {AddLabel(L"Render mode", 38, 38, 95, 22),
         AddCombo(135, 34, 230, IdMode)});
    AddTooltips(
        L"Select DLAA or the DLSS quality/performance preset. This control is available only for DLSS render modes.",
        {AddLabel(L"DLSS preset", 375, 38, 82, 22),
         AddCombo(458, 34, 100, IdDlssQuality)});
    AddTooltips(
        L"AUTO queries the active OpenXR runtime immediately before saving or launching and applies its exact recommended per-eye resolution. Disable AUTO to use the Quest 3 presets or a custom resolution.",
        {AddLabel(L"Resolution", 38, 70, 95, 22),
         AddCombo(135, 66, 160, IdResolution),
         AddControl(L"BUTTON", L"AUTO", BS_AUTOCHECKBOX | WS_TABSTOP,
             304, 66, 66, 25, IdResolutionAuto),
         AddControl(L"EDIT", L"", WS_BORDER | ES_NUMBER | ES_CENTER |
             WS_TABSTOP, 378, 66, 70, 25, IdWidth, WS_EX_CLIENTEDGE),
         AddLabel(L"x", 451, 70, 12, 22, 0, SS_CENTER),
         AddControl(L"EDIT", L"", WS_BORDER | ES_NUMBER | ES_CENTER |
             WS_TABSTOP, 466, 66, 70, 25, IdHeight, WS_EX_CLIENTEDGE)});
    AddTooltips(
        L"Select Off, OptiScaler, ReShade or both. OptiScaler requires a DLSS render route and uses the custom VR build. Only the NVIDIA NR DLL is required in the DLSS5 reference.",
        {AddLabel(L"Integration", 38, 102, 95, 22),
         AddCombo(135, 98, 230, IdIntegrationMode)});
    AddTooltip(AddCombo(375, 98, 183, IdRemasterAa),
        L"Remastered 5.x only: anti-aliasing. FXAA: the game's FXAA. FSR per eye: the game's FSR with one FSR history per eye so the eyes do not ghost into each other; smoother edges, slightly softer image, up to about 180 MB more VRAM. DLSS per eye: the same with the game's DLSS, NVIDIA GPUs only (other GPUs fall back to the game's FSR with one shared history, which ghosts). The quality preset is set in the game's graphics menu.");
    AddTooltips(
        L"Remastered 5.x Stereo only (when FSR per eye is selected): sets the internal FSR render scale while keeping the OpenXR/headset output and HUD at 100% resolution. When active, this overrides the in-game FSR quality preset (FidelityFX loader / FSR 3.1+ path; GPUs on the built-in FSR 2 path keep the game preset). Dynamic: renders at 100% while the GPU keeps up with the headset's refresh rate, lowers the scale in 5% steps down to the given limit in demanding scenes, and raises it again after about two seconds of headroom; both eyes always use the same scale. Game preset leaves the in-game setting unchanged.",
        {AddLabel(L"FSR Scale (5.x)", 264, 134, 106, 22),
         AddCombo(375, 130, 183, IdRemasterFsrScale)});
    AddTooltip(AddControl(L"BUTTON", L"Comfort and interface", BS_GROUPBOX,
        20, 174, 560, 448),
        L"Tune headset presentation, HUD, cinema framing, and comfort options. Hover any setting name or control for details.");
    AddTooltips(
        L"Adjusts angular image size in the headset using matching producer and OpenXR FOV. No final image resampling or black-canvas pass.",
        {AddLabel(L"Presentation size", 38, 200, 155, 22),
         AddTrack(193, 194, 310, IdPresentationScale, 50, 100),
         AddLabel(L"1.00", 510, 200, 50, 22,
              IdPresentationScaleValue, SS_RIGHT)});

    AddTooltips(
        L"Controls REDengine render-proxy culling and downstream world-detail distance. 100% preserves the full corrected range; lower values can recover performance at the cost of earlier object, texture-detail, and shadow transitions.",
        {AddLabel(L"World detail range", 38, 240, 155, 22),
         AddTrack(193, 234, 310, IdWorldDetailRange, 40, 100),
         AddLabel(L"100%", 510, 240, 50, 22,
              IdWorldDetailRangeValue, SS_RIGHT)});

    AddTooltips(
        L"Adjust the stereo depth of gameplay HUD elements. Move it only enough to make the interface comfortable to focus on.",
        {AddLabel(L"HUD convergence", 38, 280, 155, 22),
         AddTrack(193, 274, 310, IdConvergence, -64, 64),
         AddLabel(L"0", 510, 280, 50, 22,
              IdConvergenceValue, SS_RIGHT)});

    AddTooltips(
        L"Changes the size of the floating menu window without changing its distance.",
        {AddLabel(L"Menu window size", 38, 320, 155, 22),
         AddTrack(193, 314, 310, IdMenuScale, 30, 150),
         AddLabel(L"0.85", 510, 320, 50, 22,
              IdMenuScaleValue, SS_RIGHT)});

    AddTooltips(
        L"Changes the size of the anchored Cinema3D screen used by menus, videos, and non-Full-VR scenes.",
        {AddLabel(L"Cinema screen size", 38, 360, 130, 22),
         AddTrack(168, 354, 170, IdCinemaScale, 30, 150),
         AddLabel(L"0.90", 340, 360, 44, 22,
              IdCinemaScaleValue, SS_RIGHT)});
    AddTooltips(
        L"Select the Cinema3D aspect ratio for manual F10 and automatic panel cutscenes. Available formats: 5:4, 4:3, 16:10, and 16:9.",
        {AddLabel(L"Aspect", 392, 360, 50, 22),
         AddCombo(445, 352, 115, IdCinemaAspect)});

    AddTooltips(
        L"Adjusts the close third-person camera preset selected with F8. Higher values move the camera farther from Geralt.",
        {AddLabel(L"Near View", 38, 400, 155, 22),
         AddTrack(193, 394, 310, IdNearView, -200, 300),
         AddLabel(L"0.75", 510, 400, 50, 22,
              IdNearViewValue, SS_RIGHT)});

    AddTooltips(
        L"Additional cutscene-only HUD and subtitle scale applied on top of the HUD Editor profile for Cinema3D. Use the HUD Editor to move and place elements.",
        {AddLabel(L"Cinema3D HUD/text size", 38, 440, 150, 22),
         AddTrack(188, 434, 55, IdCinemaHudScale, 50, 150),
         AddLabel(L"1.30", 245, 440, 43, 22,
              IdCinemaHudScaleValue, SS_RIGHT)});
    AddTooltips(
        L"Additional cutscene-only HUD and subtitle scale applied on top of the HUD Editor profile for Full VR. Use the HUD Editor to move and place elements.",
        {AddLabel(L"Full VR HUD/text size", 304, 440, 145, 22),
         AddTrack(449, 434, 55, IdFullVrHudScale, 50, 150),
         AddLabel(L"1.00", 506, 440, 54, 22,
              IdFullVrHudScaleValue, SS_RIGHT)});

    AddTooltips(
        L"Additional cutscene-only Cinema3D depth correction applied on top of the HUD Editor profile. Use the HUD Editor for element placement; this control only fine-tunes convergence.",
        {AddLabel(L"Cinema3D conv. offset", 38, 480, 150, 22),
         AddTrack(188, 474, 55, IdCinemaHudConvergenceOffset, -64, 64),
         AddLabel(L"+0 / -72", 245, 480, 57, 22,
              IdCinemaHudConvergenceOffsetValue, SS_RIGHT)});
    AddTooltips(
        L"Additional cutscene-only Full VR depth correction applied on top of the HUD Editor profile. Use the HUD Editor for element placement; this control only fine-tunes convergence.",
        {AddLabel(L"Full VR conv. offset", 304, 480, 145, 22),
         AddTrack(449, 474, 55, IdFullVrHudConvergenceOffset, -64, 64),
         AddLabel(L"+0 / -36", 506, 480, 54, 22,
              IdFullVrHudConvergenceOffsetValue, SS_RIGHT)});

    AddTooltip(AddControl(L"BUTTON", L"Automatic Cutscenes in Full VR",
        BS_AUTOCHECKBOX | WS_TABSTOP, 38, 514, 260, 26, IdCinemaFullVr),
        L"Keeps supported automatic cutscenes in geometry stereo Full VR instead of placing them on the Cinema3D screen.");
    AddTooltip(AddControl(L"BUTTON", L"Steady Icons",
        BS_AUTOCHECKBOX | WS_TABSTOP, 304, 514, 256, 26, IdSteadyIcons),
        L"Stabilizes world-space icons. It adds one frame only in Stereo; under AER + AFW it may not remain as stable as it does in Stereo. Ignored on 5.x (Remastered), where it kept the controller-locked HUD from working.");

    AddTooltip(AddControl(L"BUTTON",
        L"Enable vertical mouse/pad pitch",
        BS_AUTOCHECKBOX | WS_TABSTOP, 38, 546, 260, 28, IdVerticalPitch),
        L"Allows mouse or gamepad pitch to tilt the camera vertically while the complete headset rotation remains correctly composed with the pitched camera.");
    AddTooltip(AddControl(L"BUTTON", L"Faster Movement Transitions",
        BS_AUTOCHECKBOX | WS_TABSTOP, 304, 546, 256, 26,
        IdFastMovementTransitions),
        L"Enables the bundled movement-input fix DLC for faster transitions between movement states.");

    AddTooltip(AddControl(L"BUTTON", L"Hide Static HUD Outside Combat",
        BS_AUTOCHECKBOX | WS_TABSTOP, 38, 582, 260, 26,
        IdHideStaticHudOutsideCombat),
        L"Hides the minimap, tracked objectives, vitality, buffs, equipped items, damaged-item status, companion panel, and control hints outside combat. Witcher Sense reveals them; combat and horse races preserve navigation information.");
    AddTooltip(AddControl(L"BUTTON", L"Controller-locked HUD (Experimental)",
        BS_AUTOCHECKBOX | WS_TABSTOP, 304, 582, 256, 26,
        IdHudControllerLocked),
        L"In gameplay, the HUD follows mouse or gamepad camera turns but stays in its recentered direction as the headset rotates. The reticle, menus and Cinema HUD are unchanged. Press the recenter key (Recenter, default F9) to recenter the HUD direction.");

    AddTooltip(AddControl(L"BUTTON", L"First Person and camera", BS_GROUPBOX,
        600, 18, 560, 178),
        L"First Person comfort controls and the dynamic REDengine camera-follow policy.");
    AddTooltip(AddControl(L"BUTTON", L"Gamepad Snap Turn + Head Follow",
        BS_AUTOCHECKBOX | WS_TABSTOP, 618, 44, 320, 28,
        IdFirstPersonGamepadHeadFollow),
        L"Turns the body in fixed gamepad steps and makes movement follow the headset direction while First Person is active.");
    AddTooltips(
        L"Select the number of degrees applied by each First Person gamepad snap turn.",
        {AddLabel(L"Angle", 950, 48, 52, 22),
         AddCombo(1005, 40, 135, IdFirstPersonSnapTurnDegrees)});
    AddTooltip(AddControl(L"BUTTON", L"Auto switch to third person during combats",
        BS_AUTOCHECKBOX | WS_TABSTOP, 618, 76, 320, 28,
        IdFirstPersonCombatExit),
        L"Leaves First Person when combat begins and returns after combat has safely ended. Manual view changes cancel the pending automatic return.");
    AddTooltips(
        L"Key that toggles First Person in game: F11 (default) or F4. F4 is not used by the mod or the game, so a controller tool (for example a DS4Windows touchpad swipe) can send it. [engine] first_person_toggle_key also takes other F keys, Space or a virtual-key code.",
        {AddLabel(L"Toggle", 950, 80, 52, 22),
         AddCombo(1005, 72, 135, IdFirstPersonToggleKey)});
    AddTooltip(AddControl(L"BUTTON", L"Strafe Movement",
        BS_AUTOCHECKBOX | WS_TABSTOP, 618, 108, 255, 26,
        IdFirstPersonStrafe),
        L"Keeps lateral input as strafing instead of turning Geralt while First Person is active.");
    AddTooltip(AddControl(L"BUTTON", L"Reduce Head Bobbing",
        BS_AUTOCHECKBOX | WS_TABSTOP, 885, 108, 255, 26,
        IdFirstPersonAnchorSmoothing),
        L"Smooths lateral and vertical First Person camera-anchor motion while preserving deliberate view rotation.");

    AddTooltips(
        L"Controls REDengine camera follow dynamically. Always On is disabled while on foot in First Person, but remains enabled on a horse or boat. Only Horse/Boat disables it everywhere else. Always Off never enables it.",
        {AddLabel(L"Camera Follow", 618, 148, 130, 22),
         AddCombo(755, 140, 170, IdCameraFollow)});
    AddTooltips(
        L"Key that recenters the headset view and the HUD direction in game: F9 (default), Space, or Numpad / (as in Luke Ross's R.E.A.L. VR mods). None of them is used by the mod's other shortcuts.",
        {AddLabel(L"Recenter", 940, 148, 80, 22),
         AddCombo(1022, 140, 120, IdRecenterKey)});

    AddTooltip(AddControl(L"BUTTON", L"OFXR VR Framegen", BS_GROUPBOX,
        600, 210, 560, 100),
        L"Controls the external OFXR V093 OpenXR layer. FSR 3.1 uses the DLSS motion vectors published by the custom OptiScaler build. F2  Toggle between Symmetric and Asymmetric projection. Toggle between symmetric and asymmetric projection.");
    AddTooltips(
        L"Nvidia uses the legacy presenter; Nvidia (new) uses the experimental OFXR 0.3.0 three-slot director and requires OptiScaler. FSR 3.1 requires both a DLSS render mode and OptiScaler.",
        {AddLabel(L"Engine", 618, 238, 50, 22),
         AddCombo(670, 230, 180, IdOfxrBridge)});
    AddTooltips(
        L"NVIDIA quality/performance preset. Fast is experimental; Medium is the recommended default.",
        {AddLabel(L"Preset", 860, 238, 48, 22),
         AddCombo(910, 230, 96, IdOfxrNvidiaPreset)});
    AddTooltips(
        L"Resolution used only for NVIDIA optical-flow calculation. 50% is recommended; 100% is normally too expensive.",
        {AddLabel(L"OFA", 1016, 238, 34, 22),
         AddCombo(1052, 230, 90, IdOfxrNvidiaInputScale)});
    AddTooltips(
        L"Select where OFXR draws its minimal generated-frame FPS counter, or turn it off.",
        {AddLabel(L"FPS overlay", 618, 276, 82, 22),
         AddCombo(702, 268, 148, IdOfxrOverlayPosition)});
    AddTooltip(AddControl(L"BUTTON", L"NVIDIA bidirectional consistency",
        BS_AUTOCHECKBOX | WS_TABSTOP, 870, 270, 272, 25,
        IdOfxrNvidiaBidirectional),
        L"Requests forward and backward NVIDIA optical flow. It is more expensive and applies only to the NVIDIA backend.");

    AddTooltip(AddControl(L"BUTTON", L"HUD Editor bindings", BS_GROUPBOX,
        600, 324, 560, 124),
        L"Keyboard and mouse controls dedicated to the Witcher 3 VR HUD Editor.");
    AddTooltip(AddLabel(
        L"INS  Open / save and close", 618, 348, 250, 24),
        L"Open the HUD Editor; press Insert again to save the profile and close it.");
    AddTooltip(AddLabel(
        L"Q / E  Select panel", 880, 348, 262, 24),
        L"Select the previous or next HUD panel in the editor.");
    AddTooltip(AddLabel(
        L"Arrow keys  Move panel", 618, 372, 250, 24),
        L"Move the selected HUD panel.");
    AddTooltip(AddLabel(
        L"Mouse wheel  Scale panel", 880, 372, 262, 24),
        L"Resize the selected HUD panel.");
    AddTooltip(AddLabel(
        L"R  Reset panel", 618, 396, 250, 24),
        L"Reset the selected HUD panel to its profile defaults.");
    AddTooltip(AddLabel(
        L"X  Reset profile", 880, 396, 262, 24),
        L"Reset the complete active HUD profile.");
    AddTooltip(AddLabel(
        L"F7  Toggle Layout A/B", 618, 420, 524, 24),
        L"Toggle the HUD Editor preview between layout A and layout B.");

    AddTooltip(AddControl(L"BUTTON", L"Debug and integrations", BS_GROUPBOX,
        600, 462, 560, 160),
        L"Independent diagnostic controls. Select OptiScaler, ReShade or both with the single Integration control above. Add-ons and their settings remain user-owned.");
    AddTooltip(AddControl(L"BUTTON", L"Diagnostic Logging",
        BS_AUTOCHECKBOX | WS_TABSTOP, 618, 486, 150, 24,
        IdDiagnosticLogging),
        L"Heavy diagnostic logging writes witcher3vr.log and enables all bounded runtime probes. It can affect timing and contaminate the result while investigating a performance or routing problem.");
    AddTooltip(AddControl(L"BUTTON", L"Route Log",
        BS_AUTOCHECKBOX | WS_TABSTOP, 773, 486, 95, 24,
        IdRouteLogging),
        L"Lightweight route recorder for TAAU, DLSS and AFW. It does not impact performance and writes nothing until F3 dumps the recent events.");
    AddTooltip(AddControl(L"BUTTON", L"Performance Log",
        BS_AUTOCHECKBOX | WS_TABSTOP, 873, 486, 140, 24,
        IdPerformanceLogging),
        L"Lightweight CPU/GPU phase recorder. It does not impact performance and F3 dumps its recent measurements.");
    AddTooltip(AddControl(L"BUTTON", L"RenderDoc",
        BS_AUTOCHECKBOX | WS_TABSTOP, 1018, 486, 124, 24,
        IdRenderDoc),
        L"Enables in-process RenderDoc capture with F3. Download renderdoc.dll from the dedicated package on the release page and place it beside the launcher.");
    AddTooltip(AddControl(L"BUTTON", L"OFXR log",
        BS_AUTOCHECKBOX | WS_TABSTOP, 618, 514, 120, 24,
        IdOfxrLogging),
        L"Writes the OFXR flight log. This control is disabled when OFXR VR Framegen is Off.");
    AddTooltip(AddControl(L"BUTTON", L"OptiScaler log",
        BS_AUTOCHECKBOX | WS_TABSTOP, 750, 514, 150, 24,
        IdOptiLog),
        L"Writes the full OptiScaler trace. V23074 device-removal DRED remains independently armed.");
    HWND log_note = AddLabel(
        L"Diagnostic Logging is heavy and can contaminate results; Route and Performance logs are lightweight and do not impact performance.",
        618, 540, 524, 20);
    ApplySmallFont(log_note);
    HWND menu_bindings = AddLabel(
        L"Menus:  F4 ReShade   |   DEL OptiScaler",
        618, 560, 524, 20);
    ApplySmallFont(menu_bindings);
    AddTooltip(menu_bindings,
        L"ReShade and OptiScaler menu shortcuts. The launcher does not manage ReShade add-ons or replace the root OptiScaler.ini.");
    HWND optiscaler_bindings = AddLabel(
        L"OptiScaler:  Page Up FPS   |   Page Down FPS view   |   End Frame Generation",
        618, 580, 524, 20);
    ApplySmallFont(optiscaler_bindings);
    AddTooltip(optiscaler_bindings,
        L"Native OptiScaler auxiliary bindings retained alongside the DEL menu binding.");
    AddTooltip(AddLabel(
        L"F3  Fast capture: Route / Performance / RenderDoc",
        618, 600, 318, 20),
        L"Dump each enabled lightweight recorder and request a RenderDoc frame capture when RenderDoc is enabled.");
    AddTooltip(AddLabel(
        L"Ctrl+F6  AFW visual debug", 925, 600, 217, 20),
        L"Toggle the PureDark AFW visual diagnostic without consuming an unmodified F6 press.");

    AddTooltip(AddControl(L"BUTTON", L"Desktop Spectator View", BS_GROUPBOX,
        20, 632, 1140, 68),
        L"Undistorted single-eye desktop monitor mirror while VR is active (negligible GPU cost).");
    AddTooltip(AddControl(L"BUTTON", L"Enable Spectator View",
        BS_AUTOCHECKBOX | WS_TABSTOP, 38, 660, 180, 24, IdSpectatorEnabled),
        L"Shows one stable, undistorted eye on the desktop monitor instead of alternating stretched VR eyes.");
    AddTooltip(AddControl(L"BUTTON", L"Fullscreen",
        BS_AUTOCHECKBOX | WS_TABSTOP, 232, 660, 100, 24, IdSpectatorFullscreen),
        L"Expands the game window to borderless fullscreen on its current monitor when VR starts.");
    AddTooltips(
        L"Eye mirrored to the desktop monitor (Right is recommended for aiming/camera framing).",
        {AddLabel(L"Eye", 352, 662, 34, 22),
         AddCombo(390, 656, 95, IdSpectatorEye)});
    AddTooltips(
        L"Off (Clean): HUD-free desktop view. Fixed 2D HUD: unrotated, unclipped HUD and subtitles on the monitor (default). VR HUD: mirrors the headset HUD as-is.",
        {AddLabel(L"HUD", 510, 662, 38, 22),
         AddCombo(552, 656, 155, IdSpectatorHud)});
    AddTooltips(
        L"Target horizontal FOV on the desktop monitor (90 deg matches flat-screen play; Max uses the widest undistorted cover crop).",
        {AddLabel(L"Desktop FOV", 734, 662, 92, 22),
         AddCombo(830, 656, 130, IdSpectatorFov)});

    AddTooltip(AddLabel(L"", 20, 712, 1140, 22, IdStatus, SS_LEFT),
        L"Shows validation results, saved changes, and launch status.");
    AddTooltip(AddControl(L"BUTTON", L"Configure Settings for VR",
        BS_PUSHBUTTON | WS_TABSTOP, 20, 740, 220, 36, IdConfigureVr),
        L"Installs the complete recommended VR graphics baseline, then reapplies the selected render mode and resolution.");
    AddTooltip(AddControl(L"BUTTON", L"Restore Original Settings",
        BS_PUSHBUTTON | WS_TABSTOP, 252, 740, 220, 36, IdRestoreOriginal),
        L"Restores the original dx12user.settings backup created by Configure Settings for VR.");
    AddTooltip(AddControl(L"BUTTON", L"Restore Defaults",
        BS_PUSHBUTTON | WS_TABSTOP, 484, 740, 216, 36, IdRestoreDefaults),
        L"Loads Witcher 3 VR launcher defaults into the controls. Press Save to apply them.");
    AddTooltip(AddControl(L"BUTTON", L"Save Only",
        BS_PUSHBUTTON | WS_TABSTOP, 862, 740, 130, 36, IdSave),
        L"Writes the selected launcher, renderer, and game settings without starting the game.");
    AddTooltip(AddControl(L"BUTTON", L"Save && Launch",
        BS_DEFPUSHBUTTON | WS_TABSTOP, 1002, 740, 158, 36, IdSaveLaunch),
        L"Writes all settings, enforces render-mode compatibility, and starts The Witcher 3. If selected, OFXR Bridge is enabled only for this child process.");

    HWND kofi = AddControl(WC_LINK,
        L"If you're enjoying the mod, consider <a href=\"https://ko-fi.com/tig3rmast3r\">supporting it on Ko-fi</a>.",
        WS_TABSTOP, 20, 788, 1140, 22, IdKofi);
    ApplySmallFont(kofi);

    // Hidden loading view shown while Save & Launch starts witcher3.exe.
    NONCLIENTMETRICSW title_metrics{sizeof(title_metrics)};
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(title_metrics),
            &title_metrics, 0)) {
        title_metrics.lfMessageFont.lfHeight =
            MulDiv(title_metrics.lfMessageFont.lfHeight, 18, 10);
        title_metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
        g_app.title_font = CreateFontIndirectW(&title_metrics.lfMessageFont);
    }
    g_app.loading_icon = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_LAUNCHER),
        IMAGE_ICON, 128, 128, LR_DEFAULTCOLOR));
    HWND loading_icon = AddControl(L"STATIC", L"",
        SS_ICON | SS_CENTERIMAGE, (kClientWidth - 128) / 2, 230, 128, 128,
        IdLoadingIcon);
    if (g_app.loading_icon != nullptr) {
        SendMessageW(loading_icon, STM_SETICON,
            reinterpret_cast<WPARAM>(g_app.loading_icon), 0);
    }
    HWND loading_title = AddLabel(L"Launching The Witcher 3 VR...",
        140, 384, kClientWidth - 280, 36, IdLoadingTitle, SS_CENTER);
    if (g_app.title_font != nullptr) {
        SendMessageW(loading_title, WM_SETFONT,
            reinterpret_cast<WPARAM>(g_app.title_font), TRUE);
    }
    HWND loading_progress = AddControl(PROGRESS_CLASSW, L"",
        PBS_MARQUEE, (kClientWidth - 420) / 2, 434, 420, 20,
        IdLoadingProgress);
    HWND loading_quip = AddLabel(L"",
        140, 474, kClientWidth - 280, 28, IdLoadingQuip, SS_CENTER);
    g_app.loading_controls = {
        loading_icon, loading_title, loading_progress, loading_quip};
    for (HWND ctrl : g_app.loading_controls) {
        ShowWindow(ctrl, SW_HIDE);
    }

    PopulateControls();
    LayoutInterface();
}

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        CreateInterface(window);
        return 0;
    case WM_SIZE:
        LayoutInterface();
        return 0;
    case WM_DPICHANGED: {
        const auto suggested = reinterpret_cast<const RECT*>(lparam);
        if (suggested != nullptr) {
            const RECT fitted = FitWindowToWorkArea(*suggested);
            SetWindowPos(window, nullptr,
                fitted.left, fitted.top,
                fitted.right - fitted.left,
                fitted.bottom - fitted.top,
                SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        }
        return 0;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wparam);
        const int notification = HIWORD(wparam);
        if (id == IdMode && notification == CBN_SELCHANGE) UpdateModeControls();
        if ((id == IdIntegrationMode || id == IdOfxrBridge) &&
            notification == CBN_SELCHANGE) {
            UpdateOfxrControls();
        }
        if (id == IdRemasterAa && notification == CBN_SELCHANGE) {
            UpdateRemasterFsrScaleControl();
        }
        if (id == IdFirstPersonGamepadHeadFollow && notification == BN_CLICKED) {
            UpdateFirstPersonControls();
        }
        if (id == IdResolution && notification == CBN_SELCHANGE) {
            ApplyResolutionPreset(static_cast<int>(SendMessageW(
                Item(IdResolution), CB_GETCURSEL, 0, 0)));
        }
        if (id == IdResolutionAuto && notification == BN_CLICKED) {
            UpdateResolutionControls();
        }
        if (id == IdSpectatorEnabled && notification == BN_CLICKED) {
            UpdateSpectatorControls();
        }
        if (id == IdSave && notification == BN_CLICKED) Save(false);
        if (id == IdSaveLaunch && notification == BN_CLICKED) Save(true);
        if (id == IdConfigureVr && notification == BN_CLICKED) ConfigureSettingsForVr();
        if (id == IdRestoreOriginal && notification == BN_CLICKED) RestoreOriginalSettings();
        if (id == IdRestoreDefaults && notification == BN_CLICKED) RestoreLauncherDefaults();
        return 0;
    }
    case WM_NOTIFY: {
        const auto* header = reinterpret_cast<const NMHDR*>(lparam);
        if (header != nullptr && header->idFrom == IdKofi &&
            (header->code == NM_CLICK || header->code == NM_RETURN)) {
            const auto* link = reinterpret_cast<const NMLINK*>(lparam);
            ShellExecuteW(window, L"open", link->item.szUrl,
                nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }
    case WM_HSCROLL:
        UpdateModeControls();
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wparam);
        SetBkMode(dc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_DESTROY:
        if (g_app.tooltip && IsWindow(g_app.tooltip)) {
            DestroyWindow(g_app.tooltip);
            g_app.tooltip = nullptr;
        }
        if (g_app.font) DeleteObject(g_app.font);
        if (g_app.small_font) DeleteObject(g_app.small_font);
        if (g_app.title_font) DeleteObject(g_app.title_font);
        if (g_app.loading_icon) DestroyIcon(g_app.loading_icon);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls{sizeof(controls),
        ICC_BAR_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_LINK_CLASS};
    InitCommonControlsEx(&controls);
    g_app.paths = w3vr::DiscoverPaths();
    g_app.edition = w3vr::DetectGameEdition(g_app.paths.game_executable);
    {
        std::error_code afw_error;
        g_app.afw_plugin_present = std::filesystem::is_regular_file(
            g_app.paths.launcher_directory / L"PDAFWPlugin.dll", afw_error);
    }
    {
        std::wstring script_error;
        if (!w3vr::EnsureEditionScripts(
                g_app.paths.launcher_directory, g_app.edition, script_error)) {
            MessageBoxW(nullptr, script_error.c_str(),
                L"Witcher 3 VR Launcher", MB_OK | MB_ICONWARNING);
        }
    }
    // [FIX:OFXR-ROOT-LAYOUT V1510 3/3] Remove the obsolete independent tray
    // and subfolder package before loading or saving the root-owned settings.
    std::wstring ofxr_cleanup_error;
    if (!w3vr::RemoveRetiredOfxrPayload(
            g_app.paths.launcher_directory, ofxr_cleanup_error)) {
        MessageBoxW(nullptr, ofxr_cleanup_error.c_str(),
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONERROR);
        return 3;
    }
    const auto default_ini = LoadTextResource(IDR_VR_INI);
    if (!default_ini) {
        MessageBoxW(nullptr, L"The embedded witcher3vr.ini template is missing.",
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONERROR);
        return 4;
    }
    bool created_ini{};
    std::wstring configuration_error;
    if (!w3vr::EnsureVrConfiguration(
            g_app.paths, *default_ini, created_ini, configuration_error,
            Remastered())) {
        MessageBoxW(nullptr, configuration_error.c_str(),
            L"Witcher 3 VR Launcher", MB_OK | MB_ICONERROR);
        return 5;
    }

    EnsureHudEditorReady(nullptr);

    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = WindowProcedure;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_LAUNCHER),
        IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    window_class.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_LAUNCHER),
        IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    window_class.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    window_class.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&window_class)) return 1;

    RECT bounds{0, 0, kClientWidth, kClientHeight};
    if (!AdjustWindowRectExForDpi(
            &bounds, kWindowStyle, FALSE, 0, GetDpiForSystem())) {
        AdjustWindowRectEx(&bounds, kWindowStyle, FALSE, 0);
    }
    bounds = FitWindowToWorkArea(bounds);
    HWND window = CreateWindowExW(0, kWindowClass,
        L"Witcher 3 VR Launcher - V1579",
        kWindowStyle,
        bounds.left, bounds.top, bounds.right - bounds.left,
        bounds.bottom - bounds.top, nullptr, nullptr, instance, nullptr);
    if (!window) return 2;
    ShowWindow(window, show);
    UpdateWindow(window);
    ShowStartupWarnings();

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return static_cast<int>(message.wParam);
}
