#pragma once
#include <string>

struct ModConfig {
    // [General]
    bool  enableNPCs        = true;
    bool  enableCJ          = false;
    float animChance        = 1.0f;
    float blendDelta        = 4.0f;
    float playbackSpeedMin  = 0.85f;
    float playbackSpeedMax  = 1.10f;

    // [Events] (padrao: somente tiros)
    bool  enableBullet      = true;
    bool  enableHeadshot    = true;
    bool  enableMoving      = true;   // Somente tiros enquanto corre
    bool  enableClub        = false;
    bool  enableFire        = false;
    bool  enableExplosion   = false;

    // [Crawl]
    bool  enableCrawl       = false;
    float crawlChance       = 0.08f;  // 0.0 - 1.0
    float crawlDelayMin     = 2.0f;
    float crawlDelayMax     = 6.0f;
    float crawlDurationMin  = 5.0f;
    float crawlDurationMax  = 12.0f;
    bool  enableBloodTrail  = false;
    float bloodInterval     = 0.5f;

    // [Debug]
    bool  debugLog          = false;

    void Load(const std::string& iniPath);
    void SaveDefaultIfMissing(const std::string& iniPath) const;
};
