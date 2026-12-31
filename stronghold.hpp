#pragma once

#include "modules/Module.hpp"
#include "modules/ModuleRegistry.hpp"
#include <bedrocktools/events/EventBus.hpp>
#include <bedrocktools/sdk/world/Actor.hpp>
#include <pl/ModMenu.hpp>
#include "sdk/world/NearbyActors.hpp"
#include <algorithm>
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
    std::string mStatus = "Tap EYE lalu lempar";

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
        if (length < 6.0f) { mStatus = "Eye tidak terdeteksi, coba lagi"; return; }
        const double yaw = std::atan2(-(best.ex - best.sx), best.ez - best.sz) * 180.0 / 3.14159265358979;
        mThrows.push_back({best.sx, best.sz, yaw});
        mStatus = "Eye tercatat";
    }

    void showEyeButton() {
        static_cast<void>(pl::modmenu::ButtonBuilder(kEyeButton, "Lacak Eye")
            .moduleId(moduleId)
            .label("EYE")
            .behavior(pl::modmenu::ButtonBehavior::Click)
            .onEvent([this](std::string_view, pl::modmenu::ButtonEvent event, float) {
                if (event != pl::modmenu::ButtonEvent::Click) return;
                std::lock_guard lock(mMutex);
                mOld.clear();
                mTracks.clear();
                mFirstScan = true;
                mTicksLeft = 100;
                mStatus = "Menunggu, lempar sekarang";
            })
            .registerButton());
    }
    bool mHasPlayer = false;
    std::chrono::steady_clock::time_point mDown{};
    float hudPosX = 280.f, hudPosY = 200.f, mTextSize = 22.f;

    std::string result() const {
        if (mThrows.size() < 2) return "Butuh " + std::to_string(2 - mThrows.size()) + " lemparan lagi";
        double a = 0, b = 0, c = 0, d = 0, e = 0;
        for (const auto& t : mThrows) {
            double r = t.yaw * 3.14159265358979 / 180.0;
            double nx = std::cos(r), nz = std::sin(r), k = nx * t.x + nz * t.z;
            a += nx * nx; b += nx * nz; c += nz * nz; d += nx * k; e += nz * k;
        }
        double det = a * c - b * b;
        if (det < 0.000001) return "Sudut terlalu mirip, pindah lebih menyamping";
        double x = (c * d - b * e) / det, z = (a * e - b * d) / det;
        for (const auto& t : mThrows) {
            double r = t.yaw * 3.14159265358979 / 180.0;
            if ((x - t.x) * -std::sin(r) + (z - t.z) * std::cos(r) <= 0)
                return "Garis berlawanan arah, cek input";
        }
        char out[96];
        std::snprintf(out, sizeof(out), "Overworld %.0f %.0f | Nether %.0f %.0f", x, z, x / 8, z / 8);
        return out;
    }

    void showButton() {
        pl::modmenu::ButtonBuilder(kButton, "Stronghold")
            .moduleId(moduleId)
            .label("SH")
            .behavior(pl::modmenu::ButtonBehavior::Hold)
            .onEvent([this](std::string_view, pl::modmenu::ButtonEvent event, float) {
                std::lock_guard lock(mMutex);
                auto now = std::chrono::steady_clock::now();
                if (event == pl::modmenu::ButtonEvent::Down) mDown = now;
                if (event != pl::modmenu::ButtonEvent::Up) return;
                auto held = now - mDown;
                if (held >= std::chrono::milliseconds(1500)) mThrows.clear();
                else if (held >= std::chrono::milliseconds(500)) {
                    if (!mThrows.empty()) mThrows.pop_back();
                } else if (mHasPlayer) mThrows.push_back(mNow);
            })
            .registerButton();
    }

public:
    StrongholdModule() : Module("Stronghold", "Triangulasi stronghold dari lemparan Eye of Ender.") {}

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
            scan(event.player);
        });
    }

    void onEnable() override { showButton(); showEyeButton(); }
    void onDisable() override {
        pl::modmenu::unregisterButton(kButton);
        pl::modmenu::unregisterButton(kEyeButton);
        submitDrawCommands(moduleId, {});
    }

    void onFrame() override {
        if (!enabled) return;
        std::vector<std::string> lines;
        {
            std::lock_guard lock(mMutex);
            char now[96];
            std::snprintf(now, sizeof(now), "X %.1f  Z %.1f  Yaw %.2f", mNow.x, mNow.z, mNow.yaw);
            lines = {now, "Lemparan: " + std::to_string(mThrows.size()), result(), mStatus};
            for (std::size_t i = 0; i < mThrows.size(); ++i) {
                char row[96];
                std::snprintf(row, sizeof(row), "%zu) X %.1f  Z %.1f  Yaw %.2f", i + 1, mThrows[i].x, mThrows[i].z, mThrows[i].yaw);
                lines.emplace_back(row);
            }
        }
        std::vector<PLModMenu_DrawCommand> cmds;
        float y = hudPosY;
        for (const auto& line : lines) {
            PLModMenu_DrawCommand cmd{};
            cmd.type = PL_DRAW_TEXT;
            cmd.x = hudPosX;
            cmd.y = y;
            cmd.w = cmd.h = 1.f;
            cmd.color = 0xFFFFFFFF;
            cmd.size = mTextSize;
            cmd.text = line;
            cmds.push_back(cmd);
            y += mTextSize * 1.3f;
        }
        submitDrawCommands(moduleId, cmds);
    }

    bool onMenuConfigChanged(std::string_view key, std::string_view value) override {
        std::lock_guard lock(mMutex);
        if (key == "manualXZYaw") {
            mManual = value;
        } else if (key == "tambahButton") {
            Throw t{};
            if (std::sscanf(mManual.c_str(), "%lf %lf %lf", &t.x, &t.z, &t.yaw) == 3)
                mThrows.push_back(t);
        } else if (key == "resetButton") mThrows.clear();
        else return false;
        return true;
    }

    void loadConfig(const nlohmann::json& j) override {
        hudPosX = std::fmax(j.value("hudPosX", hudPosX), 280.f);
        hudPosY = j.value("hudPosY", hudPosY);
        mTextSize = j.value("textSize", mTextSize);
        Module::loadConfig(j);
    }

    void saveConfig(nlohmann::json& j) override {
        Module::saveConfig(j);
        j["hudPosX"] = hudPosX;
        j["hudPosY"] = hudPosY;
        j["textSize"] = mTextSize;
        j["manualXZYaw"] = "";
        j["resetButton"] = false;
        j["tambahButton"] = false;
    }
};
