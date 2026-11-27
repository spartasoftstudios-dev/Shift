#include "CityGrid.h"
#include "CityBoard.h"

namespace
{
constexpr int32 WorksColumn = 21;
constexpr int32 RailwayColumn = 23;
constexpr int32 CharterStreet = 33;
constexpr int32 UtilityColumn = 25;

FIntPoint WorksAt(int32 Side) { return {WorksColumn, CharterStreet - Side}; }
FIntPoint TerminalAt(int32 Side) { return {RailwayColumn, CharterStreet + 2 * Side}; }
FIntPoint PowerAt(int32 Side) { return {UtilityColumn, CharterStreet - Side}; }
FIntPoint WaterAt(int32 Side) { return {UtilityColumn, CharterStreet + Side}; }

int32 VillageIndex(ECityUse Use)
{
    return int32(Use) - int32(ECityUse::VillageCottage);
}
}

int32 FCityGrid::MaxIndustryLevel(ECityUse Use)
{
    switch (Use)
    {
    case ECityUse::VillageWell: case ECityUse::VillageFarm:
    case ECityUse::VillageGranary: case ECityUse::VillageMill:
        return 2;
    case ECityUse::VillageCottage: case ECityUse::VillageBakery: case ECityUse::VillageMarket:
    case ECityUse::VillageHall: case ECityUse::VillageInfirmary: case ECityUse::VillageFireWatch:
        return 1;
    default:
        return 0;
    }
}

bool FCityGrid::HasCharterMonument() const
{
    return !VillageSites[VillageIndex(ECityUse::FoundersMonument)].IsEmpty();
}

bool FCityGrid::AdvanceIndustrialRetrofit(FCityCell& Cell, float Seconds)
{
    if (Cell.IsDisabled() || Cell.IndustryLevel >= MaxIndustryLevel(Cell.Use)) return false;
    const bool bSecondTier = Cell.Use == ECityUse::VillageWell
        ? Industry.WaterDecision == 1
        : Village.Report.Deliveries.Y >= 16 && (Industry.SafetyDecision == 1 || Industry.LastGoodsShipped > 0);
    if (Cell.RetrofitSeconds <= 0.0f && ((!Cell.bRoadAccess && Cell.Use != ECityUse::VillageWell)
        || (Cell.IndustryLevel == 1 && !bSecondTier))) return false;

    const float Before = Cell.RetrofitSeconds;
    Cell.RetrofitSeconds += Seconds;
    if (Cell.RetrofitSeconds >= RetrofitDuration)
    {
        ++Cell.IndustryLevel;
        Cell.RetrofitSeconds = 0.0f;
        return true;
    }
    return Before == 0.0f || (Before < RetrofitDuration * .55f && Cell.RetrofitSeconds >= RetrofitDuration * .55f);
}

bool FCityGrid::ResolveIndustryPetition(bool bFund)
{
    if (!HasEraCampaign() || GetEra() < ECityEra::Industrial || Industry.Petition == 0) return false;
    const bool bWater = Industry.Petition == uint8(ECityIndustrialPetition::Water);
    uint8& Choice = bWater ? Industry.WaterDecision : Industry.SafetyDecision;
    const int32 Cost = bFund ? (bWater ? WaterPetitionCost : SafetyPetitionCost) : 0;
    if (Choice != 0 || (Cost > 0 && Cash < Cost)) return false;
    if (Cost > 0) Cash -= Cost;
    Choice = bFund ? 1 : 2;
    Industry.PendingCivicCost += Cost;
    Industry.LastDecision = uint8((bWater ? 0 : 2) + Choice);
    Industry.Petition = 0;
    Industry.PetitionFocus = {-1, -1};
    RefreshNetworks();
    return true;
}

void FCityGrid::SettleIndustrialPetitions(FCityMonthlyReport& Report)
{
    Industry.MonthlyCivicCost = Industry.PendingCivicCost;
    Report.EventCash -= Industry.MonthlyCivicCost;
    Industry.PendingCivicCost = 0;
    if (Industry.Petition != 0) return;

    const TArray<FIntPoint>& Wells = VillageSites[VillageIndex(ECityUse::VillageWell)];
    const TArray<FIntPoint>& Homes = VillageSites[VillageIndex(ECityUse::VillageCottage)];
    if (Industry.WaterDecision == 0 && !Wells.IsEmpty() && Homes.Num() >= 4)
    {
        const FIntPoint* Unserved = Homes.FindByPredicate([this](FIntPoint Home) { return !Cells[Index(Home)].bWatered; });
        Industry.Petition = uint8(ECityIndustrialPetition::Water);
        Industry.PetitionFocus = Unserved ? *Unserved : Wells[0];
    }
    else if (Industry.SafetyDecision == 0)
    {
        const TArray<FIntPoint>& Mills = VillageSites[VillageIndex(ECityUse::VillageMill)];
        const FIntPoint* SteamMill = Mills.FindByPredicate([this](FIntPoint Mill) { return Cells[Index(Mill)].IndustryLevel > 0; });
        const FCityCell* Works = Find(Industry.Site);
        if (SteamMill || (Works && Works->Use == ECityUse::Industrial && Works->bOccupied))
        {
            Industry.Petition = uint8(ECityIndustrialPetition::Safety);
            Industry.PetitionFocus = SteamMill ? *SteamMill : Industry.Site;
        }
    }
}

int32 FCityGrid::FindWorksPlan() const
{
    if (Find({17, CharterStreet})->Use != ECityUse::Road) return 0;
    const auto CanRouteStreet = [this](FIntPoint Position)
    {
        const FCityCell& Cell = *Find(Position);
        return Cell.Use == ECityUse::Road || (Cell.Use == ECityUse::Empty && !Cell.bPassengerStation);
    };
    const auto IsEmptyLot = [this](FIntPoint Position)
    {
        const FCityCell& Cell = *Find(Position);
        return Cell.Use == ECityUse::Empty && !Cell.bRail && !Cell.bLine && !Cell.bPipe;
    };
    for (int32 Side : {1, -1})
    {
        if (!IsEmptyLot(WorksAt(Side)) || !IsEmptyLot(TerminalAt(Side)) || !IsEmptyLot(PowerAt(Side)) || !IsEmptyLot(WaterAt(Side))
            || !CanRouteStreet({22, CharterStreet + Side}) || !CanRouteStreet({22, CharterStreet + 2 * Side})) continue;
        bool bOpen = true;
        for (int32 X = 18; X <= UtilityColumn && bOpen; ++X) bOpen = CanRouteStreet({X, CharterStreet});
        for (int32 X = 18; X <= 21 && bOpen; ++X) bOpen = IsEmptyLot({X, CharterStreet + Side});
        for (int32 X = 0; X <= RailwayColumn && bOpen; ++X)
        {
            const FCityCell& Cell = *Find({X, CharterStreet + 3 * Side});
            bOpen = (Cell.Use == ECityUse::Empty || Cell.Use == ECityUse::Road) && !Cell.bBusStop;
        }
        if (bOpen) return Side;
    }
    return 0;
}

bool FCityGrid::CanChooseIndustry(ECityIndustryChoice Choice) const
{
    if (!HasEraCampaign() || IsVillage() || Industry.Choice != 0) return false;
    if (Choice == ECityIndustryChoice::Market)
    {
        const int32 MarketType = int32(ECityUse::VillageMarket) - int32(ECityUse::VillageCottage);
        return Cash >= MarketInvestment && !VillageSites[MarketType].IsEmpty();
    }
    return Choice == ECityIndustryChoice::Brickworks && Cash >= BrickworksInvestment && FindWorksPlan() != 0;
}

bool FCityGrid::ChooseIndustry(ECityIndustryChoice Choice)
{
    if (!CanChooseIndustry(Choice)) return false;
    if (Choice == ECityIndustryChoice::Market)
    {
        const int32 MarketType = int32(ECityUse::VillageMarket) - int32(ECityUse::VillageCottage);
        Industry.Choice = uint8(Choice);
        Industry.Site = VillageSites[MarketType][0];
        ChargeConstruction(MarketInvestment);
        return true;
    }

    const int32 Side = FindWorksPlan();
    FCitySnapshot Plan = Snapshot();
    const auto Tile = [&Plan](FIntPoint Position) -> FCitySavedTile&
    {
        return Plan.Tiles[Position.X + Position.Y * Size];
    };
    const auto Street = [&Tile](FIntPoint Position)
    {
        FCitySavedTile& Lot = Tile(Position);
        Lot.Use = uint8(ECityUse::Road);
        Lot.bLine = Lot.bPipe = true;
        Lot.Landscaping = uint8(ECityLandscaping::Cleared);
    };
    const auto Build = [&Tile](FIntPoint Position, ECityUse Use, ECityDevelopment Development = ECityDevelopment::Local)
    {
        FCitySavedTile& Lot = Tile(Position);
        Lot = FCitySavedTile();
        Lot.Use = uint8(Use);
        Lot.Development = uint8(Development);
        Lot.Landscaping = uint8(ECityLandscaping::Cleared);
    };
    for (int32 X = 17; X <= UtilityColumn; ++X) Street({X, CharterStreet});
    Street({22, CharterStreet + Side});
    Street({22, CharterStreet + 2 * Side});
    for (int32 X = 0; X <= RailwayColumn; ++X)
    {
        FCitySavedTile& Track = Tile({X, CharterStreet + 3 * Side});
        Track.bRail = true;
        Track.Landscaping = uint8(ECityLandscaping::Cleared);
    }
    for (int32 X = 18; X <= 21; ++X)
    {
        Build({X, CharterStreet + Side}, ECityUse::Residential, ECityDevelopment::BrickTerrace);
    }
    Build(WorksAt(Side), ECityUse::Industrial, ECityDevelopment::Brickworks);
    Build(TerminalAt(Side), ECityUse::RailTerminal);
    Build(PowerAt(Side), ECityUse::Plant);
    Build(WaterAt(Side), ECityUse::Pump);
    Plan.Cash -= BrickworksInvestment;
    Plan.ConstructionThisMonth += BrickworksInvestment;
    Plan.Industry.Choice = uint8(Choice);
    Plan.Industry.Site = WorksAt(Side);
    Plan.Industry.Debt = BrickworksLoan;
    Plan.Trade.bExportGoods = true;
    Plan.Trade.bImportMaterials = false;
    Plan.Trade.FreightSelection = uint8(ECityFreightSelection::Rail);
    return Restore(Plan);
}

bool FCityGrid::IsImprovedMarket(FIntPoint Position) const
{
    return Industry.Choice == uint8(ECityIndustryChoice::Market) && Industry.Site == Position;
}

bool FCityGrid::RespondToSmokePetition(ECitySmokeResponse Response)
{
    if (!Industry.bSmokePetition || Industry.SmokeResponse != 0
        || (Response != ECitySmokeResponse::Filters && Response != ECitySmokeResponse::Continue)) return false;
    if (Response == ECitySmokeResponse::Filters)
    {
        if (Cash < SmokeFilterCost) return false;
        Cash -= SmokeFilterCost;
        Industry.PendingPolicyCost = SmokeFilterCost;
    }
    Industry.bSmokePetition = false;
    Industry.SmokeResponse = uint8(Response);
    RefreshNetworks();
    return true;
}

void FCityGrid::SettleIndustryMonth(FCityMonthlyReport& Report)
{
    if (Industry.Choice == 0) return;
    Industry.ReportMonth = Month;
    if (Industry.Choice != uint8(ECityIndustryChoice::Brickworks)) return;
    const int32 Payment = FMath::Min3(46, Industry.Debt, FMath::Max(0, Cash) / 5);
    Cash -= Payment;
    Industry.Debt -= Payment;
    Industry.LastPayment = Payment;
    Industry.LastPolicyCost = Industry.PendingPolicyCost;
    Industry.PendingPolicyCost = 0;
    Report.EventCash -= Payment + Industry.LastPolicyCost;
    Industry.LastGoodsShipped = Report.FreightByMode.Y;
    Industry.LastRailIncome = Report.FreightCash;
    Industry.LastJobs = 0;
    Industry.LastBricks = 0;
    Industry.LastAirPollution = 0;
    const FCityCell* Works = Find(Industry.Site);
    if (!Works || Works->Development != ECityDevelopment::Brickworks || !Works->bOccupied) return;
    Industry.LastJobs = Works->Workers;
    Industry.LastBricks = Works->LastGoodsMoved;
    FIntPoint Focus = Industry.Site;
    for (int32 Y = -4; Y <= 4; ++Y)
    {
        for (int32 X = -4; X <= 4; ++X)
        {
            const FIntPoint Address = Industry.Site + FIntPoint(X, Y);
            const FCityCell* Home = Find(Address);
            if (Home && Home->bOccupied && (Home->Use == ECityUse::Residential || Home->Use == ECityUse::VillageCottage)
                && FMath::RoundToInt(Home->Pollution) > Industry.LastAirPollution)
            {
                Industry.LastAirPollution = FMath::RoundToInt(Home->Pollution);
                Focus = Address;
            }
        }
    }
    if (Industry.SmokeResponse == 0 && Industry.LastAirPollution >= 20)
    {
        Industry.bSmokePetition = true;
        Industry.SmokeFocus = Focus;
    }
}

bool ACityBoard::ChooseIndustry(ECityIndustryChoice Choice)
{
    if (!Grid.ChooseIndustry(Choice)) return false;
    if (Choice == ECityIndustryChoice::Brickworks) ++MapGeneration;
    ++StreetRevision;
    Redraw();
    return true;
}

bool ACityBoard::RespondToIndustrialSmoke(ECitySmokeResponse Response)
{
    if (!Grid.RespondToSmokePetition(Response)) return false;
    ++StreetRevision;
    Redraw();
    return true;
}

bool ACityBoard::ResolveIndustrialPetition(bool bFund)
{
    if (!Grid.ResolveIndustryPetition(bFund)) return false;
    ++StreetRevision;
    Redraw();
    return true;
}

bool ACityBoard::PrepareIndustrialCharter()
{
    if (!Grid.IsVillage()) return false;
    FCitySnapshot StartingTown = Grid.Snapshot();
    StartingTown.Month = 2;
    StartingTown.MonthTime = 0.0f;
    StartingTown.Village.MedievalPlaySeconds = FCityGrid::MedievalTimeRequired;
    StartingTown.Hazard.NextMonth = 10;
    const auto Tile = [&StartingTown](FIntPoint Site) -> FCitySavedTile&
    {
        return StartingTown.Tiles[Site.Y * FCityGrid::Size + Site.X];
    };
    FCitySavedTile& Well = Tile({17, 34});
    if (Well.Use == uint8(ECityUse::Empty))
    {
        Well.Use = uint8(ECityUse::VillageWell);
        Well.ConstructionSeconds = 4.0f;
        Well.Landscaping = uint8(ECityLandscaping::Cleared);
    }
    Tile({6, 32}).VillageStock.Y = 32;
    Tile({8, 32}).VillageStock = {12, 22};
    Tile({12, 32}).VillageStock = {12, 12};
    Tile({11, 34}).VillageStock.X = 38;
    if (!RestoreCity(StartingTown)) return false;
    if (!Grid.HasCharterMonument() && !Grid.Apply({11, 35}, ECityTool::FoundersMonument)) return false;
    Grid.RefreshNetworks();
    constexpr float Step = .125f;
    const int32 Frames = FMath::RoundToInt(Grid.GetEraReportTarget() * FCityGrid::MonthDuration / Step);
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        Grid.AdvanceVillage(Step);
        Grid.AdvanceConstruction(Step);
        Grid.AdvanceBudget(Step);
    }
    ++StreetRevision;
    Redraw();
    return Grid.CanAdvanceEra();
}
