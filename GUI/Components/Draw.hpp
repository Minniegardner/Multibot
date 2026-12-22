#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace gui
{
struct Fonts
{
    HFONT small = nullptr;
    HFONT regular = nullptr;
    HFONT bold = nullptr;
    HFONT heading = nullptr;
    HFONT title = nullptr;
    HFONT value = nullptr;
    HFONT mono = nullptr;
};

void InitFonts(Fonts& fonts, UINT dpi);
void DestroyFonts(Fonts& fonts);

std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);

void FillSolid(HDC dc, const RECT& rect, COLORREF color);
void FillRoundRect(HDC dc, const RECT& rect, int radius, COLORREF fill, COLORREF border, int borderWidth = 1);
void DrawTextLine(HDC dc, const std::wstring& text, const RECT& rect, COLORREF color, HFONT font, UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE);
void DrawTextUtf8(HDC dc, const std::string& text, const RECT& rect, COLORREF color, HFONT font, UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE);
void DrawCard(HDC dc, const RECT& rect);
void DrawButton(HDC dc, const RECT& rect, const std::wstring& text, COLORREF fill, COLORREF border, COLORREF textColor, HFONT font, bool active = false);
void DrawProgressBar(HDC dc, const RECT& rect, double ratio, COLORREF fill);
void DrawDivider(HDC dc, int x1, int y1, int x2, int y2);

struct ChartPoint
{
    double connectionsPerSecond = 0.0;
    double operationsPerSecond = 0.0;
    double latencyMs = 0.0;
};

void DrawLineChart(HDC dc, const RECT& rect, const std::vector<ChartPoint>& points, HFONT font, float scale);
}
