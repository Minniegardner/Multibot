#include "Draw.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{
namespace
{
int Scale(int value, float scale)
{
    return static_cast<int>(std::lround(static_cast<double>(value) * scale));
}

HFONT CreateFontScaled(int pixelHeight, int weight, const wchar_t* face)
{
    return CreateFontW(-pixelHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}
}

void InitFonts(Fonts& fonts, UINT dpi)
{
    DestroyFonts(fonts);
    double scale = static_cast<double>(dpi) / 96.0;
    auto px = [&](int designPx) { return std::max(8, static_cast<int>(std::lround(designPx * scale))); };
    fonts.small = CreateFontScaled(px(11), FW_NORMAL, L"Segoe UI");
    fonts.regular = CreateFontScaled(px(13), FW_NORMAL, L"Segoe UI");
    fonts.bold = CreateFontScaled(px(13), FW_SEMIBOLD, L"Segoe UI");
    fonts.heading = CreateFontScaled(px(17), FW_SEMIBOLD, L"Segoe UI");
    fonts.title = CreateFontScaled(px(22), FW_BOLD, L"Segoe UI");
    fonts.value = CreateFontScaled(px(22), FW_BOLD, L"Segoe UI");
    fonts.mono = CreateFontScaled(px(11), FW_NORMAL, L"Consolas");
}

void DestroyFonts(Fonts& fonts)
{
    for (HFONT* font : { &fonts.small, &fonts.regular, &fonts.bold, &fonts.heading, &fonts.title, &fonts.value, &fonts.mono })
    {
        if (*font) DeleteObject(*font);
        *font = nullptr;
    }
}

std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

void FillSolid(HDC dc, const RECT& rect, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void FillRoundRect(HDC dc, const RECT& rect, int radius, COLORREF fill, COLORREF border, int borderWidth)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, std::max(1, borderWidth), border);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void DrawTextLine(HDC dc, const std::wstring& text, const RECT& rect, COLORREF color, HFONT font, UINT format)
{
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT r = rect;
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, format);
    SelectObject(dc, oldFont);
}

void DrawTextUtf8(HDC dc, const std::string& text, const RECT& rect, COLORREF color, HFONT font, UINT format)
{
    DrawTextLine(dc, Utf8ToWide(text), rect, color, font, format);
}

void DrawCard(HDC dc, const RECT& rect)
{
    FillRoundRect(dc, rect, 12, colors::Card, colors::BorderSoft, 1);
}

void DrawButton(HDC dc, const RECT& rect, const std::wstring& text, COLORREF fill, COLORREF border, COLORREF textColor, HFONT font, bool active)
{
    FillRoundRect(dc, rect, 8, fill, active ? colors::Accent : border, active ? 2 : 1);
    RECT textRect = rect;
    textRect.left += 8;
    textRect.right -= 8;
    DrawTextLine(dc, text, textRect, textColor, font, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void DrawProgressBar(HDC dc, const RECT& rect, double ratio, COLORREF fill)
{
    FillRoundRect(dc, rect, 5, colors::Input, colors::BorderSoft, 1);
    ratio = std::clamp(ratio, 0.0, 1.0);
    int width = rect.right - rect.left - 2;
    int filled = static_cast<int>(std::lround(width * ratio));
    if (filled > 2)
    {
        RECT bar = rect;
        bar.left += 1;
        bar.right = bar.left + filled;
        bar.top += 1;
        bar.bottom -= 1;
        FillRoundRect(dc, bar, 4, fill, fill, 1);
    }
}

void DrawDivider(HDC dc, int x1, int y1, int x2, int y2)
{
    HPEN pen = CreatePen(PS_SOLID, 1, colors::BorderSoft);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawLineChart(HDC dc, const RECT& rect, const std::vector<ChartPoint>& points, HFONT font, float scale)
{
    FillRoundRect(dc, rect, 10, colors::Input, colors::BorderSoft, 1);
    RECT chart = rect;
    chart.left += Scale(44, scale);
    chart.right -= Scale(14, scale);
    chart.top += Scale(18, scale);
    chart.bottom -= Scale(22, scale);
    if (chart.right <= chart.left || chart.bottom <= chart.top) return;

    double maxConn = 1.0;
    double maxOps = 1.0;
    for (const auto& p : points)
    {
        maxConn = std::max(maxConn, p.connectionsPerSecond);
        maxOps = std::max(maxOps, p.operationsPerSecond);
    }
    double maxValue = std::max(maxConn, maxOps) * 1.15;

    for (int i = 0; i <= 4; ++i)
    {
        int y = chart.top + (chart.bottom - chart.top) * i / 4;
        DrawDivider(dc, chart.left, y, chart.right, y);
        wchar_t label[32]{};
        double value = maxValue * (4 - i) / 4.0;
        swprintf(label, 32, L"%.0f", value);
        RECT lr{ rect.left + Scale(4, scale), y - Scale(8, scale), chart.left - Scale(4, scale), y + Scale(9, scale) };
        DrawTextLine(dc, label, lr, colors::Dim, font, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (points.size() < 2)
    {
        RECT empty = chart;
        DrawTextLine(dc, L"Waiting for live samples...", empty, colors::Dim, font, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    auto drawSeries = [&](bool connections)
    {
        HPEN pen = CreatePen(PS_SOLID, Scale(2, scale), connections ? colors::Accent : colors::Success);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        bool started = false;
        POINT previous{};
        int count = static_cast<int>(points.size());
        for (int i = 0; i < count; ++i)
        {
            double value = connections ? points[i].connectionsPerSecond : points[i].operationsPerSecond;
            int x = chart.left + (chart.right - chart.left) * i / std::max(1, count - 1);
            int y = chart.bottom - static_cast<int>(std::lround((value / maxValue) * (chart.bottom - chart.top)));
            POINT current{ x, y };
            if (started) LineTo(dc, current.x, current.y);
            else { MoveToEx(dc, current.x, current.y, nullptr); started = true; }
            previous = current;
        }
        (void)previous;
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    };
    drawSeries(true);
    drawSeries(false);

    RECT legend{ chart.left, rect.top + Scale(4, scale), rect.right - Scale(8, scale), rect.top + Scale(22, scale) };
    DrawTextLine(dc, L"Connections/s", legend, colors::Accent, font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT legend2{ chart.left + Scale(130, scale), rect.top + Scale(4, scale), rect.right - Scale(8, scale), rect.top + Scale(22, scale) };
    DrawTextLine(dc, L"Operations/s", legend2, colors::Success, font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}
}
