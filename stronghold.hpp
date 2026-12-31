#pragma once

#include "modules/Module.hpp"
#include "modules/ModuleRegistry.hpp"
#include <bedrocktools/events/EventBus.hpp>
#include <bedrocktools/sdk/world/Actor.hpp>
#include <pl/ModMenu.hpp>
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
    bool mHasPlayer = false;
    std::chrono::steady_clock::time_point mDown{};
    float hudPosX = 40.f, hudPosY = 200.f, mTextSize = 22.f;

    std::string result() const {
        if (mThrows.size() < 2) return "Butuh " + std::to_string(2 - mThrows.size()) + " lemparan lagi";
        double a = 0, b = 0, c = 0, d = 0, e = 0;
        for (const auto& t : mThrows) {
            double r = t.yaw * 3.14159265358979 / 180.0;
            double nx = std::cos(r), nz = std::sin(r), k = nx * t.x + nz * t.z;
            a += nx * nx; b += nx * nz; c += nz * nz; d += nx * k; e += nz * k;
        }
        double det = a * c - b * b;
        if (det < 0.001) return "Sudut terlalu mirip, pindah lebih menyamping";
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
        bedrocktools::events::bus().subscribe<bedrocktools::events::LocalPlayerTickEvent>([this](auto& event) {
            if (!event.player) return;
            auto pos = event.player->position();
            auto rot = event.player->rotation();
            if (!std::isfinite(rot.y)) return;
            std::lock_guard lock(mMutex);
            mNow = {pos.x, pos.z, std::remainder(rot.y, 360.0f)};
            mHasPlayer = true;
        });
    }

    void onEnable() override { showButton(); }
    void onDisable() override {
        pl::modmenu::unregisterButton(kButton);
        submitDrawCommands(moduleId, {});
    }

    void onFrame() override {
        if (!enabled) return;
        std::vector<std::string> lines;
        {
            std::lock_guard lock(mMutex);
            char now[96];
            std::snprintf(now, sizeof(now), "X %.1f  Z %.1f  Yaw %.2f", mNow.x, mNow.z, mNow.yaw);
            lines = {now, "Lemparan: " + std::to_string(mThrows.size()), result()};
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
        hudPosX = j.value("hudPosX", hudPosX);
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
