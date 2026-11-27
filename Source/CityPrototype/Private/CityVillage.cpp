#include "CityBoard.h"
#include "CityStreets.h"
#include "Algo/AnyOf.h"

namespace
{
int32 SiteIndex(ECityUse Use)
{
    return int32(Use) - int32(ECityUse::VillageCottage);
}

int32 TileDistance(FIntPoint A, FIntPoint B)
{
    return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
}

constexpr ECityUse Producers[] = {ECityUse::VillageFarm, ECityUse::VillageMill, ECityUse::VillageBakery};
constexpr ECityUse Customers[] = {ECityUse::VillageMill, ECityUse::VillageBakery, ECityUse::VillageMarket};
constexpr int32 CartCapacity = 8;

bool CarriesFrom(ECityUse Use, int32 Cargo)
{
    return Use == Producers[Cargo] || (Cargo == 0 && Use == ECityUse::VillageGranary);
}
}

void FCityGrid::RefreshVillageServices()
{
    for (auto& Sites : VillageSites) Sites.Reset();
    if (IsVillage())
    {
        ServiceNeeds = {};
        for (auto& Gap : ServiceGaps) Gap.Reset();
    }
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Cell = Cells[Tile];
        if (!IsVillageSite(Cell.Use)) continue;
        const FIntPoint Site = PositionAt(Tile);
        FIntPoint Road;
        Cell.bWatered = false;
        Cell.bRoadAccess = FindRoadAccess(Site, Road);
        if (Cell.bRoadAccess) Cell.RoadFrontage = Road - Site;
        Cell.bOccupied = Cell.BuildingStage() == EBuildingStage::Complete && !Cell.IsDisabled()
            && (Cell.bRoadAccess || Cell.Use == ECityUse::VillageWell)
            && (Cell.Use != ECityUse::VillageCottage || (Cell.Residents() > 0
                && (!PacesGrowth() || Cell.SettlingSeconds >= MoveInDelay(Site))));
        if (Cell.bOccupied) VillageSites[SiteIndex(Cell.Use)].Add(Site);
        if (IsVillage())
        {
            ++ServiceNeeds.TrackedLots;
            if (!Cell.bRoadAccess && Cell.Use != ECityUse::VillageWell)
            {
                ServiceGaps[int32(ECityService::Road)].Add(Site);
            }
        }
    }
    for (FIntPoint Home : VillageSites[SiteIndex(ECityUse::VillageCottage)])
    {
        FCityCell& Cell = Cells[Index(Home)];
        Cell.bWatered = (!IsVillage() && Cell.bPipedWater) || HasVillageWellWater(Home);
        if (IsVillage() && !Cell.bWatered) ServiceGaps[int32(ECityService::Water)].Add(Home);
    }
    if (IsVillage())
    {
        ServiceNeeds.MissingRoad = ServiceGaps[int32(ECityService::Road)].Num();
        ServiceNeeds.MissingWater = ServiceGaps[int32(ECityService::Water)].Num();
        ServiceNeeds.MissingServices = ServiceNeeds.MissingRoad + ServiceNeeds.MissingWater;
    }
    VillageCarts.RemoveAll([this](const FCityVillageCart& Cart)
    {
        return !Cells[Index(Cart.From)].bOccupied || !CarriesFrom(Cells[Index(Cart.From)].Use, Cart.Cargo)
            || !Cells[Index(Cart.To)].bOccupied || Cells[Index(Cart.To)].Use != Customers[Cart.Cargo]
            || Algo::AnyOf(Cart.Route.TrackTiles, [this](FIntPoint Road) { return Cells[Index(Road)].Use != ECityUse::Road; });
    });
    RefreshVillageFood();
}

bool FCityGrid::HasVillageWellWater(FIntPoint Position) const
{
    const int32 Range = Hazard.Kind == uint8(ECityHazard::Drought) ? VillageWellRange - 2 : VillageWellRange;
    return Algo::AnyOf(VillageSites[SiteIndex(ECityUse::VillageWell)], [this, Position, Range](FIntPoint Well)
    {
        return InCivicRange(Position, Well, Range + 2 * Cells[Index(Well)].IndustryLevel);
    });
}

void FCityGrid::RefreshVillageFood()
{
    VillageFood = FIntVector::ZeroValue;
    for (int32 Cargo = 0; Cargo < UE_ARRAY_COUNT(Producers); ++Cargo)
    {
        for (FIntPoint Site : VillageSites[SiteIndex(Producers[Cargo])])
        {
            if (Cargo < 2) VillageFood[Cargo] += Cells[Index(Site)].VillageStock.Y;
        }
        for (FIntPoint Site : VillageSites[SiteIndex(Customers[Cargo])])
        {
            VillageFood[Cargo] += Cells[Index(Site)].VillageStock.X;
        }
    }
    for (FIntPoint Store : VillageSites[SiteIndex(ECityUse::VillageGranary)])
        VillageFood.X += Cells[Index(Store)].VillageStock.Y;
    RefreshHarvestFocus();
}

void FCityGrid::RefreshHarvestFocus()
{
    HarvestFocus.Reset();
    HarvestDistrict = INDEX_NONE;
    if (!IsVillage()) return;
    if (Village.Decision && Contains(Village.ReliefFocus))
    {
        HarvestFocus = Village.ReliefFocus;
        HarvestDistrict = LotDistrict(*HarvestFocus);
        return;
    }
    struct FSupply { int32 Need = 0, Bread = 0; TOptional<FIntPoint> Home, Market; };
    TArray<FSupply> Districts;
    Districts.SetNum(DistrictCount);
    for (FIntPoint Home : VillageSites[SiteIndex(ECityUse::VillageCottage)])
    {
        const int32 Id = LotDistrict(Home);
        if (!Districts.IsValidIndex(Id)) continue;
        FSupply& Supply = Districts[Id];
        Supply.Need += 4;
        if (!Supply.Home) Supply.Home = Home;
    }
    for (FIntPoint Shop : VillageSites[SiteIndex(ECityUse::VillageMarket)])
    {
        const int32 Id = LotDistrict(Shop);
        if (!Districts.IsValidIndex(Id)) continue;
        FSupply& Supply = Districts[Id];
        const int32 Bread = Cells[Index(Shop)].VillageStock.X;
        Supply.Bread += Bread;
        if (!Supply.Market || Bread < Cells[Index(*Supply.Market)].VillageStock.X) Supply.Market = Shop;
    }
    int32 Worst = MIN_int32;
    for (int32 Id = 0; Id < Districts.Num(); ++Id)
    {
        const FSupply& Supply = Districts[Id];
        if (!Supply.Home || Supply.Need - Supply.Bread <= Worst) continue;
        Worst = Supply.Need - Supply.Bread;
        HarvestFocus = Supply.Market ? Supply.Market : Supply.Home;
        HarvestDistrict = Id;
    }
}

bool FCityGrid::HasReliefMill() const
{
    return HarvestDistrict != INDEX_NONE && Algo::AnyOf(VillageSites[SiteIndex(ECityUse::VillageMill)],
        [this](FIntPoint Mill) { return LotDistrict(Mill) == HarvestDistrict; });
}

TOptional<FIntPoint> FCityGrid::FindImportFarm() const
{
    if (HasReliefMill())
        for (FIntPoint Farm : VillageSites[SiteIndex(ECityUse::VillageFarm)])
            if (LotDistrict(Farm) == HarvestDistrict && Cells[Index(Farm)].VillageStock.Y <= VillageStockLimit - VillageImportGrain)
                return Farm;
    return {};
}

int32 FCityGrid::GetLocalReliefGrain() const
{
    int32 Available = 0;
    if (HasReliefMill())
        for (FIntPoint Store : VillageSites[SiteIndex(ECityUse::VillageGranary)])
            if (LotDistrict(Store) == HarvestDistrict)
                Available += FMath::Min(Cells[Index(Store)].VillageStock.X, VillageStockLimit - Cells[Index(Store)].VillageStock.Y);
    return FMath::Min(Available, Village.bReservePolicy ? VillageStockLimit : ReliefGrainLimit);
}

int32 FCityGrid::GranaryCapacity(FIntPoint Site) const
{
    return 20 + 14 * Cells[Index(Site)].IndustryLevel;
}

FIntPoint FCityGrid::GetGranaryReserve() const
{
    FIntPoint Total(0, 0);
    for (FIntPoint Site : VillageSites[SiteIndex(ECityUse::VillageGranary)])
    {
        Total.X += Cells[Index(Site)].VillageStock.X;
        Total.Y += GranaryCapacity(Site);
    }
    return Total;
}

int32 FCityGrid::GetReserveCartage() const
{
    return Village.bReservePolicy ? 4 * FMath::DivideAndRoundUp(GetLocalReliefGrain(), CartCapacity) : 0;
}

bool FCityGrid::SetGranaryReservePolicy(bool bEnabled)
{
    if (!IsVillage() || Village.Decision != uint8(ECityVillageDecision::None)) return false;
    Village.bReservePolicy = bEnabled;
    return true;
}

TOptional<FIntPoint> FCityGrid::FindHarvestField() const
{
    if (!HarvestFocus || !HasReliefMill() || Cash < Cost(ECityTool::VillageFarm)) return {};
    for (int32 Radius = 1; Radius <= 6; ++Radius)
        for (int32 X = -Radius; X <= Radius; ++X)
        {
            const int32 Y = Radius - FMath::Abs(X);
            for (int32 Offset : {-Y, Y})
            {
                const FIntPoint Plot = *HarvestFocus + FIntPoint(X, Offset);
                if (CanApply(Plot, ECityTool::VillageFarm) && LotDistrict(Plot) == HarvestDistrict) return Plot;
            }
        }
    return {};
}

bool FCityGrid::CanRespondToGrainPetition(ECityVillageDecision Choice) const
{
    if (!HasGrainPetition() || Village.Decision != uint8(ECityVillageDecision::None)) return false;
    if (Choice == ECityVillageDecision::RationBread) return true;
    if (Choice == ECityVillageDecision::ReleaseReserve)
    {
        const int32 Cartage = GetReserveCartage();
        return GetLocalReliefGrain() > 0 && (Cartage == 0 || Cash >= Cartage);
    }
    if (Choice == ECityVillageDecision::HoldReserve) return Village.bReservePolicy && GetLocalReliefGrain() > 0;
    if (Choice == ECityVillageDecision::SowField) return FindHarvestField().IsSet();
    return Choice == ECityVillageDecision::ImportGrain && Cash >= VillageImportCost && FindImportFarm().IsSet();
}

bool FCityGrid::RespondToGrainPetition(ECityVillageDecision Choice)
{
    if (!CanRespondToGrainPetition(Choice)) return false;
    if (Village.bReservePolicy && (Choice == ECityVillageDecision::ReleaseReserve || Choice == ECityVillageDecision::HoldReserve))
    {
        const auto OtherChoice = Choice == ECityVillageDecision::ReleaseReserve ? ECityVillageDecision::HoldReserve : ECityVillageDecision::ReleaseReserve;
        if (CanRespondToGrainPetition(OtherChoice))
        {
            FCityGrid Alternative(*this);
            Alternative.ApplyGrainResponse(OtherChoice);
            constexpr float Step = .125f;
            const int32 Steps = FMath::CeilToInt((MonthDuration - MonthTime) / Step);
            for (int32 Frame = 0; Frame < Steps; ++Frame)
            {
                Alternative.AdvanceHazard(Step);
                Alternative.AdvanceVillage(Step);
                if (Frame + 1 < Steps) Alternative.AdvanceConstruction(Step);
            }
            Alternative.SettleVillageMonth();
            const FCityVillageReport& Result = Alternative.Village.Report;
            Village.ReserveAlternative = {Result.Households, Result.Fed, Result.BreadServed, Result.ReserveGrain, Result.ReserveCartage, Result.Balance};
        }
    }
    return ApplyGrainResponse(Choice);
}

bool FCityGrid::ApplyGrainResponse(ECityVillageDecision Choice)
{
    if (Choice == ECityVillageDecision::ImportGrain)
    {
        Cells[Index(*FindImportFarm())].VillageStock.Y += VillageImportGrain;
        Cash -= VillageImportCost;
        Village.ImportedGrain = VillageImportGrain;
    }
    else if (Choice == ECityVillageDecision::SowField)
    {
        const FIntPoint Plot = *FindHarvestField();
        if (!Apply(Plot, ECityTool::VillageFarm)) return false;
        Village.SownField = Plot;
    }
    else if (Choice == ECityVillageDecision::ReleaseReserve)
    {
        Village.ReserveCartage = GetReserveCartage();
        Cash -= Village.ReserveCartage;
        int32 Remaining = GetLocalReliefGrain();
        for (FIntPoint Store : VillageSites[SiteIndex(ECityUse::VillageGranary)])
        {
            if (LotDistrict(Store) != HarvestDistrict) continue;
            FIntPoint& Stock = Cells[Index(Store)].VillageStock;
            const int32 Load = FMath::Min3(Remaining, Stock.X, VillageStockLimit - Stock.Y);
            Stock.X -= Load;
            Stock.Y += Load;
            Remaining -= Load;
            Village.GrainReleased += Load;
            if (!Remaining) break;
        }
    }
    Village.ReliefFocus = HarvestFocus.Get(FIntPoint(-1, -1));
    Village.Decision = uint8(Choice);
    if (Choice == ECityVillageDecision::SowField) RefreshNetworks();
    else RefreshVillageFood();
    return true;
}

bool ACityBoard::ResolveGrainPetition(ECityVillageDecision Choice)
{
    if (!Grid.RespondToGrainPetition(Choice)) return false;
    if (Choice == ECityVillageDecision::SowField)
    {
        QueuePlacement(Grid.GetVillage().SownField, false);
        ++StreetRevision;
        Redraw();
    }
    return true;
}

void FCityGrid::DispatchVillageCarts()
{
    for (ECityUse Source : {ECityUse::VillageGranary, ECityUse::VillageFarm, ECityUse::VillageMill, ECityUse::VillageBakery})
    {
        const int32 Cargo = Source == ECityUse::VillageBakery ? 2 : Source == ECityUse::VillageMill ? 1 : 0;
        for (FIntPoint Origin : VillageSites[SiteIndex(Source)])
        {
            if (VillageCarts.Num() >= 12) return;
            const FCityCell& Producer = Cells[Index(Origin)];
            if (Producer.VillageStock.Y == 0 || VillageCarts.ContainsByPredicate([Origin](const FCityVillageCart& Cart)
                { return Cart.From == Origin; })) continue;
            FIntPoint Road;
            if (!FindRoadAccess(Origin, Road)) continue;
            const int32 District = RoadDistrict(Road);
            TOptional<FIntPoint> Nearest;
            FIntPoint EndRoad;
            int32 Near = MAX_int32;
            for (FIntPoint Destination : VillageSites[SiteIndex(Customers[Cargo])])
            {
                const int32 Distance = TileDistance(Origin, Destination);
                FIntPoint Access;
                if (Distance >= Near || Cells[Index(Destination)].VillageStock.X == VillageStockLimit
                    || !FindRoadAccess(Destination, Access) || RoadDistrict(Access) != District) continue;
                Near = Distance;
                Nearest = Destination;
                EndRoad = Access;
            }
            if (!Nearest) continue;
            FCityStreetTrip Trip;
            if (Road != EndRoad && !FCityStreets::BuildBusLink(*this, Road, EndRoad, Trip)) continue;
            FCityVillageCart& Cart = VillageCarts.AddDefaulted_GetRef();
            Cart.From = Origin;
            Cart.To = *Nearest;
            Cart.Cargo = Cargo;
            const int32 Capacity = CartCapacity + Producer.IndustryLevel * 2 + (Cargo == 2 && IsImprovedMarket(*Nearest) ? 2 : 0);
            Cart.Amount = FMath::Min3(Capacity, Producer.VillageStock.Y, VillageStockLimit - Cells[Index(*Nearest)].VillageStock.X);
            const auto DeliveryBay = [](FIntPoint Lot, FIntPoint Street)
            {
                return (Center(Lot) * .28 + Center(Street) * .72) + FVector(0, 0, 5.5);
            };
            Cart.Route.Points.Add(DeliveryBay(Origin, Road));
            for (const FCityStreetPoint& Point : Trip.Points)
            {
                Cart.Route.Points.Add(FVector(Point.Position.X, Point.Position.Y, 5.5));
            }
            if (Road == EndRoad) Cart.Route.Points.Add(Center(Road) + FVector(0, 0, 5.5));
            Cart.Route.Points.Add(DeliveryBay(*Nearest, EndRoad));
            for (const auto& Piece : Trip.RoadMasks) Cart.Route.TrackTiles.Add(Piece.Key);
            Cart.Route.TrackTiles.AddUnique(Road);
            Cart.Route.TrackTiles.AddUnique(EndRoad);
            Cart.Route.Measure();
        }
    }
}

void FCityGrid::AdvanceVillage(float Seconds)
{
    if (!HasEraCampaign() || Seconds <= 0.0f) return;
    bool bChanged = false;
    for (int32 IndexOfCart = VillageCarts.Num() - 1; IndexOfCart >= 0; --IndexOfCart)
    {
        FCityVillageCart& Cart = VillageCarts[IndexOfCart];
        Cart.Distance += FCityVillageCart::TravelSpeed * Seconds;
        if (Cart.Distance < Cart.Route.Length()) continue;
        FCityCell& Source = Cells[Index(Cart.From)];
        FCityCell& Destination = Cells[Index(Cart.To)];
        const int32 Delivered = FMath::Min3(Cart.Amount, Source.VillageStock.Y, VillageStockLimit - Destination.VillageStock.X);
        Source.VillageStock.Y -= Delivered;
        Destination.VillageStock.X += Delivered;
        Village.Deliveries[Cart.Cargo] += Delivered;
        if (Cart.Cargo == 0 && Cart.From == Village.FirstCropField && Source.Use == ECityUse::VillageFarm)
            Village.FirstCropDeliveries += Delivered;
        VillageCarts.RemoveAtSwap(IndexOfCart);
        bChanged = true;
    }
    Village.ProductionTime += Seconds;
    while (Village.ProductionTime >= 1.0f)
    {
        Village.ProductionTime -= 1.0f;
        const bool bFailedHarvest = IsVillage() && Month % 12 == 7;
        const bool bShortHarvest = Month == 1 || Hazard.Kind == uint8(ECityHazard::Drought);
        for (FIntPoint Farm : VillageSites[SiteIndex(ECityUse::VillageFarm)])
        {
            FCityCell& Field = Cells[Index(Farm)];
            if (bFailedHarvest || (Village.Decision == uint8(ECityVillageDecision::SowField) && Farm == Village.SownField)) continue;
            Field.VillageStock.Y = FMath::Min(VillageStockLimit, Field.VillageStock.Y + (bShortHarvest ? 1 : 4 + 2 * Field.IndustryLevel));
        }
        for (FIntPoint Site : VillageSites[SiteIndex(ECityUse::VillageGranary)])
        {
            FCityCell& Store = Cells[Index(Site)];
            const int32 Limit = GranaryCapacity(Site);
            const bool bStockpiling = IsVillage() && Village.bReservePolicy;
            const int32 FarmStockToKeep = bStockpiling ? 12 : 24;
            const int32 District = LotDistrict(Site);
            for (FIntPoint Farm : VillageSites[SiteIndex(ECityUse::VillageFarm)])
            {
                if (Store.VillageStock.X >= Limit) break;
                if (LotDistrict(Farm) != District) continue;
                int32& Harvest = Cells[Index(Farm)].VillageStock.Y;
                const int32 Deposit = FMath::Min(FMath::Max(0, Harvest - FarmStockToKeep), Limit - Store.VillageStock.X);
                Harvest -= Deposit;
                Store.VillageStock.X += Deposit;
            }
            // Keep the emergency stock sealed while the town considers its response.
            if (bStockpiling || (HasGrainPetition() && LotDistrict(Site) == HarvestDistrict)) continue;
            for (FIntPoint Mill : VillageSites[SiteIndex(ECityUse::VillageMill)])
            {
                if (Store.VillageStock.X <= 0) break;
                if (LotDistrict(Mill) != District) continue;
                int32& Grain = Cells[Index(Mill)].VillageStock.X;
                const int32 Reserve = FMath::Min3(Store.VillageStock.X, 2 + Store.IndustryLevel, FMath::Max(0, 4 - Grain));
                Store.VillageStock.X -= Reserve;
                Grain += Reserve;
                Village.GrainReleased += Reserve;
            }
        }
        for (ECityUse Use : {ECityUse::VillageMill, ECityUse::VillageBakery})
        {
            for (FIntPoint Site : VillageSites[SiteIndex(Use)])
            {
                FIntPoint& Stock = Cells[Index(Site)].VillageStock;
                const int32 Batch = FMath::Min3(4 + 2 * Cells[Index(Site)].IndustryLevel, Stock.X, VillageStockLimit - Stock.Y);
                Stock.X -= Batch;
                Stock.Y += Batch;
            }
        }
        DispatchVillageCarts();
        bChanged = true;
    }
    if (bChanged) RefreshVillageFood();
}

void FCityGrid::SettleVillageMonth(bool bMixedBudget)
{
    FCityVillageReport Report;
    Industry.LastMarketIncome = 0;
    Report.Month = Month;
    Report.Decision = Village.Decision;
    Report.ImportedGrain = Village.ImportedGrain;
    Report.ImportCost = Report.ImportedGrain > 0 ? VillageImportCost : 0;
    Report.ReserveCartage = Village.ReserveCartage;
    Report.ReserveAlternative = Village.ReserveAlternative;
    Report.Deliveries = Village.Deliveries;
    const bool bRationing = Village.Decision == uint8(ECityVillageDecision::RationBread);
    const int32 Need = bRationing ? 2 : 4;
    if (Hazard.Kind == 0 && VillageFood.Z >= Need)
    {
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Lot = Cells[Tile];
            if (!Lot.Deaths || Lot.IsDisabled() || !Lot.bRoadAccess || Lot.BuildingStage() != EBuildingStage::Complete) continue;
            const FIntPoint Site = PositionAt(Tile);
            const bool bCottage = Lot.Use == ECityUse::VillageCottage;
            if (!bCottage && (Lot.Use != ECityUse::Residential || !Lot.HasServices())) continue;
            if (bCottage && !Algo::AnyOf(VillageSites[SiteIndex(ECityUse::VillageWell)], [this, Site](FIntPoint Well)
                { return InCivicRange(Site, Well, VillageWellRange + 2 * Cells[Index(Well)].IndustryLevel); })) continue;
            if (!Algo::AnyOf(VillageSites[SiteIndex(ECityUse::VillageMarket)], [this, Site, Need](FIntPoint Shop)
                { return LotDistrict(Shop) == LotDistrict(Site) && Cells[Index(Shop)].VillageStock.X >= Need; })) continue;
            --Lot.Deaths;
            ++Report.ArrivingHouseholds;
            RefreshVillageServices();
            break;
        }
    }
    int32 TotalHappiness = 0;
    for (FIntPoint Address : VillageSites[SiteIndex(ECityUse::VillageCottage)])
    {
        FCityCell& Home = Cells[Index(Address)];
        int32 Remaining = Need;
        for (FIntPoint Shop : VillageSites[SiteIndex(ECityUse::VillageMarket)])
        {
            if (LotDistrict(Shop) != LotDistrict(Address)) continue;
            FCityCell& Market = Cells[Index(Shop)];
            const int32 Purchase = FMath::Min(Remaining, Market.VillageStock.X);
            if (IsImprovedMarket(Shop)) Industry.LastMarketIncome += Purchase;
            Market.VillageStock.X -= Purchase;
            Remaining -= Purchase;
            if (!Remaining) break;
        }
        ++Report.Households;
        Report.Fed += Remaining == 0;
        Report.Watered += Home.bWatered;
        Report.BreadServed += Need - Remaining;
        const bool bChurch = Algo::AnyOf(VillageSites[SiteIndex(ECityUse::VillageChurch)],
            [Address](FIntPoint Church) { return InCivicRange(Address, Church, 5); });
        const bool bMonument = Algo::AnyOf(VillageSites[SiteIndex(ECityUse::FoundersMonument)],
            [Address](FIntPoint Monument) { return InCivicRange(Address, Monument, 6); });
        if (bChurch) Report.ChurchIncome += 3;
        Home.Happiness = float(FMath::Clamp(45 + (Home.bWatered ? 25 : 0) + 30 * (Need - Remaining) / Need
            + (bChurch ? 9 : 0) + (bMonument ? 6 : 0) + (Industry.SafetyDecision == 1 ? 3 : 0)
            + (bMixedBudget ? Modifier(ECityModifier::Happiness) - FMath::RoundToInt(2 * FMath::Max(0.f, Policies.TaxRates.X - GetSupportedTaxRate())) : 0)
            - (bRationing ? 12 : 0) - Home.Damage / 5 - (Home.Exposure > 0.0f ? 10 : 0), 0, 100));
        TotalHappiness += int32(Home.Happiness);
    }
    if (Report.Households > 0) Report.Happiness = FMath::DivideAndRoundNearest(TotalHappiness, Report.Households);
    if (bMixedBudget)
    {
        TSet<FIntPoint> Donors;
        for (FIntPoint Church : VillageSites[SiteIndex(ECityUse::VillageChurch)])
        {
            for (int32 Y = -5; Y <= 5; ++Y)
            {
                for (int32 X = -5; X <= 5; ++X)
                {
                    const FIntPoint Home = Church + FIntPoint(X, Y);
                    const FCityCell* Lot = Find(Home);
                    if (Lot && Lot->Use == ECityUse::Residential && Lot->bOccupied && InCivicRange(Home, Church, 5))
                    {
                        Donors.Add(Home);
                    }
                }
            }
        }
        for (FIntPoint Home : Donors) Report.ChurchIncome += 3 * Cells[Index(Home)].Residents();
    }
    RefreshVillageFood();
    Report.MarketBread = VillageFood.Z;
    Report.GrainReleased = Village.GrainReleased;
    Village.GrainReleased = 0;
    for (FIntPoint Granary : VillageSites[SiteIndex(ECityUse::VillageGranary)])
    {
        Report.ReserveGrain += Cells[Index(Granary)].VillageStock.X;
    }
    // Each district shares one pool of customers and suppliers. Duplicate shops split that demand.
    struct FTradeDistrict { int32 Homes=0, Farms=0, Mills=0, Butchers=0, Clothiers=0, Tanners=0, Smiths=0; };
    TArray<FTradeDistrict> Districts;
    Districts.SetNum(DistrictCount);
    auto Count = [&](ECityUse Use, int32 FTradeDistrict::*Member)
    {
        for (FIntPoint Site : VillageSites[SiteIndex(Use)])
        {
            if (PacesGrowth() && Use >= ECityUse::Butcher && Use <= ECityUse::Smithy
                && Cells[Index(Site)].SettlingSeconds < VillageTradeDelay) continue;
            const int32 District = LotDistrict(Site);
            if (Districts.IsValidIndex(District)) ++(Districts[District].*Member);
        }
    };
    Count(ECityUse::VillageCottage,&FTradeDistrict::Homes);
    Count(ECityUse::VillageFarm,&FTradeDistrict::Farms);
    Count(ECityUse::VillageMill,&FTradeDistrict::Mills);
    Count(ECityUse::Butcher,&FTradeDistrict::Butchers);
    Count(ECityUse::Clothier,&FTradeDistrict::Clothiers);
    Count(ECityUse::Tannery,&FTradeDistrict::Tanners);
    Count(ECityUse::Smithy,&FTradeDistrict::Smiths);
    for (int I=0; I<Districts.Num(); ++I)
    {
        const FTradeDistrict& Local=Districts[I];
        const int Homes=Local.Homes + (!IsVillage() && DistrictHouseholds.IsValidIndex(I) ? DistrictHouseholds[I] : 0);
        const int Meat=FMath::Min3(Homes,Local.Farms*6,Local.Butchers*5);
        const int Leather=FMath::Min(Meat,Local.Tanners*5);
        const int Clothing=FMath::Min(Homes,Local.Clothiers*5);
        const int Tools=FMath::Min3(Homes,Local.Smiths*6,2*Local.Farms+Local.Mills+Meat+Clothing);
        Report.RetailDues += 3*Meat + 2*Clothing + FMath::Min(Clothing,Leather);
        Report.WorkshopDues += 3*Leather + 3*Tools;
    }
    int32 Upkeep = 0;
    for (int32 Site = SiteIndex(ECityUse::VillageWell); Site < VillageSiteCount; ++Site)
    {
        Upkeep += (Site == SiteIndex(ECityUse::VillageWell) ? 2 : 4) * VillageSites[Site].Num();
    }
    FCityMonthlyReport Accounts;
    Accounts.Month = Month;
    Accounts.Taxes = Report.Revenue(Industry.LastMarketIncome);
    Report.Upkeep = Upkeep;
    Accounts.DepartmentCosts = Upkeep;
    Accounts.Construction = ConstructionThisMonth;
    Accounts.EventCash = -Report.ImportCost - Report.ReserveCartage;
    if (!bMixedBudget)
    {
        Cash += Accounts.OperatingBalance();
        Accounts.ClosingCash = Cash;
        LastBudget = Accounts;
        ConstructionThisMonth = 0;
    }
    Report.bFieldStanding = Village.Decision == uint8(ECityVillageDecision::SowField)
        && Contains(Village.SownField) && Cells[Index(Village.SownField)].Use == ECityUse::VillageFarm;
    Report.Balance = Accounts.OperatingBalance() - Report.ImportCost - Report.ReserveCartage - Accounts.Construction;
    if (Village.Report.WithoutFieldFed != INDEX_NONE)
        Report.FirstCropDelivered = Village.FirstCropDeliveries;
    Village.FirstCropDeliveries = 0;
    Village.FirstCropField = Report.bFieldStanding ? Village.SownField : FIntPoint(-1, -1);
    const FCityVillageReport& Older = Village.PreviousReport;
    Village.ThirdReportHappiness = Older.Month > 0 && Older.Month == Month - 2 && Older.Households > 0
        && Older.Happiness >= 0 && Older.Happiness <= 100
        ? Older.Happiness : INDEX_NONE;
    Village.PreviousReport = Village.Report;
    Village.Report = Report;
    Village.Decision = uint8(ECityVillageDecision::None);
    Village.SownField = FIntPoint(-1, -1);
    Village.ReliefFocus = FIntPoint(-1, -1);
    Village.ImportedGrain = 0;
    Village.ReserveCartage = 0;
    Village.ReserveAlternative = {};
    Village.Deliveries = FIntVector::ZeroValue;
}

bool ACityBoard::PrepareVillageShowcase()
{
    if (Grid.IsVillage()) return true;
    const bool bNextHarvest = FParse::Param(FCommandLine::Get(), TEXT("CityNextHarvest"));
    const bool bReserveHarvest = FParse::Param(FCommandLine::Get(), TEXT("CityReserveHarvest"));
    FCitySnapshot Setup;
    Setup.Cash = 460;
    Setup.Month = 1;
    Setup.bTransitOpen = false;
    Setup.Village.bEnabled = true;
    Setup.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
    const auto At = [&Setup](FIntPoint Tile) -> FCitySavedTile&
    {
        return Setup.Tiles[Tile.X + Tile.Y * FCityGrid::Size];
    };
    const auto Place = [&At](FIntPoint Tile, ECityUse Use, float Duration, FIntPoint Stock = FIntPoint(0, 0))
    {
        FCitySavedTile& Lot = At(Tile);
        Lot.Use = uint8(Use);
        Lot.ConstructionSeconds = Duration;
        Lot.VillageStock = Stock;
        Lot.Landscaping = uint8(ECityLandscaping::Cleared);
    };
    for (int32 X = 5; X <= 17; ++X) Place({X, 33}, ECityUse::Road, 0.0f);
    for (int32 Y = 31; Y <= 36; ++Y) Place({9, Y}, ECityUse::Road, 0.0f);
    for (int32 Y = 32; Y <= 35; ++Y) Place({13, Y}, ECityUse::Road, 0.0f);
    for (int32 X = 9; X <= 13; ++X) Place({X, 36}, ECityUse::Road, 0.0f);
    for (FIntPoint Home : {FIntPoint(8, 34), FIntPoint(10, 32), FIntPoint(12, 34), FIntPoint(14, 34),
        FIntPoint(15, 32), FIntPoint(16, 34)})
    {
        Place(Home, ECityUse::VillageCottage, 4.5f);
    }
    Place({8, 35}, ECityUse::VillageWell, 4.0f);
    Place({13, 31}, ECityUse::VillageWell, 4.0f);
    Place({6, 32}, ECityUse::VillageFarm, 5.0f, {0, 3});
    Place({7, 34}, ECityUse::VillageGranary, 6.5f, {12, 0});
    Place({8, 32}, ECityUse::VillageMill, 6.0f, {0, 1});
    Place({12, 32}, ECityUse::VillageBakery, 6.0f, {0, 1});
    Place({11, 34}, ECityUse::VillageMarket, 4.5f, {1, 0});
    Place({11, 32}, ECityUse::VillageHall, 7.0f);
    if (bNextHarvest)
    {
        // Each field can reach a nearby mill, bakehouse and market by the same lane.
        Place({8, 32}, ECityUse::VillageHall, 7.0f);
        Place({6, 34}, ECityUse::VillageMill, 6.0f, {0, 1});
        Place({7, 34}, ECityUse::VillageBakery, 6.0f, {0, 1});
        Place({7, 32}, ECityUse::VillageMarket, 4.5f, {1, 0});
        Place({5, 34}, ECityUse::VillageGranary, 6.5f, {12, 0});
        Place({10, 32}, ECityUse::VillageMill, 6.0f);
        At({10, 32}).Frontage = {0, 1};
        Place({11, 32}, ECityUse::VillageBakery, 6.0f);
        Place({11, 34}, ECityUse::VillageMarket, 4.5f);
        for (int32 Y = 37; Y <= 40; ++Y) Place({11, Y}, ECityUse::Road, 0.0f);
        for (FIntPoint Home : {FIntPoint(10, 31), FIntPoint(12, 32), FIntPoint(5, 32), FIntPoint(16, 32),
            FIntPoint(17, 34), FIntPoint(9, 30), FIntPoint(8, 31), FIntPoint(10, 35), FIntPoint(14, 36),
            FIntPoint(14, 32), FIntPoint(14, 35), FIntPoint(12, 37), FIntPoint(10, 38), FIntPoint(12, 38),
            FIntPoint(10, 39), FIntPoint(12, 39), FIntPoint(11, 41)})
        {
            Place(Home, ECityUse::VillageCottage, 4.5f);
        }
        Place({6, 31}, ECityUse::VillageWell, 4.0f);
        Place({10, 37}, ECityUse::VillageWell, 4.0f);
        Place({13, 39}, ECityUse::VillageWell, 4.0f);
        Place({17, 32}, ECityUse::VillageWell, 4.0f);
    }
    if (bReserveHarvest)
    {
        Setup.Month = 6;
        Setup.Hazard.NextMonth = 8;
        Setup.Village.bReservePolicy = true;
        At({5, 34}).VillageStock = FIntPoint::ZeroValue;
        Place({10, 34}, ECityUse::VillageFarm, 5.0f);
        Place({10, 31}, ECityUse::VillageGranary, 6.5f);
        Place({12, 40}, ECityUse::VillageCottage, 4.5f);
    }
    if (!RestoreCity(Setup)) return false;
    if (bNextHarvest)
    {
        if (!bReserveHarvest && !Grid.RespondToGrainPetition(ECityVillageDecision::SowField)) return false;
        while (Grid.GetMonth() == Setup.Month)
        {
            Grid.AdvanceHazard(.125f);
            Grid.AdvanceVillage(.125f);
            Grid.AdvanceBudget(.125f);
            Grid.AdvanceConstruction(.125f);
        }
        Redraw();
        if (bReserveHarvest)
            UE_LOG(LogTemp, Display, TEXT("River Valley reserve harvest ready: month %d, %d grain stored across %d capacity"),
                Grid.GetMonth(), Grid.GetGranaryReserve().X, Grid.GetGranaryReserve().Y);
        UE_LOG(LogTemp, Display, TEXT("River Valley next harvest ready: first report month %d, %d/%d homes fed, field at %s"),
            Grid.GetVillage().Report.Month, Grid.GetVillage().Report.Fed, Grid.GetVillage().Report.Households,
            *Grid.GetVillage().FirstCropField.ToString());
    }
    return true;
}
