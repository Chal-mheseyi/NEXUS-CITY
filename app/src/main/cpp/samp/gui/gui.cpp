#include "../main.h"
#include "../main.h"
#include "../game/game.h"
#include "../game/RW/rwcore.h"
#include "../game/RW/RenderWare.h"
#include "../net/netgame.h"
#include "gui.h"
#include "../playertags.h"
#include "../net/playerbubblepool.h"
#include "vendor/str_obfuscator/str_obfuscator.hpp"
// voice
#include "../voice_new/Plugin.h"
#include "../voice_new/MicroIcon.h"
#include "../voice_new/SpeakerList.h"
#include <cmath>
#include <algorithm>
#include <ctime>
#include "../voice_new/Network.h"

#include "../gui/samp_widgets/voicebutton.h"
#include "game/Textures/TextureDatabaseRuntime.h"
#include "game/Streaming.h"
#include "game/Pools.h"
#include "nexion_minimap.h"
#include "nexioncontrols.h"
#include "nexiondeath.h"
#include "../java/jniutil.h"

extern CNetGame* pNetGame;
extern CPlayerTags* pPlayerTags;
extern UI* pUI;
extern CGame* pGame;
extern CJavaWrapper* pJavaWrapper;
//RwTexture* logo = nullptr;
UI::UI(const ImVec2& display_size, const std::string& font_path)
        : Widget(), ImGuiWrapper(display_size, font_path)
{
    UISettings::Initialize(display_size);
    this->setFixedSize(display_size);

    // Safe values until the first vehicle state is received.
    bEngine = 0;
    bLights = 0;
    bDoor = 0;
    bMeliage = 0;
    m_fuel = 0;
    m_hunger = 100;
    m_thirst = 100;
    bHealth = 0;

    //logo = (RwTexture*)CUtil::LoadTextureFromDB("mobile", "logo");
}

bool UI::initialize()
{
    if (!ImGuiWrapper::initialize()) return false;

    m_splashScreen = new SplashScreen();
    this->addChild(m_splashScreen);
    m_splashScreen->setFixedSize(size());
    m_splashScreen->setPosition(ImVec2(0.0f, 0.0f));
    m_splashScreen->setVisible(true);

    m_chat = new Chat();
    this->addChild(m_chat);
    m_chat->setFixedSize(UISettings::chatSize());
    m_chat->setPosition(UISettings::chatPos());
    m_chat->setItemSize(UISettings::chatItemSize());
    m_chat->setVisible(false);

    m_buttonPanel = new ButtonPanel();
    this->addChild(m_buttonPanel);
    m_buttonPanel->setFixedSize(UISettings::buttonPanelSize());
    m_buttonPanel->setPosition(UISettings::buttonPanelPos());
    m_buttonPanel->setVisible(false);

    m_voiceButton = new VoiceButton();
    this->addChild(m_voiceButton);
    m_voiceButton->setFixedSize(UISettings::buttonVoiceSize());
    m_voiceButton->setPosition(UISettings::buttonVoicePos());
    m_voiceButton->setVisible(false);

    m_spawn = new Spawn();
    this->addChild(m_spawn);
    m_spawn->setFixedSize(UISettings::spawnSize());
    m_spawn->setPosition(UISettings::spawnPos());
    m_spawn->setVisible(false);

    m_dialog = new Dialog();
    this->addChild(m_dialog);
    m_dialog->setVisible(false);
    m_dialog->setMinSize(UISettings::dialogMinSize());
    m_dialog->setMaxSize(UISettings::dialogMaxSize());

    m_keyboard = new Keyboard();
    this->addChild(m_keyboard);
    m_keyboard->setFixedSize(UISettings::keyboardSize());
    m_keyboard->setPosition(UISettings::keyboardPos());
    m_keyboard->setVisible(false);

    m_playerTabList = new PlayerTabList();
    this->addChild(m_playerTabList);
    m_playerTabList->setMinSize(UISettings::dialogMinSize());
    m_playerTabList->setMaxSize(UISettings::dialogMaxSize());
    m_playerTabList->setVisible(false);

    label = new Label(" ", ImColor(1.0f, 1.0f, 1.0f), true, UISettings::fontSize() / 2);
    pUI->addChild(label);

    // Added last so it always stays above the HUD, chat and widgets.
    m_settingsMenu = new NexionSettingsMenu();
    this->addChild(m_settingsMenu);
    m_settingsMenu->setFixedSize(size());
    m_settingsMenu->setPosition(ImVec2(0.0f, 0.0f));
    m_settingsMenu->setVisible(false);

    // The diagnostic overlay (version, architecture, package and time)
    // was removed so it is not displayed during the game.

    //InitHudLogo();
    // ==== version ==== //
    //d_label = new Label("", ImColor(1.0f, 1.0f, 1.0f), true, UISettings::fontSize() / 2);
    //this->addChild(d_label);
    // d_label->setPosition(ImVec2(3.0, 55.0));

    return true;
}

void UI::render()
{
    ImGuiWrapper::render();

    if(pNetGame && pNetGame->GetPlayerPool() && pNetGame->GetPlayerPool()->GetLocalPlayer())
    {
        bool isPlayerActive = pNetGame->GetPlayerPool()->GetLocalPlayer()->m_bIsActive;
        // Dead: the controls do not update the pad nor respond to touch;
        // the death screen takes over the screen until the gamemode revives the player.
        if (isPlayerActive && !NexionDeath::IsPlayerDead())
            NexionControls::SyncPadState();
        else
            NexionControls::Reset();
        if(m_buttonPanel->visible() != isPlayerActive)
            m_buttonPanel->setVisible(isPlayerActive);

        // All preferences must take effect before the player sees the
        // HUD. The menu remains closed; this call happens once per session
        // after GTA/SAMP finished creating the local player.
        if (isPlayerActive && m_settingsMenu)
        {
            m_settingsMenu->applySavedSettingsOnStartup();
        }

        // The voice button sat over the minimap. It remains hidden to
        // keep the HUD clean, without changing the voice feature initialization.
        if (m_voiceButton->visible())
        {
            m_voiceButton->setVisible(false);
        }
    }

    // GTA's native controls (analog, punch, shoot, etc.) only work
    // when DisplayHUD is true. The custom HUD (minimap, bars,
    // money) is drawn separately by ImGui and does not depend on it.

    ProcessPushedTextdraws();

    if (m_bNeedClearMousePos) {
        ImGuiIO& io = ImGui::GetIO();
        io.MousePos = ImVec2(-1, -1);
        m_bNeedClearMousePos = false;
    }

    //DrawServerTexture(); // render sprite
}

void UI::shutdown()
{
    ImGuiWrapper::shutdown();
}

void UI::ShowConnectionLost()
{
    m_bConnectionLost = true;

    // We do NOT pause the world with CTimer::m_UserPause: that makes GTA draw the
    // native pause menu behind (gray "square" panel behind the texts,
    // visible through the translucent overlay). The death fade that occurred
    // before was caused by ShutdownForGameModeRestart (SetDead), which we already
    // removed from the connection loss paths. The overlay is opaque and the button
    // leads to the launcher, so there's nothing to freeze.
}

void UI::HideConnectionLost()
{
    m_bConnectionLost = false;
}

void UI::RestartConnectionAfterLoss()
{
    RestartGameConnection();
}

namespace
{
    enum class NexionHudIcon
    {
        Pin,
        Clock,
        Coins,
        Wallet,
        Heart,
        Shield,
        Drop,
        Engine,
        Bolt,
        Lock,
        Vehicle,
        Food
    };

    static ImU32 NexionColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255)
    {
        return IM_COL32(r, g, b, a);
    }

    static ImU32 NexionWithOpacity(ImU32 color, float opacity)
    {
        opacity = std::max(0.0f, std::min(1.0f, opacity));
        const unsigned char r = static_cast<unsigned char>((color >> IM_COL32_R_SHIFT) & 0xFF);
        const unsigned char g = static_cast<unsigned char>((color >> IM_COL32_G_SHIFT) & 0xFF);
        const unsigned char b = static_cast<unsigned char>((color >> IM_COL32_B_SHIFT) & 0xFF);
        const unsigned char a = static_cast<unsigned char>(((color >> IM_COL32_A_SHIFT) & 0xFF) * opacity);
        return IM_COL32(r, g, b, a);
    }

    static ImVec2 NexionTextSize(const char* text, float fontSize)
    {
        return ImGui::GetFont()->CalcTextSizeA(fontSize, 100000.0f, 0.0f, text);
    }

    static void DrawNexionCenteredText(ImDrawList* draw, const ImVec2& center, const char* text, float fontSize, ImU32 color)
    {
        const ImVec2 textSize = NexionTextSize(text, fontSize);
        draw->AddText(ImGui::GetFont(), fontSize,
                      ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
                      color, text);
    }

    static void FormatNexionMoney(int amount, char* out, size_t outSize)
    {
        const bool negative = amount < 0;
        const unsigned int value = negative ? (unsigned int)(-(long long)amount) : (unsigned int)amount;

        char digits[24];
        snprintf(digits, sizeof(digits), "%u", value);

        char grouped[32];
        int length = 0;
        while (digits[length] != '\0') ++length;

        int write = 0;
        for (int i = 0; i < length && write < (int)sizeof(grouped) - 1; ++i)
        {
            if (i > 0 && (length - i) % 3 == 0 && write < (int)sizeof(grouped) - 1)
            {
                grouped[write++] = '.';
            }
            grouped[write++] = digits[i];
        }
        grouped[write] = '\0';

        snprintf(out, outSize, "%s₦ %s,00", negative ? "-" : "", grouped);
    }

    // The money text only changes when the player's value changes.
    static const char* GetNexionCachedMoneyText(int amount)
    {
        static bool initialized = false;
        static int cachedAmount = 0;
        static char cachedText[48] = "₦ 0,00";

        if (!initialized || cachedAmount != amount)
        {
            cachedAmount = amount;
            initialized = true;
            FormatNexionMoney(amount, cachedText, sizeof(cachedText));
        }
        return cachedText;
    }

    // HUD clock time in 24h format (HH:MM).
    // Uses the device's real time.
    static const char* GetNexionTimeText()
    {
        static char cachedText[8] = "00:00";
        static time_t lastUpdate = 0;

        time_t now = time(nullptr);
        if (now != lastUpdate)
        {
            lastUpdate = now;
            struct tm* t = localtime(&now);
            if (t)
            {
                snprintf(cachedText, sizeof(cachedText), "%02d:%02d", t->tm_hour, t->tm_min);
            }
        }
        return cachedText;
    }

    static void DrawNexionIcon(ImDrawList* draw, const ImVec2& center, float size, NexionHudIcon icon, ImU32 color)
    {
        const float h = size * 0.5f;
        const float stroke = size * 0.095f;
        const ImU32 cutout = NexionColor(18, 21, 26, 230);

        switch (icon)
        {
            case NexionHudIcon::Pin:
                draw->AddCircleFilled(ImVec2(center.x, center.y - h * 0.20f), h * 0.43f, color, 12);
                draw->AddTriangleFilled(ImVec2(center.x - h * 0.30f, center.y),
                                        ImVec2(center.x + h * 0.30f, center.y),
                                        ImVec2(center.x, center.y + h * 0.72f), color);
                draw->AddCircleFilled(ImVec2(center.x, center.y - h * 0.20f), h * 0.16f, cutout, 10);
                break;

            case NexionHudIcon::Clock:
                draw->AddCircle(center, h * 0.48f, color, 12, stroke);
                draw->AddLine(center, ImVec2(center.x, center.y - h * 0.28f), color, stroke);
                draw->AddLine(center, ImVec2(center.x + h * 0.22f, center.y + h * 0.15f), color, stroke);
                break;

            case NexionHudIcon::Coins:
                draw->AddCircleFilled(ImVec2(center.x - h * 0.20f, center.y + h * 0.18f), h * 0.30f, color, 10);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.20f, center.y - h * 0.04f), h * 0.30f, color, 10);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.03f, center.y - h * 0.32f), h * 0.30f, color, 10);
                draw->AddCircle(ImVec2(center.x + h * 0.03f, center.y - h * 0.32f), h * 0.13f, cutout, 8, stroke);
                break;

            case NexionHudIcon::Wallet:
                draw->AddRectFilled(ImVec2(center.x - h * 0.58f, center.y - h * 0.38f),
                                    ImVec2(center.x + h * 0.58f, center.y + h * 0.38f), color, h * 0.11f);
                draw->AddRectFilled(ImVec2(center.x + h * 0.04f, center.y - h * 0.12f),
                                    ImVec2(center.x + h * 0.72f, center.y + h * 0.24f), color, h * 0.09f);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.42f, center.y + h * 0.06f), h * 0.055f, cutout, 6);
                break;

            case NexionHudIcon::Heart:
                draw->AddCircleFilled(ImVec2(center.x - h * 0.25f, center.y - h * 0.15f), h * 0.27f, color, 10);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.25f, center.y - h * 0.15f), h * 0.27f, color, 10);
                draw->AddTriangleFilled(ImVec2(center.x - h * 0.50f, center.y - h * 0.04f),
                                        ImVec2(center.x + h * 0.50f, center.y - h * 0.04f),
                                        ImVec2(center.x, center.y + h * 0.58f), color);
                break;

            case NexionHudIcon::Shield:
                draw->PathLineTo(ImVec2(center.x, center.y - h * 0.57f));
                draw->PathLineTo(ImVec2(center.x + h * 0.52f, center.y - h * 0.32f));
                draw->PathLineTo(ImVec2(center.x + h * 0.37f, center.y + h * 0.36f));
                draw->PathLineTo(ImVec2(center.x, center.y + h * 0.62f));
                draw->PathLineTo(ImVec2(center.x - h * 0.37f, center.y + h * 0.36f));
                draw->PathLineTo(ImVec2(center.x - h * 0.52f, center.y - h * 0.32f));
                draw->PathFillConvex(color);
                break;

            case NexionHudIcon::Drop:
                draw->AddCircleFilled(ImVec2(center.x, center.y + h * 0.18f), h * 0.40f, color, 12);
                draw->AddTriangleFilled(ImVec2(center.x - h * 0.34f, center.y),
                                        ImVec2(center.x + h * 0.34f, center.y),
                                        ImVec2(center.x, center.y - h * 0.67f), color);
                break;

            case NexionHudIcon::Engine:
                draw->AddRectFilled(ImVec2(center.x - h * 0.56f, center.y - h * 0.30f),
                                    ImVec2(center.x + h * 0.48f, center.y + h * 0.30f), color, h * 0.08f);
                draw->AddRectFilled(ImVec2(center.x + h * 0.48f, center.y - h * 0.14f),
                                    ImVec2(center.x + h * 0.66f, center.y + h * 0.14f), color, h * 0.04f);
                draw->AddLine(ImVec2(center.x - h * 0.26f, center.y - h * 0.48f),
                              ImVec2(center.x - h * 0.26f, center.y - h * 0.30f), color, stroke);
                break;

            case NexionHudIcon::Bolt:
                draw->AddQuadFilled(ImVec2(center.x - h * 0.10f, center.y - h * 0.62f),
                                    ImVec2(center.x + h * 0.43f, center.y - h * 0.62f),
                                    ImVec2(center.x + h * 0.06f, center.y - h * 0.04f),
                                    ImVec2(center.x - h * 0.34f, center.y - h * 0.04f), color);
                draw->AddTriangleFilled(ImVec2(center.x - h * 0.06f, center.y - h * 0.02f),
                                        ImVec2(center.x + h * 0.28f, center.y - h * 0.02f),
                                        ImVec2(center.x - h * 0.34f, center.y + h * 0.63f), color);
                break;

            case NexionHudIcon::Lock:
                draw->AddRectFilled(ImVec2(center.x - h * 0.46f, center.y - h * 0.03f),
                                    ImVec2(center.x + h * 0.46f, center.y + h * 0.54f), color, h * 0.10f);
                draw->PathArcTo(ImVec2(center.x, center.y - h * 0.02f), h * 0.36f, IM_PI, 0.0f, 10);
                draw->PathStroke(color, false, stroke * 1.55f);
                draw->AddCircleFilled(ImVec2(center.x, center.y + h * 0.20f), h * 0.06f, cutout, 6);
                break;

            case NexionHudIcon::Vehicle:
                draw->AddRectFilled(ImVec2(center.x - h * 0.62f, center.y - h * 0.14f),
                                    ImVec2(center.x + h * 0.62f, center.y + h * 0.32f), color, h * 0.12f);
                draw->AddQuadFilled(ImVec2(center.x - h * 0.34f, center.y - h * 0.14f),
                                    ImVec2(center.x - h * 0.12f, center.y - h * 0.47f),
                                    ImVec2(center.x + h * 0.34f, center.y - h * 0.47f),
                                    ImVec2(center.x + h * 0.54f, center.y - h * 0.14f), color);
                draw->AddCircleFilled(ImVec2(center.x - h * 0.38f, center.y + h * 0.32f), h * 0.16f, cutout, 8);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.38f, center.y + h * 0.32f), h * 0.16f, cutout, 8);
                break;

            case NexionHudIcon::Food:
                draw->AddCircleFilled(ImVec2(center.x - h * 0.08f, center.y + h * 0.05f), h * 0.45f, color, 12);
                draw->AddCircleFilled(ImVec2(center.x + h * 0.34f, center.y - h * 0.24f), h * 0.16f, color, 10);
                draw->AddLine(ImVec2(center.x - h * 0.04f, center.y - h * 0.51f),
                              ImVec2(center.x + h * 0.14f, center.y - h * 0.72f), color, stroke * 1.2f);
                break;
        }
    }

    static const char* GetNexionLocationName()
    {
        // The position comes from the local ped's matrix. The base doesn't export
        // GTA's zone text, so the HUD uses the real regions/cities of the SA map.
        if (!pGame) return "Los Santos";
        CPlayerPed* localPed = pGame->FindPlayerPed();
        if (!localPed || !localPed->m_pPed) return "Los Santos";

        const RwMatrix matrix = localPed->m_pPed->GetMatrix().ToRwMatrix();
        const float x = matrix.pos.x;
        const float y = matrix.pos.y;

        if (x >= 44.0f && x <= 2997.0f && y >= -2893.0f && y <= -768.0f) return "Los Santos";
        if (x >= -2997.0f && x <= -1213.0f && y >= -1115.0f && y <= 1659.0f) return "San Fierro";
        if (x >= 869.0f && x <= 2997.0f && y >= 596.0f && y <= 2997.0f) return "Las Venturas";
        if (x >= -1213.0f && x <= 44.0f && y >= -768.0f && y <= 1659.0f) return "Red County";
        if (x >= -1213.0f && x <= 44.0f && y >= -2893.0f && y < -768.0f) return "Flint County";
        if (x >= -2997.0f && x < -1213.0f && y < -1115.0f) return "Whetstone";
        if (x >= -2997.0f && x < -1213.0f && y > 1659.0f) return "Tierra Robada";
        if (x >= 869.0f && x <= 2997.0f) return "Bone County";
        return "San Andreas";
    }

    // The zone is recalculated every eight frames, since it doesn't change quickly.
    // This avoids matrix reads and geographic classification every frame.
    static const char* GetNexionCachedLocationName()
    {
        static const char* cachedLocation = "Los Santos";
        static unsigned char framesUntilUpdate = 0;

        if (framesUntilUpdate == 0)
        {
            cachedLocation = GetNexionLocationName();
            framesUntilUpdate = 8;
        }
        --framesUntilUpdate;
        return cachedLocation;
    }

    static void DrawNexionTopPill(ImDrawList* draw, const ImVec2& pos, float width, float height,
                                  NexionHudIcon icon, const char* value, float scale)
    {
        const ImVec2 end(pos.x + width, pos.y + height);
        // Same border radius as the money card, to standardize the whole top.
        draw->AddRectFilled(pos, end, NexionColor(17, 20, 25, 190), 9.0f * scale);
        DrawNexionIcon(draw, ImVec2(pos.x + height * 0.48f, pos.y + height * 0.5f), height * 0.42f,
                       icon, NexionColor(248, 248, 248, 255));
        draw->AddText(ImGui::GetFont(), 20.0f * scale,
                      ImVec2(pos.x + height * 0.84f, pos.y + height * 0.28f),
                      NexionColor(244, 246, 249, 255), value);
    }

    static void DrawNexionStatusCell(ImDrawList* draw, const ImVec2& pos, float size,
                                     NexionHudIcon icon, ImU32 accent, float ratio,
                                     float opacity, float /*scale*/)
    {
        const ImVec2 end(pos.x + size, pos.y + size);
        const float clamped = ratio < 0.0f ? 0.0f : (ratio > 1.0f ? 1.0f : ratio);

        // The progress fills the card from bottom to top: as the value
        // drops, the empty part appears at the top and moves visually down through the card.
        draw->AddRectFilled(pos, end, NexionWithOpacity(NexionColor(18, 21, 26, 207), opacity), size * 0.18f);
        if (clamped > 0.0f)
        {
            const ImVec2 fillStart(pos.x, end.y - size * clamped);
            draw->AddRectFilled(fillStart, end, NexionWithOpacity(accent, opacity * 0.74f), size * 0.18f);
        }
        // No percentage: the larger icon is centered in the card itself.
        DrawNexionIcon(draw, ImVec2(pos.x + size * 0.50f, pos.y + size * 0.50f), size * 0.52f,
                       icon, NexionWithOpacity(NexionColor(250, 251, 252, 255), opacity));
    }

    static void DrawNexionPlayerStatusRow(ImDrawList* draw, const ImVec2& display, float scale,
                                          int health, int armour, int hunger, int thirst, float /*y*/)
    {
        ImVec2 groupCenter{};
        float groupSize = 0.0f;
        float groupOpacity = 1.0f;
        NexionControls::GetEditorHud(NexionControls::kEditorContextOnFoot, 0,
                                     display, groupCenter, groupSize, groupOpacity);
        const float baseCell = 56.0f * scale;
        const float baseGap = 8.0f * scale;
        const float baseWidth = baseCell * 4.0f + baseGap * 3.0f;
        const float groupScale = groupSize > 0.0f ? groupSize / baseWidth : 1.0f;
        const float cell = baseCell * groupScale;
        const float gap = baseGap * groupScale;

        // The vest (shield) only appears when the player has a vest; without it,
        // the other cards reflow and the group stays centered (no gap).
        struct NexionStatusCellDef
        {
            NexionHudIcon icon;
            ImU32 accent;
            float ratio;
        };
        NexionStatusCellDef cells[4];
        int count = 0;
        cells[count++] = { NexionHudIcon::Heart, NexionColor(242, 74, 87, 255), health / 100.0f };
        if (armour > 0)
            cells[count++] = { NexionHudIcon::Shield, NexionColor(86, 145, 238, 255), armour / 100.0f };
        cells[count++] = { NexionHudIcon::Food, NexionColor(247, 177, 66, 255), hunger / 100.0f };
        cells[count++] = { NexionHudIcon::Drop, NexionColor(66, 182, 242, 255), thirst / 100.0f };

        const float rowWidth = cell * count + gap * (count - 1);
        const float startX = groupCenter.x - rowWidth * 0.5f;
        const float rowY = groupCenter.y - cell * 0.5f;
        for (int i = 0; i < count; ++i)
        {
            DrawNexionStatusCell(draw, ImVec2(startX + (cell + gap) * i, rowY), cell,
                                 cells[i].icon, cells[i].accent, cells[i].ratio, groupOpacity, scale);
        }
    }

    static float NexionVehicleRatio(int value)
    {
        if (value <= 0) return 0.0f;
        // GTA's physical energy usually comes as 0..1000; custom armour as 0..100.
        const float divisor = value > 100 ? 1000.0f : 100.0f;
        const float ratio = value / divisor;
        return ratio > 1.0f ? 1.0f : ratio;
    }

    static void DrawNexionVehicleStatusRow(ImDrawList* draw, const ImVec2& display, float scale,
                                           int health, int armour, int hunger, int thirst,
                                           int vehicleEnergy, int vehicleArmour, float /*y*/)
    {
        ImVec2 groupCenter{};
        float groupSize = 0.0f;
        float groupOpacity = 1.0f;
        NexionControls::GetEditorHud(NexionControls::kEditorContextVehicle, 0,
                                     display, groupCenter, groupSize, groupOpacity);
        const float baseCell = 51.0f * scale;
        const float baseGap = 8.0f * scale;
        const float baseWidth = baseCell * 6.0f + baseGap * 5.0f;
        const float groupScale = groupSize > 0.0f ? groupSize / baseWidth : 1.0f;
        const float cell = baseCell * groupScale;
        const float gap = baseGap * groupScale;

        // Same behavior as the on-foot row: the vest (player shield) only
        // appears when they have a vest; without it, the cards reflow and the
        // group stays centered. The vehicle armour (car icon)
        // is independent of the vest and remains always visible.
        struct NexionStatusCellDef
        {
            NexionHudIcon icon;
            ImU32 accent;
            float ratio;
        };
        NexionStatusCellDef cells[6];
        int count = 0;
        cells[count++] = { NexionHudIcon::Heart, NexionColor(242, 74, 87, 255), health / 100.0f };
        if (armour > 0)
            cells[count++] = { NexionHudIcon::Shield, NexionColor(86, 145, 238, 255), armour / 100.0f };
        cells[count++] = { NexionHudIcon::Food, NexionColor(247, 177, 66, 255), hunger / 100.0f };
        cells[count++] = { NexionHudIcon::Drop, NexionColor(66, 182, 242, 255), thirst / 100.0f };
        cells[count++] = { NexionHudIcon::Bolt, NexionColor(250, 185, 54, 255), NexionVehicleRatio(vehicleEnergy) };
        cells[count++] = { NexionHudIcon::Vehicle, NexionColor(192, 202, 215, 255), NexionVehicleRatio(vehicleArmour) };

        const float rowWidth = cell * count + gap * (count - 1);
        const float startX = groupCenter.x - rowWidth * 0.5f;
        const float rowY = groupCenter.y - cell * 0.5f;
        for (int i = 0; i < count; ++i)
        {
            DrawNexionStatusCell(draw, ImVec2(startX + (cell + gap) * i, rowY), cell,
                                 cells[i].icon, cells[i].accent, cells[i].ratio, groupOpacity, scale);
        }
    }

    static void DrawNexionVehicleHud(ImDrawList* draw, const ImVec2& display, float scale,
                                     int speed, int fuel, int health, int armour, int hunger, int thirst,
                                     int vehicleEnergy, int vehicleArmour,
                                     bool engineOn, bool lightsOn, bool doorLocked)
    {
        ImVec2 panelCenter{};
        float panelWidth = 340.0f * scale;
        float panelOpacity = 1.0f;
        NexionControls::GetEditorHud(NexionControls::kEditorContextVehicle, 1, display,
                                     panelCenter, panelWidth, panelOpacity);
        if (panelWidth <= 0.0f)
        {
            panelWidth = 340.0f * scale;
            panelCenter = ImVec2(display.x - 38.0f * scale - panelWidth * 0.5f,
                                 display.y - 38.0f * scale - 124.0f * scale * 0.5f);
        }
        const float panelScale = panelWidth / 340.0f;
        const float panelHeight = 124.0f * panelScale;
        const float cellGap = 8.0f * panelScale;
        const ImVec2 panel(panelCenter.x - panelWidth * 0.5f, panelCenter.y - panelHeight * 0.5f);
        const ImVec2 panelEnd(panel.x + panelWidth, panel.y + panelHeight);

        draw->AddRectFilled(panel, panelEnd, NexionWithOpacity(NexionColor(14, 17, 22, 156), panelOpacity),
                            18.0f * panelScale);

        const ImVec2 dialCenter(panel.x + 93.0f * panelScale, panel.y + 97.0f * panelScale);
        const float dialRadius = 74.0f * panelScale;
        const float arcStart = IM_PI + 0.30f;
        const float arcEnd = 2.0f * IM_PI - 0.30f;
        const float normalisedSpeed = speed <= 0 ? 0.0f : (speed >= 240 ? 1.0f : speed / 240.0f);

        draw->PathArcTo(dialCenter, dialRadius, arcStart, arcEnd, 24);
        draw->PathStroke(NexionWithOpacity(NexionColor(226, 232, 239, 145), panelOpacity), false, 4.0f * panelScale);
        if (normalisedSpeed > 0.0f)
        {
            draw->PathArcTo(dialCenter, dialRadius, arcStart, arcStart + (arcEnd - arcStart) * normalisedSpeed, 24);
            draw->PathStroke(NexionWithOpacity(NexionColor(45, 153, 255, 255), panelOpacity), false, 4.8f * panelScale);
        }

        char speedText[8];
        snprintf(speedText, sizeof(speedText), "%03d", speed);
        DrawNexionCenteredText(draw, ImVec2(panel.x + 91.0f * panelScale, panel.y + 68.0f * panelScale),
                                speedText, 43.0f * panelScale,
                                NexionWithOpacity(NexionColor(249, 250, 252, 255), panelOpacity));
        draw->AddText(ImGui::GetFont(), 15.0f * panelScale,
                      ImVec2(panel.x + 146.0f * panelScale, panel.y + 72.0f * panelScale),
                      NexionWithOpacity(NexionColor(226, 231, 238, 235), panelOpacity), "KM/H");

        DrawNexionIcon(draw, ImVec2(panel.x + panelWidth - 34.0f * panelScale, panel.y + 30.0f * panelScale),
                       26.0f * panelScale, NexionHudIcon::Vehicle,
                       NexionWithOpacity(NexionColor(250, 250, 250, 235), panelOpacity));
        DrawNexionIcon(draw, ImVec2(panel.x + panelWidth - 72.0f * panelScale, panel.y + 28.0f * panelScale),
                       20.0f * panelScale, NexionHudIcon::Drop,
                       NexionWithOpacity(NexionColor(118, 207, 255, 255), panelOpacity));
        char fuelText[16];
        snprintf(fuelText, sizeof(fuelText), "%d%%", fuel);
        draw->AddText(ImGui::GetFont(), 17.0f * panelScale,
                      ImVec2(panel.x + panelWidth - 104.0f * panelScale, panel.y + 48.0f * panelScale),
                      NexionWithOpacity(NexionColor(245, 247, 250, 245), panelOpacity), fuelText);

        const float indicatorY = panel.y + panelHeight - 24.0f * panelScale;
        const float indicatorX = panel.x + panelWidth - 118.0f * panelScale;
        DrawNexionIcon(draw, ImVec2(indicatorX, indicatorY), 18.0f * panelScale, NexionHudIcon::Engine,
                       NexionWithOpacity(engineOn ? NexionColor(249, 185, 54, 255) : NexionColor(110, 117, 126, 255), panelOpacity));
        DrawNexionIcon(draw, ImVec2(indicatorX + 33.0f * panelScale, indicatorY), 18.0f * panelScale, NexionHudIcon::Bolt,
                       NexionWithOpacity(lightsOn ? NexionColor(187, 88, 238, 255) : NexionColor(110, 117, 126, 255), panelOpacity));
        DrawNexionIcon(draw, ImVec2(indicatorX + 66.0f * panelScale, indicatorY), 18.0f * panelScale, NexionHudIcon::Lock,
                       NexionWithOpacity(doorLocked ? NexionColor(220, 228, 237, 255) : NexionColor(110, 117, 126, 255), panelOpacity));

        DrawNexionVehicleStatusRow(draw, display, scale, health, armour, hunger, thirst,
                                   vehicleEnergy, vehicleArmour, panel.y + panelHeight + cellGap);
    }

    static void DrawNexionHud()
    {
        if (!pUI || !pGame || !pNetGame || !pNetGame->GetPlayerPool()) return;

        // The HUD only appears with the player active (spawned): during connection,
        // loading or class selection, no minimap, status, money
        // or buttons on screen.
        auto* localPlayer = pNetGame->GetPlayerPool()->GetLocalPlayer();
        if (!localPlayer || !localPlayer->m_bIsActive) return;

        ImGuiIO& io = ImGui::GetIO();
        if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;

        float scale = io.DisplaySize.x / 1920.0f;
        const float verticalScale = io.DisplaySize.y / 1080.0f;
        if (verticalScale < scale) scale = verticalScale;
        if (scale <= 0.0f) return;

        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        NexionMiniMap::Draw(draw, io.DisplaySize, scale);

        // The large map opens in clean mode: the minimap itself already drew the
        // cartography and the Close button; the pills and status must not overlay the map.
        if (NexionMiniMap::IsLargeMapOpen()) return;

        const float margin = 38.0f * scale;
        // Money and all top pills use the same height and same radius.
        const float pillHeight = 49.0f * scale;
        const float pillGap = 9.0f * scale;

        CPlayerPed* playerPed = pGame->FindPlayerPed();
        int health = 0;
        int armour = 0;
        int speed = 0;
        int fuel = 0;
        int hunger = (int)pUI->m_hunger;
        int thirst = (int)pUI->m_thirst;
        bool inVehicle = false;

        if (playerPed)
        {
            health = (int)playerPed->GetHealth();
            armour = (int)playerPed->GetArmour();

            // GetCurrentVehicle can keep a reference during the exit animation.
            // IsInVehicle() is the ped's real state and removes the panel in
            // the same frame the player leaves the vehicle.
            if (playerPed->IsInVehicle())
            {
                CVehicle* vehicle = playerPed->GetCurrentVehicle();
                if (vehicle && vehicle->m_pVehicle)
                {
                    CVector moveSpeed = vehicle->m_pVehicle->GetMoveSpeed();
                    speed = (int)(sqrtf((moveSpeed.x * moveSpeed.x) + (moveSpeed.y * moveSpeed.y) +
                                       (moveSpeed.z * moveSpeed.z)) * 180.0f);
                    fuel = (int)pUI->m_fuel;
                    inVehicle = true;
                }
            }
        }

        if (health < 0) health = 0;
        if (health > 100) health = 100;
        if (armour < 0) armour = 0;
        if (armour > 100) armour = 100;
        if (hunger < 0) hunger = 0;
        if (hunger > 100) hunger = 100;
        if (thirst < 0) thirst = 0;
        if (thirst > 100) thirst = 100;
        if (speed < 0) speed = 0;
        if (speed > 999) speed = 999;
        if (fuel < 0) fuel = 0;
        if (fuel > 100) fuel = 100;

        const char* cashText = GetNexionCachedMoneyText(pGame->GetLocalMoney());

        // VIP coins will be connected to the server in a later step. The
        // safe initial value is zero, without reusing the player count.
        const char* vipCoinsText = "0";

        // At the top are only: location, time and VIP coins.
        const char* locationName = GetNexionCachedLocationName();
        const float locationWidth = 210.0f * scale;
        const float timeWidth = 131.0f * scale;
        const float vipWidth = 117.0f * scale;
        const float totalWidth = locationWidth + timeWidth + vipWidth + pillGap * 2.0f;
        const ImVec2 topStart(io.DisplaySize.x - margin - totalWidth, 22.0f * scale);
        DrawNexionTopPill(draw, topStart, locationWidth, pillHeight, NexionHudIcon::Pin, locationName, scale);
        DrawNexionTopPill(draw, ImVec2(topStart.x + locationWidth + pillGap, topStart.y),
                          timeWidth, pillHeight, NexionHudIcon::Clock, GetNexionTimeText(), scale);
        DrawNexionTopPill(draw, ImVec2(topStart.x + locationWidth + timeWidth + pillGap * 2.0f, topStart.y),
                          vipWidth, pillHeight, NexionHudIcon::Coins, vipCoinsText, scale);



        // The money is right below, with no bank or additional information.
        const float moneyWidth = 210.0f * scale;
        const ImVec2 moneyPos(io.DisplaySize.x - margin - moneyWidth, topStart.y + pillHeight + 12.0f * scale);
        draw->AddRectFilled(moneyPos, ImVec2(moneyPos.x + moneyWidth, moneyPos.y + 49.0f * scale),
                            NexionColor(17, 20, 25, 178), 10.0f * scale);
        DrawNexionIcon(draw, ImVec2(moneyPos.x + 21.0f * scale, moneyPos.y + 24.5f * scale),
                       22.0f * scale, NexionHudIcon::Wallet, NexionColor(244, 246, 248, 255));
        draw->AddText(ImGui::GetFont(), 19.0f * scale,
                      ImVec2(moneyPos.x + 39.0f * scale, moneyPos.y + 13.5f * scale),
                      NexionColor(250, 251, 252, 255), cashText);

        // No additional radar over the minimap: the new HUD leaves this region clean.

        // On foot: the four statuses sit side by side. In a vehicle, the same row
        // sits right below the speedometer, and the panel disappears the moment they leave.
        if (inVehicle)
        {
            DrawNexionVehicleHud(draw, io.DisplaySize, scale, speed, fuel, health, armour, hunger, thirst,
                                  pUI->bHealth, pUI->bMeliage,
                                  pUI->bEngine != 0, pUI->bLights != 0, pUI->bDoor != 0);
        }
        else
        {
            const float cell = 56.0f * scale;
            DrawNexionPlayerStatusRow(draw, io.DisplaySize, scale, health, armour, hunger, thirst,
                                      io.DisplaySize.y - margin - cell);
        }

    }
}

void UI::DrawConnectionLost()
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) return;

    float scale = io.DisplaySize.x / 1920.0f;
    const float verticalScale = io.DisplaySize.y / 1080.0f;
    if (verticalScale < scale) scale = verticalScale;
    if (scale <= 0.0f) return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);

    // Gray overlay with a slight vertical gradient covering the whole screen,
    // FULLY opaque: nothing from GTA (pause menu, HUD, fade) appears behind the texts.
    draw->AddRectFilledMultiColor(
        ImVec2(0.0f, 0.0f), io.DisplaySize,
        NexionColor(28, 30, 34, 255),
        NexionColor(18, 20, 24, 255),
        NexionColor(18, 20, 24, 255),
        NexionColor(28, 30, 34, 255));

    // No box around the text: icon, title and body float over the
    // overlay, as in the reference. The button is also just the text (link).

    // Warning icon: red triangle with dark outline and centered "!".
    const float iconSize = 84.0f * scale;
    const ImVec2 iconCenter(center.x, center.y - 168.0f * scale);

    // Outline (larger triangle behind).
    const ImVec2 triTopO(iconCenter.x, iconCenter.y - iconSize * 0.56f);
    const ImVec2 triLeftO(iconCenter.x - iconSize * 0.62f, iconCenter.y + iconSize * 0.52f);
    const ImVec2 triRightO(iconCenter.x + iconSize * 0.62f, iconCenter.y + iconSize * 0.52f);
    draw->AddTriangleFilled(triTopO, triLeftO, triRightO, NexionColor(60, 18, 18, 255));

    // Inner triangle (red).
    const ImVec2 triTop(iconCenter.x, iconCenter.y - iconSize * 0.42f);
    const ImVec2 triLeft(iconCenter.x - iconSize * 0.47f, iconCenter.y + iconSize * 0.40f);
    const ImVec2 triRight(iconCenter.x + iconSize * 0.47f, iconCenter.y + iconSize * 0.40f);
    draw->AddTriangleFilled(triTop, triLeft, triRight, NexionColor(226, 58, 58, 255));

    // "!" at the center of the triangle.
    const char* warnText = "!";
    const float warnFont = 44.0f * scale;
    const ImVec2 warnSize = NexionTextSize(warnText, warnFont);
    draw->AddText(ImGui::GetFont(), warnFont,
                  ImVec2(iconCenter.x - warnSize.x * 0.5f, iconCenter.y - warnSize.y * 0.5f - 4.0f * scale),
                  NexionColor(255, 255, 255, 255), warnText);

    // Title.
    DrawNexionCenteredText(draw, ImVec2(center.x, center.y - 56.0f * scale),
                           "CONNECTION LOST", 38.0f * scale, NexionColor(238, 64, 64, 255));

    // Body text (3 centered lines).
    const float bodyY = center.y + 18.0f * scale;
    const float lineGap = 31.0f * scale;
    DrawNexionCenteredText(draw, ImVec2(center.x, bodyY),
                           "Your connection to the server was", 21.0f * scale, NexionColor(226, 230, 236, 255));
    DrawNexionCenteredText(draw, ImVec2(center.x, bodyY + lineGap),
                           "unexpectedly terminated. Restart the", 21.0f * scale, NexionColor(226, 230, 236, 255));
    DrawNexionCenteredText(draw, ImVec2(center.x, bodyY + lineGap * 2.0f),
                           "game to reconnect.", 21.0f * scale, NexionColor(226, 230, 236, 255));

    // "CLICK HERE TO RESTART" button — text only (red link), without a box.
    const char* btnText = "CLICK HERE TO RESTART";
    const float btnFont = 24.0f * scale;
    const ImVec2 btnSize = NexionTextSize(btnText, btnFont);
    const ImVec2 btnCenter(center.x, bodyY + lineGap * 3.0f + 32.0f * scale);
    const ImVec2 btnPadding(30.0f * scale, 20.0f * scale);
    m_connLostBtnMin = ImVec2(btnCenter.x - btnSize.x * 0.5f - btnPadding.x,
                               btnCenter.y - btnSize.y * 0.5f - btnPadding.y);
    m_connLostBtnMax = ImVec2(btnCenter.x + btnSize.x * 0.5f + btnPadding.x,
                               btnCenter.y + btnSize.y * 0.5f + btnPadding.y);

    DrawNexionCenteredText(draw, btnCenter, btnText, btnFont, NexionColor(238, 64, 64, 255));
}

void DrawNexionEditorHudPreview(ImDrawList* draw, const ImVec2& display, float scale, int context)
{
    if (!draw || display.x <= 0.0f || display.y <= 0.0f || scale <= 0.0f)
        return;

    int health = 100;
    int armour = 100;
    int speed = 0;
    int fuel = pUI ? static_cast<int>(pUI->m_fuel) : 100;
    int hunger = pUI ? static_cast<int>(pUI->m_hunger) : 100;
    int thirst = pUI ? static_cast<int>(pUI->m_thirst) : 100;
    int vehicleEnergy = 1000;
    int vehicleArmour = 100;
    bool engineOn = true;
    bool lightsOn = false;
    bool doorLocked = false;

    if (pGame)
    {
        CPlayerPed* ped = pGame->FindPlayerPed();
        if (ped)
        {
            health = std::max(0, std::min(100, static_cast<int>(ped->GetHealth())));
            armour = std::max(0, std::min(100, static_cast<int>(ped->GetArmour())));
            CVehicle* vehicle = ped->IsInVehicle() ? ped->GetCurrentVehicle() : nullptr;
            if (vehicle && vehicle->m_pVehicle)
            {
                const CVector moveSpeed = vehicle->m_pVehicle->GetMoveSpeed();
                speed = static_cast<int>(std::sqrt(moveSpeed.x * moveSpeed.x +
                                                    moveSpeed.y * moveSpeed.y +
                                                    moveSpeed.z * moveSpeed.z) * 180.0f);
            }
        }
    }

    if (context == NexionControls::kEditorContextOnFoot)
    {
        DrawNexionPlayerStatusRow(draw, display, scale, health, armour, hunger, thirst, 0.0f);
    }
    else
    {
        DrawNexionVehicleHud(draw, display, scale, speed, fuel, health, armour, hunger, thirst,
                             vehicleEnergy, vehicleArmour, engineOn, lightsOn, doorLocked);
    }
}

void UI::drawList()
{
    if (!visible()) return;

    // The connection lost screen is the outermost layer: it covers the menu, HUD and everything else.
    if (m_bConnectionLost)
    {
        NexionControls::Reset();
        DrawConnectionLost();
        return;
    }

    // The settings menu is a clean layer: while it's open,
    // we don't draw the HUD, minimap, chat, tags, bubbles or the common widgets.
    // Only the GTA scene and the menu itself remain visible.
    if (m_settingsMenu && m_settingsMenu->open())
    {
        m_settingsMenu->draw(renderer());
        return;
    }

    /*Label* label;
    label = new Label("1.0.11", ImColor(1.0f, 1.0f, 1.0f), true, UISettings::fontSize() / 2);
    label->setPosition(ImVec2(0.0, 0.0));
    this->addChild(label);*/

    DrawNexionHud();
    renderDebug();

    // The death screen is the outermost layer of the active game: it covers the HUD, minimap
    // and widgets while the player is down, and nothing else receives drawing/touch.
    if (NexionDeath::IsPlayerDead())
    {
        ImGuiIO& io = ImGui::GetIO();
        if (io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
            NexionDeath::Draw(ImGui::GetBackgroundDrawList(), io.DisplaySize);
        return;
    }

    // Keeps the large map view completely free of tags, bubbles,
    // controls and other HUD widgets.
    if (NexionMiniMap::IsLargeMapOpen()) return;

    if (pPlayerTags) pPlayerTags->Render(renderer());
    if (pNetGame && pNetGame->GetTextLabelPool()) pNetGame->GetTextLabelPool()->Render(renderer());
    if (pNetGame && pNetGame->GetPlayerBubblePool()) pNetGame->GetPlayerBubblePool()->Render(renderer());

    // Renders all child widgets (ButtonPanel with the 3 buttons, chat, etc).
    draw(renderer());
}

void UI::touchEvent(const ImVec2& pos, TouchType type)
{
    if(!visible()) return;
    /*
        ? ??????? ??????????
        1 - ??????????
        2 - ??????
        3 - ???
    */

    // The connection lost screen is modal: the touch only serves to trigger the restart
    // button, and nothing else (not even GTA) receives the event.
    if (m_bConnectionLost)
    {
        NexionControls::Reset();
        if (type == TouchType::push)
        {
            if (pos.x >= m_connLostBtnMin.x && pos.x <= m_connLostBtnMax.x &&
                pos.y >= m_connLostBtnMin.y && pos.y <= m_connLostBtnMax.y)
            {
                RestartConnectionAfterLoss();
            }
        }
        return;
    }

    // The menu is modal: any touch belongs to it while it's open.
    if (m_settingsMenu && m_settingsMenu->open())
    {
        m_settingsMenu->touchEvent(pos, type);
        return;
    }

    if (m_keyboard->visible() && m_keyboard->contains(pos))
    {
        m_keyboard->touchEvent(pos, type);
        return;
    }

    if (m_dialog->visible() && m_dialog->contains(pos))
    {
        m_dialog->touchEvent(pos, type);
        return;
    }

    Widget::touchEvent(pos, type);
}

enum eTouchType
{
    TOUCH_POP = 1,
    TOUCH_PUSH = 2,
    TOUCH_MOVE = 3
};

bool UI::OnTouchEvent(int type, bool multi, int x, int y)
{
    ImGuiIO& io = ImGui::GetIO();

    /*
    switch (type)
    {
    case 1://TOUCH_PUSH:
        io.MousePos = ImVec2(x, y);
        io.MouseDown[0] = true;
        MyLog2("TOUCH_PUSH");
        break;

    case 2://TOUCH_POP:
        io.MouseDown[0] = false;
        m_bNeedClearMousePos = true;
        MyLog2("TOUCH_POP");
        break;

    case 3://TOUCH_MOVE:
        io.MousePos = ImVec2(x, y);
        MyLog2("TOUCH_MOVE");
        break;
    }*/
    VoiceButton* vbutton = pUI->voicebutton();
    switch (type)
    {
        case TOUCH_PUSH:
            io.MousePos = ImVec2(x, y);
            io.MouseDown[0] = true;
            break;

        case TOUCH_POP:
            io.MouseDown[0] = false;
            m_bNeedClearMousePos = true;
            break;

        case TOUCH_MOVE:
            io.MousePos = ImVec2(x, y);
            //if (vbutton->countdown > 50) vbutton->countdown = 20;
            break;
    }

    return true;
}

#include "../settings.h"
extern CSettings* pSettings;
void UI::renderDebug()
{
    if (pSettings == nullptr || !pSettings->Get().iFPSCounter)
    {
        label->setText("");
        return;
    }

    char fpsText[24]{};
    static float fps = 0.0f;
    static auto lastTick = CTimer::m_snTimeInMillisecondsNonClipped;
    if (CTimer::m_snTimeInMillisecondsNonClipped - lastTick > 500)
    {
        lastTick = CTimer::m_snTimeInMillisecondsNonClipped;
        fps = std::max(0.0f, CTimer::game_FPS);
    }

    std::snprintf(fpsText, sizeof(fpsText), "FPS: %.0f", fps);
    label->setText(fpsText);
    label->setPosition(ImVec2(pUI->ScaleX(40.0f),
                              pUI->ScaleY(1080.0f - UISettings::fontSize() * 5)));

    // Architecture, memory and position texts were intentionally removed.
    // Optimization: label2-8 removed — they weren't used.
}


void UI::PushToBufferedQueueTextDrawPressed(uint16_t textdrawId)
{
    BUFFERED_COMMAND_TEXTDRAW* pCmd = m_BufferedCommandTextdraws.WriteLock();

    pCmd->textdrawId = textdrawId;

    m_BufferedCommandTextdraws.WriteUnlock();
}

void UI::ProcessPushedTextdraws()
{
    BUFFERED_COMMAND_TEXTDRAW* pCmd = nullptr;
    while (pCmd = m_BufferedCommandTextdraws.ReadLock())
    {
        RakNet::BitStream bs;
        bs.Write(pCmd->textdrawId);
        pNetGame->GetRakClient()->RPC(&RPC_ClickTextDraw, &bs, HIGH_PRIORITY, RELIABLE_SEQUENCED, 0, false, UNASSIGNED_NETWORK_ID, 0);
        m_BufferedCommandTextdraws.ReadUnlock();
    }
}