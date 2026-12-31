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
    static constexpr int kEyeOfEnder = 70; // ActorType::EyeOfEnder
    struct Track { float sx, sz, ex, ez; };
    std::unordered_set<const void*> mOld;
    std::unordered_map<const void*, Track> mTracks;
    int mTicksLeft = 0;
    bool mFirstScan = false;
    int mStatus = 0;

    void scan(bedrocktools::sdk::Actor* player) {
        if (mTicksLeft <= 0) return;
        const bedrocktools::sdk::NearbyActors nearby{player, {24.0f, 32.0f, 24.0f}, kEyeOfEnder};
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
    float hudPosX = 20.f, hudPosY = 200.f, mTextSize = 20.f;
    int mMenuLang = -1;
    float mButtonOpacity = 0.9f, mPanelOpacity = 0.65f;
    int mLang = 0, mNetherY = 25;
    bool mShowThrows = true;
    float mY = 0.f, mPitch = 0.f;

    const char* tr(const char* id, const char* en) const { return mLang == 1 ? en : id; }

    // Titik temu berbobot jarak, plus perkiraan galat (asumsi meleset sudut 0.05 derajat)
    std::string result() const {
        if (mThrows.size() < 2) return std::to_string(2 - mThrows.size()) + tr(" lemparan lagi", " more throw(s) needed");
        constexpr double kRad = 3.14159265358979 / 180.0, kSigma = 0.05 * kRad;
        double x = 0, z = 0, a = 0, b = 0, c = 0;
        for (int pass = 0; pass < 3; ++pass) {
            double d = 0, e = 0;
            a = b = c = 0;
            for (const auto& t : mThrows) {
                const double nx = std::cos(t.yaw * kRad), nz = std::sin(t.yaw * kRad);
                const double dist = pass == 0 ? 1000.0 : std::fmax(std::hypot(x - t.x, z - t.z), 50.0);
                const double w = 1.0 / (dist * dist), k = nx * t.x + nz * t.z;
                a += w * nx * nx; b += w * nx * nz; c += w * nz * nz;
                d += w * nx * k; e += w * nz * k;
            }
            const double det = a * c - b * b;
            if (det <= (a + c) * (a + c) * 1e-7) return tr("Sudut terlalu mirip, geser ke samping", "Angles too similar, move sideways");
            x = (c * d - b * e) / det;
            z = (a * e - b * d) / det;
        }
        bool inconsistent = false;
        for (const auto& t : mThrows) {
            const double sn = std::sin(t.yaw * kRad), cs = std::cos(t.yaw * kRad);
            const double along = (x - t.x) * -sn + (z - t.z) * cs;
            if (along <= 0) return tr("Garis berlawanan, reset lalu ulangi", "Lines diverge, reset and retry");
            const double side = std::fabs((x - t.x) * cs + (z - t.z) * sn);
            if (std::atan2(side, along) > 0.5 * kRad) inconsistent = true;
        }
        const double smallest = (a + c) / 2 - std::sqrt((a - c) * (a - c) / 4 + b * b);
        const double error = kSigma / std::sqrt(std::fmax(smallest, 1e-18));
        char out[96];
        std::snprintf(out, sizeof(out), "Overworld %.0f 0 %.0f\nNether %.0f %d %.0f", x, z, std::floor(x / 8), mNetherY, std::floor(z / 8));
        std::string text = out;
        std::snprintf(out, sizeof(out), "\n%s +-%.0f block", tr("Galat", "Error"), error);
        text += out;
        if (inconsistent) text += tr("\nLemparan tidak cocok, reset", "\nThrows disagree, reset");
        else if (error > 16) text += tr("\nGeser lebih jauh, lempar lagi", "\nMove further, throw again");
        else if (error <= 8) {
            std::snprintf(out, sizeof(out), "\n%s %.0f, %.0f", tr("Tangga kemungkinan", "Likely stairs"),
                          std::round((x - 4) / 16) * 16 + 4, std::round((z - 4) / 16) * 16 + 4);
            text += out;
        }
        return text;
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
        addButton(kButton, tr("Catat manual", "Manual record"), pin, pl::modmenu::ButtonBehavior::Hold, 0);
        addButton(kEyeButton, tr("Lacak Eye", "Track Eye"), eye, pl::modmenu::ButtonBehavior::Click, 1);
        addButton(kReset, tr("Ulang", "Reset"), reset, pl::modmenu::ButtonBehavior::Click, 2);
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
        pl::modmenu::submitHudEditorElements(moduleId, {});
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
            for (std::size_t from = 0, n = 0; from <= out.size(); ++n) {
                const auto to = std::min(out.find('\n', from), out.size());
                rows.push_back({out.substr(from, to - from), n == 0 ? 0xFFFFE866 : n == 1 ? 0xFFFF8A65 : 0xFFC6C6C6});
                from = to + 1;
            }
        }
        const float line = mTextSize * 1.35f, width = mTextSize * 18.f;
        const float height = line * rows.size() + 12.f, top = hudPosY, left = hudPosX;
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
        float y = top + 6.f + line / 2;
        for (const auto& row : rows) {
            PLModMenu_DrawCommand c{};
            c.type = PL_DRAW_TEXT;
            c.x = left + width / 2; c.y = y;
            c.w = c.h = 1.f;
            c.size = mTextSize;
            c.color = row.color;
            c.text = row.text;
            cmds.push_back(c);
            y += line;
        }
        submitDrawCommands(moduleId, cmds);

        pl::modmenu::HudEditorElement element;
        element.elementId = "bedrocktools.Stronghold.Panel";
        element.displayName = tr("Panel Stronghold", "Stronghold Panel");
        element.positionKeyX = "hudPosX";
        element.positionKeyY = "hudPosY";
        element.x = left;
        element.y = top;
        element.width = width;
        element.height = height;
        const std::vector<pl::modmenu::HudEditorElement> elements{element};
        pl::modmenu::submitHudEditorElements(moduleId, elements);
    }

    bool onMenuConfigChanged(std::string_view key, std::string_view value) override {
        std::lock_guard lock(mMutex);
        if (key == "manualXZYaw" || key == "Manual X Z Yaw") mManual = value;
        else if (key == "Tambah lemparan button" || key == "Add throw button") {
            Throw t{};
            if (std::sscanf(mManual.c_str(), "%lf %lf %lf", &t.x, &t.z, &t.yaw) == 3) mThrows.push_back(t);
        } else return false;
        return true;
    }

    void loadConfig(const nlohmann::json& j) override {
        const float oldOpacity = mButtonOpacity;
        auto read = [&](const char* id, const char* en, auto current) {
            return j.value(id, j.value(en, current));
        };
        hudPosX = j.value("hudPosX", hudPosX);
        hudPosY = j.value("hudPosY", hudPosY);
        mTextSize = std::fmax(read("Ukuran teks", "Text size", mTextSize), 12.f);
        mButtonOpacity = std::fmax(read("Opacity tombol", "Button opacity", mButtonOpacity), 0.15f);
        mPanelOpacity = read("Opacity panel", "Panel opacity", mPanelOpacity);
        mNetherY = read("Y Nether", "Nether Y", mNetherY);
        mShowThrows = read("Tampilkan lemparan", "Show throws", mShowThrows);
        const std::string lang = read("Bahasa (Language)", "Language", std::to_string(mLang));
        mLang = (lang == "English" || (!lang.empty() && lang[0] == '1')) ? 1 : 0;
        Module::loadConfig(j);
        if (enabled && oldOpacity != mButtonOpacity) showButtons();
    }

    void saveConfig(nlohmann::json& j) override {
        Module::saveConfig(j);
        if (mMenuLang < 0) mMenuLang = mLang;
        const bool en = mMenuLang == 1;
        j[en ? "Language" : "Bahasa (Language)"] = std::to_string(mLang) + ",Indonesia,English";
        j["hudPosX"] = hudPosX;
        j["hudPosY"] = hudPosY;
        j[en ? "Text size" : "Ukuran teks"] = mTextSize;
        j[en ? "Button opacity" : "Opacity tombol"] = mButtonOpacity;
        j[en ? "Panel opacity" : "Opacity panel"] = mPanelOpacity;
        j[en ? "Nether Y" : "Y Nether"] = mNetherY;
        j[en ? "Show throws" : "Tampilkan lemparan"] = mShowThrows;
        j["Manual X Z Yaw"] = "";
        j[en ? "Add throw button" : "Tambah lemparan button"] = false;
    }
};
