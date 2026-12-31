#pragma once
#include "skin_catalog.hpp"
#include <cstddef>
namespace curtis_skin_ids {
// Only weapon/knife identifiers absent from the VISION catalogue.
// Source: SkinsID.txt; a name-to-ID mapping is not proof an asset is loaded.
inline constexpr skin_catalog::entry extra[] = {
    {240329,15,"","DesertEagle_JadeStone"},
    {240330,43,"","M4A1_JadeStone"},
    {240406,11,"","G22_TreasureHunter"},
    {10240323,63,"","S1_FabM_CloudLily"},
    {10240324,17,"","S1_FiveSeven_BurningMist"},
    {10240325,54,"","S1_Mallard_InkWash"},
    {10240326,45,"","S1_AKR12_YearOfTheHorse"},
    {10240327,70,"","S1_Mantis_InkWash"},
    {11240323,63,"","S1_FabM_CloudLily_StatTrack"},
    {11240324,17,"","S1_FiveSeven_BurningMist_StatTrack"},
    {11240325,54,"","S1_Mallard_InkWash_StatTrack"},
    {11240326,45,"","S1_AKR12_YearOfTheHorse_StatTrack"},
    {20240323,63,"","S2_FabM_CloudLily"},
    {20240324,17,"","S2_FiveSeven_BurningMist"},
    {20240325,54,"","S2_Mallard_InkWash"},
    {20240326,45,"","S2_AKR12_YearOfTheHorse"},
    {20240327,70,"","S2_Mantis_InkWash"},
    {21240323,63,"","S2_FabM_CloudLily_StatTrack"},
    {21240324,17,"","S2_FiveSeven_BurningMist_StatTrack"},
    {21240325,54,"","S2_Mallard_InkWash_StatTrack"},
    {21240326,45,"","S2_AKR12_YearOfTheHorse_StatTrack"},
    {30240323,63,"","S3_FabM_CloudLily"},
    {30240324,17,"","S3_FiveSeven_BurningMist"},
    {30240325,54,"","S3_Mallard_InkWash"},
    {30240326,45,"","S3_AKR12_YearOfTheHorse"},
    {30240327,70,"","S3_Mantis_InkWash"},
    {31240323,63,"","S3_FabM_CloudLily_StatTrack"},
    {31240324,17,"","S3_FiveSeven_BurningMist_StatTrack"},
    {31240325,54,"","S3_Mallard_InkWash_StatTrack"},
    {31240326,45,"","S3_AKR12_YearOfTheHorse_StatTrack"},
};
inline const skin_catalog::entry* find(int id) {
    for (const auto& item : skin_catalog::entries) if (item.id == id) return &item;
    for (const auto& item : extra) if (item.id == id) return &item;
    return nullptr;
}
inline bool compatible(int weapon, int skin) {
    const auto* e = find(skin);
    return e && e->weapon == weapon;
}
} // namespace curtis_skin_ids
