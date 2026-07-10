#include "UiStyle.h"

#include "imgui.h"

namespace {
constexpr ImVec4 kAccent{0.26f, 0.52f, 0.96f, 1.0f};
constexpr ImVec4 kAccentHover{0.35f, 0.60f, 1.0f, 1.0f};
constexpr ImVec4 kAccentActive{0.18f, 0.42f, 0.82f, 1.0f};
constexpr ImVec4 kSectionTitle{0.55f, 0.78f, 1.0f, 1.0f};
constexpr ImVec4 kCardBg{0.16f, 0.16f, 0.18f, 1.0f};
constexpr ImVec4 kSidebarBg{0.11f, 0.11f, 0.12f, 1.0f};
constexpr float kFieldWidthScale = 0.72f;
constexpr float kUtmZoneFieldWidth = 45.0f;
constexpr float kCollapseBtnSize = 24.0f;
constexpr float kTitleFontSize = 28.0f;
constexpr float kAuthorFontSize = 15.0f;

ImFont* gTitleFont = nullptr;
ImFont* gAuthorFont = nullptr;
}

namespace UiStyle {

void apply(ImGuiStyle& style) {
    ImGui::StyleColorsDark(&style);

    style.WindowRounding = 10.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;

    style.WindowPadding = ImVec2(14.0f, 14.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.CellPadding = ImVec2(8.0f, 6.0f);
    style.ScrollbarSize = 14.0f;
    style.GrabMinSize = 12.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.94f, 0.94f, 0.96f, 1.0f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.55f, 0.55f, 0.58f, 1.0f);
    colors[ImGuiCol_WindowBg] = kSidebarBg;
    colors[ImGuiCol_ChildBg] = kCardBg;
    colors[ImGuiCol_PopupBg] = ImVec4(0.14f, 0.14f, 0.16f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.30f, 0.30f, 0.34f, 0.65f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.20f, 0.20f, 0.22f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.24f, 0.24f, 0.27f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.28f, 0.28f, 0.31f, 1.0f);
    colors[ImGuiCol_TitleBg] = kSidebarBg;
    colors[ImGuiCol_TitleBgActive] = kSidebarBg;
    colors[ImGuiCol_TitleBgCollapsed] = kSidebarBg;
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.13f, 0.13f, 0.14f, 1.0f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.11f, 0.11f, 0.12f, 0.5f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.35f, 0.35f, 0.38f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.42f, 0.42f, 0.46f, 1.0f);
    colors[ImGuiCol_ScrollbarGrabActive] = kAccent;
    colors[ImGuiCol_CheckMark] = kAccent;
    colors[ImGuiCol_SliderGrab] = kAccent;
    colors[ImGuiCol_SliderGrabActive] = kAccentActive;
    colors[ImGuiCol_Button] = ImVec4(0.22f, 0.22f, 0.25f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.28f, 0.28f, 0.32f, 1.0f);
    colors[ImGuiCol_ButtonActive] = kAccentActive;
    colors[ImGuiCol_Header] = ImVec4(0.22f, 0.22f, 0.26f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.28f, 0.28f, 0.34f, 1.0f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.20f, 0.36f, 0.62f, 1.0f);
    colors[ImGuiCol_Separator] = ImVec4(0.30f, 0.30f, 0.34f, 0.55f);
    colors[ImGuiCol_SeparatorHovered] = kAccentHover;
    colors[ImGuiCol_SeparatorActive] = kAccent;
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.35f, 0.35f, 0.38f, 0.4f);
    colors[ImGuiCol_ResizeGripHovered] = kAccentHover;
    colors[ImGuiCol_ResizeGripActive] = kAccent;
    colors[ImGuiCol_Tab] = ImVec4(0.18f, 0.18f, 0.20f, 1.0f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.28f, 0.28f, 0.32f, 1.0f);
    colors[ImGuiCol_TabActive] = ImVec4(0.22f, 0.36f, 0.58f, 1.0f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.26f, 0.52f, 0.96f, 0.35f);
}

bool loadSegoeFont(ImGuiIO& io, float sizePoints) {
    const char* fontPaths[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\SegoeUI.ttf"
    };
    const char* titleFontPaths[] = {
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\seguisb.ttf",
        "C:\\Windows\\Fonts\\seguibl.ttf"
    };

    const char* regularPath = nullptr;
    ImFont* regular = nullptr;
    for (const char* path : fontPaths) {
        if (ImFont* font = io.Fonts->AddFontFromFileTTF(path, sizePoints)) {
            io.FontDefault = font;
            regular = font;
            regularPath = path;
            break;
        }
    }

    for (const char* path : titleFontPaths) {
        if (ImFont* font = io.Fonts->AddFontFromFileTTF(path, kTitleFontSize)) {
            gTitleFont = font;
            break;
        }
    }
    if (!gTitleFont && regularPath) {
        gTitleFont = io.Fonts->AddFontFromFileTTF(regularPath, kTitleFontSize);
    }

    if (regularPath) {
        gAuthorFont = io.Fonts->AddFontFromFileTTF(regularPath, kAuthorFontSize);
    }

    return regular != nullptr;
}

float fieldWidth() {
    return ImGui::GetContentRegionAvail().x * kFieldWidthScale;
}

void fieldLabel(const char* text) {
    ImGui::TextDisabled("%s", text);
}

float narrowFieldWidth() {
    return kUtmZoneFieldWidth;
}

static bool collapseButton(bool expanded) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
    const bool clicked = ImGui::Button(expanded ? "-" : "+", ImVec2(kCollapseBtnSize, kCollapseBtnSize));
    ImGui::PopStyleVar(2);
    return clicked;
}

bool beginSection(const char* id, const char* title, bool& expanded, bool topSpacing) {
    if (topSpacing) {
        ImGui::Spacing();
    }
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::BeginChild(id, ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Border | ImGuiChildFlags_AutoResizeY);

    const float headerY = ImGui::GetCursorPosY();
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, kSectionTitle);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();

    const float btnX = ImGui::GetWindowContentRegionMax().x - kCollapseBtnSize;
    ImGui::SetCursorPos(ImVec2(btnX, headerY));
    if (collapseButton(expanded)) {
        expanded = !expanded;
    }

    ImGui::SetCursorPosY(headerY + kCollapseBtnSize + 6.0f);
    ImGui::Separator();

    if (!expanded) {
        return false;
    }

    ImGui::Spacing();
    return true;
}

void endSection() {
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void appTitle(const char* title, const char* version, const char* author) {
    ImGui::PushFont(gTitleFont ? gTitleFont : ImGui::GetFont());
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.98f, 1.0f));
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    ImGui::TextUnformatted(version);
    ImGui::PopStyleColor();
    ImGui::PopFont();

    if (author && author[0] != '\0') {
        ImGui::PushFont(gAuthorFont ? gAuthorFont : ImGui::GetFont());
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.55f, 0.58f, 1.0f));
        ImGui::TextUnformatted(author);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    ImGui::Spacing();
}

}
