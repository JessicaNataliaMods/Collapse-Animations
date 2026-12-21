#include "Config.h"
#include <Windows.h>
#include <fstream>
#include <cstdlib>

static float ReadFloat(const char* sec, const char* key, float def, const char* path) {
    char buf[64]{};
    GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), path);
    if (buf[0] == '\0') return def;
    return static_cast<float>(std::atof(buf));
}

static bool ReadBool(const char* sec, const char* key, bool def, const char* path) {
    return GetPrivateProfileIntA(sec, key, def ? 1 : 0, path) != 0;
}

void ModConfig::SaveDefaultIfMissing(const std::string& iniPath) const {
    DWORD attr = GetFileAttributesA(iniPath.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES) return;

    std::ofstream f(iniPath);
    if (!f.is_open()) return;
    f << "[General]\n"
      << "EnableNPCs=1\n"
      << "EnableCJ=0\n"
      << "AnimChance=1.0\n"
      << "BlendDelta=4.0\n"
      << "PlaybackSpeedMin=0.85\n"
      << "PlaybackSpeedMax=1.10\n"
      << "\n[Events]\n"
      << "EnableBullet=1\n"
      << "EnableHeadshot=1\n"
      << "EnableMoving=1\n"
      << "EnableClub=0\n"
      << "EnableFire=0\n"
      << "EnableExplosion=0\n"
      << "\n[Crawl]\n"
      << "EnableCrawl=0\n"
      << "CrawlChance=0.25\n"
      << "CrawlDelayMin=2.0\n"
      << "CrawlDelayMax=6.0\n"
      << "CrawlDurationMin=5.0\n"
      << "CrawlDurationMax=12.0\n"
      << "EnableBloodTrail=1\n"
      << "BloodInterval=0.5\n"
      << "\n[Debug]\n"
      << "DebugLog=0\n";
}

void ModConfig::Load(const std::string& iniPath) {
    SaveDefaultIfMissing(iniPath);
    const char* p = iniPath.c_str();

    enableNPCs       = ReadBool ("General", "EnableNPCs",       enableNPCs, p);
    enableCJ         = ReadBool ("General", "EnableCJ",         ReadBool("General", "EnablePlayers", enableCJ, p), p);
    animChance       = ReadFloat("General", "AnimChance",       animChance, p);
    blendDelta       = ReadFloat("General", "BlendDelta",       blendDelta, p);
    playbackSpeedMin = ReadFloat("General", "PlaybackSpeedMin", playbackSpeedMin, p);
    playbackSpeedMax = ReadFloat("General", "PlaybackSpeedMax", playbackSpeedMax, p);

    enableBullet     = ReadBool ("Events", "EnableBullet",    enableBullet, p);
    enableHeadshot   = ReadBool ("Events", "EnableHeadshot",  enableHeadshot, p);
    enableClub       = ReadBool ("Events", "EnableClub",      enableClub, p);
    enableFire       = ReadBool ("Events", "EnableFire",      enableFire, p);
    enableExplosion  = ReadBool ("Events", "EnableExplosion", enableExplosion, p);
    enableMoving     = ReadBool ("Events", "EnableMoving",    enableMoving, p);

    enableCrawl      = ReadBool ("Crawl", "EnableCrawl",      enableCrawl, p);
    crawlChance      = ReadFloat("Crawl", "CrawlChance",      crawlChance, p);
    crawlDelayMin    = ReadFloat("Crawl", "CrawlDelayMin",    crawlDelayMin, p);
    crawlDelayMax    = ReadFloat("Crawl", "CrawlDelayMax",    crawlDelayMax, p);
    crawlDurationMin = ReadFloat("Crawl", "CrawlDurationMin", crawlDurationMin, p);
    crawlDurationMax = ReadFloat("Crawl", "CrawlDurationMax", crawlDurationMax, p);
    enableBloodTrail = ReadBool ("Crawl", "EnableBloodTrail", enableBloodTrail, p);
    bloodInterval    = ReadFloat("Crawl", "BloodInterval",    bloodInterval, p);

    debugLog         = ReadBool ("Debug", "DebugLog", debugLog, p);
}
