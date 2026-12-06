#include "../main.h"
#include "../game/game.h"
#include "netgame.h"
#include "game/World.h"

extern CGame* pGame;
extern CNetGame* pNetGame;

// 0.3.7
C3DTextLabelPool::C3DTextLabelPool()
{
	for (int i = 0; i < MAX_TEXT_LABELS; i++) {
		//m_TextLabels[i].pszText = nullptr;
		m_TextLabels[i] = nullptr;

		m_bSlotUsed[i] = false;
	}
}
// 0.3.7
C3DTextLabelPool::~C3DTextLabelPool()
{
	for (int i = 0; i < MAX_TEXT_LABELS; i++) {
		if (m_bSlotUsed[i]) {
			this->ClearLabel(i);
		}
	}
}
// 0.3.7
void C3DTextLabelPool::NewLabel(uint16_t wLabelId, TEXT_LABEL* pLabel) {

	if (wLabelId < MAX_TEXT_LABELS) {

		if (m_TextLabels[wLabelId])
		{
			delete m_TextLabels[wLabelId];
			m_TextLabels[wLabelId] = nullptr;
			m_bSlotUsed[wLabelId] = false;
		}

		//labelInfo.dwColor = (labelInfo.dwColor >> 8) | (labelInfo.dwColor << 24);
		//pTextLabel->pszText = new char[strlen(pLabel->pszText) + 1];
		//strcpy(pTextLabel->pszText, pLabel->pszText);
		TEXT_LABEL* pTextLabel = new TEXT_LABEL;
		pTextLabel->text = Encoding::cp2utf(pLabel->text);

		pTextLabel->dwColor = pLabel->dwColor;
		pTextLabel->vecPos.x = pLabel->vecPos.x;
		pTextLabel->vecPos.y = pLabel->vecPos.y;
		pTextLabel->vecPos.z = pLabel->vecPos.z;
		pTextLabel->fDistance = pLabel->fDistance;
		pTextLabel->bTestLOS = pLabel->bTestLOS;
		pTextLabel->playerId = pLabel->playerId;
		pTextLabel->vehicleId = pLabel->vehicleId;

		m_TextLabels[wLabelId] = pTextLabel;
		m_bSlotUsed[wLabelId] = true;
	}
}
// 0.3.7
void C3DTextLabelPool::ClearLabel(uint16_t wLabelId) {
	if (wLabelId < 0 || wLabelId >= MAX_TEXT_LABELS)
	{
		return;
	}
	m_bSlotUsed[wLabelId] = false;
	if (m_TextLabels[wLabelId])
	{
		delete m_TextLabels[wLabelId];
		m_TextLabels[wLabelId] = nullptr;
	}
}

void C3DTextLabelPool::Render(ImGuiRenderer* renderer)
{
	CPlayerPed *pPlayerPed = pGame->FindPlayerPed();
	if(!pPlayerPed) return;

    static CCamera& TheCamera = *reinterpret_cast<CCamera*>(g_libGTASA + (VER_x32 ? 0x00951FA8 : 0xBBA8D0));

	for (int i = 0; i < MAX_TEXT_LABELS; i++)
	{
		if (m_bSlotUsed[i]) {
            CPlayerPool *pPlayerPool = pNetGame->GetPlayerPool();
            if (!pPlayerPool) break;

            TEXT_LABEL *pTextLabel = m_TextLabels[i];

            CVector vecTextPos = pTextLabel->vecPos;

            if (pTextLabel->playerId != INVALID_PLAYER_ID) {
                if (pTextLabel->playerId == pPlayerPool->GetLocalPlayerID()) continue;

                if (pPlayerPool && pPlayerPool->GetSlotState(pTextLabel->playerId)) {
                    CRemotePlayer *pPlayer = pPlayerPool->GetAt(pTextLabel->playerId);
                    if (pPlayer && pPlayer->GetDistanceFromLocalPlayer() < pTextLabel->fDistance) {
                        CPlayerPed *pPlayerPed = pPlayer->GetPlayerPed();
                        if (pPlayerPed && pPlayerPed->m_pPed->IsAdded()) {
                            CVector matBone;
                            pPlayerPed->GetBonePosition(8, &matBone);

                            vecTextPos.x = matBone.x + pTextLabel->vecPos.x;
                            vecTextPos.y = matBone.y + pTextLabel->vecPos.y;
                            vecTextPos.z = matBone.z + 0.23 + pTextLabel->vecPos.z;

                            this->Draw(renderer, pTextLabel, vecTextPos, pTextLabel->text,
                                       pTextLabel->dwColor);

                        }
                    }
                }
            }
			if (pTextLabel->vehicleId != INVALID_VEHICLE_ID) {
				CVehiclePool *pVehiclePool = pNetGame->GetVehiclePool();
				if (pVehiclePool && pVehiclePool->GetSlotState(pTextLabel->vehicleId)) {
					CVehicle *pVehicle = pVehiclePool->GetAt(pTextLabel->vehicleId);
					if (pVehicle && pVehicle->m_pVehicle->IsAdded() &&
						pVehicle->m_pVehicle->GetDistanceFromLocalPlayerPed() < pTextLabel->fDistance) {
						RwMatrix matVehicle = pVehicle->m_pVehicle->GetMatrix().ToRwMatrix();

						vecTextPos.x = matVehicle.pos.x + pTextLabel->vecPos.x;
						vecTextPos.y = matVehicle.pos.y + pTextLabel->vecPos.y;
						vecTextPos.z = matVehicle.pos.z + pTextLabel->vecPos.z;

						this->Draw(renderer, pTextLabel, vecTextPos, pTextLabel->text,
								   pTextLabel->dwColor);
					}
				}
			}

			if (pPlayerPed->m_pPed->GetDistanceFromPoint(pTextLabel->vecPos.x, pTextLabel->vecPos.y, pTextLabel->vecPos.z) <= pTextLabel->fDistance)
				this->Draw(renderer, pTextLabel, vecTextPos, pTextLabel->text,
						   pTextLabel->dwColor);
        }
	}
}

void C3DTextLabelPool::Draw(ImGuiRenderer* renderer, TEXT_LABEL* label, CVector vecPos, const std::string& text, uint32_t dwColor)
{
	CVector vPos;
	vPos.x = vecPos.x;
	vPos.y = vecPos.y;
	vPos.z = vecPos.z;

    static CCamera& TheCamera = *reinterpret_cast<CCamera*>(g_libGTASA + (VER_x32 ? 0x00951FA8 : 0xBBA8D0));

	int hitEntity = 0;
    if (label->bTestLOS) {
		CAMERA_AIM *pCam = GameGetInternalAim();
		if (!pCam)
		{
			return;
		}

        RwMatrix matPlayer = pNetGame->GetPlayerPool()->GetLocalPlayer()->GetPlayerPed()->m_pPed->GetMatrix().ToRwMatrix();

		CVector vec;
		vec.x = pCam->pos1x;
		vec.y = pCam->pos1y;
		vec.z = pCam->pos1z;

		//bool isLineOfSightClear = ((bool (*)(CVector*, CVector*, int, int, int, int, int, int, int))(g_libGTASA + 0x423418 + 1))(&vec, &matPlayer.pos, 1, 0, 0, 1, 0, 0, 0);

        hitEntity = CWorld::GetIsLineOfSightClear(vecPos, TheCamera.GetPosition(), true, false, false, true, false, false, false);
		/*if(!isLineOfSightClear)
		{
			LOGI("labelpool draw ok no render fuck you bitch");
			return;
		}*/
    }

	if (!label->bTestLOS || hitEntity) {
		if (pNetGame->GetPlayerPool()->GetLocalPlayer()->GetPlayerPed()->m_pPed->GetDistanceFromPoint(vecPos.x, vecPos.y, vecPos.z) <= label->fDistance) {
			CVector vecOut;
			// CSprite::CalcScreenCoors
			((void (*)(CVector *, CVector *, float *, float *, bool, bool)) (g_libGTASA + (VER_x32 ? 0x005C57E8 + 1 : 0x6E9DF8)))(
					&vPos, &vecOut, 0, 0, 0, 0);
			if (vecOut.z < 1.0f) return;

			std::stringstream ss_data(text);
			std::string s_row;
			while (std::getline(ss_data, s_row, '\n')) {
				ImVec2 sz = renderer->calculateTextSize(s_row, UISettings::fontSize() / 2);
				renderer->drawText(ImVec2(vecOut.x - (sz.x / 2), vecOut.y),
								   __builtin_bswap32(dwColor | (0x000000FF)), s_row, true,
								   UISettings::fontSize() / 2);
				vecOut.y += UISettings::fontSize() / 2;
			}
		}
	}
}
// ---- Nexus world markers ----
#include <string>
#include <chrono>
#include <cstdio>
#include <cstring>
#include "../java/jniutil.h"
extern CJavaWrapper *pJavaWrapper;
struct NxMk { int id; float x, y, z; char kind[12]; char label[40]; };
static NxMk g_nxMk[8];
static int g_nxMkN = 0;
static int g_nxMkSent = -1;

void CefMarkers_Set(const char* s)
{
    g_nxMkN = 0;
    if (!s || s[0] == '-') return;
    char buf[1100];
    strncpy(buf, s, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    char* save = nullptr;
    for (char* rec = strtok_r(buf, ";", &save); rec && g_nxMkN < 8; rec = strtok_r(nullptr, ";", &save))
    {
        NxMk m;
        memset(&m, 0, sizeof(m));
        if (sscanf(rec, "%d,%f,%f,%f,%11[^,],%39[^\n]", &m.id, &m.x, &m.y, &m.z, m.kind, m.label) >= 5)
            g_nxMk[g_nxMkN++] = m;
    }
}

void CefMarkers_Update()
{
    static long long last = 0;
    if (!pJavaWrapper) return;
    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now - last < 50) return;
    last = now;
    char out[800];
    out[0] = 0;
    int shown = 0;
    for (int i = 0; i < g_nxMkN; i++)
    {
        CVector p;
        p.x = g_nxMk[i].x; p.y = g_nxMk[i].y; p.z = g_nxMk[i].z;
        CVector o;
        ((void (*)(CVector *, CVector *, float *, float *, bool, bool)) (g_libGTASA + (VER_x32 ? 0x005C57E8 + 1 : 0x6E9DF8)))(&p, &o, 0, 0, 0, 0);
        if (o.z < 1.0f) continue;
        char e[110];
        snprintf(e, sizeof(e), "%d,%.0f,%.0f,%s,%s;", g_nxMk[i].id, o.x, o.y, g_nxMk[i].kind, g_nxMk[i].label);
        strncat(out, e, sizeof(out) - strlen(out) - 1);
        shown++;
    }
    if (shown == 0 && g_nxMkSent == 0) return;
    g_nxMkSent = shown;
    pJavaWrapper->UpdateMarkers(out);
}
