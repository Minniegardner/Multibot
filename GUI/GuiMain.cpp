#include "../src/BotManager/BotManager.hpp"
#include "../src/Core/Config.hpp"
#include "../src/Core/Logger.hpp"
#include "../src/Monitoring/HealthMonitor.hpp"
#include "Components/Draw.hpp"
#include "Components/Theme.hpp"
#include "ViewModels/GuiState.hpp"
#include "Views/Views.hpp"

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <memory>
#include <unordered_map>

namespace
{
struct AppState
{
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    HBRUSH inputBrush = nullptr;
    HBRUSH backgroundBrush = nullptr;
    gui::Fonts fonts;
    HFONT editFont = nullptr;
    std::unique_ptr<mb::HealthMonitor> health;
    std::unique_ptr<mb::BotManager> manager;
    gui::UiState state;
    std::vector<gui::HitRegion> hits;
    std::unordered_map<int, HWND> edits;
    HDC memDC = nullptr;
    HBITMAP memBmp = nullptr;
    int memW = 0;
    int memH = 0;
    float scale = 1.0f;
    UINT dpi = 96;
    bool shuttingDown = false;
    std::string lastSeenReport;
    bool lastReportReady = false;
};

constexpr int kEditBaseId = 4000;
constexpr UINT_PTR kTimerId = 1;

AppState* GetApp(HWND hwnd)
{
    return reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetFeedback(AppState& app, const std::string& text)
{
    app.state.localFeedback = text;
    app.state.localFeedbackMs = mb::NowMs();
    mb::LogInfo("GUI", text);
}

void LayoutEdits(AppState& app)
{
    RECT client{};
    GetClientRect(app.hwnd, &client);
    for (const auto& field : gui::AllFields())
    {
        auto it = app.edits.find(static_cast<int>(field.id));
        if (it == app.edits.end() || !it->second) continue;
        if (field.view != app.state.view)
        {
            ShowWindow(it->second, SW_HIDE);
            continue;
        }
        RECT r = gui::FieldEditRect(field, client, app.scale);
        MoveWindow(it->second, r.left, r.top, std::max(10, static_cast<int>(r.right - r.left)), std::max(10, static_cast<int>(r.bottom - r.top)), TRUE);
        ShowWindow(it->second, SW_SHOW);
    }
}

void SyncFieldsFromSettings(AppState& app)
{
    app.state.settings.Normalize();
    for (const auto& field : gui::AllFields())
    {
        auto it = app.edits.find(static_cast<int>(field.id));
        if (it == app.edits.end() || !it->second) continue;
        std::wstring text = gui::FieldValue(field.id, app.state.settings);
        SetWindowTextW(it->second, text.c_str());
    }
}

void SyncSettingsFromFields(AppState& app)
{
    for (const auto& field : gui::AllFields())
    {
        auto it = app.edits.find(static_cast<int>(field.id));
        if (it == app.edits.end() || !it->second) continue;
        wchar_t buffer[1024]{};
        GetWindowTextW(it->second, buffer, 1024);
        std::string value = gui::WideToUtf8(buffer);
        gui::ApplyFieldValue(field.id, value, app.state.settings);
    }
    app.state.settings.Normalize();
}

bool SaveSettings(AppState& app)
{
    bool saved = app.state.settings.Save(app.state.configDir);
    if (app.health) app.health->UpdateConfig(app.state.settings.monitoring);
    return saved;
}

void PollState(AppState& app)
{
    if (!app.manager) return;
    mb::UiSnapshot snap = app.manager->GetSnapshot();
    app.state.snapshot = snap;
    std::int64_t now = mb::NowMs();
    if (now - app.state.lastChartMs >= 500)
    {
        app.state.lastChartMs = now;
        gui::ChartPoint point;
        point.connectionsPerSecond = snap.connectionsPerSecond;
        point.operationsPerSecond = snap.operationsPerSecond;
        point.latencyMs = snap.latencies.primary.average;
        app.state.chart.push_back(point);
        if (app.state.chart.size() > 120) app.state.chart.erase(app.state.chart.begin());
    }
    bool reportChanged = (snap.reportReady != app.lastReportReady) || (!snap.lastReportJson.empty() && snap.lastReportJson != app.lastSeenReport);
    if (reportChanged)
    {
        app.lastReportReady = snap.reportReady;
        app.lastSeenReport = snap.lastReportJson;
        gui::RefreshReportList(app.state);
        if (!app.state.reportFiles.empty())
        {
            app.state.selectedReport = 0;
            gui::LoadSelectedReport(app.state, 0);
        }
    }
    else if (app.state.view == gui::View::Reports && now - app.state.lastReportRefreshMs > 2500)
    {
        app.state.lastReportRefreshMs = now;
        int selected = app.state.selectedReport;
        gui::RefreshReportList(app.state);
        if (selected >= 0 && selected < static_cast<int>(app.state.reportFiles.size()) && selected != app.state.selectedReport)
        {
            app.state.selectedReport = selected;
            gui::LoadSelectedReport(app.state, selected);
        }
    }
}

void HandleHit(AppState& app, const std::string& id)
{
    if (id.rfind("nav:", 0) == 0)
    {
        std::string key = id.substr(4);
        if (key == "dashboard") app.state.view = gui::View::Dashboard;
        else if (key == "config") app.state.view = gui::View::Config;
        else if (key == "worlds") app.state.view = gui::View::Worlds;
        else if (key == "loadtest") app.state.view = gui::View::LoadTest;
        else if (key == "health") app.state.view = gui::View::Health;
        else if (key == "reports")
        {
            app.state.view = gui::View::Reports;
            gui::RefreshReportList(app.state);
        }
        LayoutEdits(app);
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "emergency_stop")
    {
        if (app.manager) app.manager->EmergencyStop();
        SetFeedback(app, "EMERGENCY STOP triggered — cancelling new connections and bot operations gracefully.");
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id.rfind("preset:", 0) == 0)
    {
        int value = std::atoi(id.substr(7).c_str());
        if (value > 0)
        {
            SyncSettingsFromFields(app);
            app.state.settings.scale.bot_count = value;
            if (app.state.settings.scale.max_concurrent_connections < value)
                app.state.settings.scale.max_concurrent_connections = value;
            SyncFieldsFromSettings(app);
            SetFeedback(app, "Bot count preset applied: " + std::to_string(value) + " (max concurrent raised if needed). Press START BOTS or SAVE & APPLY.");
            InvalidateRect(app.hwnd, nullptr, FALSE);
        }
        return;
    }
    if (id == "config:toggle_reconnect")
    {
        app.state.settings.reconnect.enabled = !app.state.settings.reconnect.enabled;
        SetFeedback(app, std::string("Reconnect policy ") + (app.state.settings.reconnect.enabled ? "enabled." : "disabled."));
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "config:save")
    {
        SyncSettingsFromFields(app);
        bool ok = SaveSettings(app);
        if (app.manager) app.manager->SubmitApplyWorlds(app.state.settings.worlds);
        SyncFieldsFromSettings(app);
        SetFeedback(app, ok ? "Configuration saved and applied." : "Configuration applied, but writing config/settings.json failed.");
        LayoutEdits(app);
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "worlds:apply")
    {
        SyncSettingsFromFields(app);
        bool ok = SaveSettings(app);
        if (app.manager) app.manager->SubmitApplyWorlds(app.state.settings.worlds);
        SyncFieldsFromSettings(app);
        SetFeedback(app, ok ? "World weights applied." : "World weights applied, but saving config failed.");
        LayoutEdits(app);
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "load:toggle_auto_join") { app.state.settings.load_test.auto_join_world = !app.state.settings.load_test.auto_join_world; InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "load:toggle_auto_move") { app.state.settings.load_test.auto_movement = !app.state.settings.load_test.auto_movement; InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "load:toggle_auto_chat") { app.state.settings.load_test.auto_chat = !app.state.settings.load_test.auto_chat; InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id.rfind("report:", 0) == 0)
    {
        int index = std::atoi(id.substr(7).c_str());
        gui::LoadSelectedReport(app.state, index);
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }

    if (id == "ctrl:start" || id == "load:start")
    {
        SyncSettingsFromFields(app);
        SyncFieldsFromSettings(app);
        SaveSettings(app);
        if (id == "ctrl:start")
        {
            if (app.manager) app.manager->SubmitStartBots(app.state.settings);
            SetFeedback(app, "START BOTS requested: " + std::to_string(app.state.settings.scale.bot_count) + " bots against " +
                app.state.settings.target.host + ":" + std::to_string(app.state.settings.target.logon_port) + ".");
        }
        else
        {
            if (app.manager) app.manager->SubmitStartLoadTest(app.state.settings);
            SetFeedback(app, "Staged load test requested up to max load " + std::to_string(app.state.settings.load_test.max_load) + " bots.");
        }
        LayoutEdits(app);
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "ctrl:stop") { if (app.manager) app.manager->SubmitStopBots(); SetFeedback(app, "STOP BOTS requested: new connections cancelled and bots disconnecting gracefully."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:join_world") { if (app.manager) app.manager->SubmitJoinWorld(); SetFeedback(app, "JOIN WORLD requested for eligible bots."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:start_move") { if (app.manager) app.manager->SubmitStartMovement(); SetFeedback(app, "RANDOM MOVEMENT started."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:stop_move") { if (app.manager) app.manager->SubmitStopMovement(); SetFeedback(app, "STOP MOVEMENT requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:start_chat") { if (app.manager) app.manager->SubmitStartChat(); SetFeedback(app, "RANDOM CHAT started."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:stop_chat") { if (app.manager) app.manager->SubmitStopChat(); SetFeedback(app, "STOP CHAT requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:disconnect_all") { if (app.manager) app.manager->SubmitDisconnectAll(); SetFeedback(app, "DISCONNECT ALL requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:clear_session") { if (app.manager) app.manager->SubmitClearSession(); SetFeedback(app, "CLEAR SESSION requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "ctrl:export_report" || id == "reports:export") { if (app.manager) app.manager->SubmitExportReport(); SetFeedback(app, "EXPORT REPORT requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "load:stop") { if (app.manager) app.manager->SubmitStopLoadTest(); SetFeedback(app, "STOP LOAD TEST requested."); InvalidateRect(app.hwnd, nullptr, FALSE); return; }
    if (id == "reports:refresh")
    {
        gui::RefreshReportList(app.state);
        SetFeedback(app, "Report list refreshed.");
        InvalidateRect(app.hwnd, nullptr, FALSE);
        return;
    }
    if (id == "reports:open_folder")
    {
        auto dir = app.state.root / app.state.settings.report_dir;
        mb::EnsureDirectory(dir);
        ShellExecuteW(app.hwnd, L"open", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
}

void RecreateBackbuffer(AppState& app)
{
    RECT client{};
    GetClientRect(app.hwnd, &client);
    int w = std::max(1, static_cast<int>(client.right - client.left));
    int h = std::max(1, static_cast<int>(client.bottom - client.top));
    if (app.memDC && app.memW == w && app.memH == h) return;
    if (app.memDC)
    {
        if (app.memBmp) DeleteObject(app.memBmp);
        DeleteDC(app.memDC);
        app.memDC = nullptr;
        app.memBmp = nullptr;
    }
    HDC screen = GetDC(app.hwnd);
    app.memDC = CreateCompatibleDC(screen);
    app.memBmp = CreateCompatibleBitmap(screen, w, h);
    SelectObject(app.memDC, app.memBmp);
    ReleaseDC(app.hwnd, screen);
    app.memW = w;
    app.memH = h;
}

void UpdateDpi(AppState& app)
{
    app.dpi = GetDpiForWindow(app.hwnd);
    if (app.dpi == 0) app.dpi = 96;
    app.scale = static_cast<float>(app.dpi) / 96.0f;
    gui::DestroyFonts(app.fonts);
    gui::InitFonts(app.fonts, app.dpi);
    if (app.editFont) DeleteObject(app.editFont);
    app.editFont = CreateFontW(-static_cast<int>(std::lround(13.0 * app.scale)), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    for (auto& [id, hwnd] : app.edits)
    {
        if (hwnd) SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(app.editFont), TRUE);
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    AppState* appPtr = GetApp(hwnd);
    switch (message)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    case WM_CREATE:
    {
        AppState* app = GetApp(hwnd);
        app->hwnd = hwnd;
        UpdateDpi(*app);
        app->inputBrush = CreateSolidBrush(gui::colors::Input);
        app->backgroundBrush = CreateSolidBrush(gui::colors::Background);
        for (const auto& field : gui::AllFields())
        {
            HWND edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
                0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditBaseId + static_cast<int>(field.id))),
                app->instance, nullptr);
            if (edit)
            {
                SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(app->editFont), TRUE);
                SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(field.maxLen), 0);
                SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
                app->edits[static_cast<int>(field.id)] = edit;
            }
        }
        SyncFieldsFromSettings(*app);
        LayoutEdits(*app);
        return 0;
    }
    case WM_SIZE:
        if (appPtr)
        {
            RecreateBackbuffer(*appPtr);
            LayoutEdits(*appPtr);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_DPICHANGED:
        if (appPtr)
        {
            UpdateDpi(*appPtr);
            RECT* suggested = reinterpret_cast<RECT*>(lParam);
            if (suggested) SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left, suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            LayoutEdits(*appPtr);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO:
    {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        AppState* app = appPtr ? appPtr : GetApp(hwnd);
        float scale = app ? app->scale : 1.0f;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        LONG workW = std::max<LONG>(640, work.right - work.left - 16);
        LONG workH = std::max<LONG>(480, work.bottom - work.top - 16);
        info->ptMinTrackSize.x = std::min<LONG>(static_cast<LONG>(1100 * scale), workW);
        info->ptMinTrackSize.y = std::min<LONG>(static_cast<LONG>(680 * scale), workH);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    {
        AppState* app = appPtr ? appPtr : GetApp(hwnd);
        if (!app || !app->inputBrush) break;
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, gui::colors::Text);
        SetBkColor(dc, gui::colors::Input);
        return reinterpret_cast<LRESULT>(app->inputBrush);
    }
    case WM_TIMER:
        if (appPtr && wParam == kTimerId)
        {
            PollState(*appPtr);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (appPtr)
        {
            POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            std::string hitId;
            for (auto it = appPtr->hits.rbegin(); it != appPtr->hits.rend(); ++it)
            {
                if (PtInRect(&it->rect, pt))
                {
                    hitId = it->id;
                    break;
                }
            }
            if (!hitId.empty())
            {
                HandleHit(*appPtr, hitId);
                return 0;
            }
        }
        break;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        AppState* app = appPtr ? appPtr : GetApp(hwnd);
        if (app)
        {
            RecreateBackbuffer(*app);
            RECT client{};
            GetClientRect(hwnd, &client);
            app->hits.clear();
            gui::RenderGui(app->memDC, client, app->scale, app->fonts, app->state, app->hits);
            BitBlt(dc, 0, 0, client.right, client.bottom, app->memDC, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        if (appPtr && !appPtr->shuttingDown)
        {
            appPtr->shuttingDown = true;
            KillTimer(hwnd, kTimerId);
            if (appPtr->manager) appPtr->manager->Shutdown();
            if (appPtr->health) appPtr->health->Stop();
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_DESTROY:
        if (appPtr)
        {
            if (appPtr->memDC)
            {
                if (appPtr->memBmp) DeleteObject(appPtr->memBmp);
                DeleteDC(appPtr->memDC);
                appPtr->memDC = nullptr;
                appPtr->memBmp = nullptr;
            }
            if (appPtr->inputBrush) DeleteObject(appPtr->inputBrush);
            if (appPtr->backgroundBrush) DeleteObject(appPtr->backgroundBrush);
            if (appPtr->editFont) DeleteObject(appPtr->editFont);
            gui::DestroyFonts(appPtr->fonts);
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    AppState app;
    app.instance = instance;
    app.state.root = mb::AppRoot();
    app.state.configDir = app.state.root / "config";
    mb::Logger::Instance().Init(app.state.root / "logs");
    app.state.settings = mb::Settings::Load(app.state.configDir);
    app.state.settings.Normalize();

    app.health = std::make_unique<mb::HealthMonitor>();
    app.health->Start(app.state.settings.monitoring);
    app.manager = std::make_unique<mb::BotManager>(app.health.get());
    app.manager->Start();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hIcon = LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"GrowPlusMultiBotWindow";
    if (!RegisterClassExW(&wc))
    {
        MessageBoxW(nullptr, L"Failed to register window class.", L"GrowPlus MultiBot", MB_ICONERROR);
        return 1;
    }
    UINT dpi = GetDpiForSystem();
    float scale = static_cast<float>(dpi) / 96.0f;
    RECT wr{ 0, 0, static_cast<LONG>(1440 * scale), static_cast<LONG>(920 * scale) };
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, FALSE, 0);
    int width = wr.right - wr.left;
    int height = wr.bottom - wr.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    if (workW > 0 && workH > 0)
    {
        width = std::min(width, std::max(800, workW - 16));
        height = std::min(height, std::max(600, workH - 16));
    }
    int screenW = workW > 0 ? workW : GetSystemMetrics(SM_CXSCREEN);
    int screenH = workH > 0 ? workH : GetSystemMetrics(SM_CYSCREEN);
    int x = std::max<int>(0, static_cast<int>(workW > 0 ? work.left : 0) + (screenW - width) / 2);
    int y = std::max<int>(0, static_cast<int>(workH > 0 ? work.top : 0) + (screenH - height) / 2);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"GrowPlus MultiBot — Load Testing & Server Stability Analyzer",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, width, height, nullptr, nullptr, instance, &app);
    if (!hwnd)
    {
        MessageBoxW(nullptr, L"Failed to create application window.", L"GrowPlus MultiBot", MB_ICONERROR);
        return 1;
    }
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    ShowWindow(hwnd, showCommand == SW_SHOWDEFAULT ? SW_SHOWNORMAL : showCommand);
    UpdateWindow(hwnd);
    SetTimer(hwnd, kTimerId, 100, nullptr);
    gui::RefreshReportList(app.state);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
