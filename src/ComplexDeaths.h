#pragma once
#include "Config.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class CPed;
class CPedDamageResponseCalculator;
class CPedDamageResponse;
class CAnimBlock;
class CAnimBlendHierarchy;
class CAnimBlendAssociation;

enum PedDeathPhase : uint8_t {
    PHASE_SKIPPED = 0,
    PHASE_DYING,
    PHASE_WAIT_CRAWL,
    PHASE_CRAWLING,
    PHASE_CRAWL_STOP,
    PHASE_DONE
};

struct LastHitInfo {
    uint8_t  bodyPart     = 3;
    uint32_t weaponType   = 0;
    float    damage       = 0.0f;
    bool     hasDamager   = false;
    float    shotYaw      = 0.0f;
    bool     wasBackshot  = false;
    bool     wasMoving    = false;
    bool     wasInVehicle = false;
    bool     wasInAir     = false;
    bool     wasDowned    = false;
    uint32_t timeMs       = 0;
};

struct ActivePedDeath {
    PedDeathPhase        phase = PHASE_SKIPPED;
    CAnimBlendHierarchy* activeHier = nullptr;
    CAnimBlendHierarchy* deathHier = nullptr;
    CAnimBlendHierarchy* prevHier = nullptr;
    std::string          animName;
    float                speed = 1.0f;
    float                timer = 0.0f;
    float                limit = 0.0f;
    float                bloodTimer = 0.0f;
    bool                 isHeadshot = false;
    bool                 canCrawl = false;
    bool                 loggedDiag = false;
};

struct AnimEntry {
    std::string          name;
    std::string          fallDir; // "back", "fwd", "left", "right"
    CAnimBlendHierarchy* hier = nullptr;
};

class ComplexDeaths {
public:
    static ComplexDeaths& Get();

    void Init(const std::string& moduleDir);
    void Shutdown();

    void OnProcessScripts();
    void OnPedDtor(CPed* ped);
    void OnDamageResponse(CPedDamageResponseCalculator* calc, CPed* ped, CPedDamageResponse& response);

private:
    ComplexDeaths() = default;

    bool LoadIfpAndManifest(const std::string& moduleDir);
    void InstallDamageHook();
    void Log(const char* fmt, ...) const;

    bool IsPedEligible(CPed* ped) const;
    std::string ChooseCategory(CPed* ped, const LastHitInfo* hit, bool& outIsHead, bool& outCanCrawl) const;
    CAnimBlendHierarchy* PickRandomHier(const std::string& cat, const std::string& desiredDir, std::string& outName) const;
    void StartDeathAnim(CPed* ped);
    void SuppressVanillaDeathAnims(CPed* ped, CAnimBlendHierarchy* keepHier, CAnimBlendHierarchy* blendFromHier = nullptr);
    CAnimBlendAssociation* PlayNativeAnim(CPed* ped, CAnimBlendHierarchy* hier, bool looped, float speed, float blendDeltaOverride = -1.0f, CAnimBlendHierarchy* blendFromHier = nullptr);
    void BeginCrawlStop(CPed* ped, ActivePedDeath& d);
    void SpawnBloodDecal(CPed* ped);

    static float NormalizeAngle(float a);
    static float Rand01();
    static float RandRange(float lo, float hi);

    ModConfig                                                m_cfg;
    std::string                                              m_moduleDir;
    std::string                                              m_logPath;
    CAnimBlock*                                              m_animBlock = nullptr;
    std::unordered_map<std::string, std::vector<AnimEntry>>  m_categories;
    std::unordered_map<CPed*, LastHitInfo>                   m_lastHits;
    std::unordered_map<CPed*, ActivePedDeath>                m_activePeds;
    bool                                                     m_initialized = false;
    bool                                                     m_ifpLoadAttempted = false;
    bool                                                     m_ifpLoaded = false;
    bool                                                     m_damageHookInstalled = false;
};
