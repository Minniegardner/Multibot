#pragma once

#include "../../src/Core/Config.hpp"
#include "../../src/BotManager/BotManager.hpp"
#include "../../src/Diagnostics/ConsistencyAnalyzer.hpp"
#include "../Components/Draw.hpp"

#include <nlohmann/json.hpp>
#include <windows.h>

#include <filesystem>
#include <string>
#include <vector>

namespace gui
{
enum class View
{
    Dashboard = 0,
    Config,
    Worlds,
    LoadTest,
    Health,
    Reports,
    Count
};

inline const wchar_t* ViewTitle(View view)
{
    switch (view)
    {
    case View::Dashboard: return L"Dashboard";
    case View::Config: return L"Bot Configuration";
    case View::Worlds: return L"World Distribution";
    case View::LoadTest: return L"Load Test";
    case View::Health: return L"Server Health";
    case View::Reports: return L"Reports";
    case View::Count: break;
    }
    return L"Dashboard";
}

inline const wchar_t* ViewSubtitle(View view)
{
    switch (view)
    {
    case View::Dashboard: return L"Live fleet telemetry, controls and stability overview";
    case View::Config: return L"Target endpoint, scale, reconnect policy and operation limits";
    case View::Worlds: return L"START1-START5 weighted distribution and capacity tracking";
    case View::LoadTest: return L"Staged load ramp with explicit health-check gates";
    case View::Health: return L"Local process telemetry, database probe and bottleneck analysis";
    case View::Reports: return L"Automated JSON and CSV test reports with acceptance criteria";
    case View::Count: break;
    }
    return L"";
}

enum class FieldId
{
    Host = 0,
    Port,
    GameHostOverride,
    SubserverCount,
    BotCount,
    MaxConcurrent,
    RampUp,
    EnterGameDelay,
    CleanupWait,
    ReconnectMaxAttempts,
    ReconnectBaseDelay,
    ReconnectMaxDelay,
    MovementMin,
    MovementMax,
    GlobalMoveRate,
    PingInterval,
    ChatMin,
    ChatMax,
    GlobalChatRate,
    JoinRate,
    ChatTemplates,
    LoadMaxLoad,
    LoadStageDuration,
    LoadRampUp,
    LoadMaxP99,
    LoadMinConn,
    LoadMinAuth,
    LoadMinJoin,
    LoadMaxDisconnect,
    LoadMaxMemoryGrowth,
    LoadMinDuration,
    WorldWeight1,
    WorldWeight2,
    WorldWeight3,
    WorldWeight4,
    WorldWeight5,
    Count
};

struct FieldDef
{
    FieldId id;
    View view;
    const wchar_t* label;
    const wchar_t* suffix;
    int x = 0;
    int y = 0;
    int w = 220;
    int maxLen = 64;
};

const std::vector<FieldDef>& AllFields();
const FieldDef* FindField(FieldId id);
std::wstring FieldValue(FieldId id, const mb::Settings& settings);
void ApplyFieldValue(FieldId id, const std::string& value, mb::Settings& settings);

struct HitRegion
{
    RECT rect{};
    std::string id;
};

struct UiState
{
    View view = View::Dashboard;
    mb::Settings settings;
    std::filesystem::path root;
    std::filesystem::path configDir;
    mb::UiSnapshot snapshot;
    std::vector<ChartPoint> chart;
    std::int64_t lastChartMs = 0;
    std::string localFeedback;
    std::int64_t localFeedbackMs = 0;
    std::vector<std::filesystem::path> reportFiles;
    int selectedReport = -1;
    nlohmann::json selectedReportJson;
    std::string selectedReportPath;
    int64_t lastReportRefreshMs = 0;
};

void RefreshReportList(UiState& state);
bool LoadSelectedReport(UiState& state, int index);
}
