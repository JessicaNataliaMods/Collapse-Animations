#include "ComplexDeaths.h"

#include "plugin.h"
#include "CPed.h"
#include "CPools.h"
#include "CTimer.h"
#include "CWorld.h"
#include "CShadows.h"
#include "Fx_c.h"
#include "CAnimManager.h"
#include "CAnimBlock.h"
#include "CAnimBlendHierarchy.h"
#include "CAnimBlendAssociation.h"
#include "CPedDamageResponseCalculator.h"
#include "CPedDamageResponse.h"
#include "common.h"
#include "eWeaponType.h"
#include "ePedState.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <algorithm>

using namespace plugin;

static constexpr float PI_F = 3.14159265358979323846f;

// ---------------------------------------------------------------------------
// Damage Hook (GTA SA 1.0 US: 0x4B5B27)
// ---------------------------------------------------------------------------
static void (__fastcall *g_origComputeDamage)(
    CPedDamageResponseCalculator* self, void* /*edx*/, CPed* ped, CPedDamageResponse& response, bool bSpeak
) = nullptr;

static void __fastcall HookedComputeDamage(
    CPedDamageResponseCalculator* self, void* edx, CPed* ped, CPedDamageResponse& response, bool bSpeak
) {
    if (g_origComputeDamage) {
        g_origComputeDamage(self, edx, ped, response, bSpeak);
    }
    if (self && ped) {
        ComplexDeaths::Get().OnDamageResponse(self, ped, response);
    }
}

// ---------------------------------------------------------------------------
// ComplexDeaths implementation
// ---------------------------------------------------------------------------
ComplexDeaths& ComplexDeaths::Get() {
    static ComplexDeaths inst;
    return inst;
}

float ComplexDeaths::NormalizeAngle(float a) {
    while (a >  PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}

float ComplexDeaths::Rand01() {
    return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
}

float ComplexDeaths::RandRange(float lo, float hi) {
    if (hi <= lo) return lo;
    return lo + Rand01() * (hi - lo);
}

void ComplexDeaths::Log(const char* fmt, ...) const {
    if (!m_cfg.debugLog || m_logPath.empty()) return;
    FILE* f = nullptr;
    fopen_s(&f, m_logPath.c_str(), "a");
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    std::fprintf(f, "\n");
    va_end(args);
    std::fclose(f);
}

bool ComplexDeaths::LoadIfpAndManifest(const std::string& moduleDir) {
    std::string ifpPath = moduleDir + "complex_deaths.ifp";
    std::string txtPath = moduleDir + "complex_deaths.txt";

    RwStream* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, ifpPath.c_str());
    if (!stream) {
        ifpPath = "complex_deaths.ifp";
        txtPath = "complex_deaths.txt";
        stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, ifpPath.c_str());
    }
    if (!stream) {
        Log("[Error] Failed to open complex_deaths.ifp");
        return false;
    }

    // Register block "cdeaths" and load the ANP3 IFP uncompressed into GTA SA's CAnimManager
    CAnimManager::RegisterAnimBlock("cdeaths");
    CAnimManager::LoadAnimFile(stream, false, nullptr);
    RwStreamClose(stream, nullptr);

    m_animBlock = CAnimManager::GetAnimationBlock("cdeaths");
    if (!m_animBlock || !m_animBlock->bLoaded) {
        Log("[Error] CAnimManager failed to load block 'cdeaths'");
        return false;
    }
    m_animBlock->usRefs++; // Pin block in memory permanently

    // Parse manifest (cat=ifpName=fallDir)
    std::ifstream mf(txtPath);
    if (!mf.is_open()) {
        Log("[Error] Failed to open %s", txtPath.c_str());
        return false;
    }

    int loadedCount = 0;
    std::string line;
    while (std::getline(mf, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
        size_t eq1 = line.find('=');
        if (eq1 == std::string::npos) continue;
        size_t eq2 = line.find('=', eq1 + 1);
        std::string cat = line.substr(0, eq1);
        std::string animName = (eq2 == std::string::npos) ? line.substr(eq1 + 1) : line.substr(eq1 + 1, eq2 - eq1 - 1);
        std::string fallDir  = (eq2 == std::string::npos) ? "back" : line.substr(eq2 + 1);
        CAnimBlendHierarchy* hier = CAnimManager::GetAnimation(animName.c_str(), m_animBlock);
        if (hier) {
            m_categories[cat].push_back({ animName, fallDir, hier });
            loadedCount++;
        }
    }

    auto itSample = m_categories.find("bd_torso");
    if (itSample != m_categories.end() && !itSample->second.empty()) {
        auto* h = itSample->second[0].hier;
        Log("[Verify] %s: seqs=%u compressed=%d totalTime=%.2fs",
            itSample->second[0].name.c_str(), (unsigned)h->m_nSeqCount, h->m_bRunningCompressed ? 1 : 0, h->m_fTotalTime);
    }

    Log("[Init] Loaded native IFP 'cdeaths' (%d anims in %d categories, blockCount=%d)",
        loadedCount, (int)m_categories.size(), m_animBlock->animationCount);
    return loadedCount > 0;
}

void ComplexDeaths::InstallDamageHook() {
    constexpr uintptr_t CALL_SITE = 0x4B5B27;
    uint8_t opcode = *reinterpret_cast<uint8_t*>(CALL_SITE);
    if (opcode == 0xE8) {
        int32_t rel = *reinterpret_cast<int32_t*>(CALL_SITE + 1);
        uintptr_t currentTarget = CALL_SITE + 5 + rel;
        g_origComputeDamage = reinterpret_cast<decltype(g_origComputeDamage)>(currentTarget);
        patch::RedirectCall(CALL_SITE, HookedComputeDamage);
        m_damageHookInstalled = true;
        Log("[Hook] Chained 0x4B5B27 -> 0x%08X", static_cast<unsigned int>(currentTarget));
    }
}

void ComplexDeaths::Init(const std::string& moduleDir) {
    if (m_initialized) return;
    std::srand(static_cast<unsigned int>(std::time(nullptr)));

    m_moduleDir = moduleDir;
    m_logPath = moduleDir + "CollapseAnimations.log";
    m_cfg.Load(moduleDir + "CollapseAnimations.ini");
    InstallDamageHook();
    m_initialized = true;
}

void ComplexDeaths::Shutdown() {
    m_activePeds.clear();
    m_lastHits.clear();
    m_categories.clear();
    m_animBlock = nullptr;
    m_ifpLoadAttempted = false;
    m_ifpLoaded = false;
    m_initialized = false;
}

void ComplexDeaths::OnPedDtor(CPed* ped) {
    m_activePeds.erase(ped);
    m_lastHits.erase(ped);
}

static bool IsPedInAnyVehicle(CPed* ped) {
    if (!ped) return false;
    if (ped->bInVehicle || ped->m_pVehicle != nullptr) return true;
    switch (ped->m_ePedState) {
    case PEDSTATE_DRIVING:
    case PEDSTATE_PASSENGER:
    case PEDSTATE_TAXI_PASSENGER:
    case PEDSTATE_ENTER_CAR:
    case PEDSTATE_EXIT_CAR:
    case PEDSTATE_CARJACK:
    case PEDSTATE_DRAGGED_FROM_CAR:
    case PEDSTATE_STEAL_CAR:
        return true;
    default:
        return false;
    }
}

static bool IsPedDownedOnGround(CPed* ped) {
    if (!ped) return false;
    if (ped->bFallenDown || ped->bKnockedUpIntoAir || ped->bKnockedOffBike || ped->UseGroundColModel()) {
        return true;
    }
    if (ped->m_ePedState == PEDSTATE_FALL || ped->m_ePedState == PEDSTATE_GETUP) {
        return true;
    }
    // Check live head bone height above ground to catch any knocked-down/lying ped
    if (ped->m_pRwClump) {
        RpHAnimHierarchy* hier = GetAnimHierarchyFromSkinClump(ped->m_pRwClump);
        if (hier && hier->pMatrixArray && hier->pNodeInfo && hier->numNodes > 0) {
            for (int i = 0; i < hier->numNodes; ++i) {
                if (hier->pNodeInfo[i].nodeID == 5) { // Head
                    CVector pedPos = ped->GetPosition();
                    float headZ = hier->pMatrixArray[i].pos.z;
                    if (hier->flags & rpHANIMHIERARCHYLOCALSPACEMATRICES) {
                        headZ += pedPos.z;
                    }
                    bool foundG = false;
                    float gz = CWorld::FindGroundZFor3DCoord(pedPos.x, pedPos.y, pedPos.z + 0.5f, &foundG, nullptr);
                    if (foundG && (headZ - gz) < 0.95f) {
                        return true;
                    }
                    break;
                }
            }
        }
    }
    return false;
}

static bool IsExplosionWeapon(uint32_t weapon) {
    return (weapon == WEAPONTYPE_GRENADE || weapon == WEAPONTYPE_RLAUNCHER || weapon == WEAPONTYPE_RLAUNCHER_HS ||
            weapon == WEAPONTYPE_ROCKET || weapon == WEAPONTYPE_ROCKET_HS ||
            weapon == WEAPONTYPE_SATCHEL_CHARGE || weapon == 0x33u);
}

static bool IsBulletWeapon(uint32_t weapon) {
    return (weapon >= WEAPONTYPE_PISTOL && weapon <= WEAPONTYPE_SNIPERRIFLE) ||
           (weapon == WEAPONTYPE_MINIGUN);
}

static bool IsMeleeWeapon(uint32_t weapon) {
    return (weapon == WEAPONTYPE_UNARMED || weapon == WEAPONTYPE_BRASSKNUCKLE || weapon == WEAPONTYPE_GOLFCLUB ||
            weapon == WEAPONTYPE_NIGHTSTICK || weapon == WEAPONTYPE_KNIFE || weapon == WEAPONTYPE_BASEBALLBAT ||
            weapon == WEAPONTYPE_SHOVEL || weapon == WEAPONTYPE_POOLCUE || weapon == WEAPONTYPE_KATANA ||
            weapon == WEAPONTYPE_CHAINSAW || weapon == WEAPONTYPE_DILDO1 || weapon == WEAPONTYPE_DILDO2 ||
            weapon == WEAPONTYPE_VIBE1 || weapon == WEAPONTYPE_VIBE2 || weapon == WEAPONTYPE_CANE);
}

void ComplexDeaths::OnDamageResponse(CPedDamageResponseCalculator* calc, CPed* ped, CPedDamageResponse& response) {
    if (!m_ifpLoaded) return;

    // Overkill: shooting a crawling ped smoothly relaxes them onto the ground
    auto activeIt = m_activePeds.find(ped);
    if (activeIt != m_activePeds.end()) {
        auto& d = activeIt->second;
        if (d.phase == PHASE_WAIT_CRAWL) {
            d.phase = PHASE_DONE;
        } else if (d.phase == PHASE_CRAWLING) {
            BeginCrawlStop(ped, d);
            Log("[Overkill] Ped %p smoothly relaxing from crawl", ped);
        }
        return;
    }

    LastHitInfo hit;
    hit.bodyPart     = calc->m_bodyPart;
    hit.weaponType   = static_cast<uint32_t>(calc->m_weaponType);
    hit.damage       = calc->m_fDamageFactor;
    hit.wasMoving    = (ped->m_vecMoveSpeed.Magnitude2D() > 0.16f);
    hit.wasInVehicle = IsPedInAnyVehicle(ped);
    hit.wasInAir     = ped->bIsInTheAir || !ped->bIsStanding || (ped->m_ePedState == PEDSTATE_FALL) || (ped->m_vecMoveSpeed.z < -0.15f);
    hit.wasDowned    = IsPedDownedOnGround(ped);
    hit.timeMs       = CTimer::m_snTimeInMilliseconds;

    if (calc->m_pDamager) {
        CVector pedPos = ped->GetPosition();
        CVector dmgPos = calc->m_pDamager->GetPosition();
        float dx = dmgPos.x - pedPos.x;
        float dy = dmgPos.y - pedPos.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len > 0.05f) {
            hit.hasDamager = true;
            hit.shotYaw = std::atan2(-dx, dy);
            CVector fwd = ped->GetForward();
            float dot = (dx / len) * fwd.x + (dy / len) * fwd.y;
            hit.wasBackshot = (dot < -0.35f);
        }
    }

    m_lastHits[ped] = hit;
}

bool ComplexDeaths::IsPedEligible(CPed* ped) const {
    if (!ped || !ped->m_pRwClump) return false;
    if (ped->IsPlayer() && !m_cfg.enableCJ) return false;
    if (!ped->IsPlayer() && !m_cfg.enableNPCs) return false;
    if (IsPedInAnyVehicle(ped)) return false;
    if (ped->bSubmergedInWater) return false;
    if (ped->m_pAttachedTo != nullptr) return false;
    if (IsPedDownedOnGround(ped)) return false;
    // Allow explosion blasts that just lifted the ped slightly off the ground
    bool isExpDeath = m_cfg.enableExplosion && IsExplosionWeapon(static_cast<uint32_t>(ped->m_nLastWeaponDamage));
    if (!isExpDeath && (ped->bIsInTheAir || ped->m_vecMoveSpeed.z < -0.15f)) return false;
    return true;
}

std::string ComplexDeaths::ChooseCategory(CPed* ped, const LastHitInfo* hit, bool& outIsHead, bool& outCanCrawl) const {
    outIsHead = false;
    outCanCrawl = false;

    uint32_t weapon = hit ? hit->weaponType : static_cast<uint32_t>(ped->m_nLastWeaponDamage);
    uint8_t bodyPart = hit ? hit->bodyPart : 3;

    // Explosions can bypass 0x4B5B27 or lift the ped off the ground on the blast frame
    if (IsExplosionWeapon(weapon)) {
        if (!m_cfg.enableExplosion) return "";
        if (hit && (hit->wasInVehicle || hit->wasDowned)) return "";
        return "exp";
    }

    // All other deaths require a recent hit while standing on foot
    if (!hit) return "";
    if (hit->wasInVehicle || hit->wasInAir || hit->wasDowned) return "";

    // Reject falls (54), car ram/runover (49, 50), drowning (53)
    if (weapon == 49u || weapon == 50u || weapon == 53u || weapon == 54u) {
        return "";
    }

    // Fire
    if (ped->m_pFire != nullptr || weapon == WEAPONTYPE_FTHROWER || weapon == WEAPONTYPE_MOLOTOV || weapon == WEAPONTYPE_FLARE) {
        return m_cfg.enableFire ? "fire" : "";
    }

    // Melee / Club
    if (IsMeleeWeapon(weapon)) {
        if (!m_cfg.enableClub) return "";
        outCanCrawl = true;
        return "club";
    }

    // Gunshots / Bullets
    if (!IsBulletWeapon(weapon) || !m_cfg.enableBullet) {
        return "";
    }

    if ((hit->wasMoving || ped->m_vecMoveSpeed.Magnitude2D() > 0.16f) && m_cfg.enableMoving) {
        return "moving";
    }

    outCanCrawl = true;
    if (bodyPart == 9) {
        outIsHead = true;
        outCanCrawl = false;
        if (!m_cfg.enableHeadshot) return "";
        return "bd_head";
    }
    if (bodyPart == 3 || bodyPart == 4) return "bd_torso";
    if (bodyPart == 5) return "bd_larm";
    if (bodyPart == 6) return "bd_rarm";
    if (bodyPart == 7) return "bd_lleg";
    if (bodyPart == 8) return "bd_rleg";

    return "dying";
}

CAnimBlendHierarchy* ComplexDeaths::PickRandomHier(const std::string& cat, const std::string& desiredDir, std::string& outName) const {
    // 1. Try exact category + exact fall direction matching the bullet angle
    if (!desiredDir.empty()) {
        auto it = m_categories.find(cat);
        if (it != m_categories.end()) {
            std::vector<const AnimEntry*> matches;
            for (const auto& e : it->second) {
                if (e.fallDir == desiredDir) matches.push_back(&e);
            }
            if (!matches.empty()) {
                const auto* pick = matches[static_cast<size_t>(std::rand()) % matches.size()];
                outName = pick->name;
                return pick->hier;
            }
        }
        // 2. Fallback: any bullet/death category matching the exact fall direction (so back/side shots ALWAYS fall the right way!)
        if (cat != "fire" && cat != "crawl" && cat != "exp" && cat != "moving") {
            std::vector<const AnimEntry*> dirPool;
            for (const auto& kv : m_categories) {
                if (kv.first == "fire" || kv.first == "crawl" || kv.first == "exp" || kv.first == "moving") continue;
                for (const auto& e : kv.second) {
                    if (e.fallDir == desiredDir) dirPool.push_back(&e);
                }
            }
            if (!dirPool.empty()) {
                const auto* pick = dirPool[static_cast<size_t>(std::rand()) % dirPool.size()];
                outName = pick->name;
                return pick->hier;
            }
        }
    }

    // 3. Standard category fallback
    auto it = m_categories.find(cat);
    if (it == m_categories.end() || it->second.empty()) {
        it = m_categories.find("dying");
        if (it == m_categories.end() || it->second.empty()) return nullptr;
    }
    const auto& vec = it->second;
    const auto& pick = vec[static_cast<size_t>(std::rand()) % vec.size()];
    outName = pick.name;
    return pick.hier;
}

void ComplexDeaths::SuppressVanillaDeathAnims(CPed* ped, CAnimBlendHierarchy* keepHier, CAnimBlendHierarchy* blendFromHier) {
    if (!ped || !ped->m_pRwClump) return;
    // Mute competing vanilla associations without deleting them, while keeping blendFromHier
    // untouched so CAnimManager::BlendAnimation can smoothly crossfade between our animations!
    for (auto* a = RpAnimBlendClumpGetFirstAssociation(ped->m_pRwClump); a; a = RpAnimBlendGetNextAssociation(a)) {
        if (a->m_pHierarchy != keepHier && a->m_pHierarchy != blendFromHier) {
            a->m_nFlags &= ~(ANIMATION_TRANLSATE_X | ANIMATION_TRANLSATE_Y);
            a->m_fSpeed = 0.0f;
            a->m_fBlendAmount = 0.0f;
            a->m_fBlendDelta = 0.0f;
        }
    }
}

CAnimBlendAssociation* ComplexDeaths::PlayNativeAnim(CPed* ped, CAnimBlendHierarchy* hier, bool looped, float speed, float blendDeltaOverride, CAnimBlendHierarchy* blendFromHier) {
    if (!ped || !ped->m_pRwClump || !hier) return nullptr;
    int flags = ANIMATION_STARTED | ANIMATION_TRANLSATE_X | ANIMATION_TRANLSATE_Y;
    if (ped->IsPlayer()) {
        flags |= ANIMATION_INDESTRUCTIBLE;
    }
    if (looped) {
        flags |= ANIMATION_LOOPED;
    }

    if (hier->m_bRunningCompressed) {
        CAnimManager::UncompressAnimation(hier);
    }
    SuppressVanillaDeathAnims(ped, hier, blendFromHier);
    float bDelta = (blendDeltaOverride > 0.0f) ? blendDeltaOverride : m_cfg.blendDelta;
    CAnimBlendAssociation* assoc = CAnimManager::BlendAnimation(ped->m_pRwClump, hier, flags, bDelta);
    if (assoc) {
        assoc->m_fSpeed = speed;
        assoc->m_nFlags |= ANIMATION_STARTED;
        assoc->m_nFlags &= ~ANIMATION_FREEZE_LAST_FRAME;
    }
    return assoc;
}

void ComplexDeaths::BeginCrawlStop(CPed* ped, ActivePedDeath& d) {
    if (!ped || !ped->m_pRwClump) {
        d.phase = PHASE_DONE;
        return;
    }
    CAnimBlendHierarchy* crawlHier = d.activeHier;
    // Stop crawl loop & translation immediately, keeping its current pose as the crossfade source
    for (auto* a = RpAnimBlendClumpGetFirstAssociation(ped->m_pRwClump); a; a = RpAnimBlendGetNextAssociation(a)) {
        if (a->m_pHierarchy == crawlHier) {
            a->m_nFlags &= ~(ANIMATION_LOOPED | ANIMATION_TRANLSATE_X | ANIMATION_TRANLSATE_Y);
            a->m_fSpeed = 0.25f;
            a->m_fBlendDelta = -1.4f;
        }
    }
    // Smoothly blend (~0.7s) into the relaxed final lying frame of the ped's death animation
    if (d.deathHier) {
        CAnimBlendAssociation* restAssoc = PlayNativeAnim(ped, d.deathHier, false, 0.0f, 1.4f, crawlHier);
        if (restAssoc) {
            restAssoc->m_nFlags &= ~(ANIMATION_TRANLSATE_X | ANIMATION_TRANLSATE_Y);
            restAssoc->m_fCurrentTime = d.deathHier->m_fTotalTime;
            restAssoc->m_fSpeed = 0.0f;
        }
        d.prevHier = crawlHier;
        d.activeHier = d.deathHier;
        d.phase = PHASE_CRAWL_STOP;
        d.timer = 0.0f;
        d.limit = 0.85f;
    } else {
        d.phase = PHASE_DONE;
    }
}

void ComplexDeaths::StartDeathAnim(CPed* ped) {
    ActivePedDeath d;
    if (Rand01() > m_cfg.animChance) {
        d.phase = PHASE_SKIPPED;
        m_activePeds[ped] = d;
        return;
    }

    const LastHitInfo* hit = nullptr;
    auto hitIt = m_lastHits.find(ped);
    if (hitIt != m_lastHits.end() && (CTimer::m_snTimeInMilliseconds - hitIt->second.timeMs) < 2500) {
        hit = &hitIt->second;
    }

    bool isHead = false, canCrawl = false;
    std::string cat = ChooseCategory(ped, hit, isHead, canCrawl);
    if (cat.empty()) {
        d.phase = PHASE_SKIPPED;
        m_activePeds[ped] = d;
        return;
    }

    // Determine desired fall direction from the exact shot angle relative to the ped's facing!
    // rel == 0: front shot -> fall "back"; rel == +-PI: back shot -> fall "fwd"
    // rel == +PI/2: attacker on ped's LEFT -> fall "right"; rel == -PI/2: attacker on ped's RIGHT -> fall "left"
    std::string desiredDir;
    if (hit && hit->hasDamager && cat != "moving" && cat != "fire") {
        float rel = NormalizeAngle(hit->shotYaw - ped->m_fCurrentRotation);
        if (std::fabs(rel) <= 0.96f) {          // <= 55 deg: front
            desiredDir = "back";
        } else if (std::fabs(rel) >= 2.18f) {   // >= 125 deg: back
            desiredDir = "fwd";
        } else if (rel > 0.0f) {                // attacker on left -> fall right
            desiredDir = "right";
        } else {                                // attacker on right -> fall left
            desiredDir = "left";
        }
    }

    std::string animName;
    CAnimBlendHierarchy* hier = PickRandomHier(cat, desiredDir, animName);
    if (!hier) {
        d.phase = PHASE_SKIPPED;
        m_activePeds[ped] = d;
        return;
    }

    // Zero vanilla bullet/knockback velocity so the ped doesn't hop/lunge forward before the collapse starts!
    ped->m_vecMoveSpeed = CVector(0.0f, 0.0f, 0.0f);

    float speed = RandRange(m_cfg.playbackSpeedMin, m_cfg.playbackSpeedMax);
    CAnimBlendAssociation* assoc = PlayNativeAnim(ped, hier, false, speed);
    if (!assoc) {
        d.phase = PHASE_SKIPPED;
        m_activePeds[ped] = d;
        return;
    }

    d.phase = PHASE_DYING;
    d.activeHier = hier;
    d.deathHier = hier;
    d.prevHier = nullptr;
    d.animName = animName;
    d.speed = speed;
    d.isHeadshot = isHead;
    d.canCrawl = canCrawl && m_cfg.enableCrawl;
    d.timer = 0.0f;
    d.limit = (hier->m_fTotalTime > 0.1f) ? (hier->m_fTotalTime / std::max(0.2f, speed)) : 2.5f;

    m_activePeds[ped] = d;
    Log("[Death] ped=%p cat=%s dir=%s anim=%s dur=%.2fs spd=%.2f part=%u",
        ped, cat.c_str(), desiredDir.c_str(), animName.c_str(), d.limit, speed,
        hit ? (unsigned)hit->bodyPart : 0u);
}

void ComplexDeaths::SpawnBloodDecal(CPed* ped) {
    if (!m_cfg.enableBloodTrail || !ped) return;
    CVector pos = ped->GetPosition();
    if (gpBloodPoolTex) {
        CVector p(pos.x, pos.y, pos.z - 0.85f);
        float r = RandRange(0.25f, 0.45f);
        CShadows::AddPermanentShadow(SHADOW_DEFAULT, gpBloodPoolTex, &p, r, 0.0f, 0.0f, -r, 170, 140, 0, 0, 4.0f, 25000, 1.0f);
    }
    CVector origin(pos.x, pos.y, pos.z - 0.75f);
    CVector dir(RandRange(-0.25f, 0.25f), RandRange(-0.25f, 0.25f), 0.2f);
    g_fx.AddBlood(origin, dir, 2, 0.5f);
}

void ComplexDeaths::OnProcessScripts() {
    if (!m_initialized) return;
    if (!m_ifpLoaded) {
        if (m_ifpLoadAttempted) return;
        if (CAnimManager::ms_numAnimBlocks <= 0) return; // Wait until CAnimManager::Initialise() has finished!
        m_ifpLoadAttempted = true;
        m_ifpLoaded = LoadIfpAndManifest(m_moduleDir);
        if (!m_ifpLoaded) return;
    }

    float dt = CTimer::ms_fTimeStep * (1.0f / 50.0f);
    if (dt <= 0.0f || dt > 0.2f) dt = 0.016f;

    // 1. Detect newly dying peds
    auto* pool = CPools::ms_pPedPool;
    if (pool) {
        for (int i = 0; i < pool->m_nSize; ++i) {
            CPed* ped = pool->GetAt(i);
            if (!IsPedEligible(ped)) continue;

            bool isDead = (ped->m_fHealth <= 0.0f) ||
                          (ped->m_ePedState == PEDSTATE_DIE) ||
                          (ped->m_ePedState == PEDSTATE_DEAD);

            auto it = m_activePeds.find(ped);
            if (isDead && it == m_activePeds.end()) {
                StartDeathAnim(ped);
            } else if (!isDead && it != m_activePeds.end()) {
                if (ped->m_pRwClump && it->second.activeHier) {
                    for (auto* a = RpAnimBlendClumpGetFirstAssociation(ped->m_pRwClump); a; a = RpAnimBlendGetNextAssociation(a)) {
                        if (a->m_pHierarchy == it->second.activeHier || a->m_pHierarchy == it->second.deathHier) {
                            a->m_nFlags &= ~ANIMATION_INDESTRUCTIBLE;
                            a->m_fBlendDelta = -8.0f;
                        }
                    }
                }
                m_activePeds.erase(it);
            }
        }
    }

    // 2. Keep active native death / crawl animations in control & handle crawl transition
    for (auto it = m_activePeds.begin(); it != m_activePeds.end(); ++it) {
        CPed* ped = it->first;
        ActivePedDeath& d = it->second;
        if (!ped || !ped->m_pRwClump || d.phase == PHASE_SKIPPED) continue;

        if (d.activeHier) {
            // Keep prevHier alive while crossfading into crawl or crawl-stop
            CAnimBlendHierarchy* blendSrc = (d.timer < 0.9f) ? d.prevHier : nullptr;
            SuppressVanillaDeathAnims(ped, d.activeHier, blendSrc);

            // Ensure our association is still alive & advancing
            CAnimBlendAssociation* curAssoc = nullptr;
            for (auto* a = RpAnimBlendClumpGetFirstAssociation(ped->m_pRwClump); a; a = RpAnimBlendGetNextAssociation(a)) {
                if (a->m_pHierarchy == d.activeHier) {
                    curAssoc = a;
                    break;
                }
            }
            if (!curAssoc && (d.phase == PHASE_DYING || d.phase == PHASE_CRAWLING)) {
                curAssoc = PlayNativeAnim(ped, d.activeHier, d.phase == PHASE_CRAWLING, d.speed);
                if (curAssoc) {
                    curAssoc->m_fCurrentTime = std::min(d.timer * d.speed, d.activeHier->m_fTotalTime);
                    curAssoc->m_fBlendAmount = 1.0f;
                }
            }
            if (curAssoc && (d.phase == PHASE_DYING || d.phase == PHASE_CRAWLING)) {
                if (d.activeHier->m_bRunningCompressed) {
                    CAnimManager::UncompressAnimation(d.activeHier);
                }
                curAssoc->m_nFlags |= ANIMATION_STARTED;
                curAssoc->m_nFlags &= ~ANIMATION_FREEZE_LAST_FRAME;
                curAssoc->m_fSpeed = d.speed;
                if (curAssoc->m_fBlendAmount < 1.0f && curAssoc->m_fBlendDelta <= 0.0f) {
                    curAssoc->m_fBlendDelta = (d.phase == PHASE_CRAWLING) ? 1.5f : m_cfg.blendDelta;
                }
                if (ped->m_ePedState == PEDSTATE_DEAD) {
                    curAssoc->m_fCurrentTime += dt * d.speed;
                    if (d.phase == PHASE_CRAWLING && d.activeHier->m_fTotalTime > 0.05f &&
                        curAssoc->m_fCurrentTime >= d.activeHier->m_fTotalTime) {
                        curAssoc->m_fCurrentTime = std::fmod(curAssoc->m_fCurrentTime, d.activeHier->m_fTotalTime);
                    } else if (curAssoc->m_fCurrentTime > d.activeHier->m_fTotalTime) {
                        curAssoc->m_fCurrentTime = d.activeHier->m_fTotalTime;
                    }
                }
            }
        }

        if (d.phase == PHASE_DYING) {
            d.timer += dt;
            if (d.timer < 0.18f) {
                ped->m_vecMoveSpeed = CVector(0.0f, 0.0f, 0.0f);
            }
            if (d.timer >= d.limit) {
                if (d.canCrawl && Rand01() < m_cfg.crawlChance) {
                    d.phase = PHASE_WAIT_CRAWL;
                    d.timer = 0.0f;
                    d.limit = RandRange(m_cfg.crawlDelayMin, m_cfg.crawlDelayMax);
                } else {
                    d.phase = PHASE_DONE;
                }
            }
        } else if (d.phase == PHASE_WAIT_CRAWL) {
            d.timer += dt;
            if (d.timer >= d.limit) {
                std::string crawlName;
                CAnimBlendHierarchy* cHier = PickRandomHier("crawl", "", crawlName);
                CAnimBlendHierarchy* fromHier = d.deathHier;
                if (cHier && PlayNativeAnim(ped, cHier, true, 0.9f, 1.5f, fromHier)) {
                    // Gently fade out the lying death pose over ~0.65s as crawl blends in
                    for (auto* a = RpAnimBlendClumpGetFirstAssociation(ped->m_pRwClump); a; a = RpAnimBlendGetNextAssociation(a)) {
                        if (a->m_pHierarchy == fromHier) {
                            a->m_fBlendDelta = -1.5f;
                        }
                    }
                    d.phase = PHASE_CRAWLING;
                    d.prevHier = fromHier;
                    d.activeHier = cHier;
                    d.animName = crawlName;
                    d.speed = 0.9f;
                    d.timer = 0.0f;
                    d.limit = RandRange(m_cfg.crawlDurationMin, m_cfg.crawlDurationMax);
                    d.bloodTimer = 0.0f;
                    Log("[Crawl] ped=%p anim=%s dur=%.1fs", ped, crawlName.c_str(), d.limit);
                } else {
                    d.phase = PHASE_DONE;
                }
            }
        } else if (d.phase == PHASE_CRAWLING) {
            d.timer += dt;
            d.bloodTimer += dt;
            if (d.bloodTimer >= m_cfg.bloodInterval) {
                d.bloodTimer = 0.0f;
                SpawnBloodDecal(ped);
            }
            if (d.timer >= d.limit) {
                BeginCrawlStop(ped, d);
            }
        } else if (d.phase == PHASE_CRAWL_STOP) {
            d.timer += dt;
            if (d.timer >= d.limit) {
                d.prevHier = nullptr;
                d.phase = PHASE_DONE;
            }
        }
    }
}
