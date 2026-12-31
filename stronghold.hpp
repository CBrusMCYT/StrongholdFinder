#pragma once

#include "modules/Module.hpp"
#include "modules/ModuleRegistry.hpp"
#include <bedrocktools/events/EventBus.hpp>
#include <bedrocktools/sdk/world/Actor.hpp>
#include <pl/ModMenu.hpp>
#include "sdk/world/NearbyActors.hpp"
#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

class StrongholdModule : public Module {
    struct Throw { double x, z, yaw; };
    static constexpr const char* kReset = "bedrocktools.Stronghold.Reset";
    static constexpr const char* kButton = "bedrocktools.Stronghold.Button";
    std::mutex mMutex;
    std::vector<Throw> mThrows;
    Throw mNow{};
    std::string mManual;
    static constexpr const char* kEyeButton = "bedrocktools.Stronghold.Eye";
    static constexpr int kAllActors = 1;
    struct Track { float sx, sz, ex, ez; };
    std::unordered_set<const void*> mOld;
    std::unordered_map<const void*, Track> mTracks;
    int mTicksLeft = 0;
    bool mFirstScan = false;
    int mStatus = 0;

    void scan(bedrocktools::sdk::Actor* player) {
        if (mTicksLeft <= 0) return;
        const bedrocktools::sdk::NearbyActors nearby{player, {24.0f, 32.0f, 24.0f}, kAllActors};
        const auto me = player->position();
        for (const auto& entry : nearby.entries()) {
            auto* actor = entry.actor;
            if (!actor || actor == player) continue;
            if (mFirstScan) { mOld.insert(actor); continue; }
            if (mOld.count(actor)) continue;
            const auto pos = actor->position();
            auto it = mTracks.find(actor);
            if (it != mTracks.end()) { it->second.ex = pos.x; it->second.ez = pos.z; }
            else if (std::hypot(pos.x - me.x, pos.z - me.z) < 4.0f)
                mTracks.emplace(actor, Track{pos.x, pos.z, pos.x, pos.z});
        }
        mFirstScan = false;
        if (--mTicksLeft > 0) return;
        Track best{};
        float length = 0.0f;
        for (const auto& [ptr, t] : mTracks) {
            const float l = std::hypot(t.ex - t.sx, t.ez - t.sz);
            if (l > length) { length = l; best = t; }
        }
        if (length < 6.0f) { mStatus = 3; return; }
        const double yaw = std::atan2(-(best.ex - best.sx), best.ez - best.sz) * 180.0 / 3.14159265358979;
        mThrows.push_back({best.sx, best.sz, yaw});
        mStatus = 2;
    }

    bool mHasPlayer = false;
    std::chrono::steady_clock::time_point mDown{};
    float positionX = 240.f, positionY = 210.f, mTextSize = 20.f;
    float mButtonOpacity = 0.9f, mPanelOpacity = 0.65f;
    int mLang = 0, mNetherY = 25;
    bool mShowThrows = true;
    float mY = 0.f, mPitch = 0.f;

    const char* tr(const char* id, const char* en) const { return mLang == 1 ? en : id; }

    std::string result() const {
        if (mThrows.size() < 2) return std::to_string(2 - mThrows.size()) + tr(" lemparan lagi", " more throw(s)");
        double a = 0, b = 0, c = 0, d = 0, e = 0;
        for (const auto& t : mThrows) {
            double r = t.yaw * 3.14159265358979 / 180.0;
            double nx = std::cos(r), nz = std::sin(r), k = nx * t.x + nz * t.z;
            a += nx * nx; b += nx * nz; c += nz * nz; d += nx * k; e += nz * k;
        }
        double det = a * c - b * b;
        if (det < 0.000001) return tr("Sudut terlalu mirip, geser ke samping", "Angles too similar, move sideways");
        double x = (c * d - b * e) / det, z = (a * e - b * d) / det;
        for (const auto& t : mThrows) {
            double r = t.yaw * 3.14159265358979 / 180.0;
            if ((x - t.x) * -std::sin(r) + (z - t.z) * std::cos(r) <= 0)
                return tr("Garis berlawanan, cek input", "Lines diverge, check input");
        }
        char out[96];
        std::snprintf(out, sizeof(out), "Overworld %.0f 0 %.0f\nNether %.0f %d %.0f", x, z, std::floor(x / 8), mNetherY, std::floor(z / 8));
        return out;
    }

    std::string icon(const char* const (&glyph)[10], bool pressed) const {
        std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='72' height='72' viewBox='0 0 18 18' shape-rendering='crispEdges'>";
        auto rect = [&](int x, int y, int w, int h, const char* color) {
            char b[160];
            std::snprintf(b, sizeof(b), "<rect x='%d' y='%d' width='%d' height='%d' fill='%s' fill-opacity='%.2f'/>",
                          x, y, w, h, color, mButtonOpacity);
            svg += b;
        };
        const int o = pressed ? 1 : 0;
        rect(0, o, 18, 18 - o, "#1E1E1F");
        rect(1, 1 + o, 16, 16 - o, pressed ? "#8C8D90" : "#C6C6C6");
        rect(1, 1 + o, 16, 1, pressed ? "#B1B2B5" : "#FFFFFF");
        if (!pressed) rect(1, 15, 16, 2, "#58585A");
        for (int y = 0; y < 10; ++y)
            for (int x = 0; x < 10; ++x) {
                const char c = glyph[y][x];
                if (c == '.') continue;
                rect(4 + x, 3 + y + o, 1, 1, c == 'g' ? "#2E8B57" : c == 'l' ? "#8BE07A" : "#1E1E1F");
            }
        return svg + "</svg>";
    }

    void addButton(const char* id, const char* name, const char* const (&glyph)[10],
                   pl::modmenu::ButtonBehavior behavior, int action) {
        pl::modmenu::unregisterButton(id);
        static_cast<void>(pl::modmenu::ButtonBuilder(id, name)
            .moduleId(moduleId)
            .behavior(behavior)
            .styleColors(0x00000001, 0x00000001, 0x00000001)
            .svgIcon(icon(glyph, false))
            .activeSvgIcon(icon(glyph, true))
            .onEvent([this, action](std::string_view, pl::modmenu::ButtonEvent event, float) {
                press(action, event);
            })
            .registerButton());
    }

    void press(int action, pl::modmenu::ButtonEvent event) {
        using Event = pl::modmenu::ButtonEvent;
        std::lock_guard lock(mMutex);
        if (action == 0) {
            const auto now = std::chrono::steady_clock::now();
            if (event == Event::Down) mDown = now;
            if (event != Event::Up) return;
            if (now - mDown >= std::chrono::milliseconds(500)) {
                if (!mThrows.empty()) mThrows.pop_back();
            } else if (mHasPlayer) mThrows.push_back(mNow);
            return;
        }
        if (event != Event::Click) return;
        mOld.clear();
        mTracks.clear();
        if (action == 1) {
            mFirstScan = true;
            mTicksLeft = 100;
            mStatus = 1;
        } else {
            mThrows.clear();
            mTicksLeft = 0;
            mStatus = 0;
        }
    }

    void showButtons() {
        static const char* const pin[10] = {"...####...", "..#llll#..", ".#llggll#.", ".#lg##gl#.", ".#llggll#.",
                                            "..#llll#..", "...#ll#...", "....##....", "..........", "..######.."};
        static const char* const eye[10] = {"..........", "...####...", ".##llll##.", "#llg##gll#", "#lgg##ggl#",
                                            "#llg##gll#", ".##llll##.", "...####...", "..........", ".........."};
        static const char* const reset[10] = {".#######..", ".##....##.", ".##....##.", ".##....##.", ".#######..",
                                              ".##.##....", ".##..##...", ".##...##..", ".##....##.", ".........."};
        addButton(kButton, "SH (manual)", pin, pl::modmenu::ButtonBehavior::Hold, 0);
        addButton(kEyeButton, "Eye", eye, pl::modmenu::ButtonBehavior::Click, 1);
        addButton(kReset, "Reset", reset, pl::modmenu::ButtonBehavior::Click, 2);
    }

public:
    StrongholdModule() : Module("Stronghold", "Cari stronghold dari Eye of Ender / Locate strongholds from Eye of Ender.") {}

    void onInit() override {
        bedrocktools::sdk::NearbyActors::initialize();
        bedrocktools::events::bus().subscribe<bedrocktools::events::LocalPlayerTickEvent>([this](auto& event) {
            if (!event.player) return;
            auto pos = event.player->position();
            auto rot = event.player->rotation();
            if (!std::isfinite(rot.y)) return;
            std::lock_guard lock(mMutex);
            mNow = {pos.x, pos.z, std::remainder(rot.y, 360.0f)};
            mHasPlayer = true;
            mY = pos.y;
            mPitch = rot.x;
            scan(event.player);
        });
    }

    void onEnable() override { showButtons(); }
    void onDisable() override {
        pl::modmenu::unregisterButton(kButton);
        pl::modmenu::unregisterButton(kEyeButton);
        pl::modmenu::unregisterButton(kReset);
        submitDrawCommands(moduleId, {});
    }

    void onFrame() override {
        if (!enabled) return;
        struct Row { std::string text; std::uint32_t color; };
        std::vector<Row> rows;
        {
            std::lock_guard lock(mMutex);
            char b[96];
            rows.push_back({"STRONGHOLD FINDER", 0xFF8BE07A});
            std::snprintf(b, sizeof(b), "XYZ %.1f / %.1f / %.1f", mNow.x, mY, mNow.z);
            rows.push_back({b, 0xFFFFFFFF});
            std::snprintf(b, sizeof(b), "Yaw %.2f   Pitch %.2f", mNow.yaw, mPitch);
            rows.push_back({b, 0xFFFFFFFF});
            const char* status[] = {tr("Tap EYE lalu lempar", "Tap EYE, then throw"), tr("Lempar sekarang...", "Throw now..."),
                                    tr("Eye tercatat", "Eye recorded"), tr("Eye tidak terdeteksi", "Eye not detected")};
            rows.push_back({status[mStatus], 0xFFC6C6C6});
            rows.push_back({tr("Lemparan: ", "Throws: ") + std::to_string(mThrows.size()), 0xFFC6C6C6});
            if (mShowThrows) {
                const std::size_t first = mThrows.size() > 3 ? mThrows.size() - 3 : 0;
                for (std::size_t i = first; i < mThrows.size(); ++i) {
                    std::snprintf(b, sizeof(b), "%zu) %.1f, %.1f  yaw %.2f", i + 1, mThrows[i].x, mThrows[i].z, mThrows[i].yaw);
                    rows.push_back({b, 0xFF9A9A9A});
                }
            }
            const std::string out = result();
            const auto split = out.find('\n');
            rows.push_back({out.substr(0, split), 0xFFFFE866});
            if (split != std::string::npos) rows.push_back({out.substr(split + 1), 0xFFFF8A65});
        }
        const float line = mTextSize * 1.35f, width = mTextSize * 18.f;
        const float height = line * rows.size() + 12.f, top = positionY - line / 2 - 6.f;
        const float left = positionX - width / 2;
        const auto alpha = static_cast<std::uint32_t>(mPanelOpacity * 255) << 24;
        std::vector<PLModMenu_DrawCommand> cmds;
        auto box = [&](float x, float y, float w, float h, std::uint32_t color) {
            PLModMenu_DrawCommand c{};
            c.type = PL_DRAW_RECT_FILLED;
            c.x = x; c.y = y; c.w = w; c.h = h;
            c.color = color;
            cmds.push_back(c);
        };
        box(left - 3, top - 3, width + 6, height + 6, alpha | 0x1E1E1F);
        box(left, top, width, height, alpha | 0x48494A);
        box(left, top, width, line + 3, alpha | 0x313233);
        float y = positionY;
        for (const auto& row : rows) {
            PLModMenu_DrawCommand c{};
            c.type = PL_DRAW_TEXT;
            c.x = positionX; c.y = y;
            c.w = c.h = 1.f;
            c.size = mTextSize;
            c.color = row.color;
            c.text = row.text;
            cmds.push_back(c);
            y += line;
        }
        submitDrawCommands(moduleId, cmds);
    }

    bool onMenuConfigChanged(std::string_view key, std::string_view value) override {
        std::lock_guard lock(mMutex);
        if (key == "manualXZYaw") mManual = value;
        else if (key == "tambahButton") {
            Throw t{};
            if (std::sscanf(mManual.c_str(), "%lf %lf %lf", &t.x, &t.z, &t.yaw) == 3) mThrows.push_back(t);
        } else return false;
        return true;
    }

    void loadConfig(const nlohmann::json& j) override {
        const float oldOpacity = mButtonOpacity;
        positionX = j.value("positionX", positionX);
        positionY = j.value("positionY", positionY);
        mTextSize = std::fmax(j.value("textSize", mTextSize), 12.f);
        mButtonOpacity = std::fmax(j.value("buttonOpacity", mButtonOpacity), 0.15f);
        mPanelOpacity = j.value("panelOpacity", mPanelOpacity);
        mNetherY = j.value("netherY", mNetherY);
        mShowThrows = j.value("showThrows", mShowThrows);
        const std::string lang = j.value("language", std::to_string(mLang));
        mLang = (lang == "English" || (!lang.empty() && lang[0] == '1')) ? 1 : 0;
        Module::loadConfig(j);
        if (enabled && oldOpacity != mButtonOpacity) showButtons();
    }

    void saveConfig(nlohmann::json& j) override {
        Module::saveConfig(j);
        j["language"] = std::to_string(mLang) + ",Indonesia,English";
        j["positionX"] = positionX;
        j["positionY"] = positionY;
        j["textSize"] = mTextSize;
        j["buttonOpacity"] = mButtonOpacity;
        j["panelOpacity"] = mPanelOpacity;
        j["netherY"] = mNetherY;
        j["showThrows"] = mShowThrows;
        j["manualXZYaw"] = "";
        j["tambahButton"] = false;
    }
};
