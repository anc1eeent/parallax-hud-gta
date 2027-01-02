#include "games/sa/hud/HudValues.h"

#include <plugin.h>
#include <CCamera.h>
#include <CDarkel.h>
#include <CHud.h>
#include <CKeyGen.h>
#include <CModelInfo.h>
#include <CPlayerPed.h>
#include <CRadar.h>
#include <CStats.h>
#include <CTimer.h>
#include <CTxdStore.h>
#include <CWanted.h>
#include <CWeaponInfo.h>
#include <CWorld.h>
#include <common.h>
#include <eCamMode.h>
#include <eWeaponFire.h>

#include <algorithm>
#include <cmath>

#include "core/Input.h"
#include "games/sa/Localization.h"
#include "games/sa/map/GameInfo.h"

namespace parallax::sa::hud
{
    namespace
    {
        float Share(float value, float most)
        {
            return most > 0.0f ? std::clamp(value / most, 0.0f, 1.0f) : 0.0f;
        }

        bool Aims()
        {
            switch (TheCamera.m_aCams[TheCamera.m_nActiveCam].m_nMode)
            {
            case MODE_AIMWEAPON:
            case MODE_AIMWEAPON_FROMCAR:
            case MODE_AIMWEAPON_ATTACHED:
            case MODE_SNIPER:
            case MODE_ROCKETLAUNCHER:
            case MODE_ROCKETLAUNCHER_HS:
            case MODE_M16_1STPERSON:
            case MODE_HELICANNON_1STPERSON:
            case MODE_CAMERA:
                return true;
            default:
                return false;
            }
        }

        // The picture that the stock HUD shows: a texture with the name of the weapon's model and "ICON" behind it.
        RwRaster* PictureOf(int model)
        {
            if (model <= 0)
            {
                const RwTexture* fist = CHud::Sprites[HUDSPRITE_FIST].m_pTexture;
                return fist ? fist->raster : nullptr;
            }
            const CBaseModelInfo* info = CModelInfo::GetModelInfo(model);
            const TxdDef* textures = info ? CTxdStore::ms_pTxdPool->GetAt(info->m_nTxdIndex) : nullptr;
            if (!textures || !textures->m_pRwDictionary)
            {
                return nullptr; // not loaded yet
            }
            const RwTexture* picture = RwTexDictionaryFindHashNamedTexture(textures->m_pRwDictionary,
                                                                           CKeyGen::AppendStringToKey(info->m_nKey, "ICON"));
            return picture ? picture->raster : nullptr;
        }

        bool HasAmmunition(const CWeapon& weapon, const CWeaponInfo& info)
        {
            switch (weapon.m_eWeaponType)
            {
            case WEAPONTYPE_UNARMED:
            case WEAPONTYPE_DETONATOR:
            case WEAPONTYPE_DILDO1:
            case WEAPONTYPE_DILDO2:
            case WEAPONTYPE_VIBE1:
            case WEAPONTYPE_VIBE2:
            case WEAPONTYPE_FLOWERS:
            case WEAPONTYPE_CANE:
            case WEAPONTYPE_PARACHUTE:
                return false;
            default:
                return info.m_nWeaponFire != WEAPON_FIRE_USE && info.m_nSlot > 1 && !CDarkel::FrenzyOnGoing();
            }
        }

        // By the rules of the stock HUD.
        void ReadWeapon(Values& values, CPlayerPed& ped)
        {
            const CWeapon& weapon = *ped.GetWeapon();
            const CWeaponInfo& info = *CWeaponInfo::GetWeaponInfo(weapon.m_eWeaponType, ped.GetWeaponSkill());
            values.weapon = weapon.m_eWeaponType;
            values.weaponPicture = PictureOf(info.m_nModelId);
            values.fights = Aims() || weapon.m_nState == WEAPONSTATE_FIRING || weapon.m_nState == WEAPONSTATE_RELOADING;

            constexpr int kEndless = 9999;
            const int total = static_cast<int>(weapon.m_nAmmoTotal);
            const int loaded = static_cast<int>(weapon.m_nAmmoInClip);
            if (!HasAmmunition(weapon, info) || total - loaded >= kEndless)
            {
                return;
            }
            const bool hasMagazine = info.m_nAmmoClip > 1 && info.m_nAmmoClip < 1000;
            if (!hasMagazine)
            {
                values.reserve = total;
                return;
            }
            // A flamethrower counts its fuel in tenths.
            const int unit = weapon.m_eWeaponType == WEAPONTYPE_FTHROWER ? 10 : 1;
            values.magazine = loaded / unit;
            values.reserve = (total - loaded) / unit;
        }

        void ReadWanted(Values& values, const CWanted& wanted)
        {
            constexpr unsigned int kNewMilliseconds = 2000;
            values.stars = static_cast<int>(wanted.m_nWantedLevel);
            values.lostStars = static_cast<int>(wanted.m_nWantedLevelBeforeParole);
            values.starsNew = CTimer::m_snTimeInMilliseconds < wanted.m_nLastTimeWantedLevelChanged + kNewMilliseconds;
        }

        void ReadPlace(Values& values)
        {
            const game_info::Player player = game_info::FindPlayer();
            values.player.place = {player.x, player.y, player.z};
            values.heading = player.heading;

            CVehicle* vehicle = FindPlayerVehicle();
            if (!vehicle)
            {
                return;
            }
            constexpr float kStepsInSecond = 50.0f; // the game counts its speeds in meters per fiftieth of a second
            const CVector& speed = FindPlayerSpeed();
            values.player.speed = std::hypot(speed.x, speed.y) * kStepsInSecond;
            const bool aircraft = vehicle->m_nVehicleSubClass == VEHICLE_PLANE || vehicle->m_nVehicleSubClass == VEHICLE_HELI;
            values.player.travel = aircraft ? map::Travel::Flying : map::Travel::Driving;
        }

        std::string TextOf(const char* text)
        {
            return text ? localization::FromGame(text) : std::string();
        }
    }

    std::optional<Values> Read()
    {
        CPlayerPed* ped = FindPlayerPed();
        if (!ped || !ped->m_pPlayerData)
        {
            return std::nullopt;
        }
        const CPlayerInfo& info = CWorld::Players[CWorld::PlayerInFocus];
        Values values;
        values.health = Share(ped->m_fHealth, info.m_nMaxHealth);
        values.armor = ped->m_fArmour > 1.0f ? Share(ped->m_fArmour, info.m_nMaxArmour) : 0.0f;
        values.breath = Share(ped->m_pPlayerData->m_fBreath, CStats::GetFatAndMuscleModifier(STAT_MOD_AIR_IN_LUNG));
        if (!info.m_bDoesNotGetTired)
        {
            values.stamina = Share(ped->m_pPlayerData->m_fTimeCanRun, CStats::GetFatAndMuscleModifier(STAT_MOD_TIME_CAN_RUN));
        }
        values.money = info.m_nDisplayMoney;
        ReadWeapon(values, *ped);
        if (const CWanted* wanted = ped->m_pPlayerData->m_pWanted)
        {
            ReadWanted(values, *wanted);
        }
        ReadPlace(values);

        values.zone = TextOf(CHud::m_pZoneName);
        values.vehicle = TextOf(CHud::m_pVehicleName);
        values.helpShown = CHud::m_nHelpMessageState != 0 && CHud::m_pHelpMessage[0] != '\0';
        values.asked = input::IsDown(VK_TAB) || CHud::bDrawingVitalStats;
        return values;
    }
}
