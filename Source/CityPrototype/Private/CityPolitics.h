#pragma once

#include "CoreMinimal.h"

enum class ECityOrdinance : uint8
{
    RecyclingPickup, CleanIndustry, ClinicAccess,
    EfficientRoutes, StreetMaintenance, WaterworksTraining, GridModernization, WastePrevention, YardWaste,
    MaterialRecovery, NeighborhoodWatch, FirePrevention, SchoolTutoring, CollegePartnership,
    LibraryEvenings, ParkStewardship, MuseumPass, ShopfrontGrants, StarterHomes, LocalSuppliers,
    HeavyTruckFees, ParkingMeters, IndustrialInspection, CleanFreight, EnergyRetrofits,
    WaterRepairCrews, SaferCrossings, QuietHours, HealthScreening, WeekendMarkets, Count
};
constexpr int32 CityOrdinanceCount = static_cast<int32>(ECityOrdinance::Count);

enum class ECityModifier : uint8
{
    None, StreetSpeed, UtilityBuild, WasteCapacity, Safety, Health, Education, Culture,
    IndustryPollution, RecyclingSort, WasteReduction, HomeGrowth, ShopGrowth, IndustryGrowth,
    Happiness, ShopRevenue, IndustryRevenue, Count
};

struct FCityPolicyEffect
{
    ECityModifier Kind = ECityModifier::None;
    int32 Amount = 0;
};

struct FCityOrdinanceSpec
{
    const TCHAR* Name;
    const TCHAR* Effect;
    int32 MonthlyCost;
    FCityPolicyEffect Primary;
    FCityPolicyEffect Secondary;
};

enum class ECityAgendaTrigger : uint8 { Open, Waste, Roads, Power, Water, Homes, Shops, Industry, Civic };

struct FCityAgendaChoice
{
    const TCHAR* Label;
    const TCHAR* Summary;
    int32 Cost = 0;
    FCityPolicyEffect Effect;
    int32 Duration = 0;
    int32 Trust = 0;
    ECityOrdinance Law = ECityOrdinance::Count;
};

struct FCityAgendaSpec
{
    const TCHAR* Title;
    const TCHAR* Detail;
    ECityAgendaTrigger Trigger;
    bool bPetition;
    FCityAgendaChoice Choices[2];
    bool bIndustrialOnly = false;
};

enum class ECityPromise : uint8
{
    HomeTax, ShopTax, Roads, Power, Water, Waste, Health, Education, Safety, Culture, Balanced, Recycling, Count
};
constexpr int32 CityPromiseCount = static_cast<int32>(ECityPromise::Count);

struct FCityPromiseSpec
{
    const TCHAR* Name;
    const TCHAR* Requirement;
};

enum class ECityNewsKind : uint8 { Agenda, Council, Election, Resolution };
enum class ECityVoteKind : uint8 { None, Budget, Enact, Repeal };

constexpr int32 CityCouncilSeats = 5;
const TCHAR* CityCouncilSeatName(int32 Seat);
TConstArrayView<FCityAgendaSpec> CityAgendaCatalog();
const FCityPromiseSpec& CityPromiseSpec(ECityPromise Promise);

struct FCityElectionPoll
{
    int32 Electorate = 0;
    float Support = 0;
    float Happiness = 0;
    float Tax = 0;
    float Services = 0;
    float Promises = 0;
    float Trust = 0;
};
