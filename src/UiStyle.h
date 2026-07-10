#pragma once

struct ImGuiIO;
struct ImGuiStyle;

namespace UiStyle {
void apply(ImGuiStyle& style);
bool loadSegoeFont(ImGuiIO& io, float sizePoints = 17.0f);
bool beginSection(const char* id, const char* title, bool& expanded, bool topSpacing = true);
void endSection();
void appTitle(const char* title, const char* version, const char* author = nullptr);
float fieldWidth();
float narrowFieldWidth();
void fieldLabel(const char* text);
}
