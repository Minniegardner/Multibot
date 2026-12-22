#pragma once

#include "../Components/Draw.hpp"
#include "../ViewModels/GuiState.hpp"

namespace gui
{
constexpr int kSidebarWidth = 210;
constexpr int kTopbarHeight = 64;

RECT ContentRect(const RECT& client, float scale);
RECT FieldWellRect(const FieldDef& field, const RECT& client, float scale);
RECT FieldEditRect(const FieldDef& field, const RECT& client, float scale);
void RenderGui(HDC dc, const RECT& client, float scale, const Fonts& fonts, UiState& state, std::vector<HitRegion>& hits);
}
