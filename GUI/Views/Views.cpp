#include "Views.hpp"
#include "../Components/Theme.hpp"

#include "../../src/Core/Evaluation.hpp"
#include "../../src/Core/Logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <sstream>

namespace gui
{
using namespace mb;

namespace
{
int S(int value, float scale) { return static_cast<int>(std::lround(static_cast<double>(value) * scale)); }
RECT MakeRect(int x, int y, int w, int h) { return RECT{ x, y, x + w, y + h }; }
RECT OffsetRect(const RECT& base, int dx, int dy) { return RECT{ base.left + dx, base.top + dy, base.right + dx, base.bottom + dy }; }
RECT LocalRect(const RECT& content, int x, int y, int w, int h, float scale)
{
    return MakeRect(content.left + S(x, scale), content.top + S(y, scale), S(w, scale), S(h, scale));
}
RECT Inset(const RECT& r, int d) { return RECT{ r.left + d, r.top + d, r.right - d, r.bottom - d }; }
std::wstring W(const std::string& s) { return Utf8ToWide(s); }
std::wstring W(const char* s) { return Utf8ToWide(s); }
std::wstring WNum(double v, int decimals = 1)
{
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(decimals) << v;
    return Utf8ToWide(ss.str());
}
std::wstring WInt(long long v) { return std::to_wstring(v); }
std::wstring WPct(double ratio) { return Utf8ToWide(FormatPercent(ratio)); }

COLORREF ResultColor(TestResult result)
{
    switch (result)
    {
    case TestResult::PASS: return colors::Success;
    case TestResult::WARNING: return colors::Warning;
    case TestResult::FAIL: return colors::Error;
    case TestResult::INCONCLUSIVE: return colors::Muted;
    }
    return colors::Muted;
}

COLORREF PhaseColor(const std::string& phase)
{
    if (phase.find("Running") != std::string::npos) return colors::Success;
    if (phase.find("Stopping") != std::string::npos || phase.find("Disconnecting") != std::string::npos) return colors::Warning;
    if (phase.find("Completed") != std::string::npos) return colors::Accent;
    if (phase.find("Disconnected") != std::string::npos) return colors::Muted;
    return colors::Muted;
}

COLORREF SeverityColor(const std::string& severity)
{
    if (severity == "CRITICAL") return colors::Error;
    if (severity == "WARNING") return colors::Warning;
    return colors::Accent;
}

void DrawPill(HDC dc, const RECT& rect, const std::wstring& text, COLORREF color, HFONT font)
{
    FillRoundRect(dc, rect, (rect.bottom - rect.top) / 2, colors::Input, color, 1);
    RECT t = rect;
    t.left += S(6, 1.0f);
    t.right -= S(6, 1.0f);
    DrawTextLine(dc, text, t, color, font, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void DrawFieldWells(HDC dc, const RECT& client, const RECT& content, View view, const Fonts& fonts, float scale)
{
    SetBkMode(dc, TRANSPARENT);
    for (const auto& field : AllFields())
    {
        if (field.view != view) continue;
        RECT well = FieldWellRect(field, client, scale);
        if (field.id >= FieldId::WorldWeight1 && field.id <= FieldId::WorldWeight5)
        {
            FillRoundRect(dc, well, 6, colors::Input, colors::Border, 1);
            continue;
        }
        if (field.label && field.label[0] != L'\0')
        {
            RECT labelRect = MakeRect(well.left - S(2, scale), well.top - S(24, scale), S(field.w + 20, scale), S(20, scale));
            DrawTextLine(dc, field.label, labelRect, colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        FillRoundRect(dc, well, 6, colors::Input, colors::Border, 1);
    }
}

void DrawHeader(HDC dc, const RECT& rect, const std::wstring& title, const std::wstring& subtitle, const Fonts& fonts, float scale)
{
    RECT r = rect;
    r.left += S(14, scale);
    DrawTextLine(dc, title, MakeRect(r.left, r.top + S(8, scale), r.right - r.left, S(22, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextLine(dc, subtitle, MakeRect(r.left, r.top + S(28, scale), r.right - r.left, S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

std::wstring LogTime(std::uint64_t ms)
{
    std::time_t seconds = static_cast<std::time_t>(ms / 1000);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &seconds);
#else
    localtime_r(&seconds, &tm);
#endif
    wchar_t buf[16]{};
    swprintf(buf, 16, L"%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    return buf;
}

std::string JsonValueString(const nlohmann::json& v)
{
    try
    {
        if (v.is_string()) return v.get<std::string>();
        return v.dump();
    }
    catch (...) { return {}; }
}

std::string SafeString(const nlohmann::json& j, const char* key, const std::string& fallback = "")
{
    if (!j.contains(key)) return fallback;
    try
    {
        if (j[key].is_string()) return j[key].get<std::string>();
        return j[key].dump();
    }
    catch (...) { return fallback; }
}

double SafeNumber(const nlohmann::json& j, const char* key, double fallback = 0.0)
{
    if (!j.contains(key)) return fallback;
    try
    {
        if (j[key].is_number()) return j[key].get<double>();
    }
    catch (...) {}
    return fallback;
}
}

RECT ContentRect(const RECT& client, float scale)
{
    RECT c{};
    c.left = S(kSidebarWidth, scale) + S(24, scale);
    c.top = S(kTopbarHeight, scale) + S(16, scale);
    c.right = client.right - S(24, scale);
    c.bottom = client.bottom - S(20, scale);
    if (c.right < c.left + S(400, scale)) c.right = c.left + S(400, scale);
    if (c.bottom < c.top + S(300, scale)) c.bottom = c.top + S(300, scale);
    return c;
}

RECT FieldWellRect(const FieldDef& field, const RECT& client, float scale)
{
    RECT content = ContentRect(client, scale);
    return MakeRect(content.left + S(field.x, scale), content.top + S(field.y, scale), S(field.w, scale), S(32, scale));
}

RECT FieldEditRect(const FieldDef& field, const RECT& client, float scale)
{
    RECT well = FieldWellRect(field, client, scale);
    well.left += S(8, scale);
    well.right -= S(8, scale);
    well.top += S(5, scale);
    well.bottom -= S(5, scale);
    return well;
}

void RenderGui(HDC dc, const RECT& client, float scale, const Fonts& fonts, UiState& state, std::vector<HitRegion>& hits)
{
    const UiSnapshot& snap = state.snapshot;
    const RECT content = ContentRect(client, scale);
    const int sidebarW = S(kSidebarWidth, scale);
    const int topbarH = S(kTopbarHeight, scale);
    const int contentW = content.right - content.left;
    const int contentH = content.bottom - content.top;

    FillSolid(dc, client, colors::Background);
    FillSolid(dc, MakeRect(0, 0, sidebarW, client.bottom), colors::Sidebar);
    DrawDivider(dc, sidebarW - 1, 0, sidebarW - 1, client.bottom);

    auto addHit = [&](const RECT& r, const std::string& id) { hits.push_back(HitRegion{ r, id }); };
    auto heading = [&](int x, int y, const wchar_t* text)
    {
        DrawTextLine(dc, text, LocalRect(content, x, y, 900, 24, scale), colors::Text, fonts.heading, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    };
    auto smallText = [&](int x, int y, int w, int h, const std::wstring& text, COLORREF color, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS)
    {
        DrawTextLine(dc, text, LocalRect(content, x, y, w, h, scale), color, fonts.small, fmt);
    };
    auto button = [&](const RECT& r, const std::wstring& text, COLORREF fill, COLORREF border, COLORREF textColor, HFONT font, bool active, const std::string& id)
    {
        DrawButton(dc, r, text, fill, border, textColor, font, active);
        if (!id.empty()) addHit(r, id);
    };
    auto fieldWell = [&](const FieldDef& f) -> RECT
    {
        RECT r = FieldWellRect(f, client, scale);
        return r;
    };

    DrawTextLine(dc, L"GROWPLUS", MakeRect(S(18, scale), S(22, scale), S(180, scale), S(16, scale)), colors::Accent, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextLine(dc, L"MultiBot", MakeRect(S(18, scale), S(38, scale), S(180, scale), S(34, scale)), colors::Text, fonts.title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextLine(dc, L"Load Testing & Server Stability", MakeRect(S(18, scale), S(72, scale), S(185, scale), S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    struct NavItem { View view; const wchar_t* label; const char* id; };
    static const NavItem navItems[] = {
        { View::Dashboard, L"Dashboard", "nav:dashboard" },
        { View::Config, L"Bot Configuration", "nav:config" },
        { View::Worlds, L"Worlds", "nav:worlds" },
        { View::LoadTest, L"Load Test", "nav:loadtest" },
        { View::Health, L"Server Health", "nav:health" },
        { View::Reports, L"Reports", "nav:reports" }
    };
    int navY = S(114, scale);
    for (const auto& item : navItems)
    {
        RECT navRect = MakeRect(S(12, scale), navY, sidebarW - S(24, scale), S(40, scale));
        bool active = state.view == item.view;
        if (active)
        {
            FillRoundRect(dc, navRect, 8, colors::AccentSoft, colors::Accent, 1);
            FillSolid(dc, MakeRect(navRect.left + 1, navRect.top + S(8, scale), S(4, scale), navRect.bottom - navRect.top - S(16, scale)), colors::Accent);
        }
        RECT textRect = navRect;
        textRect.left += S(18, scale);
        DrawTextLine(dc, item.label, textRect, active ? colors::Text : colors::Muted, active ? fonts.bold : fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        addHit(navRect, item.id);
        navY += S(48, scale);
    }

    int bottomY = client.bottom - S(112, scale);
    RECT statusPanel = MakeRect(S(14, scale), bottomY - S(64, scale), sidebarW - S(28, scale), S(52, scale));
    DrawCard(dc, statusPanel);
    COLORREF phaseColor = state.snapshot.emergencyStopped ? colors::Error : (state.snapshot.testActive ? PhaseColor(state.snapshot.phase) : colors::Muted);
    DrawTextLine(dc, W(state.snapshot.phase.empty() ? "Idle" : state.snapshot.phase), MakeRect(statusPanel.left + S(10, scale), statusPanel.top + S(6, scale), statusPanel.right - statusPanel.left - S(20, scale), S(20, scale)), phaseColor, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextLine(dc, W(state.settings.target.host + ":" + std::to_string(state.settings.target.logon_port)), MakeRect(statusPanel.left + S(10, scale), statusPanel.top + S(26, scale), statusPanel.right - statusPanel.left - S(20, scale), S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT emergency = MakeRect(S(14, scale), client.bottom - S(58, scale), sidebarW - S(28, scale), S(42, scale));
    DrawButton(dc, emergency, L"EMERGENCY STOP", colors::ErrorDark, colors::Error, colors::Text, fonts.bold, false);
    addHit(emergency, "emergency_stop");

    FillSolid(dc, MakeRect(sidebarW, 0, client.right - sidebarW, topbarH), colors::Topbar);
    DrawDivider(dc, sidebarW, topbarH - 1, client.right, topbarH - 1);
    RECT titleRect = MakeRect(sidebarW + S(24, scale), S(10, scale), S(520, scale), S(28, scale));
    DrawTextLine(dc, ViewTitle(state.view), titleRect, colors::Text, fonts.heading, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT subtitleRect = MakeRect(sidebarW + S(24, scale), S(36, scale), S(640, scale), S(18, scale));
    DrawTextLine(dc, ViewSubtitle(state.view), subtitleRect, colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    int topRight = client.right - S(24, scale);
    RECT phasePill = MakeRect(topRight - S(180, scale), S(18, scale), S(180, scale), S(28, scale));
    DrawPill(dc, phasePill, W(state.snapshot.emergencyStopped ? "EMERGENCY STOP" : (state.snapshot.phase.empty() ? "Idle" : state.snapshot.phase)), phaseColor, fonts.small);
    if (!state.snapshot.testId.empty())
    {
        RECT testRect = MakeRect(topRight - S(540, scale), S(16, scale), S(350, scale), S(16, scale));
        DrawTextLine(dc, W(state.snapshot.testId), testRect, colors::Muted, fonts.small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT durRect = MakeRect(topRight - S(540, scale), S(32, scale), S(350, scale), S(16, scale));
        DrawTextLine(dc, W("elapsed " + FormatDuration(state.snapshot.durationSeconds)), durRect, colors::Dim, fonts.small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    if (state.view == View::Dashboard)
    {
        const int cols = 5;
        const int gap = S(8, scale);
        const int cardW = (contentW - gap * (cols - 1)) / cols;
        const int cardH = S(72, scale);
        const auto& lat = snap.latencies;
        struct StatCard { const wchar_t* label; std::wstring value; std::wstring sub; COLORREF accent; };
        std::vector<StatCard> cards = {
            { L"TOTAL CONFIGURED BOTS", WInt(snap.totalConfigured), L"target session size", colors::Accent },
            { L"ACTIVE BOTS", WInt(snap.active), L"non-terminal sessions", colors::Accent },
            { L"CONNECTED BOTS", WInt(snap.connected), L"active ENet links", colors::Cyan },
            { L"AUTHENTICATED BOTS", WInt(snap.authenticated), L"accepted game sessions", colors::Success },
            { L"BOTS IN WORLDS", WInt(snap.inWorld), L"in-world population", colors::Success },
            { L"FAILED CONNECTIONS", WInt(snap.failed), L"terminal failures", colors::Error },
            { L"DISCONNECTED BOTS", WInt(snap.disconnected), L"unexpected / dropped", colors::Warning },
            { L"RECONNECTING", WInt(snap.reconnecting), L"bounded backoff retries", colors::Warning },
            { L"CONNECTION RATE", WNum(snap.connectionsPerSecond, 2), L"connections / second", colors::Accent },
            { L"OPERATION RATE", WNum(snap.operationsPerSecond, 1), L"move + chat + ping / second", colors::Purple },
            { L"AVERAGE LATENCY", lat.primary.count > 0 ? W(FormatMs(lat.primary.average)) : L"—", W("source: " + lat.primarySource), colors::Cyan },
            { L"P95 LATENCY", lat.primary.count > 0 ? W(FormatMs(lat.primary.p95)) : L"—", W("samples: " + std::to_string(lat.primary.count)), colors::Cyan },
            { L"P99 LATENCY", lat.primary.count > 0 ? W(FormatMs(lat.primary.p99)) : L"—", W("max: " + (lat.primary.count > 0 ? FormatMs(lat.primary.maximum) : std::string("—"))), colors::Cyan },
            { L"RECEIVED DATA", W(FormatBytes(snap.totals.bytesRx)), W(std::to_string(snap.totals.packetsRx) + " packets"), colors::Success },
            { L"TRANSMITTED DATA", W(FormatBytes(snap.totals.bytesTx)), W(std::to_string(snap.totals.packetsTx) + " packets"), colors::Accent }
        };
        int gridBottom = content.top;
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            int cx = static_cast<int>(i % cols) * (cardW + gap);
            int cy = static_cast<int>(i / cols) * (cardH + gap);
            RECT card = MakeRect(content.left + cx, content.top + cy, cardW, cardH);
            DrawCard(dc, card);
            FillSolid(dc, MakeRect(card.left + 1, card.top + S(12, scale), S(3, scale), cardH - S(24, scale)), cards[i].accent);
            DrawTextLine(dc, cards[i].label, MakeRect(card.left + S(14, scale), card.top + S(6, scale), cardW - S(24, scale), S(12, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(dc, cards[i].value, MakeRect(card.left + S(14, scale), card.top + S(18, scale), cardW - S(24, scale), S(28, scale)), colors::Text, fonts.value, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(dc, cards[i].sub, MakeRect(card.left + S(14, scale), card.top + S(49, scale), cardW - S(24, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            gridBottom = card.bottom;
        }

        int y = gridBottom + gap;
        int controlsH = S(150, scale);
        RECT controlsCard = MakeRect(content.left, y, contentW, controlsH);
        DrawCard(dc, controlsCard);
        RECT controlsTitle = MakeRect(controlsCard.left + S(16, scale), controlsCard.top + S(10, scale), contentW - S(32, scale), S(22, scale));
        DrawTextLine(dc, L"MAIN CONTROLS", controlsTitle, colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        int btnGap = S(8, scale);
        int innerMargin = S(16, scale);
        int btnW = (contentW - innerMargin * 2 - btnGap * 4) / 5;
        int btnH = S(28, scale);
        int by = controlsCard.top + S(36, scale);
        struct CtrlBtn { const wchar_t* label; const char* id; COLORREF fill; COLORREF border; bool active; };
        CtrlBtn buttons[] = {
            { L"START BOTS", "ctrl:start", RGB(18, 72, 48), colors::Success, snap.testActive },
            { L"STOP BOTS", "ctrl:stop", RGB(84, 30, 34), colors::Error, false },
            { L"JOIN WORLD", "ctrl:join_world", RGB(16, 46, 64), colors::Accent, snap.manualJoinActive || snap.autoJoin },
            { L"RANDOM MOVEMENT", "ctrl:start_move", RGB(38, 30, 68), colors::Purple, snap.movementActive },
            { L"RANDOM CHAT", "ctrl:start_chat", RGB(38, 30, 68), colors::Purple, snap.chatActive },
            { L"STOP MOVEMENT", "ctrl:stop_move", RGB(26, 36, 52), colors::Border, false },
            { L"STOP CHAT", "ctrl:stop_chat", RGB(26, 36, 52), colors::Border, false },
            { L"DISCONNECT ALL", "ctrl:disconnect_all", RGB(66, 46, 16), colors::Warning, false },
            { L"CLEAR SESSION", "ctrl:clear_session", RGB(26, 36, 52), colors::Border, false },
            { L"EXPORT REPORT", "ctrl:export_report", RGB(16, 46, 64), colors::Accent, false }
        };
        for (int i = 0; i < 10; ++i)
        {
            int col = i % 5;
            int row = i / 5;
            RECT br = MakeRect(controlsCard.left + innerMargin + col * (btnW + btnGap), by + row * (btnH + S(6, scale)), btnW, btnH);
            button(br, buttons[i].label, buttons[i].fill, buttons[i].border, colors::Text, fonts.bold, buttons[i].active, buttons[i].id);
        }
        std::string fb = snap.feedback;
        if (!state.localFeedback.empty() && NowMs() - state.localFeedbackMs < 4000) fb = state.localFeedback;
        DrawTextLine(dc, W(fb), MakeRect(controlsCard.left + innerMargin, controlsCard.bottom - S(22, scale), contentW - innerMargin * 2, S(16, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        y = controlsCard.bottom + gap;
        int chartH = S(112, scale);
        RECT chartCard = MakeRect(content.left, y, contentW, chartH);
        DrawCard(dc, chartCard);
        DrawTextLine(dc, L"THROUGHPUT (LAST 2 MINUTES)", MakeRect(chartCard.left + S(14, scale), chartCard.top + S(6, scale), contentW - S(28, scale), S(16, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT chartRect = MakeRect(chartCard.left + S(12, scale), chartCard.top + S(26, scale), contentW - S(24, scale), chartH - S(34, scale));
        DrawLineChart(dc, chartRect, state.chart, fonts.small, scale);

        y = chartCard.bottom + gap;
        int logH = std::max<int>(S(56, scale), static_cast<int>(content.bottom - y));
        RECT logCard = MakeRect(content.left, y, contentW, logH);
        DrawCard(dc, logCard);
        DrawTextLine(dc, L"LIVE ACTIVITY", MakeRect(logCard.left + S(14, scale), logCard.top + S(6, scale), contentW - S(28, scale), S(16, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        auto logs = Logger::Instance().Recent(64);
        int lineH = S(15, scale);
        int maxLines = std::max(1, (logH - S(30, scale)) / lineH);
        int startIdx = std::max(0, static_cast<int>(logs.size()) - maxLines);
        int ly = logCard.top + S(26, scale);
        if (logs.empty()) DrawTextLine(dc, L"No activity yet. Use START BOTS to begin.", MakeRect(logCard.left + S(16, scale), ly, contentW - S(32, scale), lineH), colors::Dim, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        for (int i = startIdx; i < static_cast<int>(logs.size()); ++i)
        {
            const auto& e = logs[static_cast<std::size_t>(i)];
            COLORREF c = e.level == LogLevel::Error ? colors::Error : (e.level == LogLevel::Warn ? colors::Warning : (e.level == LogLevel::Debug ? colors::Dim : colors::Muted));
            std::wstring line = LogTime(static_cast<std::uint64_t>(e.timeMs)) + L" [" + Utf8ToWide(LogLevelName(e.level)) + L"] " + Utf8ToWide(e.component) + L"  " + Utf8ToWide(e.message);
            DrawTextLine(dc, line, MakeRect(logCard.left + S(14, scale), ly, contentW - S(28, scale), lineH), c, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            ly += lineH;
        }
    }
    else if (state.view == View::Config)
    {
        heading(0, 0, L"Target & Connection");
        heading(320, 0, L"Scale & Session");
        heading(640, 0, L"Reconnect Policy");
        DrawFieldWells(dc, client, content, View::Config, fonts, scale);

        RECT recToggle = LocalRect(content, 640, 48, 300, 32, scale);
        bool rec = state.settings.reconnect.enabled;
        button(recToggle, rec ? L"Reconnect: ENABLED (click to toggle)" : L"Reconnect: DISABLED (click to toggle)",
            rec ? RGB(18, 62, 46) : colors::SurfaceAlt, rec ? colors::Success : colors::Border, colors::Text, fonts.regular, rec, "config:toggle_reconnect");

        heading(0, 300, L"Operations & Pacing");
        heading(0, 494, L"Quick Bot Count Presets");
        static const int presets[] = { 10, 100, 500, 1000, 5000, 10000 };
        for (int i = 0; i < 6; ++i)
        {
            RECT pr = LocalRect(content, i * 124, 520, 114, 30, scale);
            button(pr, std::to_wstring(presets[i]), colors::SurfaceAlt, colors::Border, colors::Text, fonts.bold, state.settings.scale.bot_count == presets[i], "preset:" + std::to_string(presets[i]));
        }
        RECT save = LocalRect(content, 790, 518, 160, 34, scale);
        button(save, L"SAVE & APPLY", RGB(16, 62, 84), colors::Accent, colors::Text, fonts.bold, false, "config:save");
        smallText(0, 558, 760, 32, L"Guest authentication uses the server-supported ltoken format. Protocol, version and platform are fixed from settings.json authentication block. Movement intervals are clamped to >= 1200 ms and chat to >= 6000 ms to respect server anti-spam limits.", colors::Muted, DT_LEFT | DT_WORDBREAK);
    }
    else if (state.view == View::Worlds)
    {
        heading(0, 0, L"Designated World Distribution");
        smallText(0, 30, contentW, 36, L"Connected bot sessions are distributed using the configured weights. A world-full response marks that world temporarily unavailable and queued bots are reassigned to eligible worlds automatically.", colors::Muted, DT_LEFT | DT_WORDBREAK);
        int headerY = 124;
        auto col = [&](int x, int w, const wchar_t* text)
        {
            smallText(x, headerY, w, 20, text, colors::Dim, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        };
        col(24, 110, L"WORLD");
        col(150, 80, L"WEIGHT");
        col(250, 56, L"TARGET");
        col(315, 66, L"IN WORLD");
        col(390, 62, L"JOINING");
        col(460, 60, L"JOIN OK");
        col(535, 60, L"JOIN FAIL");
        col(605, 52, L"FULL");
        col(675, 70, L"CAPACITY");
        col(760, 80, L"AVG JOIN");
        col(850, 140, L"STATUS");

        std::vector<WorldSnapshot> rows = snap.worlds;
        if (rows.empty())
        {
            for (int i = 0; i < static_cast<int>(state.settings.worlds.size()); ++i)
            {
                WorldSnapshot ws;
                ws.name = state.settings.worlds[static_cast<std::size_t>(i)].name;
                ws.weight = state.settings.worlds[static_cast<std::size_t>(i)].weight;
                rows.push_back(ws);
            }
        }
        for (int i = 0; i < static_cast<int>(rows.size()) && i < 5; ++i)
        {
            const auto& w = rows[static_cast<std::size_t>(i)];
            int rowY = 160 + i * 58;
            RECT row = LocalRect(content, 12, rowY, 990, 50, scale);
            DrawCard(dc, row);
            int ty = rowY + 12;
            DrawTextLine(dc, W(w.name), LocalRect(content, 24, ty, 110, 26, scale), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.target), LocalRect(content, 250, ty, 56, 26, scale), colors::Text, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.inWorld), LocalRect(content, 315, ty, 66, 26, scale), w.inWorld > 0 ? colors::Success : colors::Muted, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.joining), LocalRect(content, 390, ty, 62, 26, scale), colors::Accent, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.successes), LocalRect(content, 460, ty, 60, 26, scale), colors::Success, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.failures), LocalRect(content, 535, ty, 60, 26, scale), w.failures > 0 ? colors::Warning : colors::Muted, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, WInt(w.fullResponses), LocalRect(content, 605, ty, 52, 26, scale), w.fullResponses > 0 ? colors::Error : colors::Muted, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, w.observedCapacity > 0 ? WInt(w.observedCapacity) : L"—", LocalRect(content, 675, ty, 70, 26, scale), colors::Muted, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, w.averageJoinLatencyMs > 0.0 ? W(FormatMs(w.averageJoinLatencyMs)) : L"—", LocalRect(content, 760, ty, 80, 26, scale), colors::Muted, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT pill = LocalRect(content, 850, rowY + 10, 140, 28, scale);
            if (w.full)
                DrawPill(dc, pill, L"FULL / COOLDOWN", colors::Error, fonts.small);
            else if (w.lastError.empty())
                DrawPill(dc, pill, L"AVAILABLE", colors::Success, fonts.small);
            else
                DrawPill(dc, pill, L"LAST: " + W(w.lastError.substr(0, 22)), colors::Warning, fonts.small);
        }
        DrawFieldWells(dc, client, content, View::Worlds, fonts, scale);
        RECT apply = LocalRect(content, 820, 470, 170, 36, scale);
        button(apply, L"APPLY WEIGHTS", RGB(16, 62, 84), colors::Accent, colors::Text, fonts.bold, false, "worlds:apply");
        RECT summary = LocalRect(content, 12, 514, 990, 74, scale);
        DrawCard(dc, summary);
        std::wstring summaryLine = L"Live in-world bots: " + WInt(snap.inWorld) + L"   |   Join attempts: " + WInt(snap.totals.worldJoinAttempts) +
            L"   |   Join successes: " + WInt(snap.totals.worldJoinSuccesses) + L"   |   Join failures: " + WInt(snap.totals.worldJoinFailures) +
            L"   |   World-full responses: " + WInt(snap.totals.worldFullResponses);
        DrawTextLine(dc, summaryLine, MakeRect(summary.left + S(16, scale), summary.top + S(8, scale), summary.right - summary.left - S(32, scale), S(20, scale)), colors::Text, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring campaign = (snap.manualJoinActive || snap.autoJoin) ? L"Join campaign active: eligible bots are assigned weighted worlds as they enter the lobby." : L"Join campaign idle. Press JOIN WORLD on the Dashboard or run a staged load test.";
        DrawTextLine(dc, campaign, MakeRect(summary.left + S(16, scale), summary.top + S(30, scale), summary.right - summary.left - S(32, scale), S(18, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextLine(dc, L"Configured weights are relative; target counts scale with the configured bot total. Capacity is learned from server world-full responses unless max_players is set in worlds.json.", MakeRect(summary.left + S(16, scale), summary.top + S(50, scale), summary.right - summary.left - S(32, scale), S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    else if (state.view == View::LoadTest)
    {
        int leftW = 400;
        int panelDesignH = std::min(660, std::max(420, static_cast<int>(contentH / std::max(0.1f, scale))));
        RECT stagePanel = LocalRect(content, 0, 0, leftW, panelDesignH, scale);
        DrawCard(dc, stagePanel);
        DrawTextLine(dc, L"STAGED LOAD PLAN", MakeRect(stagePanel.left + S(14, scale), stagePanel.top + S(10, scale), leftW - S(28, scale), S(20, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        int hy = 44;
        DrawTextLine(dc, L"BOTS", MakeRect(stagePanel.left + S(16, scale), stagePanel.top + S(hy, scale), S(70, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(dc, L"STATUS", MakeRect(stagePanel.left + S(96, scale), stagePanel.top + S(hy, scale), S(110, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(dc, L"PEAK", MakeRect(stagePanel.left + S(220, scale), stagePanel.top + S(hy, scale), S(70, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextLine(dc, L"HEALTH CHECK", MakeRect(stagePanel.left + S(292, scale), stagePanel.top + S(hy, scale), S(100, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        std::vector<LoadStageSnapshot> stages = snap.loadStages;
        if (stages.empty())
        {
            for (int s : state.settings.load_test.stages)
            {
                LoadStageSnapshot st;
                st.bots = s;
                st.status = s <= state.settings.load_test.max_load ? "Pending" : "Skipped";
                st.detail = s <= state.settings.load_test.max_load ? "Ready" : "Above max load";
                stages.push_back(st);
            }
        }
        int rowY = 68;
        for (int i = 0; i < static_cast<int>(stages.size()) && i < 12; ++i)
        {
            const auto& st = stages[static_cast<std::size_t>(i)];
            RECT row = MakeRect(stagePanel.left + S(10, scale), stagePanel.top + S(rowY, scale), S(leftW - 20, scale), S(40, scale));
            bool current = i == snap.loadStageIndex;
            FillRoundRect(dc, row, 6, current ? RGB(19, 42, 58) : colors::SurfaceAlt, current ? colors::Accent : colors::BorderSoft, 1);
            COLORREF sc = st.status == "Passed" ? colors::Success : (st.status == "Failed" ? colors::Error : (st.status == "Warning" ? colors::Warning : (current ? colors::Accent : colors::Muted)));
            DrawTextLine(dc, WInt(st.bots), MakeRect(row.left + S(8, scale), row.top + S(4, scale), S(68, scale), S(30, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, W(st.status), MakeRect(row.left + S(86, scale), row.top + S(4, scale), S(114, scale), S(30, scale)), sc, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(dc, WInt(st.peakConnected), MakeRect(row.left + S(210, scale), row.top + S(4, scale), S(64, scale), S(30, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, W(st.detail), MakeRect(row.left + S(282, scale), row.top + S(4, scale), S(100, scale), S(30, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            rowY += 44;
        }
        RECT progress = MakeRect(stagePanel.left + S(16, scale), stagePanel.top + S(rowY + 12, scale), S(leftW - 32, scale), S(10, scale));
        double progressRatio = snap.loadStageDurationMs > 0 ? static_cast<double>(snap.loadStageElapsedMs) / static_cast<double>(snap.loadStageDurationMs) : 0.0;
        DrawProgressBar(dc, progress, progressRatio, colors::Accent);
        std::wstring stageLine = snap.loadStageIndex >= 0 ? (L"Current stage: " + WInt(snap.loadStageTarget) + L" bots (" + W(FormatDuration(static_cast<double>(snap.loadStageElapsedMs) / 1000.0)) + L" / " + W(FormatDuration(static_cast<double>(snap.loadStageDurationMs) / 1000.0)) + L")") : L"No staged test running.";
        DrawTextLine(dc, stageLine, MakeRect(stagePanel.left + S(16, scale), stagePanel.top + S(rowY + 28, scale), S(leftW - 32, scale), S(20, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring resultLine = std::wstring(L"Current evaluation: ") + W(TestResultName(snap.overallResult)) + L" — " + W(snap.resultReason);
        DrawTextLine(dc, resultLine, MakeRect(stagePanel.left + S(16, scale), stagePanel.top + S(rowY + 52, scale), S(leftW - 32, scale), S(42, scale)), ResultColor(snap.overallResult), fonts.small, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);

        DrawFieldWells(dc, client, content, View::LoadTest, fonts, scale);
        bool autoJoin = snap.testActive ? snap.autoJoin : state.settings.load_test.auto_join_world;
        bool autoMove = snap.testActive ? snap.movementActive : state.settings.load_test.auto_movement;
        bool autoChat = snap.testActive ? snap.chatActive : state.settings.load_test.auto_chat;
        RECT t1 = LocalRect(content, 430, 366, 180, 32, scale);
        RECT t2 = LocalRect(content, 625, 366, 180, 32, scale);
        RECT t3 = LocalRect(content, 820, 366, 180, 32, scale);
        button(t1, autoJoin ? L"Auto JOIN: ON" : L"Auto JOIN: OFF", autoJoin ? RGB(18, 62, 46) : colors::SurfaceAlt, autoJoin ? colors::Success : colors::Border, colors::Text, fonts.small, autoJoin, "load:toggle_auto_join");
        button(t2, autoMove ? L"Auto MOVEMENT: ON" : L"Auto MOVEMENT: OFF", autoMove ? RGB(38, 30, 68) : colors::SurfaceAlt, autoMove ? colors::Purple : colors::Border, colors::Text, fonts.small, autoMove, "load:toggle_auto_move");
        button(t3, autoChat ? L"Auto CHAT: ON" : L"Auto CHAT: OFF", autoChat ? RGB(38, 30, 68) : colors::SurfaceAlt, autoChat ? colors::Purple : colors::Border, colors::Text, fonts.small, autoChat, "load:toggle_auto_chat");

        RECT startBtn = LocalRect(content, 430, 422, 250, 42, scale);
        RECT stopBtn = LocalRect(content, 700, 422, 220, 42, scale);
        button(startBtn, L"START STAGED TEST", RGB(18, 72, 48), colors::Success, colors::Text, fonts.bold, snap.loadTestRunning, "load:start");
        button(stopBtn, L"STOP LOAD TEST", RGB(84, 30, 34), colors::Error, colors::Text, fonts.bold, false, "load:stop");

        RECT info = LocalRect(content, 430, 476, 570, 108, scale);
        DrawCard(dc, info);
        DrawTextLine(dc, L"Staged test policy", MakeRect(info.left + S(14, scale), info.top + S(10, scale), S(542, scale), S(20, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        std::wstring policy = L"Only PASS advances to the next stage. WARNING, FAIL, or INCONCLUSIVE halts the run. Reaching a bot count is not a pass by itself.";
        DrawTextLine(dc, policy, MakeRect(info.left + S(14, scale), info.top + S(30, scale), S(542, scale), S(44, scale)), colors::Muted, fonts.small, DT_LEFT | DT_WORDBREAK);
        std::wstring current = L"Phase: " + W(snap.phase.empty() ? "Idle" : snap.phase) + L"   ·   Active bots: " + WInt(snap.active) + L"   ·   In-world: " + WInt(snap.inWorld) + L"   ·   Result: " + W(TestResultName(snap.overallResult));
        DrawTextLine(dc, current, MakeRect(info.left + S(14, scale), info.top + S(76, scale), S(542, scale), S(18, scale)), colors::Text, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring lastReport = snap.lastReportJson.empty() ? L"No report generated yet." : (L"Last report: " + W(snap.lastReportJson));
        DrawTextLine(dc, lastReport, MakeRect(info.left + S(14, scale), info.top + S(92, scale), S(542, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    else if (state.view == View::Health)
    {
        const MonitoringSnapshot& mon = snap.monitoring;
        int cols = 4;
        int gap = S(10, scale);
        int cardW = (contentW - gap * (cols - 1)) / cols;
        int cardH = S(88, scale);
        struct HCard { const wchar_t* label; std::wstring value; std::wstring sub; COLORREF accent; };
        std::vector<HCard> cards;
        cards.push_back({ L"SYSTEM CPU", W(FormatPercent(mon.system.cpuPercent / 100.0)), W("processes: " + std::to_string(mon.system.processCount) + " · threads: " + std::to_string(mon.system.threadCount)), mon.system.cpuPercent >= 85.0 ? colors::Error : colors::Accent });
        cards.push_back({ L"SYSTEM MEMORY", W(FormatMb(mon.system.memoryUsedMb)), W("of " + FormatMb(mon.system.memoryTotalMb) + " (" + FormatPercent(mon.system.memoryUsedPercent / 100.0) + ")"), mon.system.memoryUsedPercent >= 90.0 ? colors::Warning : colors::Success });
        cards.push_back({ L"LOCAL SERVER PROCESSES", mon.localServerInstrumented ? WInt(static_cast<long long>(mon.processes.size())) + L" proc" : L"N/A", mon.localServerInstrumented ? (W("CPU " + FormatPercent(mon.totalServerCpuPercent / 100.0) + " · RAM " + FormatMb(mon.totalServerMemoryMb))) : L"no local Master.exe / Game.exe matched", mon.localServerInstrumented ? colors::Success : colors::Warning });
        cards.push_back({ L"DATABASE PROBE", !mon.db.enabled ? L"Disabled" : (mon.db.tcpReachable ? W(FormatMs(mon.db.tcpConnectMs)) : L"Unreachable"), mon.db.mysqlReachable ? (W("query " + FormatMs(mon.db.mysqlQueryMs) + " · conn " + (mon.db.mysqlConnections >= 0 ? std::to_string(mon.db.mysqlConnections) : std::string("N/A")))) : W(mon.db.mysqlStatus.empty() ? "TCP connect only" : mon.db.mysqlStatus), mon.db.enabled && mon.db.tcpReachable ? colors::Success : colors::Warning });
        for (int i = 0; i < 4; ++i)
        {
            RECT card = MakeRect(content.left + i * (cardW + gap), content.top, cardW, cardH);
            DrawCard(dc, card);
            FillSolid(dc, MakeRect(card.left + 1, card.top + S(12, scale), S(3, scale), cardH - S(24, scale)), cards[i].accent);
            DrawTextLine(dc, cards[i].label, MakeRect(card.left + S(14, scale), card.top + S(10, scale), cardW - S(24, scale), S(14, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(dc, cards[i].value, MakeRect(card.left + S(14, scale), card.top + S(26, scale), cardW - S(24, scale), S(28, scale)), colors::Text, fonts.heading, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextLine(dc, cards[i].sub, MakeRect(card.left + S(14, scale), card.top + S(56, scale), cardW - S(24, scale), S(26, scale)), colors::Dim, fonts.small, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }

        int y = content.top + cardH + gap;
        int leftW = (contentW - gap) * 48 / 100;
        int rightW = contentW - gap - leftW;
        int midH = S(248, scale);
        RECT procPanel = MakeRect(content.left, y, leftW, midH);
        RECT subPanel = MakeRect(content.left + leftW + gap, y, rightW, midH);
        DrawCard(dc, procPanel);
        DrawCard(dc, subPanel);
        DrawHeader(dc, procPanel, L"Local Server Processes", L"Measured Windows process telemetry (local host)", fonts, scale);
        DrawHeader(dc, subPanel, L"Observed Subservers & Bot Health", L"Bot-observed connection, authentication and join health", fonts, scale);
        int py = procPanel.top + S(54, scale);
        if (!mon.localServerInstrumented)
        {
            DrawTextLine(dc, L"No local Master.exe / Game.exe process matched the configured process names.", MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(44, scale)), colors::Warning, fonts.small, DT_LEFT | DT_WORDBREAK);
            py += S(44, scale);
            DrawTextLine(dc, L"Remote server CPU, RAM, thread and handle metrics are not exposed by GrowPlus; they are intentionally shown as N/A rather than fabricated.", MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(54, scale)), colors::Muted, fonts.small, DT_LEFT | DT_WORDBREAK);
        }
        else
        {
            DrawTextLine(dc, L"NAME                 PID     CPU%    RAM       THREADS  HANDLES  I/O", MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(16, scale)), colors::Dim, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            py += S(20, scale);
            int shown = 0;
            for (const auto& p : mon.processes)
            {
                if (shown >= 5) break;
                wchar_t line[192]{};
                swprintf(line, 192, L"%-20s %-7u %-7.1f %-9s %-8u %-8u %.1f/%.1f MB",
                    Utf8ToWide(p.name).c_str(), p.pid, p.cpuPercent, Utf8ToWide(FormatMb(p.workingSetMb)).c_str(), p.threads, p.handles, p.ioReadMb, p.ioWriteMb);
                DrawTextLine(dc, line, MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(22, scale)), p.accessible ? colors::Text : colors::Dim, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                py += S(24, scale);
                ++shown;
            }
            if (mon.processes.size() > 5)
                DrawTextLine(dc, W("+" + std::to_string(mon.processes.size() - 5) + " more process(es)"), MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            py += S(26, scale);
            DrawTextLine(dc, W("MultiBot app: " + FormatMb(mon.app.workingSetMb) + " · " + std::to_string(mon.app.threads) + " threads · " + std::to_string(mon.app.handles) + " handles · CPU " + FormatPercent(mon.app.cpuPercent / 100.0)), MakeRect(procPanel.left + S(16, scale), py, leftW - S(32, scale), S(20, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        int sy = subPanel.top + S(54, scale);
        DrawTextLine(dc, L"ENDPOINT              LIVE  AUTH OK  JOIN OK  JOIN FAIL  DISC", MakeRect(subPanel.left + S(16, scale), sy, rightW - S(32, scale), S(16, scale)), colors::Dim, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        sy += S(20, scale);
        if (snap.subservers.empty())
            DrawTextLine(dc, L"No game server sessions observed yet. Start bots to populate subserver health.", MakeRect(subPanel.left + S(16, scale), sy, rightW - S(32, scale), S(24, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        for (const auto& sub : snap.subservers)
        {
            if (sy > subPanel.bottom - S(78, scale)) break;
            wchar_t line[192]{};
            swprintf(line, 192, L"%-21s %-5u %-8llu %-8llu %-10llu %llu",
                Utf8ToWide(sub.endpoint).c_str(), sub.liveAuthenticated,
                static_cast<unsigned long long>(sub.authSuccesses), static_cast<unsigned long long>(sub.joinSuccesses),
                static_cast<unsigned long long>(sub.joinFailures), static_cast<unsigned long long>(sub.unexpectedDisconnects));
            DrawTextLine(dc, line, MakeRect(subPanel.left + S(16, scale), sy, rightW - S(32, scale), S(22, scale)), colors::Text, fonts.mono, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            sy += S(24, scale);
        }
        sy = std::max<int>(sy, static_cast<int>(subPanel.bottom) - S(76, scale));
        std::wstring healthLine = L"Latency (" + W(snap.latencies.primarySource) + L"): avg " + W(snap.latencies.primary.count > 0 ? FormatMs(snap.latencies.primary.average) : "N/A") +
            L" · p95 " + W(snap.latencies.primary.count > 0 ? FormatMs(snap.latencies.primary.p95) : "N/A") +
            L" · p99 " + W(snap.latencies.primary.count > 0 ? FormatMs(snap.latencies.primary.p99) : "N/A");
        DrawTextLine(dc, healthLine, MakeRect(subPanel.left + S(16, scale), sy, rightW - S(32, scale), S(20, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        sy += S(22, scale);
        std::wstring connLine = L"Connections " + WInt(snap.totals.connectionSuccesses) + L"/" + WInt(snap.totals.connectionAttempts) +
            L" · Auth " + WInt(snap.totals.authSuccesses) + L"/" + WInt(snap.totals.authAttempts) +
            L" · Unexpected disconnects " + WInt(snap.totals.unexpectedDisconnects) + L" · Reconnects " + WInt(snap.totals.reconnectAttempts);
        DrawTextLine(dc, connLine, MakeRect(subPanel.left + S(16, scale), sy, rightW - S(32, scale), S(20, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        y += midH + gap;
        int lowerH = std::max<int>(S(160, scale), static_cast<int>(content.bottom - y));
        int lowerLeftW = leftW;
        int lowerRightW = rightW;
        RECT dbPanel = MakeRect(content.left, y, lowerLeftW, lowerH);
        RECT bottleneckPanel = MakeRect(content.left + lowerLeftW + gap, y, lowerRightW, lowerH);
        DrawCard(dc, dbPanel);
        DrawCard(dc, bottleneckPanel);
        DrawHeader(dc, dbPanel, L"Database Probe & Instrumentation", L"Read-only telemetry; missing interfaces are listed explicitly", fonts, scale);
        DrawHeader(dc, bottleneckPanel, L"Bottleneck Signals", L"Facts separated from hypotheses", fonts, scale);
        int dy = dbPanel.top + S(54, scale);
        std::wstring dbLine = !mon.db.enabled ? L"Database probe disabled in settings." :
            (L"TCP " + std::wstring(mon.db.tcpReachable ? L"reachable" : L"unreachable") + L" (" + W(FormatMs(mon.db.tcpConnectMs)) + L")" +
             (mon.db.tcpReachable ? L"" : L" " + W(mon.db.tcpError)) +
             L" · MySQL: " + W(mon.db.mysqlStatus.empty() ? "not configured" : mon.db.mysqlStatus) +
             (mon.db.mysqlReachable ? (L" · query " + W(FormatMs(mon.db.mysqlQueryMs)) + L" · connections " + (mon.db.mysqlConnections >= 0 ? WInt(mon.db.mysqlConnections) : L"N/A")) : L""));
        DrawTextLine(dc, dbLine, MakeRect(dbPanel.left + S(16, scale), dy, lowerLeftW - S(32, scale), S(36, scale)), colors::Muted, fonts.small, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        dy += S(44, scale);
        DrawTextLine(dc, L"Missing / unavailable instrumentation:", MakeRect(dbPanel.left + S(16, scale), dy, lowerLeftW - S(32, scale), S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        dy += S(20, scale);
        for (const auto& missing : mon.missingInstrumentation)
        {
            if (dy > dbPanel.bottom - S(20, scale)) break;
            DrawTextLine(dc, L"• " + W(missing), MakeRect(dbPanel.left + S(16, scale), dy, lowerLeftW - S(32, scale), S(18, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            dy += S(18, scale);
        }

        int fy = bottleneckPanel.top + S(54, scale);
        if (snap.findings.empty())
        {
            DrawTextLine(dc, L"No bottleneck signals yet. Start a test to collect telemetry and hypotheses.", MakeRect(bottleneckPanel.left + S(16, scale), fy, lowerRightW - S(32, scale), S(24, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        else
        {
            int shown = 0;
            for (const auto& f : snap.findings)
            {
                if (shown >= 4 || fy > bottleneckPanel.bottom - S(42, scale)) break;
                COLORREF sc = SeverityColor(f.severity);
                DrawTextLine(dc, W(f.severity) + L"  ·  " + W(f.subsystem) + L"  ·  " + W(f.title), MakeRect(bottleneckPanel.left + S(16, scale), fy, lowerRightW - S(32, scale), S(18, scale)), sc, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                fy += S(18, scale);
                DrawTextLine(dc, W("Fact: " + f.fact), MakeRect(bottleneckPanel.left + S(24, scale), fy, lowerRightW - S(40, scale), S(16, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                fy += S(16, scale);
                DrawTextLine(dc, W("Hypothesis: " + f.hypothesis), MakeRect(bottleneckPanel.left + S(24, scale), fy, lowerRightW - S(40, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                fy += S(22, scale);
                ++shown;
            }
        }
    }
    else if (state.view == View::Reports)
    {
        int listW = 360;
        RECT listPanel = LocalRect(content, 0, 0, listW, std::max(400, contentH), scale);
        DrawCard(dc, listPanel);
        DrawTextLine(dc, L"SAVED REPORTS", MakeRect(listPanel.left + S(14, scale), listPanel.top + S(12, scale), S(170, scale), S(20, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT refreshBtn = MakeRect(listPanel.left + S(206, scale), listPanel.top + S(10, scale), S(64, scale), S(26, scale));
        RECT folderBtn = MakeRect(listPanel.left + S(276, scale), listPanel.top + S(10, scale), S(72, scale), S(26, scale));
        button(refreshBtn, L"Refresh", colors::SurfaceAlt, colors::Border, colors::Text, fonts.small, false, "reports:refresh");
        button(folderBtn, L"Folder", colors::SurfaceAlt, colors::Border, colors::Text, fonts.small, false, "reports:open_folder");
        int ry = listPanel.top + S(48, scale);
        int rowH = S(32, scale);
        int maxRows = std::max(1, static_cast<int>((listPanel.bottom - ry - S(52, scale)) / rowH));
        if (state.reportFiles.empty())
            DrawTextLine(dc, L"No reports yet. Stop a test or press EXPORT REPORT.", MakeRect(listPanel.left + S(14, scale), ry, listW - S(28, scale), S(24, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        for (int i = 0; i < static_cast<int>(state.reportFiles.size()) && i < maxRows; ++i)
        {
            RECT row = MakeRect(listPanel.left + S(10, scale), ry, S(listW - 20, scale), rowH - S(4, scale));
            bool selected = state.selectedReport == i;
            if (selected) FillRoundRect(dc, row, 6, colors::AccentSoft, colors::Accent, 1);
            std::string label = state.reportFiles[static_cast<std::size_t>(i)].stem().string();
            DrawTextLine(dc, W(label), MakeRect(row.left + S(10, scale), row.top, row.right - row.left - S(16, scale), row.bottom - row.top), selected ? colors::Text : colors::Muted, selected ? fonts.bold : fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            addHit(row, "report:" + std::to_string(i));
            ry += rowH;
        }
        RECT exportBtn = MakeRect(listPanel.left + S(12, scale), listPanel.bottom - S(42, scale), S(listW - 24, scale), S(30, scale));
        button(exportBtn, L"EXPORT CURRENT REPORT", colors::AccentSoft, colors::Accent, colors::Text, fonts.bold, false, "reports:export");

        int detailX = listPanel.right + S(12, scale);
        RECT detailPanel = MakeRect(detailX, content.top, content.right - detailX, std::max(400, contentH));
        DrawCard(dc, detailPanel);
        const auto& rj = state.selectedReportJson;
        if (rj.is_null() || rj.empty())
        {
            DrawTextLine(dc, L"Select a report from the list to view its summary.", MakeRect(detailPanel.left + S(20, scale), detailPanel.top + S(24, scale), detailPanel.right - detailPanel.left - S(40, scale), S(24, scale)), colors::Muted, fonts.regular, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            return;
        }
        std::string result = SafeString(rj, "result", "INCONCLUSIVE");
        COLORREF rc = result == "PASS" ? colors::Success : (result == "WARNING" ? colors::Warning : (result == "FAIL" ? colors::Error : colors::Muted));
        int dx = detailPanel.left + S(20, scale);
        int dw = detailPanel.right - detailPanel.left - S(40, scale);
        int dy = detailPanel.top + S(18, scale);
        DrawTextLine(dc, W(SafeString(rj, "test_id", "Report")), MakeRect(dx, dy, dw - S(140, scale), S(26, scale)), colors::Text, fonts.heading, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT resultPill = MakeRect(detailPanel.right - S(150, scale), dy, S(130, scale), S(28, scale));
        DrawPill(dc, resultPill, W(result), rc, fonts.bold);
        dy += S(30, scale);
        std::string meta = SafeString(rj, "start_time") + "  →  " + SafeString(rj, "end_time") + "  ·  duration " + SafeString(rj, "duration_seconds") + "s";
        DrawTextLine(dc, W(meta), MakeRect(dx, dy, dw, S(18, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        dy += S(22, scale);
        DrawTextLine(dc, W(SafeString(rj, "result_reason")), MakeRect(dx, dy, dw, S(34, scale)), colors::Muted, fonts.small, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        dy += S(42, scale);
        auto metricLine = [&](int col, int row, const std::string& label, const std::string& value)
        {
            int x = dx + col * (dw / 3);
            int y = dy + row * S(24, scale);
            DrawTextLine(dc, W(label), MakeRect(x, y, S(132, scale), S(20, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextLine(dc, W(value), MakeRect(x + S(136, scale), y, S(120, scale), S(20, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        };
        auto numStr = [&](const char* key, int dec = 0)
        {
            double v = SafeNumber(rj, key, 0.0);
            std::ostringstream ss;
            ss << std::fixed << std::setprecision(dec) << v;
            return ss.str();
        };
        metricLine(0, 0, "Total bots", numStr("total_bots"));
        metricLine(1, 0, "Peak connections", numStr("peak_concurrent_connections"));
        metricLine(2, 0, "Successful joins", numStr("successful_world_joins"));
        metricLine(0, 1, "Connections", numStr("successful_connections") + " / " + numStr("failed_connections") + " fail");
        metricLine(1, 1, "Avg latency", numStr("average_latency_ms", 1) + " ms");
        metricLine(2, 1, "P95 / P99", numStr("p95_latency_ms", 1) + " / " + numStr("p99_latency_ms", 1));
        metricLine(0, 2, "Disconnects", numStr("disconnect_count") + " (" + numStr("unexpected_disconnects") + " unexpected)");
        metricLine(1, 2, "World full", numStr("world_full_responses"));
        metricLine(2, 2, "Emergency stop", rj.value("emergency_stopped", false) ? "yes" : "no");
        dy += S(84, scale);

        DrawTextLine(dc, L"ACCEPTANCE CRITERIA", MakeRect(dx, dy, dw, S(18, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        dy += S(22, scale);
        if (rj.contains("acceptance_criteria") && rj["acceptance_criteria"].is_array())
        {
            int shown = 0;
            for (const auto& c : rj["acceptance_criteria"])
            {
                if (shown >= 6 || dy > detailPanel.bottom - S(180, scale)) break;
                bool evaluated = c.value("evaluated", true);
                bool passed = c.value("passed", false);
                COLORREF cc = !evaluated ? colors::Muted : (passed ? colors::Success : colors::Error);
                std::string line = SafeString(c, "name") + ": " + SafeString(c, "actual") + "  (expected " + SafeString(c, "expected") + ")";
                DrawTextLine(dc, W((evaluated ? (passed ? "PASS  " : "FAIL  ") : "N/A   ") + line), MakeRect(dx, dy, dw, S(18, scale)), cc, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                dy += S(19, scale);
                ++shown;
            }
        }
        dy += S(6, scale);
        DrawTextLine(dc, L"SUSPECTED BOTTLENECKS", MakeRect(dx, dy, dw, S(18, scale)), colors::Text, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        dy += S(22, scale);
        if (rj.contains("suspected_bottlenecks") && rj["suspected_bottlenecks"].is_array())
        {
            int shown = 0;
            for (const auto& f : rj["suspected_bottlenecks"])
            {
                if (shown >= 4 || dy > detailPanel.bottom - S(90, scale)) break;
                std::string sev = SafeString(f, "severity", "INFO");
                COLORREF sc = SeverityColor(sev);
                DrawTextLine(dc, W(sev + "  ·  " + SafeString(f, "subsystem") + "  ·  " + SafeString(f, "title")), MakeRect(dx, dy, dw, S(18, scale)), sc, fonts.bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                dy += S(18, scale);
                DrawTextLine(dc, W("Fact: " + SafeString(f, "measured_fact")), MakeRect(dx + S(8, scale), dy, dw - S(8, scale), S(16, scale)), colors::Muted, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                dy += S(16, scale);
                DrawTextLine(dc, W("Hypothesis: " + SafeString(f, "hypothesis")), MakeRect(dx + S(8, scale), dy, dw - S(8, scale), S(16, scale)), colors::Dim, fonts.small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                dy += S(22, scale);
                ++shown;
            }
        }
        dy += S(4, scale);
        std::string footer;
        if (rj.contains("stability_findings") && rj["stability_findings"].is_array() && !rj["stability_findings"].empty())
            footer = JsonValueString(rj["stability_findings"][0]);
        if (rj.contains("missing_instrumentation") && rj["missing_instrumentation"].is_array() && !rj["missing_instrumentation"].empty())
            footer += (footer.empty() ? "" : "  |  ") + std::string("Missing instrumentation: ") + JsonValueString(rj["missing_instrumentation"][0]);
        if (!footer.empty())
            DrawTextLine(dc, W(footer), MakeRect(dx, detailPanel.bottom - S(40, scale), dw, S(28, scale)), colors::Dim, fonts.small, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
    }
}
}
