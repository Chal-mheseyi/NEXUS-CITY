#include "../../main.h"
#include "../gui.h"
#include "../../game/game.h"
#include "../../net/netgame.h"
#include "../../net/localplayer.h"
#include "../../vendor/imgui/imgui.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <string>
#include <chrono>
#include <cstring>

extern UI* pUI;
extern CNetGame* pNetGame;
void NexionPressEnterKey();

bool bNeedEnterVehicle = false;

// Queue the native F/enter action for the existing CPad vehicle hook.
void NexionPressEnterKey()
{
    bNeedEnterVehicle = true;
}

// ---- Context button: the server sends a hint through game text: ~INT~<action>|<label>
//   action = Y / N / H (key press) or a chat command such as /en
//   "~INT~OFF" hides the button.
namespace
{
    std::mutex g_hintMutex;
    std::string g_hintAction;
    std::string g_hintLabel;
    std::chrono::steady_clock::time_point g_hintUntil;
}

void NexionSetContextHint(const char* hint, int durationMs)
{
    std::lock_guard<std::mutex> lock(g_hintMutex);
    if (!hint || !*hint || std::strcmp(hint, "OFF") == 0)
    {
        g_hintAction.clear();
        g_hintLabel.clear();
        g_hintUntil = std::chrono::steady_clock::time_point();
        return;
    }

    const char* sep = std::strchr(hint, '|');
    if (!sep) return;

    g_hintAction.assign(hint, static_cast<size_t>(sep - hint));
    g_hintLabel.assign(sep + 1);
    if (g_hintLabel.size() > 24) g_hintLabel = g_hintLabel.substr(0, 22) + "..";
    if (durationMs < 400) durationMs = 400;
    g_hintUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(durationMs);
}

static bool NexionGetContextHint(std::string& action, std::string& label)
{
    std::lock_guard<std::mutex> lock(g_hintMutex);
    if (g_hintAction.empty() || std::chrono::steady_clock::now() > g_hintUntil) return false;
    action = g_hintAction;
    label = g_hintLabel;
    return true;
}

static void NexionRunContextAction(const std::string& action)
{
    if (action.empty()) return;
    if (action[0] == '/')
    {
        if (pNetGame) pNetGame->SendChatCommand(action.c_str());
    }
    else if (action == "Y") LocalPlayerKeys.bKeys[ePadKeys::KEY_YES] = true;
    else if (action == "N") LocalPlayerKeys.bKeys[ePadKeys::KEY_NO] = true;
    else if (action == "H") LocalPlayerKeys.bKeys[ePadKeys::KEY_CTRL_BACK] = true;
    else if (action == "F") NexionPressEnterKey();
}
// Mantido para compatibilidade com o desenho de CButton legado.
bool OpenButton = false;

namespace
{
    enum class NexionControlIcon
    {
        Settings,
        Radio,
        Chat,
        Text
    };

    class HudControlButton : public Widget
    {
    public:
        HudControlButton(NexionControlIcon icon, const std::string& caption = "")
            : m_icon(icon), m_caption(caption)
        {
        }

        void setCallback(const std::function<void()>& callback)
        {
            m_callback = callback;
        }

        virtual void performLayout() override
        {
            // O painel pode ocupar uma area maior, mas os controles permanecem
            // compactos como os botoes de atalho abaixo do minimapa.
            const float edge = UISettings::fontSize() * 2.0f;
            this->setFixedSize(ImVec2(edge, edge));
        }

        virtual void draw(ImGuiRenderer* renderer) override
        {
            const ImVec2 pos = absolutePosition();
            const ImVec2 end = pos + size();
            const ImColor background = focused()
                    ? UISettings::buttonFocusedColor()
                    : UISettings::buttonColor();
            const ImColor iconColor = ImColor(1.0f, 1.0f, 1.0f, 0.96f);
            const ImVec2 center = pos + size() * 0.50f;
            const float unit = ImMin(width(), height());

            renderer->drawRoundedRect(pos, end, background, unit * 0.20f, true);

            switch (m_icon)
            {
                case NexionControlIcon::Settings:
                {
                    const float half = unit * 0.22f;
                    const float gap = unit * 0.16f;
                    renderer->drawLine(ImVec2(center.x - half, center.y - gap), ImVec2(center.x + half, center.y - gap), iconColor, 2.0f);
                    renderer->drawLine(ImVec2(center.x - half, center.y),       ImVec2(center.x + half, center.y),       iconColor, 2.0f);
                    renderer->drawLine(ImVec2(center.x - half, center.y + gap), ImVec2(center.x + half, center.y + gap), iconColor, 2.0f);
                    break;
                }

                case NexionControlIcon::Radio:
                {
                    const float outer = unit * 0.24f;
                    const float inner = unit * 0.09f;
                    renderer->drawRoundedRect(ImVec2(center.x - outer, center.y - outer),
                                              ImVec2(center.x + outer, center.y + outer),
                                              iconColor, outer, false, 2.0f);
                    renderer->drawRoundedRect(ImVec2(center.x - inner, center.y - inner),
                                              ImVec2(center.x + inner, center.y + inner),
                                              iconColor, inner, true);
                    break;
                }

                case NexionControlIcon::Chat:
                {
                    const float halfW = unit * 0.25f;
                    const float halfH = unit * 0.19f;
                    const ImVec2 bubbleMin(center.x - halfW, center.y - halfH);
                    const ImVec2 bubbleMax(center.x + halfW, center.y + halfH);
                    renderer->drawRoundedRect(bubbleMin, bubbleMax, iconColor, unit * 0.08f, false, 2.0f);
                    renderer->drawTriangle(ImVec2(center.x - halfW * 0.15f, bubbleMax.y),
                                           ImVec2(center.x + halfW * 0.20f, bubbleMax.y),
                                           ImVec2(center.x - halfW * 0.06f, bubbleMax.y + unit * 0.13f),
                                           iconColor, true);
                    break;
                }

                case NexionControlIcon::Text:
                {
                    const float captionSize = unit * 0.50f;
                    const ImVec2 textSize = renderer->calculateTextSize(m_caption, captionSize);
                    renderer->drawText(center - textSize * 0.50f, iconColor, m_caption, false, captionSize);
                    break;
                }
            }
        }

        virtual void touchPopEvent() override
        {
            if (m_callback) m_callback();
        }

    private:
        NexionControlIcon m_icon;
        std::string m_caption;
        std::function<void()> m_callback;
    };

    // Pill-shaped button that only shows while the server sends an interaction hint.
    class ContextButton : public Widget
    {
    public:
        virtual void performLayout() override
        {
            this->setFixedSize(ImVec2(UISettings::fontSize() * 8.0f, UISettings::fontSize() * 2.6f));
        }

        virtual void draw(ImGuiRenderer* renderer) override
        {
            std::string action, label;
            if (!NexionGetContextHint(action, label)) return;

            const ImVec2 pos = absolutePosition();
            const ImVec2 end = pos + size();
            const ImColor background = focused()
                    ? ImColor(0.16f, 0.62f, 1.0f, 1.0f)
                    : ImColor(0.10f, 0.50f, 0.92f, 0.94f);
            const ImColor textColor = ImColor(1.0f, 1.0f, 1.0f, 1.0f);

            renderer->drawRoundedRect(pos, end, background, height() * 0.5f, true);

            const float fontSize = height() * 0.36f;
            const ImVec2 textSize = renderer->calculateTextSize(label, fontSize);
            renderer->drawText(pos + (size() - textSize) * 0.50f, textColor, label, false, fontSize);
        }

        virtual void touchPopEvent() override
        {
            std::string action, label;
            if (!NexionGetContextHint(action, label)) return;
            NexionRunContextAction(action);
        }
    };
}

void ButtonPanel::performLayout()
{
    // Os tres controles ficam ao lado direito do radar, acompanhando a
    // curvatura do circulo desenhado pelo NexionMiniMap. Usamos a mesma
    // escala uniforme do radar (min(DisplaySize / 1920x1080)) para que os
    // botoes acompanhem exatamente a borda do circulo em qualquer resolucao.
    ImGuiIO& io = ImGui::GetIO();
    const float scale = std::min(io.DisplaySize.x / 1920.0f, io.DisplaySize.y / 1080.0f);
    if (scale <= 0.0f) return;

    // Mesmos valores usados em nexion_minimap.cpp: centro (margin+radius) e raio 146*scale.
    const float radarRadius = 146.0f * scale;
    const float radarMargin = 26.0f * scale;
    const ImVec2 radarCenter(radarMargin + radarRadius, radarMargin + radarRadius);

    // Botoes proporcionais ao radar (e nao ao fontSize, que escala demais em
    // telas verticais e fazia os botoes cobrirem o mapa).
    const float buttonEdge = 72.0f * scale;

    // Arco do lado direito do circulo (0 graus = direita, negativo = cima),
    // perto do radar e com espaco visivel entre os botoes.
    static const float kAnglesDeg[3] = { -32.0f, 0.0f, 32.0f };
    static const float kGaps[3] = { 55.0f, 55.0f, 55.0f };
    const float kPi = 3.14159265358979f;
    const ImVec2 panelOrigin = absolutePosition();

    for (size_t i = 0; i < children().size() && i < 3; ++i)
    {
        Widget* child = children()[i];
        child->performLayout();
        child->setFixedSize(ImVec2(buttonEdge, buttonEdge));

        const float angle = kAnglesDeg[i] * kPi / 180.0f;
        const float arcRadius = radarRadius + kGaps[i] * scale;
        const ImVec2 arcPoint(
            radarCenter.x + arcRadius * std::cos(angle),
            radarCenter.y + arcRadius * std::sin(angle));

        // Centraliza o botao no ponto do arco, relativo ao painel.
        child->setPosition(ImVec2(
            arcPoint.x - panelOrigin.x - child->width() * 0.5f,
            arcPoint.y - panelOrigin.y - child->height() * 0.5f));
    }

    // Row under the HUD, right side: [context pill] [N menu button]
    const float menuEdge = 84.0f * scale;
    const float pillW = 250.0f * scale;
    const float pillH = 78.0f * scale;
    const float rowGap = 18.0f * scale;
    const float rowRight = io.DisplaySize.x - 160.0f * scale;
    const float rowTop = io.DisplaySize.y * 0.60f;
    for (size_t i = 3; i < children().size(); ++i)
    {
        Widget* child = children()[i];
        child->performLayout();
        if (i == 3)
        {
            child->setFixedSize(ImVec2(pillW, pillH));
            child->setPosition(ImVec2(
                rowRight - menuEdge - rowGap - pillW - panelOrigin.x,
                rowTop + (menuEdge - pillH) * 0.5f - panelOrigin.y));
        }
        else
        {
            child->setFixedSize(ImVec2(menuEdge, menuEdge));
            child->setPosition(ImVec2(rowRight - menuEdge - panelOrigin.x, rowTop - panelOrigin.y));
        }
    }
}

ButtonPanel::ButtonPanel()
        : Layout(Orientation::HORIZONTAL)
{
    setPadding(0.0f);
    setSpacing(UISettings::fontSize() * 0.18f);

    auto* settingsButton = new HudControlButton(NexionControlIcon::Settings);
    auto* radioButton = new HudControlButton(NexionControlIcon::Radio);
    auto* chatButton = new HudControlButton(NexionControlIcon::Chat);

    // Apenas o primeiro atalho abre o menu nativo de configurações.
    settingsButton->setCallback([]()
    {
        if (pUI && pUI->settingsmenu())
        {
            pUI->settingsmenu()->show();
        }
    });
    radioButton->setCallback([]() {});
    chatButton->setCallback([]()
    {
        if (pUI && pUI->chat())
        {
            pUI->chat()->setVisible(!pUI->chat()->visible());
        }
    });

    m_bSettings = settingsButton;
    m_bRadio = radioButton;
    m_bChat = chatButton;

    this->addChild(m_bSettings);
    this->addChild(m_bRadio);
    this->addChild(m_bChat);

    // Child 3: context button (appears near things you can interact with).
    // Child 4: small N button that opens the server menu (radial menu).
    this->addChild(new ContextButton());

    auto* menuButton = new HudControlButton(NexionControlIcon::Text, "N");
    menuButton->setCallback([]() { LocalPlayerKeys.bKeys[ePadKeys::KEY_NO] = true; });
    this->addChild(menuButton);
}
