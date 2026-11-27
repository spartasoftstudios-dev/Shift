#include "CityBoard.h"
#include "CityMobility.h"
#include "CityTransit.h"

namespace
{
const FIntPoint OfficeLots[] = {{20, 34}, {21, 36}};
const FIntPoint StoreLots[] = {{19, 36}, {21, 34}};
const FIntPoint ExistingCourt(18, 34);
const FIntPoint ApartmentLots[] = {{17, 34}, {20, 36}};
const FIntPoint ShuttleWest(10, 35), ShuttleEast(20, 35);
constexpr int32 ApartmentInvestment = 90;

FCitySavedTile& LotAt(FCitySnapshot& Snapshot, FIntPoint Lot)
{
    return Snapshot.Tiles[Lot.X + Lot.Y * FCityGrid::Size];
}

void SetLot(FCitySavedTile& Lot, ECityUse Use, ECityDevelopment Development, float Progress, FIntPoint Frontage)
{
    Lot = {};
    Lot.Use = uint8(Use);
    Lot.Development = uint8(Development);
    Lot.ConstructionSeconds = Progress;
    Lot.Frontage = Frontage;
    Lot.Landscaping = uint8(ECityLandscaping::Cleared);
}

void ExtendStreet(FCitySavedTile& Lot)
{
    Lot.Use = uint8(ECityUse::Road);
    Lot.bLine = Lot.bPipe = true;
    Lot.Landscaping = uint8(ECityLandscaping::Cleared);
}
}

TOptional<FIntPoint> ACityBoard::PrepareDowntownShowcase()
{
    if (!PrepareEconomyShowcase() || !PrepareTourismShowcase()) return {};
    FCitySnapshot Setup = Grid.Snapshot();
    for (int32 X = 6; X <= 22; ++X) ExtendStreet(LotAt(Setup, {X, 35}));
    for (int32 X = 16; X <= 22; ++X) ExtendStreet(LotAt(Setup, {X, 33}));
    for (int32 X : {6, 16, 22}) ExtendStreet(LotAt(Setup, {X, 34}));

    SetLot(LotAt(Setup, ExistingCourt), ECityUse::Residential, ECityDevelopment::Apartments, 11.0f, {0, 1});
    for (int32 X : {9, 10, 11})
    {
        SetLot(LotAt(Setup, {X, 36}), ECityUse::Residential, ECityDevelopment::Local, 6.0f, {0, -1});
    }
    for (FIntPoint Office : OfficeLots)
    {
        SetLot(LotAt(Setup, Office), ECityUse::Commercial, ECityDevelopment::Office, 12.0f, {0, 35 - Office.Y});
    }
    for (FIntPoint Store : StoreLots)
    {
        FCitySavedTile& Lot = LotAt(Setup, Store);
        SetLot(Lot, ECityUse::Commercial, ECityDevelopment::Local, 7.0f, {0, 35 - Store.Y});
        Lot.GoodsStock = 12;
    }
    SetLot(LotAt(Setup, {18, 36}), ECityUse::Park, ECityDevelopment::Local, 0.0f, {0, -1});
    Setup.bTransitOpen = true;
    Setup.MonthTime = 0.0f;
    if (!RestoreCity(Setup)) return {};
    DowntownStart = Grid.Snapshot();
    return FIntPoint(18, 35);
}

int32 ACityBoard::DowntownCost(ECityDowntownChoice Choice)
{
    switch (Choice)
    {
    case ECityDowntownChoice::Apartments: return UE_ARRAY_COUNT(ApartmentLots) * ApartmentInvestment;
    case ECityDowntownChoice::Shuttle: return 2 * FCityGrid::Cost(ECityTool::BusStop);
    default: return 0;
    }
}

bool ACityBoard::StartDowntownTrial(ECityDowntownChoice Choice)
{
    if (!DowntownStart || DowntownChoice || Choice >= ECityDowntownChoice::Count) return false;
    FCitySnapshot Setup = *DowntownStart;
    const int32 Cost = DowntownCost(Choice);
    if (Setup.Cash < Cost) return false;
    Setup.Cash -= Cost;
    Setup.ConstructionThisMonth += Cost;
    if (Choice == ECityDowntownChoice::Apartments)
    {
        for (FIntPoint Lot : ApartmentLots)
        {
            SetLot(LotAt(Setup, Lot), ECityUse::Residential, ECityDevelopment::Apartments, 0.0f, {0, 35 - Lot.Y});
        }
    }
    else if (Choice == ECityDowntownChoice::Shuttle)
    {
        LotAt(Setup, ShuttleWest).bBusStop = true;
        LotAt(Setup, ShuttleEast).bBusStop = true;
        Setup.TransitLines.Add({false, ShuttleWest, ShuttleEast});
    }
    if (!RestoreCity(Setup)) return false;
    DowntownChoice = Choice;
    DowntownResults[static_cast<int32>(Choice)].Reset();
    DowntownFrameSeconds = 0.0f;
    Clock.SetHourOfDay(FCityClock::AfternoonHour);
    Clock.SetSpeed(ECitySpeed::Normal);
    return true;
}

void ACityBoard::FinishDowntownTrial(const FCityTransitStats& Traffic)
{
    if (!DowntownChoice || Grid.GetMonth() == DowntownStart->Month) return;
    FCityDowntownResult Result;
    for (FIntPoint Office : OfficeLots)
    {
        const FCityCell& Lot = *Grid.Find(Office);
        if (!Lot.IsOffice()) continue;
        Result.OfficeCapacity += Lot.JobCapacity();
        Result.OfficeJobs += Lot.Workers;
    }
    for (FIntPoint Shop : StoreLots)
    {
        const FCityCell& Lot = *Grid.Find(Shop);
        if (Lot.Use == ECityUse::Commercial && !Lot.IsOffice()) Result.ShopSales += Lot.LastGoodsMoved;
    }
    int32 Rent = 0;
    int32 Households = 0;
    for (FIntPoint Address : {ExistingCourt, ApartmentLots[0], ApartmentLots[1]})
    {
        const FCityCell& Lot = *Grid.Find(Address);
        if (Lot.Use != ECityUse::Residential || !Lot.bOccupied || Lot.IsInformalHome()) continue;
        Rent += Lot.Rent * Lot.HouseholdCount();
        Households += Lot.HouseholdCount();
    }
    if (Households > 0) Result.AverageRent = float(Rent) / Households;
    Result.CarDepartures = Traffic.CarsStarted;
    Result.TransitBoardings = Traffic.Boarded;
    DowntownResults[static_cast<int32>(DowntownChoice.GetValue())] = Result;
    DowntownChoice.Reset();
    Clock.SetSpeed(ECitySpeed::Paused);
}
