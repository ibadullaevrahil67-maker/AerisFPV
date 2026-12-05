#pragma once
#include "imgui.h"
#include "theme.h"
#include "widgets.h"
#include "aeris_menu.h"

namespace menu
{
enum Page { Page_Aim, Page_Visuals, Page_Drone, Page_Movement, Page_Teleport, Page_Configs, Page_Settings, Page_COUNT };

struct NavItem
{
    unsigned icon;
    const char* label;
    const char* subs[3];
    int subCount;
};

struct State
{
    int page = Page_Aim;
    int sub[Page_COUNT] = {};
    double changedAt = -10.0;
    bool resetScroll = false;
};

extern State S;
extern const fpv::Json* settings;
extern const std::string* feedback;
extern const std::wstring* application_status;
extern std::vector<echo::MenuChange>* changes;

void SetLanguage(bool russian);
const char* Tr(const char* english, const char* russian);
void SetPage(int page, int sub = -1);
bool BeginColumns(const char* id, float left_weight = 0.5f);
void NextColumn();
void EndColumns();
void DrawAerisPage(int page, int sub);
bool CapturingKey();
bool CaptureKeyInput(int key, bool down);
bool BindingKeyBlocked(int key);
void CancelKeyCapture();
void RestartTransition();
} // namespace menu
