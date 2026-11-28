#include "nexiondeath.h"

#include "../main.h"
#include "../game/RW/RenderWare.h"
#include "../game/game.h"
#include "../game/Camera.h"
#include "../game/playerped.h"
#include "../net/netgame.h"
#include "../net/playerpool.h"
#include "../net/localplayer.h"
#include "../vendor/imgui/imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

extern CGame* pGame;
extern CNetGame* pNetGame;

namespace
{
    // The GM (GmNexion/gamemodes/GM.pwn) revives the player 3 seconds after death
    // (OnPlayerDeath -> SetTimerEx("RespawnPlayer", 3000)). The screen countdown
    // follows this time so the player sees the revival coming.
    constexpr uint32_t kDeathRespawnMs = 3000;

    // Faint sprite (dizzy duck 3D) — RGBA 1024x1024 image with transparent
    // background, copied to SAMP/death/death_monkey.rgba (the filename is kept
    // for compatibility, but the content is the current sprite).
    constexpr int kMonkeyTextureWidth = 1024;
    constexpr int kMonkeyTextureHeight = 1024;

    // Highlight blue of the death screen (DeepSkyBlue #00BFFF = 0, 191, 255).
    constexpr unsigned char kAccentR = 0;
    constexpr unsigned char kAccentG = 191;
    constexpr unsigned char kAccentB = 255;

    uint32_t g_deathStartTick = 0;
    bool g_deathActive = false;
    bool g_respawnRequested = false;
    bool g_hasKiller = false;
    char g_reasonText[96] = {0};
    char g_killerName[32] = {0};

    // Faint sprite texture loaded on demand from storage (SAMP/death), in the
    // same RenderWare pipeline used by HUD buttons (nexioncontrols.cpp).
    RwTexture* g_monkeyTexture = nullptr;
    uint32_t g_monkeyNextAttempt = 0;

    // Fixed death camera: from above the player (classic look), looking straight
    // down, at a comfortable height (zoom) so it isn't glued to the fallen body.
    // The pose is calculated in LockCamera — static, no orbit/sway.

    // Last displaySize/scale used in drawing — the touch hit-test uses the same.
    ImVec2 g_lastDisplaySize(0.0f, 0.0f);
    float g_lastScale = 1.0f;

    // Regions of the "Respawn" and "Call rescue" buttons (touch).
    ImVec2 g_renascerMin(0.0f, 0.0f);
    ImVec2 g_renascerMax(0.0f, 0.0f);
    ImVec2 g_resgateMin(0.0f, 0.0f);
    ImVec2 g_resgateMax(0.0f, 0.0f);

    // Maps the SA-MP death reason byte (FindDeathReasonAndResponsiblePlayer)
    // to the weapon/cause name in English.
    const char* DeathReasonName(uint8_t reason)
    {
        switch (reason)
        {
            case 0: return "Fists";
            case 1: return "Brass Knuckles";
            case 2: return "Golf Club";
            case 3: return "Nightstick";
            case 4: return "Knife";
            case 5: return "Baseball Bat";
            case 6: return "Shovel";
            case 7: return "Pool Cue";
            case 8: return "Katana";
            case 9: return "Chainsaw";
            case 10:
            case 11: return "Dildo";
            case 12:
            case 13: return "Vibrator";
            case 14: return "Flowers";
            case 15: return "Cane";
            case 16: return "Grenade";
            case 17: return "Tear Gas";
            case 18: return "Molotov Cocktail";
            case 22: return "Colt 45";
            case 23: return "Silenced Pistol";
            case 24: return "Desert Eagle";
            case 25: return "Shotgun";
            case 26: return "Sawed-off Shotgun";
            case 27: return "SPAS-12 Shotgun";
            case 28: return "Micro Uzi";
            case 29: return "MP5";
            case 30: return "AK-47";
            case 31: return "M4";
            case 32: return "Tec-9";
            case 33: return "Rifle";
            case 34: return "Sniper";
            case 35: return "Rocket Launcher";
            case 36: return "Homing Missile";
            case 37: return "Flamethrower";
            case 38: return "Minigun";
            case 39: return "Explosive";
            case 40: return "Detonator";
            case 41: return "Spray";
            case 42: return "Fire Extinguisher";
            case 43: return "Camera";
            case 44: return "Night Vision";
            case 45: return "Infrared";
            case 46: return "Parachute";
            case 49: return "Vehicle";
            case 50: return "Run Over";
            case 51: return "Explosion";
            case 52: return "Drive-by";
            case 53: return "Drowning";
            case 54: return "Fall";
            default: return "Unknown";
        }
    }

    bool EnsureMonkeyTexture()
    {
        if (g_monkeyTexture) return true;

        const uint32_t now = GetTickCount();
        if (now < g_monkeyNextAttempt) return false;
        g_monkeyNextAttempt = now + 2500;

        if (!g_pszStorage || !RwImageCreate || !RwImageAllocatePixels || !RwImageDestroy ||
            !RwRasterCreate || !RwRasterSetFromImage || !RwRasterDestroy || !RwTextureCreate)
            return false;

        char path[512]{};
        std::snprintf(path, sizeof(path), "%sSAMP/death/death_monkey.rgba", g_pszStorage);
        std::FILE* file = std::fopen(path, "rb");
        if (!file)
        {
            FLog("NexionDeath: missing asset: %s", path);
            return false;
        }

        RwImage* image = RwImageCreate(kMonkeyTextureWidth, kMonkeyTextureHeight, 32);
        if (!image || !RwImageAllocatePixels(image) || !image->cpPixels)
        {
            if (image) RwImageDestroy(image);
            std::fclose(file);
            return false;
        }

        bool ok = true;
        const size_t rowBytes = static_cast<size_t>(kMonkeyTextureWidth) * 4;
        for (int row = 0; row < kMonkeyTextureHeight; ++row)
        {
            uint8_t* pixels = image->cpPixels + static_cast<size_t>(row) * image->stride;
            if (std::fread(pixels, 1, rowBytes, file) != rowBytes)
            {
                ok = false;
                break;
            }
        }
        std::fclose(file);

        if (!ok)
        {
            RwImageDestroy(image);
            FLog("NexionDeath: incomplete asset: %s", path);
            return false;
        }

        RwRaster* raster = RwRasterCreate(kMonkeyTextureWidth, kMonkeyTextureHeight, 32,
                                           rwRASTERFORMAT8888 | rwRASTERTYPETEXTURE);
        if (!raster || !RwRasterSetFromImage(raster, image))
        {
            if (raster && RwRasterDestroy) RwRasterDestroy(raster);
            RwImageDestroy(image);
            return false;
        }
        RwImageDestroy(image);

        g_monkeyTexture = RwTextureCreate(raster);
        if (!g_monkeyTexture)
        {
            if (RwRasterDestroy) RwRasterDestroy(raster);
            return false;
        }

        RwTextureSetFilterMode(g_monkeyTexture, rwFILTERLINEAR);
        FLog("NexionDeath: monkey texture loaded");
        return true;
    }

    ImVec2 TextSize(const char* text, float fontSize)
    {
        ImFont* font = ImGui::GetFont();
        if (!font || !text) return ImVec2(0.0f, 0.0f);
        return font->CalcTextSizeA(fontSize, 10000.0f, 0.0f, text);
    }

    void DrawCentered(ImDrawList* draw, const ImVec2& center, const char* text, float fontSize, ImU32 color)
    {
        const ImVec2 size = TextSize(text, fontSize);
        draw->AddText(ImGui::GetFont(), fontSize,
                      ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f), color, text);
    }

    // Heartbeat line (ECG) that flanks the "FAINTED" title.
    void DrawHeartbeat(ImDrawList* draw, const ImVec2& origin, float width, float height,
                       float thickness, ImU32 color, bool mirror)
    {
        ImVec2 points[8];
        points[0] = ImVec2(0.00f, 0.50f);
        points[1] = ImVec2(0.30f, 0.50f);
        points[2] = ImVec2(0.36f, 0.40f);
        points[3] = ImVec2(0.46f, 0.10f);   // peak upwards
        points[4] = ImVec2(0.54f, 0.90f);   // peak downwards
        points[5] = ImVec2(0.62f, 0.42f);
        points[6] = ImVec2(0.68f, 0.50f);
        points[7] = ImVec2(1.00f, 0.50f);

        for (int i = 0; i < 8; ++i)
        {
            const float px = mirror ? 1.0f - points[i].x : points[i].x;
            points[i] = ImVec2(origin.x + px * width, origin.y + points[i].y * height);
        }
        draw->AddPolyline(points, 8, color, 0, thickness);
    }

    // Clock icon (circle + 12h and 3h hands).
    void DrawClockIcon(ImDrawList* draw, const ImVec2& center, float size, ImU32 color, float thickness)
    {
        draw->AddCircle(center, size * 0.5f, color, 24, thickness);
        draw->AddLine(center, ImVec2(center.x, center.y - size * 0.28f), color, thickness);
        draw->AddLine(center, ImVec2(center.x + size * 0.24f, center.y), color, thickness);
    }

    // Person icon (head + shoulders) used before "Killed by:".
    void DrawUserIcon(ImDrawList* draw, const ImVec2& center, float size, ImU32 color, float thickness)
    {
        // Head: circle.
        draw->AddCircle(ImVec2(center.x, center.y - size * 0.40f), size * 0.20f, color, 24, thickness);

        // Shoulders: simplified arc using PathArcTo (1 call instead of 18 lines).
        const float domeRadius = size * 0.46f;
        const float domeCenterY = center.y + size * 0.26f;
        const float rx = domeRadius;
        const float ry = domeRadius * 0.7f;
        // Draws the semi-arc (shoulders) with 10 segments.
        constexpr int kDomeSegments = 10;
        const float kPi = 3.14159265f;
        for (int i = 0; i < kDomeSegments; ++i)
        {
            const float a0 = kPi + kPi * static_cast<float>(i) / static_cast<float>(kDomeSegments);
            const float a1 = kPi + kPi * static_cast<float>(i + 1) / static_cast<float>(kDomeSegments);
            const ImVec2 p0(center.x + std::cos(a0) * rx, domeCenterY + std::sin(a0) * ry);
            const ImVec2 p1(center.x + std::cos(a1) * rx, domeCenterY + std::sin(a1) * ry);
            draw->AddLine(p0, p1, color, thickness);
        }
    }

    // Reload/respawn icon (circular arc with arrow), used in the "Respawn" button.
    void DrawRefreshIcon(ImDrawList* draw, const ImVec2& center, float size, ImU32 color, float thickness)
    {
        const float radius = size * 0.5f;
        const int segments = 20;
        const float start = -3.14159265f * 0.5f;   // top
        const float sweep = 3.14159265f * 1.7f;    // ~306° clockwise
        ImVec2 last;
        for (int i = 0; i <= segments; ++i)
        {
            const float a = start + sweep * i / segments;
            const ImVec2 point(center.x + std::cos(a) * radius, center.y + std::sin(a) * radius);
            if (i > 0) draw->AddLine(last, point, color, thickness);
            last = point;
        }

        // Arrow at the end of the arc.
        const float tipAngle = start + sweep;
        const ImVec2 tip(center.x + std::cos(tipAngle) * radius, center.y + std::sin(tipAngle) * radius);
        const float tang = tipAngle + 3.14159265f * 0.5f;
        const ImVec2 dir(std::cos(tang), std::sin(tang));
        const ImVec2 perp(-dir.y, dir.x);
        const float arrowLen = size * 0.18f;
        draw->AddLine(tip, tip - dir * arrowLen + perp * arrowLen * 0.5f, color, thickness);
        draw->AddLine(tip, tip - dir * arrowLen - perp * arrowLen * 0.5f, color, thickness);
    }

    // Phone icon (earpiece + mouthpiece + arc), used in "Call rescue".
    void DrawPhoneIcon(ImDrawList* draw, const ImVec2& center, float size, ImU32 color, float thickness)
    {
        const float r = size * 0.5f;
        draw->AddCircle(ImVec2(center.x - r * 0.40f, center.y - r * 0.28f), r * 0.15f, color, 16, thickness);
        draw->AddCircle(ImVec2(center.x + r * 0.40f, center.y + r * 0.28f), r * 0.15f, color, 16, thickness);

        const float arcRadius = r * 0.80f;
        const int segments = 14;
        const float startAngle = 3.14159265f * 1.04f;
        const float sweep = 3.14159265f * 0.92f;
        for (int i = 0; i < segments; ++i)
        {
            const float a0 = startAngle + i * sweep / segments;
            const float a1 = startAngle + (i + 1) * sweep / segments;
            const ImVec2 p0(center.x + std::cos(a0) * arcRadius, center.y + std::sin(a0) * arcRadius);
            const ImVec2 p1(center.x + std::cos(a1) * arcRadius, center.y + std::sin(a1) * arcRadius);
            draw->AddLine(p0, p1, color, thickness);
        }
    }

    // Procedural fallback in case the sprite texture hasn't loaded yet.
    void DrawMonkeyFallback(ImDrawList* draw, const ImVec2& center, float size, ImU32 accent, ImU32 dark)
    {
        draw->AddCircleFilled(center, size * 0.5f, accent, 48);
        const float eyeY = center.y - size * 0.06f;
        draw->AddCircleFilled(ImVec2(center.x - size * 0.18f, eyeY), size * 0.105f, dark, 24);
        draw->AddCircleFilled(ImVec2(center.x + size * 0.18f, eyeY), size * 0.105f, dark, 24);

        const float jawW = size * 0.40f;
        const float jawH = size * 0.14f;
        const float jawY = center.y + size * 0.20f;
        draw->AddRectFilled(ImVec2(center.x - jawW * 0.5f, jawY),
                            ImVec2(center.x + jawW * 0.5f, jawY + jawH), dark, size * 0.06f);
        const float toothThickness = std::max(1.0f, size * 0.025f);
        for (int i = -1; i <= 1; ++i)
        {
            const float tx = center.x + i * jawW * 0.26f;
            draw->AddLine(ImVec2(tx, jawY), ImVec2(tx, jawY + jawH), accent, toothThickness);
        }
    }

}

namespace NexionDeath
{
    void OnPlayerDied()
    {
        if (g_deathActive) return;
        g_deathActive = true;
        g_deathStartTick = GetTickCount();

        // Captures the reason/killer at the moment of death. FindPlayerPed is safe
        // here because OnPlayerDied is only called inside the game (CLocalPlayer::Process).
        CPlayerPed* ped = pGame ? pGame->FindPlayerPed() : nullptr;
        if (ped)
        {
            uint16_t killer = INVALID_PLAYER_ID;
            const uint8_t reason = ped->FindDeathReasonAndResponsiblePlayer(&killer);
            if (killer != INVALID_PLAYER_ID && pNetGame && pNetGame->GetPlayerPool())
            {
                const char* name = pNetGame->GetPlayerPool()->GetPlayerName(killer);
                if (name && name[0])
                {
                    snprintf(g_killerName, sizeof(g_killerName), "%s", name);
                    g_hasKiller = true;
                }
            }
            snprintf(g_reasonText, sizeof(g_reasonText), "%s", DeathReasonName(reason));
        }
    }

    void LockCamera()
    {
        if (!g_deathActive) return;

        CPlayerPed* ped = pGame ? pGame->FindPlayerPed() : nullptr;
        if (!ped || !ped->m_pPed) return;

        // Fixed death camera: from above the player (classic look), looking
        // at the fallen body, at a comfortable height (zoom). The pose is written
        // at all points the render uses (CCam, CCamera matrix and RwCamera frame)
        // with a RIGHT-HANDED orthonormal basis (right x up = at). A mirrored
        // basis (left-handed, right x up = -at) flips the image and makes the
        // view appear "upside down".
        const CVector pos = ped->m_pPed->GetPosition();
        const float camHeight = 8.0f;
        const CVector source(pos.x, pos.y, pos.z + camHeight);
        const CVector right(-1.0f, 0.0f, 0.0f);
        const CVector up(0.0f, 1.0f, 0.0f);
        const CVector at(0.0f, 0.0f, -1.0f);   // view direction: downwards

        CCamera& TheCamera = *reinterpret_cast<CCamera*>(g_libGTASA + (VER_x32 ? 0x00951FA8 : 0xBBA8D0));
        CMatrix& mat = TheCamera.m_mCameraMatrix;

        // 1) Active camera (CCam): fixed mode + fixed values, in case the game rereads from here.
        CCam& cam = TheCamera.GetActiveCamera();
        cam.m_nMode = MODE_FIXED;
        cam.Source = source;
        cam.Front  = at;
        cam.Up     = up;

        // 2) CCamera matrix (the one used in render calculation).
        mat.m_right   = right;
        mat.m_forward = up;
        mat.m_up      = at;
        mat.m_pos     = source;

        // 3) RwCamera frame — the final render view (modelling and ltm).
        if (TheCamera.m_pRwCamera)
        {
            RwFrame* frame = RwCameraGetFrame(TheCamera.m_pRwCamera);
            if (frame)
            {
                frame->modelling.right = right;
                frame->modelling.up    = up;
                frame->modelling.at    = at;
                frame->modelling.pos   = source;
                frame->ltm.right = right;
                frame->ltm.up    = up;
                frame->ltm.at    = at;
                frame->ltm.pos   = source;
            }
        }
    }

    bool IsPlayerDead()
    {
        // The screen is active from the moment of death until respawn is completed (Spawn()).
        // It doesn't query the ped here: GTA restores the ped's health at the end of the death
        // sequence and this must not hide the screen or release automatic respawn.
        if (!pGame || !pNetGame || !pNetGame->GetPlayerPool()) return false;
        return g_deathActive;
    }

    bool ConsumeRespawnRequest()
    {
        const bool requested = g_respawnRequested;
        g_respawnRequested = false;
        return requested;
    }

    void Reset()
    {
        g_deathActive = false;
        g_deathStartTick = 0;
        g_respawnRequested = false;
        g_hasKiller = false;
        g_reasonText[0] = '\0';
        g_killerName[0] = '\0';
        g_renascerMin = ImVec2(0.0f, 0.0f);
        g_renascerMax = ImVec2(0.0f, 0.0f);
        g_resgateMin = ImVec2(0.0f, 0.0f);
        g_resgateMax = ImVec2(0.0f, 0.0f);

        // The death camera is only overwritten per frame (LockCamera); when it stops
        // writing, the game resumes normal control on its own in Spawn().
    }

    void HandleTouch(int type, int x, int y)
    {
        const ImVec2 point(static_cast<float>(x), static_cast<float>(y));

        // "Respawn" button: only exists after the countdown finishes.
        const bool canRespawn = g_deathActive &&
                                (GetTickCount() - g_deathStartTick) >= kDeathRespawnMs;
        if (type == 2 && canRespawn && g_renascerMax.x > g_renascerMin.x &&
            point.x >= g_renascerMin.x && point.x <= g_renascerMax.x &&
            point.y >= g_renascerMin.y && point.y <= g_renascerMax.y)
        {
            // Marks the respawn request (released in the client death flow)
            // and notifies the gamemode. The command via RPC_ServerCommand does not appear in chat.
            g_respawnRequested = true;
            if (pNetGame) pNetGame->SendChatCommand("/renascer");
            return;
        }

        // "Call rescue" button.
        if (type == 2 && g_resgateMax.x > g_resgateMin.x &&
            point.x >= g_resgateMin.x && point.x <= g_resgateMax.x &&
            point.y >= g_resgateMin.y && point.y <= g_resgateMax.y)
        {
            // Sends the command via RPC_ServerCommand: does not appear in chat.
            if (pNetGame) pNetGame->SendChatCommand("/resgate");
            return;
        }

    }

    void Draw(ImDrawList* draw, const ImVec2& displaySize)
    {
        // Only draws while the screen is active (death detected by
        // OnPlayerDied). The screen remains until respawn is completed in Spawn().
        if (!draw || displaySize.x <= 0.0f || displaySize.y <= 0.0f || !pGame) return;
        if (!g_deathActive) return;

        const float scale = std::min(displaySize.x / 1920.0f, displaySize.y / 1080.0f);
        if (scale <= 0.0f) return;
        g_lastDisplaySize = displaySize;
        g_lastScale = scale;

        const ImU32 accent = ImColor(kAccentR, kAccentG, kAccentB);
        const ImU32 accentSoft = ImColor(kAccentR, kAccentG, kAccentB, 60);
        const ImU32 dark = ImColor(18, 21, 26, 255);
        const ImU32 white = ImColor(255, 255, 255, 255);
        const ImU32 softWhite = ImColor(226, 230, 236, 255);

        // Translucent fullscreen overlay: dark with a slight purple tone at the top
        // (FiveM reference). Translucent on purpose: with GTA's automatic restart
        // disabled (CGameLogic::ForceDeathRestart) and without fade
        // (CCamera::Fade), the player sees the fallen character behind the screen
        // and the death screen on top — with no blackout and no player "spawning".
        draw->AddRectFilledMultiColor(
            ImVec2(0.0f, 0.0f), displaySize,
            ImColor(38, 28, 55, 172),
            ImColor(26, 21, 38, 180),
            ImColor(14, 16, 22, 186),
            ImColor(30, 24, 44, 178));

        const ImVec2 center(displaySize.x * 0.5f, displaySize.y * 0.40f);

        // Faint icon (texture, with procedural fallback).
        const float monkeySize = 330.0f * scale;
        EnsureMonkeyTexture();
        if (g_monkeyTexture && g_monkeyTexture->raster)
        {
            draw->AddImage(reinterpret_cast<ImTextureID>(g_monkeyTexture->raster),
                           ImVec2(center.x - monkeySize * 0.5f, center.y - monkeySize * 0.5f),
                           ImVec2(center.x + monkeySize * 0.5f, center.y + monkeySize * 0.5f));
        }
        else
        {
            DrawMonkeyFallback(draw, center, monkeySize, accent, dark);
        }

        // "You are" capsule (dark background, border and lime-green text).
        const float capsuleFont = 20.0f * scale;
        const char* capsuleText = "You are";
        const ImVec2 capsuleSize = TextSize(capsuleText, capsuleFont);
        const float capsuleW = capsuleSize.x + 44.0f * scale;
        const float capsuleH = capsuleSize.y + 16.0f * scale;
        const ImVec2 capsuleCenter(center.x, center.y + monkeySize * 0.5f + 40.0f * scale);
        const ImVec2 capsuleMin(capsuleCenter.x - capsuleW * 0.5f, capsuleCenter.y - capsuleH * 0.5f);
        const ImVec2 capsuleMax(capsuleCenter.x + capsuleW * 0.5f, capsuleCenter.y + capsuleH * 0.5f);
        draw->AddRectFilled(capsuleMin, capsuleMax, ImColor(10, 14, 10, 200), capsuleH * 0.5f);
        draw->AddRect(capsuleMin, capsuleMax, accent, capsuleH * 0.5f, 0, 1.5f * scale);
        DrawCentered(draw, capsuleCenter, capsuleText, capsuleFont, accent);

        // "FAINTED" title with heartbeats on both sides.
        const float titleFont = 66.0f * scale;
        const ImVec2 titleCenter(center.x, capsuleMax.y + 52.0f * scale);
        const ImVec2 titleSize = TextSize("FAINTED", titleFont);
        DrawCentered(draw, titleCenter, "FAINTED", titleFont, accent);

        const float heartW = 92.0f * scale;
        const float heartH = 26.0f * scale;
        const float heartGap = 20.0f * scale;
        const float heartY = titleCenter.y - heartH * 0.5f;
        DrawHeartbeat(draw, ImVec2(titleCenter.x - titleSize.x * 0.5f - heartGap - heartW, heartY),
                      heartW, heartH, 2.5f * scale, accent, false);
        DrawHeartbeat(draw, ImVec2(titleCenter.x + titleSize.x * 0.5f + heartGap, heartY),
                      heartW, heartH, 2.5f * scale, accent, true);

        // "Killed by: <killer or cause>" with a person icon on the left.
        char motivo[160];
        if (g_hasKiller)
            snprintf(motivo, sizeof(motivo), "Killed by: %s", g_killerName);
        else
            snprintf(motivo, sizeof(motivo), "Killed by: %s", g_reasonText);

        const float motivoFont = 24.0f * scale;
        const ImVec2 motivoSize = TextSize(motivo, motivoFont);
        const float motivoIconSize = 24.0f * scale;
        const float motivoGap = 14.0f * scale;
        const float motivoGroupW = motivoIconSize + motivoGap + motivoSize.x;
        const ImVec2 motivoCenter(center.x, titleCenter.y + 66.0f * scale);
        const float motivoGroupLeft = motivoCenter.x - motivoGroupW * 0.5f;
        DrawUserIcon(draw, ImVec2(motivoGroupLeft + motivoIconSize * 0.5f, motivoCenter.y),
                     motivoIconSize, softWhite, 2.0f * scale);
        draw->AddText(ImGui::GetFont(), motivoFont,
                      ImVec2(motivoGroupLeft + motivoIconSize + motivoGap,
                             motivoCenter.y - motivoSize.y * 0.5f),
                      softWhite, motivo);

        // Countdown before releasing manual respawn. When it ends,
        // the counter becomes the "Respawn" button (the gamemode does NOT respawn automatically).
        const uint32_t elapsed = GetTickCount() - g_deathStartTick;
        const float remainingMs = std::max(0.0f, static_cast<float>(kDeathRespawnMs) - static_cast<float>(elapsed));
        const float progress = std::clamp(remainingMs / static_cast<float>(kDeathRespawnMs), 0.0f, 1.0f);
        const int seconds = static_cast<int>(std::ceil(std::max(remainingMs, 0.0f) / 1000.0f));
        const bool canRespawn = remainingMs <= 0.0f;

        const float btnH = 68.0f * scale;
        const float btnFont = 24.0f * scale;
        const float btnGap = 14.0f * scale;
        const float btnIconSize = 26.0f * scale;
        const ImVec2 btnCenter(center.x, motivoCenter.y + 80.0f * scale);

        if (!canRespawn)
        {
            // Countdown button (dark background, green border, clock + text).
            char secondsText[48];
            snprintf(secondsText, sizeof(secondsText), "%d Seconds remaining", seconds);
            const ImVec2 btnTextSize = TextSize(secondsText, btnFont);
            const float btnW = btnIconSize + btnGap + btnTextSize.x + 72.0f * scale;
            const ImVec2 btnMin(btnCenter.x - btnW * 0.5f, btnCenter.y - btnH * 0.5f);
            const ImVec2 btnMax(btnCenter.x + btnW * 0.5f, btnCenter.y + btnH * 0.5f);
            draw->AddRectFilled(btnMin, btnMax, ImColor(14, 17, 22, 235), 14.0f * scale);
            draw->AddRect(btnMin, btnMax, accent, 14.0f * scale, 0, 2.0f * scale);
            if (progress > 0.0f)
                draw->AddRectFilled(btnMin, ImVec2(btnMin.x + btnW * progress, btnMax.y),
                                    accentSoft, 14.0f * scale);

            const float btnGroupW = btnIconSize + btnGap + btnTextSize.x;
            const float btnGroupLeft = btnCenter.x - btnGroupW * 0.5f;
            DrawClockIcon(draw, ImVec2(btnGroupLeft + btnIconSize * 0.5f, btnCenter.y),
                          btnIconSize, accent, 2.0f * scale);
            draw->AddText(ImGui::GetFont(), btnFont,
                          ImVec2(btnGroupLeft + btnIconSize + btnGap, btnCenter.y - btnTextSize.y * 0.5f),
                          white, secondsText);
        }
        else
        {
            // "Respawn" button (solid green) in place of the counter.
            const char* renascerText = "Respawn";
            const ImVec2 btnTextSize = TextSize(renascerText, btnFont);
            const float btnW = btnIconSize + btnGap + btnTextSize.x + 72.0f * scale;
            const ImVec2 btnMin(btnCenter.x - btnW * 0.5f, btnCenter.y - btnH * 0.5f);
            const ImVec2 btnMax(btnCenter.x + btnW * 0.5f, btnCenter.y + btnH * 0.5f);
            g_renascerMin = btnMin;
            g_renascerMax = btnMax;
            draw->AddRectFilled(btnMin, btnMax, accent, 14.0f * scale);

            const float btnGroupW = btnIconSize + btnGap + btnTextSize.x;
            const float btnGroupLeft = btnCenter.x - btnGroupW * 0.5f;
            DrawRefreshIcon(draw, ImVec2(btnGroupLeft + btnIconSize * 0.5f, btnCenter.y),
                            btnIconSize, dark, 2.5f * scale);
            draw->AddText(ImGui::GetFont(), btnFont,
                          ImVec2(btnGroupLeft + btnIconSize + btnGap, btnCenter.y - btnTextSize.y * 0.5f),
                          dark, renascerText);
        }

        // "Call rescue" button (bottom right corner, lime-green).
        const float resH = 80.0f * scale;
        const float margin = 44.0f * scale;
        const char* resText = "Call rescue";
        const float resFont = 26.0f * scale;
        const float resIconSize = 30.0f * scale;
        const float resGap = 12.0f * scale;
        const ImVec2 resTextSize = TextSize(resText, resFont);
        const float resW = resIconSize + resGap + resTextSize.x + 56.0f * scale;
        const ImVec2 resMin(displaySize.x - resW - margin, displaySize.y - resH - margin);
        const ImVec2 resMax(displaySize.x - margin, displaySize.y - margin);
        g_resgateMin = resMin;
        g_resgateMax = resMax;
        draw->AddRectFilled(resMin, resMax, accent, 16.0f * scale);

        const float resGroupW = resIconSize + resGap + resTextSize.x;
        const float resGroupLeft = (resMin.x + resMax.x) * 0.5f - resGroupW * 0.5f;
        const float resCenterY = (resMin.y + resMax.y) * 0.5f;
        DrawPhoneIcon(draw, ImVec2(resGroupLeft + resIconSize * 0.5f, resCenterY),
                      resIconSize, dark, 2.5f * scale);
        draw->AddText(ImGui::GetFont(), resFont,
                      ImVec2(resGroupLeft + resIconSize + resGap, resCenterY - resTextSize.y * 0.5f),
                      dark, resText);

    }
}