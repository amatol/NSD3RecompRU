// Lua runs on the server. Game objects and source textures stay on the
// client. Only snapshots and user input cross into the overlay.
#include "script_hud.h"
#include "window.h"
#include "imgui.h"
#include "mods/localization.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace ScriptHUD {
namespace {
using Clock = std::chrono::steady_clock;
struct Rect { float x, y, right, bottom; };
std::mutex lockHUD;
HUDSnapshot latest, frame;
Clock::time_point updated;
std::vector<Rect> bounds;
std::vector<Panel> layout;
std::atomic<bool> requested{false};
Clock::time_point submitted;
struct Click { int index, power, pad; Clock::time_point time; };
Click click{}, held{};
bool Fresh()
{
    const auto now = Clock::now();
    return !layout.empty() && now - updated < std::chrono::milliseconds(500) &&
           now - submitted < std::chrono::milliseconds(500);
}

bool Listed(int index)
{
    for (const auto & panel : layout)
        for (const auto & item : panel.widgets)
            if (item.slot == index + 1) return true;
    return false;
}

void Meter(const Widget & widget)
{
    const char * name = widget.label;
    float value = widget.value, maxValue = widget.maximum;
    int color = widget.color;
    char label[128];
    snprintf(label, sizeof(label), "%.48s   %.0f / %.0f", name, value, maxValue);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, IM_COL32(color >> 16, (color >> 8) & 255, color & 255, 255));
    float width = 18 * ImGui::GetFontSize() + 5 * ImGui::GetStyle().ItemSpacing.x;
    ImGui::ProgressBar(maxValue > 0 ? value / maxValue : 0, ImVec2(width, 0), label);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", label);
}

std::map<int, HUDIcon> pendingIcons;
std::map<int, ImFontAtlasRectId> icons;

void UploadIcons()
{
    std::map<int, HUDIcon> pending;
    {
        std::lock_guard<std::mutex> guard(lockHUD);
        pending.swap(pendingIcons);
    }
    auto atlas = ImGui::GetIO().Fonts;
    for (const auto & entry : pending) {
        ImFontAtlasRect r;
        auto id = atlas->AddCustomRect(HUDIcon::Size, HUDIcon::Size, &r);
        if (id == ImFontAtlasRectId_Invalid) continue;
        for (int y = 0; y < HUDIcon::Size; ++y)
            memcpy(atlas->TexData->GetPixelsAt(r.x, r.y + y), entry.second.rgba[y], sizeof(entry.second.rgba[y]));
        atlas->TexData->UseColors = true;
        icons[entry.first] = id;
    }
}

// A full bar occupies 38 x 7.6 type units, with four units per skill.
constexpr float Pi = 3.14159265f;
constexpr ImU32 Brass = IM_COL32(162, 115, 63, 255);
constexpr ImU32 Light = IM_COL32(246, 213, 155, 255);
constexpr ImU32 Shadow = IM_COL32(12, 9, 9, 255);

float Unit()
{
    return std::min(ImGui::GetFontSize(), ImGui::GetIO().DisplaySize.x / 39);
}

ImVec2 Polar(ImVec2 c, float r, float a)
{
    return ImVec2(c.x + r * cosf(a), c.y + r * sinf(a));
}

void Gem(ImDrawList * d, ImVec2 c, float r)
{
    auto facet = [&](float scale, ImU32 color) {
        float w = r * scale;
        d->AddQuadFilled({c.x-w,c.y}, {c.x,c.y-w}, {c.x+w,c.y}, {c.x,c.y+w}, color);
    };
    facet(1.25f, Shadow);
    facet(1, Brass);
    facet(.68f, IM_COL32(113, 36, 15, 255));
    d->AddTriangleFilled({c.x-r*.55f,c.y}, {c.x,c.y-r*.55f}, {c.x+r*.55f,c.y}, Light);
}

void Globe(ImDrawList * d, ImVec2 c, float u, float value, float maximum, bool life)
{
    const float r = 2.65f*u;
    auto circle = [&](float radius, ImU32 color) { d->AddCircleFilled(c, r*radius, color, 80); };
    circle(1.23f, Shadow);
    circle(1.18f, Brass);
    circle(1.155f, IM_COL32(47, 37, 32, 255));
    for (int k = 0; k < 48; ++k) {
        float a = k * Pi / 24;
        d->AddLine(Polar(c, 1.08f*r, a), Polar(c, 1.15f*r, a), k%3 ? Shadow : Brass, u*.07f);
    }
    circle(1.07f, Light);
    circle(1.05f, Shadow);
    circle(1, IM_COL32(28, 24, 29, 255));
    float fraction = maximum > 0 ? std::clamp(value/maximum, 0.f, 1.f) : 0;
    float surface = c.y + (1 - 2*fraction) * r;
    if (fraction > 0) {
        d->PushClipRect({c.x-r, surface}, {c.x+r,c.y+r}, true);
        for (int k = 0; k < 32; ++k) {
            float t = k / 32.f;
            ImU32 color = life ? IM_COL32(int(58+170*t), int(4+20*t), int(12+22*t), 255)
                               : IM_COL32(int(5+16*t), int(24+119*t), int(65+187*t), 255);
            d->AddCircleFilled({c.x,c.y+r*t*.38f}, r*(1-t), color, 64);
        }
        float dx = 2*r*sqrtf(fraction*(1-fraction));
        d->AddLine({c.x-dx,surface+1}, {c.x+dx,surface+1}, IM_COL32(255,239,196,160), 2);
        d->PopClipRect();
    }
    d->PathArcTo(c, r*.88f, 3.62f, 5.24f, 32);
    d->PathStroke(IM_COL32(255,240,220,85), u*.12f);
    d->AddEllipseFilled({c.x-r*.42f,c.y-r*.65f}, {r*.24f,r*.075f}, IM_COL32(255,255,255,96), -.55f);
    char label[48];
    snprintf(label, sizeof(label), "%.0f", value);
    float width = ImGui::CalcTextSize(label).x;
    float scale = std::min(1.14f, 4*u/std::max(1.f,width));
    ImVec2 p(c.x-width*scale/2, c.y-ImGui::GetFontSize()*scale/2);
    d->AddText(ImGui::GetFont(), ImGui::GetFontSize()*scale, {p.x+1,p.y+2}, Shadow, label);
    d->AddText(ImGui::GetFont(), ImGui::GetFontSize()*scale, p, IM_COL32_WHITE, label);
    Gem(d, {c.x,c.y+1.13f*r}, .35f*u);
    if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect({c.x-r,c.y-r},{c.x+r,c.y+r}))
        ImGui::SetTooltip("%s   %.0f / %.0f", life ? D3UiLocalize("Life") : D3UiLocalize("Resource"), value, maximum);
}

void ActionFrame()
{
    ImVec2 p = ImGui::GetWindowPos();
    auto d = ImGui::GetWindowDrawList();
    float u = Unit();
    auto at = [&](float x, float y) { return ImVec2(p.x+x*u,p.y+y*u); };
    d->AddRectFilled(at(3,1.02f), at(35,7), Shadow, u*.45f);
    d->AddRect(at(3,1.14f), at(35,6.87f), Brass, u*.42f, .1f*u);
    d->AddRect(at(3,1.32f), at(35,6.68f), IM_COL32(90,69,50,255), u*.38f);
    d->AddRectFilledMultiColor(at(5,1.45f), at(33,6.55f), Brass, Brass, Shadow, Shadow);
    for (int side : {-1,1}) {
        for (int n = 0; n < 3; ++n) {
            auto a = at(19+side*(1.f+n),.96f);
            auto b = at(19+side*(7.f+n),.96f);
            auto tip = at(19+side*(.5f+n),.48f+.13f*n);
            d->AddTriangleFilled(a,b,tip,IM_COL32(80,55,32,255));
            d->AddLine(tip,b,Brass,1.3f);
        }
    }
    Gem(d, at(19,.81f), u*.55f);
    Globe(d, at(3.5f,3.8f), u, frame.life, frame.maxLife, true);
    Globe(d, at(34.5f,3.8f), u, frame.resource, frame.maxResource, false);
}

// Clear clockwise from twelve o'clock, leaving a shaded sector for time left.
void Sweep(ImDrawList * d, ImVec2 c, float r, float remaining)
{
    float start = Pi*1.5f - 2*Pi*std::clamp(remaining,0.f,1.f);
    int n = std::max(1, int(std::ceil((Pi*1.5f-start)*10)));
    ImVec2 edge = Polar(c,r,start);
    ImVec2 last = edge;
    auto flags = d->Flags;
    d->Flags &= ~ImDrawFlags_AAFill;
    for (int k = 1; k <= n; ++k) {
        ImVec2 next = Polar(c,r,start+(Pi*1.5f-start)*k/n);
        d->AddTriangleFilled(c,last,next,IM_COL32(0,0,0,173));
        last = next;
    }
    d->Flags = flags;
    d->PathArcTo(c,r,start,Pi*1.5f,n);
    d->PathStroke(Brass, 2.f);
    d->AddLine(c,edge,Light,1.5f);
    d->AddCircleFilled(edge,2.f,Light);
}


void Slot(int i, int position, bool actionBar, bool previousSlot)
{
    const auto & skill = frame.skills[i];
    if (actionBar) ImGui::SetCursorPos({(7.16f + 4 * position) * Unit(), 1.68f * Unit()});
    else if (previousSlot) ImGui::SameLine();
    const bool ready = frame.life > 0 && skill.power && !skill.disabled && skill.cooldown <= 0 && skill.pad >= 0;
    const float font = actionBar ? Unit() : ImGui::GetFontSize();
    const float size = (actionBar ? 3.68f : 3.f) * font;
    ImGui::PushID(position);
    // A press cannot transfer to a different assignment on mouse release.
    ImGui::PushID(i);
    ImGui::PushID(skill.power);
    ImGui::PushID(skill.pad);
    ImGui::PushID(ready || skill.active ? 1 : 0);
    bool pressed = ImGui::InvisibleButton("skill", ImVec2(size, size + font));
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    bool hover = ImGui::IsItemHovered();
    // A normal skill can be dragged into the world and released to aim.
    // Releasing over another widget cancels the drag.
    const bool outside = !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow |
                                                 ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const bool drop = outside && ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(0);
    if (ready && (skill.channel ? ImGui::IsItemActivated() : pressed || drop)) {
        std::lock_guard<std::mutex> guard(lockHUD);
        click = {i, skill.power, skill.pad, Clock::now()};
    }

    if (outside && ImGui::IsItemActive() && (ready || skill.active)) {
        auto fg = ImGui::GetForegroundDrawList();
        ImVec2 pos = ImGui::GetMousePos();
        fg->AddCircle(pos,font*.6f,Shadow,32,3.f);
        fg->AddCircle(pos,font*.6f,Light,32,1.5f);
        for (int j=0; j<4; ++j)
            fg->AddLine(Polar(pos,font*.4f,j*Pi/2),Polar(pos,font*.85f,j*Pi/2),Light,2.f);
    }
    auto draw = ImGui::GetWindowDrawList();
    auto p = ImGui::GetItemRectMin();
    auto end = ImGui::GetItemRectMax();
    draw->AddRectFilled(p, end, IM_COL32(20, 17, 15, 255), 4);
    if (actionBar) {
        draw->AddRect({p.x-2,p.y-2}, {end.x+2,end.y+2}, Shadow, 4, 3.f);
        draw->AddRectFilledMultiColor({p.x,p.y+size}, end, IM_COL32(55,42,32,255), IM_COL32(55,42,32,255), Shadow, Shadow);
    }
    auto atlas = ImGui::GetIO().Fonts;
    ImFontAtlasRect rect;
    auto found = icons.find(skill.power);
    if (found != icons.end() && atlas->GetCustomRect(found->second, &rect)) {
        draw->AddImage(atlas->TexRef, p, ImVec2(end.x, p.y + size), rect.uv0, rect.uv1,
                       ready || skill.active || skill.cooldown > 0 ? IM_COL32_WHITE : IM_COL32(110, 110, 110, 255));
    } else {
        char number[8];
        snprintf(number, sizeof(number), "%d", i + 1);
        draw->AddText(ImVec2(p.x + (size - ImGui::CalcTextSize(number).x)/2, p.y + font),
                      skill.power ? IM_COL32_WHITE : IM_COL32(115, 105, 95, 255), number);
    }
    if (skill.cooldown > 0) {
        ImVec2 center(p.x+size/2,p.y+size/2);
        Sweep(draw, center, size*.46f, skill.duration > 0 ? skill.cooldown/skill.duration : 1);
        char timer[24];
        snprintf(timer, sizeof(timer), "%.1f", std::ceil(skill.cooldown * 10) / 10);
        float textSize = std::min(font, (size - 6)*ImGui::GetFontSize()/ImGui::CalcTextSize(timer).x);
        float half = ImGui::CalcTextSize(timer).x * textSize / ImGui::GetFontSize() / 2;
        draw->AddRectFilled({center.x-half-2,center.y-textSize*.56f},{center.x+half+2,center.y+textSize*.56f},IM_COL32(0,0,0,190),4);
        draw->AddText(ImGui::GetFont(),textSize,{center.x-half,center.y-textSize/2},IM_COL32_WHITE,timer);
    }
    const char * keys = skill.label;
    const char * split = strstr(keys, ", ");
    if (!split) split = keys + strlen(keys);
    float textWidth = ImGui::CalcTextSize(keys, split).x;
    float scale = std::min(0.85f, (size - 4) / std::max(textWidth, 1.f));
    draw->AddText(ImGui::GetFont(), font * scale, ImVec2(p.x + (size - textWidth * scale)/2,
                  p.y + size + font * (1-scale)/2), IM_COL32(238, 211, 157, 255), keys, split);
    draw->AddRect(p, end, skill.active || (hover && ready) ? Light : Brass, 3, skill.active ? 3.f : 1.f);
    if (skill.active) {
        draw->AddRectFilled({p.x+2,p.y+size-3},{end.x-2,p.y+size},Light);
    }
    if (hover) {
        // Keep the tooltip clear of the countdown and neighboring keys.
        bool above = p.y > 4 * font;
        ImGui::SetNextWindowPos(ImVec2(p.x + size/2, above ? p.y - 6 : end.y + 6),
                                ImGuiCond_Always, ImVec2(0.5f, above ? 1.f : 0.f));
        ImGui::SetTooltip(D3UiLocalize("Slot %d   %s\n%s  |  %s"), i + 1, skill.power ? skill.name : D3UiLocalize("Empty"),
                          keys, !skill.power ? D3UiLocalize("Unassigned") : skill.cooldown > 0 ? D3UiLocalize("Cooling down") :
                          skill.active ? D3UiLocalize("Channeling") : ready ? (skill.channel ? D3UiLocalize("Hold to channel") : D3UiLocalize("Click to use")) : D3UiLocalize("Unavailable"));
    }
}
} // namespace

void Layout(std::vector<Panel> panels)
{
    std::lock_guard<std::mutex> guard(lockHUD);
    layout = std::move(panels);
    submitted = Clock::now();
    requested = !layout.empty();
    if (layout.empty())
    {
        bounds.clear();
        updated = {};
    }
    if (click.power && !Listed(click.index)) click = {};
    if (held.power && !Listed(held.index)) held = {};
}

bool Requested() { return requested.load(); }
void Cancel()
{
    std::lock_guard<std::mutex> guard(lockHUD);
    click = held = {};
    updated = {};
    bounds.clear();
}

void Release()
{
    std::lock_guard<std::mutex> guard(lockHUD);
    held = {};
    if (click.power && latest.skills[click.index].channel) click = {};
}

int HeldPad()
{
    std::lock_guard<std::mutex> guard(lockHUD);
    if (!Fresh()) held = {};
    return held.power ? held.pad : -1;
}

void Publish(const HUDSnapshot & hud)
{
    // Resolve new frames outside the mutex. The renderer only receives RGBA.
    static std::map<int, Clock::time_point> attempted;
    for (const auto & skill : hud.skills) {
        if (!skill.power) continue;
        auto it = attempted.find(skill.power);
        if (it == attempted.end() && attempted.size() >= 512) continue;
        if (it != attempted.end() && Clock::now() < it->second) continue;
        HUDIcon icon;
        bool loaded = ReadIcon(skill.power, icon);
        attempted[skill.power] = loaded ? Clock::time_point::max() : Clock::now() + std::chrono::seconds(2);
        if (loaded) {
            std::lock_guard<std::mutex> guard(lockHUD);
            pendingIcons.emplace(skill.power, icon);
        }
    }
    int tap = -1;
    std::unique_lock<std::mutex> guard(lockHUD);
    if (!Fresh()) click = held = {};
    if (held.power) {
        const auto & skill = hud.skills[held.index];
        if (!Listed(held.index) || hud.life <= 0 || skill.power != held.power || !skill.channel ||
            skill.pad != held.pad || (!skill.active && skill.disabled))
            held = {};
    }
    if (click.power) {
        const auto & skill = hud.skills[click.index];
        int pad = skill.pad;
        if (Listed(click.index) && hud.life > 0 && skill.power == click.power && skill.pad == click.pad && pad >= 0 &&
            !skill.disabled && skill.cooldown <= 0 && Clock::now() - click.time < std::chrono::milliseconds(250)) {
            if (skill.channel) held = click;
            else tap = pad;
            if (getenv("D3_HUD_TRACE")) fprintf(stderr, "hud: click %d %s pad %d\n", click.index + 1, skill.name, pad);
        }
        click = {};
    }
    if (getenv("D3_HUD_TRACE")) {
        for (int i = 0; i < 6; ++i) {
            const auto & skill = hud.skills[i];
            const auto & prev = latest.skills[i];
            if (skill.active != prev.active)
                fprintf(stderr, "hud: channel %s %s resource %.1f\n", skill.name, skill.active ? "start" : "stop", hud.resource);
            if (skill.power != prev.power || std::ceil(skill.cooldown) != std::ceil(prev.cooldown))
                fprintf(stderr, "hud: slot %d %s input %d cooldown %.2f disabled %d life %.0f duration %.2f\n",
                        i + 1, skill.name, skill.pad, skill.cooldown, skill.disabled, hud.life, skill.duration);
        }
    }
    static bool first = true;
    if (first && getenv("D3_HUD_TRACE")) {
        fprintf(stderr, "hud: live snapshot life %.0f/%.0f, resource %.0f/%.0f\n", hud.life, hud.maxLife, hud.resource, hud.maxResource);
        first = false;
    }
    latest = hud;
    updated = Clock::now();
    guard.unlock();
    if (tap >= 0) d3_pad_tap(tap, 85);
}

bool Hit(float x, float y)
{
    std::lock_guard<std::mutex> guard(lockHUD);
    if (!Fresh()) return false;
    for (auto r : bounds)
        if (x >= r.x && x < r.right && y >= r.y && y < r.bottom) return true;
    return false;
}

bool Visible()
{
    if (!Requested()) return false;
    std::lock_guard<std::mutex> guard(lockHUD);
    return Fresh();
}

void Draw()
{
    std::vector<Panel> panels;
    {
        std::lock_guard<std::mutex> guard(lockHUD);
        if (!Fresh()) return;
        panels = layout;
        frame = latest;
    }
    if (!ImGui::IsMouseDown(0)) Release();
    UploadIcons();
    std::vector<Rect> next;
    next.reserve(panels.size());
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    float y = display.y * 0.82f;
    for (const auto & panel : panels) {
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
        std::string title = panel.name + "###script." + panel.name;
        if (panel.actionBar) {
            title += ".bar";
            flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground;
            ImGui::SetNextWindowSize({38*Unit(),7.6f*Unit()});
            ImGui::SetNextWindowPos({display.x*.5f,display.y-Unit()*.55f}, ImGuiCond_FirstUseEver, {.5f,1});
        } else {
            flags |= ImGuiWindowFlags_AlwaysAutoResize;
            ImGui::SetNextWindowPos({display.x*.5f,y}, ImGuiCond_FirstUseEver, {.5f,.5f});
        }
        if (ImGui::Begin(title.c_str(), nullptr, flags)) {
            if (panel.actionBar) ActionFrame();
            int position = 0;
            bool previousSlot = false;
            for (const auto & item : panel.widgets) {
                if (item.slot) Slot(item.slot - 1, position, panel.actionBar, previousSlot);
                else Meter(item);
                previousSlot = item.slot != 0;
                ++position;
            }
            auto pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
            next.push_back({pos.x/display.x, pos.y/display.y, (pos.x+size.x)/display.x, (pos.y+size.y)/display.y});
            y -= size.y + 8;
        }
        ImGui::End();
    }
    std::lock_guard<std::mutex> guard(lockHUD);
    bounds.swap(next);
}
} // namespace ScriptHUD
