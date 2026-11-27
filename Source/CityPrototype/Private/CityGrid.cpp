#include "CityGrid.h"
#include "CityTransit.h"
#include "Algo/AnyOf.h"
#include "CityFreightRoutes.h"

const FIntPoint FCityGrid::Directions[4] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

namespace
{
FIntVector TownRevenueBase(const FCityVillageReport& Town, int32 MarketIncome)
{
    return Town.Revenue(MarketIncome);
}
constexpr FCityCivicSpec CivicBuildings[] = {
    {TEXT("Clinic"), TEXT("Health care"), 270, 12, 5, 7.0f, 9.0f, ECityCivicBenefit::Health},
    {TEXT("Police station"), TEXT("Police protection"), 370, 16, 6, 9.0f, 8.0f, ECityCivicBenefit::Police},
    {TEXT("Fire station"), TEXT("Fire protection"), 340, 14, 6, 8.0f, 6.0f, ECityCivicBenefit::Fire},
    {TEXT("Elementary school"), TEXT("Education"), 420, 17, 5, 9.0f, 10.0f, ECityCivicBenefit::Education},
    {TEXT("Library"), TEXT("Library access"), 210, 8, 4, 6.0f, 5.0f, ECityCivicBenefit::Library},
    {TEXT("Hospital"), TEXT("Hospital care"), 760, 29, 8, 13.0f, 15.0f, ECityCivicBenefit::Health, 8, ECityUse::Clinic},
    {TEXT("College"), TEXT("Higher education"), 665, 26, 7, 12.0f, 16.0f, ECityCivicBenefit::Education, 6, ECityUse::School},
    {TEXT("Museum"), TEXT("Culture and exhibitions"), 455, 19, 6, 10.0f, 10.0f, ECityCivicBenefit::Culture, 5, ECityUse::Library},
    {TEXT("Waste transfer station"), TEXT("Regional garbage disposal"), 460, 23, 7, 8.0f, 0.0f,
        ECityCivicBenefit::Count, 0, ECityUse::Empty, 70},
    {TEXT("Recycling centre"), TEXT("Recyclable materials recovery"), 350, 16, 6, 7.0f, 0.0f,
        ECityCivicBenefit::Count, 0, ECityUse::Empty, 32}
};
static_assert(UE_ARRAY_COUNT(CivicBuildings) == CivicServiceCount);
static_assert(static_cast<int32>(ECityUse::Recycling) - static_cast<int32>(ECityUse::Clinic) + 1 == CivicServiceCount);
static_assert(static_cast<int32>(ECityTool::Recycling) - static_cast<int32>(ECityTool::Clinic) + 1 == CivicServiceCount);
static_assert(CivicServiceCount <= 16);
static_assert(CivicBuildings[8].RequiredHomes == 0 && CivicBuildings[9].RequiredHomes == 0);

constexpr ECityDepartment CivicDepartments[] = {
    ECityDepartment::Health, ECityDepartment::Safety, ECityDepartment::Safety,
    ECityDepartment::Education, ECityDepartment::Culture, ECityDepartment::Health,
    ECityDepartment::Education, ECityDepartment::Culture, ECityDepartment::Sanitation, ECityDepartment::Sanitation
};
static_assert(UE_ARRAY_COUNT(CivicDepartments) == CivicServiceCount);

int32 CivicIndex(ECityUse Use)
{
    return static_cast<int32>(Use) - static_cast<int32>(ECityUse::Clinic);
}

constexpr uint16 CivicBit(int32 Index)
{
    return uint16(1u << Index);
}

ECityUse UseForTool(ECityTool Tool)
{
    if (Tool >= ECityTool::Butcher && Tool <= ECityTool::Smithy)
        return ECityUse(int32(ECityUse::Butcher) + int32(Tool) - int32(ECityTool::Butcher));
    if (Tool >= ECityTool::VillageCottage && Tool <= ECityTool::VillageFireWatch)
    {
        return ECityUse(int32(ECityUse::VillageCottage) + int32(Tool) - int32(ECityTool::VillageCottage));
    }
    if (FCityGrid::CivicSpec(Tool))
    {
        return ECityUse(static_cast<int32>(ECityUse::Clinic) + static_cast<int32>(Tool) - static_cast<int32>(ECityTool::Clinic));
    }
    switch (Tool)
    {
    case ECityTool::VillageGranary: return ECityUse::VillageGranary;
    case ECityTool::FoundersMonument: return ECityUse::FoundersMonument;
    case ECityTool::Road: return ECityUse::Road;
    case ECityTool::Residential: return ECityUse::Residential;
    case ECityTool::BrickTerrace: return ECityUse::Residential;
    case ECityTool::Commercial: return ECityUse::Commercial;
    case ECityTool::Industrial: return ECityUse::Industrial;
    case ECityTool::Brickworks: return ECityUse::Industrial;
    case ECityTool::Plant: return ECityUse::Plant;
    case ECityTool::SolarFarm: return ECityUse::Plant;
    case ECityTool::Pump: return ECityUse::Pump;
    case ECityTool::Park: return ECityUse::Park;
    case ECityTool::TradeDepot: return ECityUse::TradeDepot;
    case ECityTool::RailTerminal: return ECityUse::RailTerminal;
    case ECityTool::Shipyard: return ECityUse::Shipyard;
    case ECityTool::MarketGrounds: return ECityUse::MarketGrounds;
    case ECityTool::Hotel: return ECityUse::Hotel;
    default: return ECityUse::Empty;
    }
}

bool CanDesignate(const FCityCell& Cell, ECityUse Use)
{
    if (Cell.IsInformalHome() && Use == ECityUse::Residential && !Cell.HasServices()) return false;
    return Use != ECityUse::Empty && !Cell.bLine && !Cell.bPipe && !Cell.bRail && (Cell.Use == ECityUse::Empty || Cell.Use == Use
        || (Cell.Use == ECityUse::VillageCottage && Use == ECityUse::Residential)
        || (FCityGrid::IsZone(Cell.Use) && FCityGrid::IsZone(Use)));
}

bool CanLandscape(const FCityCell& Cell, ECityTool Tool)
{
    const ECityLandscaping Target = Tool == ECityTool::PlantTrees ? ECityLandscaping::Planted : ECityLandscaping::Cleared;
    return Cell.Use == ECityUse::Empty && !Cell.bRail && Cell.Landscaping != Target;
}

float BuildDuration(ECityUse Use, ECityDevelopment Development = ECityDevelopment::Local)
{
    if (FCityGrid::IsVillageSite(Use))
    {
        constexpr float VillageBuildTimes[] = {4.5f, 4.0f, 5.0f, 6.0f, 6.0f, 4.5f, 7.0f, 8.0f, 6.0f, 6.0f, 6.5f, 15.0f, 5.0f, 5.0f, 6.5f, 6.5f};
        static_assert(UE_ARRAY_COUNT(VillageBuildTimes) == FCityGrid::VillageSiteCount);
        return VillageBuildTimes[int32(Use) - int32(ECityUse::VillageCottage)];
    }
    if (const FCityCivicSpec* Spec = FCityGrid::CivicSpec(Use))
    {
        return Spec->BuildSeconds;
    }
    switch (Use)
    {
    case ECityUse::Residential:
        return Development == ECityDevelopment::Apartments ? 11.0f
            : Development == ECityDevelopment::BrickTerrace ? 8.5f
            : Development == ECityDevelopment::InformalHome ? 4.0f : 6.0f;
    case ECityUse::Commercial: return Development == ECityDevelopment::Office ? 12.0f : 7.0f;
    case ECityUse::Industrial: return Development == ECityDevelopment::Brickworks ? 10.0f : 8.0f;
    case ECityUse::Plant: return 10.0f;
    case ECityUse::Pump: return 8.0f;
    case ECityUse::TradeDepot: return FCityGrid::TradeDepotBuildTime;
    case ECityUse::RailTerminal: return FCityGrid::RailTerminalBuildTime;
    case ECityUse::Shipyard: return FCityGrid::ShipyardBuildTime;
    case ECityUse::MarketGrounds: return FCityGrid::MarketBuildTime;
    case ECityUse::Hotel: return FCityGrid::HotelBuildTime;
    default: return 0.0f;
    }
}

int32 ZoneIndex(ECityUse Use)
{
    return static_cast<int32>(Use) - static_cast<int32>(ECityUse::Residential);
}
}

float FCityGrid::ConstructionDuration(ECityUse Use, ECityDevelopment Development)
{
    return BuildDuration(Use, Development);
}

float FCityCell::ConstructionProgress() const
{
    const float Duration = BuildDuration(Use, Development);
    return Duration > 0.0f ? FMath::Min(ConstructionSeconds / Duration, 1.0f) : 0.0f;
}

EBuildingStage FCityCell::BuildingStage() const
{
    const float Progress = ConstructionProgress();
    if (Progress >= 1.0f) return EBuildingStage::Complete;
    if (Progress >= 0.78f) return EBuildingStage::Finishing;
    if (Progress >= 0.40f) return EBuildingStage::Frame;
    if (Progress > 0.0f || bRepairing || FCityGrid::IsVillageSite(Use) || FCityGrid::IsUtilityBuilding(Use)
        || FCityGrid::CivicSpec(Use) || FCityGrid::FreightModeFor(Use) || FCityGrid::IsTourismSite(Use))
    {
        return EBuildingStage::Foundation;
    }
    return EBuildingStage::Unstarted;
}

float FCityCell::DevelopmentRate() const
{
    if (Use != ECityUse::Residential)
    {
        return 1.0f;
    }
    // Light background pollution is tolerated. Parks offset stronger local impacts.
    const float Impact = FMath::Max(0.0f, Pollution - 20.0f) * 0.54f;
    const float BaseRate = FMath::Clamp(1.0f + (ParkBenefit - Impact) / 72.0f, 0.45f, 1.45f);
    return FMath::Min(BaseRate + CivicBenefit * 0.006f, 1.55f);
}

bool FCityCell::IsCivicOnline() const
{
    return FCityGrid::CivicSpec(Use) && HasServices() && BuildingStage() == EBuildingStage::Complete;
}

FCityGrid::FCityGrid()
{
    Cells.SetNum(Size * Size);
    RoadDistricts.Init(INDEX_NONE, Cells.Num());
}

TConstArrayView<FCityArchitectureSpec> FCityGrid::ArchitectureStyles()
{
    static constexpr FCityArchitectureSpec Styles[] = {
        {ECityEra::Medieval, TEXT("Regional Mix"), TEXT("New lots use a varied blend of designs from the current era.")},
        {ECityEra::Medieval, TEXT("Thatched Hamlet"), TEXT("Low thatched roofs and open market stalls.")},
        {ECityEra::Medieval, TEXT("Timber Borough"), TEXT("Tall timber fronts and covered shops.")},
        {ECityEra::Industrial, TEXT("Mill Town"), TEXT("Brick terraces, grocers and steam-era workshops.")},
        {ECityEra::Industrial, TEXT("Canal Quarter"), TEXT("Canal lofts, villas and foundry yards.")},
        {ECityEra::Modern, TEXT("Garden District"), TEXT("Courtyard homes, showrooms and low-rise workshops.")},
        {ECityEra::Modern, TEXT("Brick Main Street"), TEXT("Gabled homes, corner stores and brick industrial sheds.")},
        {ECityEra::Futuristic, TEXT("Canopy City"), TEXT("Planted roofs, hydroponic markets and clean workshops.")},
        {ECityEra::Futuristic, TEXT("Glass Horizon"), TEXT("Glass lofts, sculpted homes and energy workshops.")}
    };
    static_assert(UE_ARRAY_COUNT(Styles) == int32(ECityArchitecture::Count));
    return Styles;
}

bool FCityGrid::SupportsArchitecture(ECityUse Use)
{
    return IsZone(Use) || Use == ECityUse::VillageCottage || Use == ECityUse::VillageMarket;
}

bool FCityGrid::IsStyleableLot(const FCityCell& Cell)
{
    return SupportsArchitecture(Cell.Use) && Cell.Development == ECityDevelopment::Local;
}

bool FCityGrid::CanStyleLot(const FCityCell& Cell) const
{
    return IsStyleableLot(Cell) && Cell.Architecture != Architecture;
}

bool FCityGrid::IsArchitectureUnlocked(ECityArchitecture Style) const
{
    const auto Styles = ArchitectureStyles();
    const int32 Index = int32(Style);
    return Styles.IsValidIndex(Index) && Styles[Index].UnlockEra <= GetEra();
}

bool FCityGrid::SelectArchitecture(ECityArchitecture Style)
{
    if (!IsArchitectureUnlocked(Style)) return false;
    Architecture = Style;
    return true;
}

bool FCityGrid::IsOrdinanceActive(ECityOrdinance Ordinance) const
{
    const int32 Index = static_cast<int32>(Ordinance);
    return Index < CityOrdinanceCount && (Policies.ActiveLaws & (uint64(1) << Index)) != 0;
}

bool FCityGrid::SetTaxRate(int32 Zone, int32 Rate)
{
    if (Zone < 0 || Zone >= 3 || Rate < MinTaxRate || Rate > MaxTaxRate || Rate == Policies.TaxRates[Zone])
    {
        return false;
    }
    Policies.TaxRates[Zone] = Rate;
    RefreshEnvironment();
    RefreshDemandAndBudget();
    return true;
}

bool FCityGrid::SetFunding(ECityDepartment Department, int32 Funding)
{
    const int32 Index = static_cast<int32>(Department);
    if (Index >= CityDepartmentCount || Funding < MinFunding || Funding > MaxFunding || Funding == Policies.Funding[Index])
    {
        return false;
    }
    Policies.Funding[Index] = Funding;
    RefreshEnvironment();
    RefreshDemandAndBudget();
    return true;
}

bool FCityGrid::ToggleOrdinance(ECityOrdinance Ordinance)
{
    const int32 Index = static_cast<int32>(Ordinance);
    if (Index >= CityOrdinanceCount)
    {
        return false;
    }
    Policies.ActiveLaws ^= uint64(1) << Index;
    RefreshModifiers();
    RefreshEnvironment();
    RefreshDemandAndBudget();
    return true;
}

void FCityGrid::SetNeighborWasteContract(bool bEnabled)
{
    Policies.bNeighborWaste = bEnabled;
    BudgetForecast.NeighborCost = bEnabled ? NeighborWasteRetainer + NeighborWasteCapacity : 0;
}

float FCityGrid::GetDrivingSpeedFactor() const
{
    return (0.50f + 0.005f * GetFunding(ECityDepartment::Streets)) * ModifierScale(ECityModifier::StreetSpeed);
}

int32 FCityGrid::GetWasteFacilityCapacity(ECityUse Use) const
{
    const FCityCivicSpec* Spec = CivicSpec(Use);
    return Spec ? FMath::FloorToInt((Spec->WasteCapacity * GetFunding(ECityDepartment::Sanitation) / 100)
        * ModifierScale(ECityModifier::WasteCapacity)) : 0;
}

void FCityGrid::ChargeConstruction(int32 Cost)
{
    Cash -= Cost;
    ConstructionThisMonth = int32(FMath::Min<int64>(int64(ConstructionThisMonth) + Cost, MAX_int32));
    BudgetForecast.Construction = ConstructionThisMonth;
}

float FCityGrid::TaxDevelopmentFactor(int32 Zone) const
{
    const float Difference = Policies.TaxRates[Zone] - CityStartingTaxRate;
    const float Pressure = Difference > 0.0f ? FMath::Max(0.0f, Difference - TaxHeadroom) : Difference;
    const ECityModifier Growth[] = {ECityModifier::HomeGrowth, ECityModifier::ShopGrowth, ECityModifier::IndustryGrowth};
    return (1.0f - 0.05f * Pressure) * ModifierScale(Growth[Zone]);
}

bool FCityGrid::Contains(FIntPoint Position)
{
    return Position.X >= 0 && Position.Y >= 0 && Position.X < Size && Position.Y < Size;
}

bool FCityGrid::IsZone(ECityUse Use)
{
    return Use == ECityUse::Residential || Use == ECityUse::Commercial || Use == ECityUse::Industrial;
}

bool FCityGrid::IsUtilityBuilding(ECityUse Use)
{
    return Use == ECityUse::Plant || Use == ECityUse::Pump;
}

const FCityCivicSpec* FCityGrid::CivicSpec(ECityUse Use)
{
    const int32 Index = CivicIndex(Use);
    return Index >= 0 && Index < CivicServiceCount ? &CivicBuildings[Index] : nullptr;
}

const FCityCivicSpec* FCityGrid::CivicSpec(ECityTool Tool)
{
    const int32 Index = static_cast<int32>(Tool) - static_cast<int32>(ECityTool::Clinic);
    return Index >= 0 && Index < CivicServiceCount ? &CivicBuildings[Index] : nullptr;
}

bool FCityGrid::HasOnlineCivic(ECityUse Use) const
{
    return CivicSpec(Use) && (OnlineCivic & CivicBit(CivicIndex(Use))) != 0;
}

bool FCityGrid::IsCivicUnlocked(ECityTool Tool) const
{
    const FCityCivicSpec* Spec = CivicSpec(Tool);
    const int32 Index = static_cast<int32>(Tool) - static_cast<int32>(ECityTool::Clinic);
    return Spec && (Spec->RequiredHomes == 0 || (CivicUnlocks & CivicBit(Index)) != 0);
}

bool FCityGrid::InCivicRange(FIntPoint From, FIntPoint To, int32 Radius)
{
    const FIntPoint Offset = From - To;
    return FMath::Square(Offset.X) + FMath::Square(Offset.Y) <= FMath::Square(Radius);
}

FIntPoint FCityGrid::CellAt(FVector Location)
{
    return {FMath::FloorToInt32(Location.X / TileSize + Size / 2.0),
            FMath::FloorToInt32(Location.Y / TileSize + Size / 2.0)};
}

FVector FCityGrid::Center(FIntPoint Position)
{
    return {(Position.X + 0.5 - Size / 2.0) * TileSize,
            (Position.Y + 0.5 - Size / 2.0) * TileSize, 0.0};
}

const FCityCell* FCityGrid::Find(FIntPoint Position) const
{
    return Contains(Position) ? &Cells[Index(Position)] : nullptr;
}

int32 FCityGrid::RoadDistrict(FIntPoint Road) const
{
    return Contains(Road) ? RoadDistricts[Index(Road)] : INDEX_NONE;
}

bool FCityGrid::FindRoadAccess(FIntPoint Lot, FIntPoint& Road) const
{
    const FCityCell* Cell = Find(Lot);
    if (!Cell)
    {
        return false;
    }
    Road = Lot + Cell->RoadFrontage;
    if (RoadDistrict(Road) != INDEX_NONE)
    {
        return true;
    }
    for (FIntPoint Direction : Directions)
    {
        Road = Lot + Direction;
        if (RoadDistrict(Road) != INDEX_NONE)
        {
            return true;
        }
    }
    return false;
}

uint8 FCityGrid::RoadConnections(FIntPoint Position) const
{
    uint8 Mask = 0;
    for (int32 Side = 0; Side < UE_ARRAY_COUNT(Directions); ++Side)
    {
        const FCityCell* Neighbor = Find(Position + Directions[Side]);
        if (Neighbor && Neighbor->Use == ECityUse::Road)
        {
            Mask |= 1 << Side;
        }
    }
    return Mask;
}

bool FCityGrid::IsSignalJunction(FIntPoint Position) const
{
    const FCityCell* Cell = Find(Position);
    return Cell && Cell->Use == ECityUse::Road && FMath::CountBits(uint32(RoadConnections(Position))) >= 3;
}

int32 FCityGrid::Cost(ECityTool Tool)
{
    if (Tool >= ECityTool::VillageCottage && Tool <= ECityTool::VillageFireWatch)
    {
        constexpr int32 CostByTool[] = {55, 70, 95, 125, 115, 95, 150, 165, 135, 120};
        return CostByTool[int32(Tool) - int32(ECityTool::VillageCottage)];
    }
    if (const FCityCivicSpec* Spec = CivicSpec(Tool))
    {
        return Spec->Cost;
    }
    switch (Tool)
    {
    case ECityTool::Butcher: return 80;
    case ECityTool::Clothier: return 90;
    case ECityTool::Tannery: return 110;
    case ECityTool::Smithy: return 120;
    case ECityTool::VillageGranary: return 52;
    case ECityTool::FoundersMonument: return FoundersMonumentCost;
    case ECityTool::Road: return 25;
    case ECityTool::PaveRoad: return 28;
    case ECityTool::Brickworks: return 250;
    case ECityTool::BrickTerrace: return 92;
    case ECityTool::Residential: return 8;
    case ECityTool::Commercial: return 10;
    case ECityTool::Industrial: return 12;
    case ECityTool::Plant: return 850;
    case ECityTool::SolarFarm: return 920;
    case ECityTool::Line: return 6;
    case ECityTool::Pump: return 650;
    case ECityTool::Pipe: return 7;
    case ECityTool::Park: return 110;
    case ECityTool::Signal: return 90;
    case ECityTool::PlantTrees: return 6;
    case ECityTool::TradeDepot: return 440;
    case ECityTool::RailTrack: return 18;
    case ECityTool::RailTerminal: return 610;
    case ECityTool::Shipyard: return 740;
    case ECityTool::BusStop: return 45;
    case ECityTool::PassengerStation: return 160;
    case ECityTool::MarketGrounds: return 225;
    case ECityTool::Hotel: return 315;
    default: return 0;
    }
}

int32 FCityGrid::CostAt(FIntPoint Position, ECityTool Tool) const
{
    const FCityCell* Cell = Find(Position);
    if (Tool == ECityTool::Repair && Cell && Cell->Damage > 0) return 16 + Cell->Damage / 2;
    return Tool == ECityTool::Signal && Cell && Cell->bTrafficSignal ? 0 : Cost(Tool);
}

ECityUse FCityGrid::PlacementUse(ECityTool Tool)
{
    return UseForTool(Tool);
}

bool FCityGrid::IsAreaTool(ECityTool Tool)
{
    return Tool == ECityTool::StyleBrush || IsZone(UseForTool(Tool)) || IsLandscapingTool(Tool) || Tool == ECityTool::VillageCottage
        || Tool == ECityTool::VillageMarket || Tool == ECityTool::VillageFarm;
}

bool FCityGrid::IsLandscapingTool(ECityTool Tool)
{
    return Tool == ECityTool::ClearTrees || Tool == ECityTool::PlantTrees;
}

FIntRect FCityGrid::AreaRectangle(FIntPoint From, FIntPoint To)
{
    return {{FMath::Min(From.X, To.X), FMath::Min(From.Y, To.Y)},
        {FMath::Max(From.X, To.X) + 1, FMath::Max(From.Y, To.Y) + 1}};
}

bool FCityGrid::PlanRoad(FIntPoint Start, FIntPoint End, bool bFlip, TArray<FIntPoint>& Route, int32& Price) const
{
    Route.Reset();
    Price = 0;
    if (!Contains(Start) || !Contains(End)) return false;
    const FIntPoint Delta = End - Start;
    const bool bXFirst = (FMath::Abs(Delta.X) >= FMath::Abs(Delta.Y)) != bFlip;
    const FIntPoint Bend = bXFirst ? FIntPoint(End.X,Start.Y) : FIntPoint(Start.X,End.Y);
    Route.Add(Start);
    for (FIntPoint Target : {Bend,End})
    {
        while (Start != Target)
        {
            Start += FIntPoint(FMath::Sign(Target.X-Start.X),FMath::Sign(Target.Y-Start.Y));
            Route.Add(Start);
        }
    }
    bool bClear = true;
    for (FIntPoint Site : Route)
    {
        const FCityCell& Tile = *Find(Site);
        if (Tile.Use == ECityUse::Road) continue;
        bClear &= Tile.Use == ECityUse::Empty && !Tile.bPassengerStation;
        Price += Cost(ECityTool::Road);
    }
    return bClear;
}

void FCityGrid::FindAreaLots(FIntRect Area, ECityTool Tool, TArray<FIntPoint>& Lots) const
{
    Lots.Reset();
    const ECityUse Use = UseForTool(Tool);
    const bool bLandscaping = IsLandscapingTool(Tool);
    const bool bStyling = Tool == ECityTool::StyleBrush;
    if (!IsAreaTool(Tool) || !IsToolAvailable(Tool))
    {
        return;
    }
    Area.Clip(FIntRect(0, 0, Size, Size));
    for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
    {
        for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
        {
            const FIntPoint Position(X, Y);
            const FCityCell& Cell = Cells[Index(Position)];
            const bool bTerraceUpgrade = Tool == ECityTool::BrickTerrace && Cell.Development != ECityDevelopment::BrickTerrace;
            const bool bCanChange = bStyling ? CanStyleLot(Cell) : bLandscaping ? CanLandscape(Cell, Tool)
                : (Cell.Use != Use || Cell.IsInformalHome() || bTerraceUpgrade) && CanDesignate(Cell, Use);
            if (bCanChange)
            {
                Lots.Add(Position);
            }
        }
    }
}

bool FCityGrid::ApplyAreaRectangle(FIntRect Area, ECityTool Tool)
{
    TArray<FIntPoint> Lots;
    FindAreaLots(Area, Tool, Lots);
    const int32 Total = Cost(Tool) * Lots.Num();
    if (Lots.IsEmpty() || (Total > 0 && Cash < Total))
    {
        return false;
    }
    for (FIntPoint Lot : Lots)
    {
        Apply(Lot, Tool);
    }
    if (!IsLandscapingTool(Tool) && Tool != ECityTool::StyleBrush)
    {
        RefreshNetworks();
    }
    return true;
}

bool FCityGrid::CanApply(FIntPoint Position, ECityTool Tool) const
{
    const FCityCell* Cell = Find(Position);
    if (!Cell || !IsToolAvailable(Tool))
    {
        return false;
    }
    if (Tool == ECityTool::StyleBrush) return CanStyleLot(*Cell);
    const ECityUse Target = UseForTool(Tool);
    if (IsVillageSite(Target))
    {
        return CanDesignate(*Cell, Target) && Cell->Use == ECityUse::Empty && Cash >= Cost(Tool);
    }
    if (Tool == ECityTool::Repair)
    {
        return Cell->Damage > 0 && !Cell->bRepairing && Cell->FireTime <= 0.0f && !Cell->bFlooded && Cash >= CostAt(Position, Tool);
    }
    if (Tool == ECityTool::PaveRoad) return IsDirtRoad(*Cell) && Cash >= Cost(Tool);
    if (Tool == ECityTool::Bulldoze)
    {
        return Cell->Use != ECityUse::Empty || Cell->bLine || Cell->bPipe || Cell->bRail;
    }
    if (Tool == ECityTool::Signal)
    {
        return Cell->bTrafficSignal || (Cash >= Cost(Tool) && IsSignalJunction(Position));
    }
    if (Tool == ECityTool::ClearTrees)
    {
        return CanLandscape(*Cell, Tool);
    }
    if (Cash < Cost(Tool))
    {
        return false;
    }
    if (Tool == ECityTool::PlantTrees)
    {
        return CanLandscape(*Cell, Tool);
    }
    if (Tool == ECityTool::BusRoute || Tool == ECityTool::PassengerRoute)
    {
        return HasTransitStop(Position, Tool == ECityTool::PassengerRoute);
    }
    if (Tool == ECityTool::BusStop)
    {
        return BusStopPlacementAt(Position).IsSet();
    }
    if (Tool == ECityTool::PassengerStation)
    {
        FIntPoint Road, Side;
        return Cell->bRail && Cell->Use == ECityUse::Empty && !Cell->bPassengerStation && FindTransitCurb(Position, true, Road, Side);
    }
    if (Tool == ECityTool::RailTrack)
    {
        return !Cell->bRail && !Cell->bBusStop && (Cell->Use == ECityUse::Empty || Cell->Use == ECityUse::Road);
    }
    if (Tool == ECityTool::Shipyard && !FCityFreightRoutes::CanBerth(Position))
    {
        return false;
    }
    if (CivicSpec(Tool) && !IsCivicUnlocked(Tool))
    {
        return false;
    }
    if (Tool == ECityTool::Line || Tool == ECityTool::Pipe)
    {
        return Cell->Use == ECityUse::Empty || Cell->Use == ECityUse::Road;
    }
    const ECityUse NewUse = UseForTool(Tool);
    if (NewUse == ECityUse::Road)
    {
        return !Cell->bPassengerStation && (Cell->Use == ECityUse::Empty || Cell->Use == ECityUse::Road);
    }
    return CanDesignate(*Cell, NewUse);
}

bool FCityGrid::Apply(FIntPoint Position, ECityTool Tool)
{
    if (Tool == ECityTool::BusStop)
    {
        Position = BusStopPlacementAt(Position).Get(Position);
    }
    if (!CanApply(Position, Tool))
    {
        return false;
    }
    FCityCell& Cell = Cells[Index(Position)];
    const int32 Price = CostAt(Position, Tool);
    const FCityCell Before = PendingPlacement ? Cell : FCityCell{};
    switch (Tool)
    {
    case ECityTool::StyleBrush:
        Cell.Architecture = Architecture;
        break;
    case ECityTool::PaveRoad:
        Cell.bHistoricLane = false;
        break;
    case ECityTool::Repair:
        Cell.bRepairing = true;
        Cell.ConstructionSeconds = BuildDuration(Cell.Use, Cell.Development) * .12f;
        break;
    case ECityTool::Bulldoze:
    {
        if (Position == Village.FirstCropField) Village.FirstCropField = FIntPoint(-1, -1);
        if (Position == Village.SownField) Village.SownField = FIntPoint(-1, -1);
        TransitLines.RemoveAll([Position](const FCityTransitLine& Line) { return Line.Start == Position || Line.End == Position; });
        const ECityLandscaping Landscaping = Cell.Use == ECityUse::Empty ? Cell.Landscaping : ECityLandscaping::Cleared;
        Cell = FCityCell();
        Cell.Landscaping = Landscaping;
        return true;
    }
    case ECityTool::BusRoute:
    case ECityTool::PassengerRoute:
        return false;
    case ECityTool::BusStop:
        Cell.bBusStop = true;
        break;
    case ECityTool::PassengerStation:
        Cell.bPassengerStation = true;
        break;
    case ECityTool::ClearTrees:
        Cell.Landscaping = ECityLandscaping::Cleared;
        break;
    case ECityTool::PlantTrees:
        Cell.Landscaping = ECityLandscaping::Planted;
        break;
    case ECityTool::Signal:
        Cell.bTrafficSignal = !Cell.bTrafficSignal;
        break;
    case ECityTool::RailTrack:
        Cell.bRail = true;
        Cell.Landscaping = ECityLandscaping::Cleared;
        break;
    case ECityTool::Line:
    case ECityTool::Pipe:
    {
        bool& bConduit = Tool == ECityTool::Line ? Cell.bLine : Cell.bPipe;
        if (bConduit)
        {
            return false;
        }
        bConduit = true;
        break;
    }
    default:
    {
        const ECityUse NewUse = UseForTool(Tool);
        if (Cell.Use == NewUse && !Cell.IsInformalHome()
            && !(Tool == ECityTool::BrickTerrace && Cell.Development != ECityDevelopment::BrickTerrace))
        {
            return false;
        }
        Cell.Use = NewUse;
        Cell.Landscaping = ECityLandscaping::Cleared;
        Cell.ConstructionSeconds = 0.0f;
        Cell.SettlingSeconds = 0.0f;
        Cell.Development = Tool == ECityTool::SolarFarm ? ECityDevelopment::Solar
            : Tool == ECityTool::Brickworks ? ECityDevelopment::Brickworks
            : Tool == ECityTool::BrickTerrace ? ECityDevelopment::BrickTerrace : ECityDevelopment::Local;
        Cell.Architecture = IsStyleableLot(Cell)
            ? Architecture : ECityArchitecture::RegionalMix;
        Cell.bHistoricLane = NewUse == ECityUse::Road && IsVillage();
        Cell.bHistoricShop = NewUse == ECityUse::Commercial && GetEra() == ECityEra::Industrial;
        Cell.IndustryLevel = HasEraCampaign() && !IsVillage() && MaxIndustryLevel(NewUse) > 0 ? 1 : 0;
        Cell.RetrofitSeconds = 0.0f;
        Cell.Damage = Cell.Deaths = 0;
        Cell.FireTime = Cell.Exposure = 0.0f;
        Cell.bRepairing = Cell.bFlooded = false;
        Cell.GoodsStock = Cell.LastGoodsMoved = 0;
        Cell.VisitorSales = 0;
        Cell.VillageStock = FIntPoint::ZeroValue;
        break;
    }
    }
    if (Tool != ECityTool::StyleBrush) ChargeConstruction(Price);
    if (PendingPlacement)
    {
        PendingPlacement->Lots.Add({Position, Before, Cell});
        PendingPlacement->Cost += Price;
    }
    return true;
}

void FCityGrid::BeginPlacementEdit(bool bArchitectureOnly)
{
    PendingPlacement.Emplace();
    PendingPlacement->PurchaseMonth = Month;
    PendingPlacement->bArchitectureOnly = bArchitectureOnly;
}

void FCityGrid::EndPlacementEdit()
{
    if (PendingPlacement && !PendingPlacement->Lots.IsEmpty())
    {
        constexpr int32 HistoryLimit = 24;
        RedoPlacements.Reset();
        if (UndoPlacements.Num() == HistoryLimit)
            UndoPlacements.RemoveAt(0, 1, EAllowShrinking::No);
        UndoPlacements.Add(MoveTemp(*PendingPlacement));
    }
    PendingPlacement.Reset();
}

void FCityGrid::ClearPlacementHistory()
{
    PendingPlacement.Reset();
    UndoPlacements.Reset();
    RedoPlacements.Reset();
}

bool FCityGrid::CanReplayPlacement(bool bRedo) const
{
    const auto& History = bRedo ? RedoPlacements : UndoPlacements;
    if (History.IsEmpty() || PendingPlacement) return false;
    const auto& Edit = History.Last();
    if (bRedo && Edit.Cost > 0 && Cash < Edit.Cost) return false;
    if (!bRedo && int64(Cash) + Edit.Cost > 1000000000) return false;
    for (const FPlacementLot& Lot : Edit.Lots)
    {
        const FCityCell& Current = Cells[Index(Lot.Site)];
        const FCityCell& Expected = bRedo ? Lot.Before : Lot.After;
        if (Current.Use != Expected.Use || Current.Architecture != Expected.Architecture) return false;
        if (Edit.bArchitectureOnly) continue;
        if (Current.Landscaping != Expected.Landscaping
            || Current.bLine != Expected.bLine || Current.bPipe != Expected.bPipe
            || Current.bRail != Expected.bRail || Current.bBusStop != Expected.bBusStop
            || Current.bPassengerStation != Expected.bPassengerStation || Current.bHistoricLane != Expected.bHistoricLane
            || (MarketWeekend.Month == Month && (Lot.Site == MarketWeekend.Venue || Lot.Site == MarketWeekend.Hotel)))
        {
            return false;
        }
    }
    return true;
}

bool FCityGrid::ReplayPlacement(bool bRedo, bool& bArchitectureOnly)
{
    if (!CanReplayPlacement(bRedo)) return false;
    auto& From = bRedo ? RedoPlacements : UndoPlacements;
    auto& To = bRedo ? UndoPlacements : RedoPlacements;
    FPlacementEdit Edit = From.Pop(EAllowShrinking::No);
    bArchitectureOnly = Edit.bArchitectureOnly;
    if (bArchitectureOnly)
    {
        for (const FPlacementLot& Lot : Edit.Lots)
            Cells[Index(Lot.Site)].Architecture = bRedo ? Lot.After.Architecture : Lot.Before.Architecture;
        To.Add(MoveTemp(Edit));
        return true;
    }
    for (const FPlacementLot& Lot : Edit.Lots)
        Cells[Index(Lot.Site)] = bRedo ? Lot.After : Lot.Before;

    if (bRedo)
    {
        ChargeConstruction(Edit.Cost);
        Edit.PurchaseMonth = Month;
    }
    else
    {
        Cash += Edit.Cost;
        // Earlier reports stay as issued. Only this month's construction total is still open.
        if (Edit.PurchaseMonth == Month)
            ConstructionThisMonth = FMath::Max(0, ConstructionThisMonth - Edit.Cost);
        BudgetForecast.Construction = ConstructionThisMonth;
    }
    To.Add(MoveTemp(Edit));
    RefreshNetworks();
    return true;
}

void FCityGrid::RefreshDistricts()
{
    RoadDistricts.Init(INDEX_NONE, Cells.Num());
    DistrictCount = 0;
    TArray<FIntPoint> Queue;
    for (int32 Start = 0; Start < Cells.Num(); ++Start)
    {
        if (Cells[Start].Use != ECityUse::Road || RoadDistricts[Start] != INDEX_NONE)
        {
            continue;
        }
        const int32 District = DistrictCount++;
        Queue.Reset();
        Queue.Add(PositionAt(Start));
        RoadDistricts[Start] = District;
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            const FIntPoint Position = Queue[Head];
            for (const FIntPoint Direction : Directions)
            {
                const FIntPoint Neighbor = Position + Direction;
                if (const FCityCell* Cell = Find(Neighbor); Cell && Cell->Use == ECityUse::Road
                    && RoadDistricts[Index(Neighbor)] == INDEX_NONE)
                {
                    RoadDistricts[Index(Neighbor)] = District;
                    Queue.Add(Neighbor);
                }
            }
        }
    }
}

void FCityGrid::RefreshNetworks()
{
    RefreshDistricts();
    if (IsVillage())
    {
        RefreshVillageServices();
        return;
    }
    PropagateUtility(ECityTradeUtility::Power, ECityUse::Plant, &FCityCell::bLine, &FCityCell::bPowered, PlantCapacity);
    PropagateUtility(ECityTradeUtility::Water, ECityUse::Pump, &FCityCell::bPipe, &FCityCell::bPipedWater, PumpCapacity);
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const FIntPoint Position = PositionAt(Tile);
        FCityCell& Cell = Cells[Tile];
        Cell.bWatered = Cell.bPipedWater;
        if (Cell.bTrafficSignal && !IsSignalJunction(Position))
        {
            Cell.bTrafficSignal = false;
        }
        FIntPoint Road;
        const bool bAdjacentRoad = FindRoadAccess(Position, Road);
        Cell.bRoadAccess = Cell.Use == ECityUse::Road || bAdjacentRoad;
        if (bAdjacentRoad && Cell.Use != ECityUse::Empty && Cell.Use != ECityUse::Road)
        {
            Cell.RoadFrontage = Road - Position;
        }
    }
    RefreshFreightTerminals();
    if (HasEraCampaign())
    {
        RefreshVillageServices();
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Cell = Cells[Tile];
            if (Cell.bHistoricShop && !Cell.bWatered) Cell.bWatered = HasVillageWellWater(PositionAt(Tile));
        }
    }
    RefreshEnvironment();
    RefreshDemandAndBudget();
    StartPolitics();
}

void FCityGrid::RefreshEnvironment()
{
    for (FCityCell& Cell : Cells)
    {
        Cell.Pollution = FMath::Min(45.0f, 2.5f * FMath::Max(0, Cell.WasteTotal() - WasteWarningThreshold + 1));
        Cell.ParkBenefit = 0.0f;
        Cell.CivicBenefit = 0.0f;
        for (float& Strength : Cell.CivicCoverage)
        {
            Strength = 0.0f;
        }
    }
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const FCityCell& Source = Cells[Tile];
        const FIntPoint Origin = PositionAt(Tile);
        if (Source.Use == ECityUse::VillageChurch && Source.bRoadAccess && !Source.IsDisabled()
            && Source.BuildingStage() == EBuildingStage::Complete)
        {
            for (int32 Y = -5; Y <= 5; ++Y)
            {
                for (int32 X = -5; X <= 5; ++X)
                {
                    const FIntPoint Home = Origin + FIntPoint(X, Y);
                    if (Contains(Home) && IsZone(Cells[Index(Home)].Use) && InCivicRange(Origin, Home, 5))
                    {
                        Cells[Index(Home)].CivicBenefit = 9.0f;
                    }
                }
            }
        }
        if (const FCityCivicSpec* Spec = CivicSpec(Source.Use); Spec && Spec->Happiness > 0.0f && Source.IsCivicOnline())
        {
            const int32 Service = CivicIndex(Source.Use);
            const ECityDepartment Department = CivicDepartments[Service];
            const float Funding = GetFunding(Department) / 100.0f;
            constexpr ECityModifier Services[] = {
                ECityModifier::StreetSpeed, ECityModifier::UtilityBuild, ECityModifier::WasteCapacity, ECityModifier::Safety,
                ECityModifier::Health, ECityModifier::Education, ECityModifier::Culture
            };
            static_assert(UE_ARRAY_COUNT(Services) == CityDepartmentCount);
            const float Access = ModifierScale(Services[static_cast<int32>(Department)]);
            for (int32 Y = -Spec->Radius; Y <= Spec->Radius; ++Y)
            {
                for (int32 X = -Spec->Radius; X <= Spec->Radius; ++X)
                {
                    const FIntPoint Neighbor = Origin + FIntPoint(X, Y);
                    if (Contains(Neighbor) && InCivicRange(Origin, Neighbor, Spec->Radius))
                    {
                        float& Coverage = Cells[Index(Neighbor)].CivicCoverage[Service];
                        const float Distance = FMath::Sqrt(float(X * X + Y * Y));
                        Coverage = FMath::Max(Coverage, Funding * Access * (1.0f - 0.55f * Distance / Spec->Radius));
                    }
                }
            }
        }
        const bool bPark = Source.Use == ECityUse::Park;
        const float ParkFunding = GetFunding(ECityDepartment::Culture) / 100.0f * ModifierScale(ECityModifier::Culture);
        float Intensity = bPark ? 36.0f * ParkFunding : 0.0f;
        float Falloff = 7.0f * ParkFunding;
        if (Source.BuildingStage() == EBuildingStage::Complete)
        {
            if (Source.Use == ECityUse::Plant && Source.Development != ECityDevelopment::Solar && !Source.IsDisabled())
            {
                Intensity = 48.0f;
                Falloff = 10.0f;
            }
            else if (Source.Use == ECityUse::Industrial && Source.HasServices())
            {
                const bool bFilteredWorks = Source.Development == ECityDevelopment::Brickworks && Origin == Industry.Site
                    && Industry.SmokeResponse == uint8(ECitySmokeResponse::Filters);
                const float CleanFactor = ModifierScale(ECityModifier::IndustryPollution) * (bFilteredWorks ? .44f : 1.0f);
                Intensity = 58.0f * CleanFactor;
                Falloff = 12.0f * CleanFactor;
            }
        }
        if (Intensity == 0.0f)
        {
            continue;
        }
        for (int32 Y = -4; Y <= 4; ++Y)
        {
            const int32 HalfWidth = 4 - FMath::Abs(Y);
            for (int32 X = -HalfWidth; X <= HalfWidth; ++X)
            {
                const FIntPoint Neighbor = Origin + FIntPoint(X, Y);
                if (Contains(Neighbor))
                {
                    FCityCell& Cell = Cells[Index(Neighbor)];
                    (bPark ? Cell.ParkBenefit : Cell.Pollution) += Intensity - Falloff * (FMath::Abs(X) + FMath::Abs(Y));
                }
            }
        }
    }
    float HeadroomSum = 0.0f;
    int32 ServedHomes = 0;
    for (FCityCell& Cell : Cells)
    {
        Cell.Pollution = FMath::Min(Cell.Pollution, 100.0f);
        Cell.ParkBenefit = FMath::Min(Cell.ParkBenefit, 45.0f);
        Cell.LandValue = FMath::Clamp(60.0f + Cell.ParkBenefit - 0.54f * Cell.Pollution, 0.0f, 100.0f);
        if (Cell.Use == ECityUse::Residential)
        {
            float Strongest[static_cast<int32>(ECityCivicBenefit::Count)] = {};
            for (int32 Service = 0; Service < CivicServiceCount; ++Service)
            {
                const FCityCivicSpec& Spec = CivicBuildings[Service];
                if (Spec.Happiness > 0.0f)
                {
                    float& Benefit = Strongest[static_cast<int32>(Spec.Benefit)];
                    Benefit = FMath::Max(Benefit, Cell.CivicCoverage[Service] * Spec.Happiness);
                }
            }
            for (float Benefit : Strongest)
            {
                Cell.CivicBenefit += Benefit;
            }
            const float Headroom = Cell.HasServices()
                ? FMath::Clamp((Cell.CivicBenefit + 0.40f * Cell.ParkBenefit) / 5.0f, 0.0f, 6.0f) : 0.0f;
            if (Cell.HasServices())
            {
                HeadroomSum += Headroom;
                ++ServedHomes;
            }
            const float HomeRate = Policies.TaxRates.X - CityStartingTaxRate;
            const float HomePressure = HomeRate >= 0.0f ? FMath::Max(0.0f, HomeRate - Headroom) : HomeRate * 0.55f;
            const float BusinessPressure = 0.22f * FMath::Max(0.0f, Policies.TaxRates.Y - CityStartingTaxRate - Headroom)
                + 0.15f * FMath::Max(0.0f, Policies.TaxRates.Z - CityStartingTaxRate - Headroom);
            Cell.Happiness = FMath::Clamp(60.0f + 0.45f * Cell.ParkBenefit - 0.40f * Cell.Pollution + Cell.CivicBenefit
                - (Cell.bRoadAccess ? 0.0f : 14.0f) - (Cell.bPowered ? 0.0f : 16.0f)
                - (Cell.bWatered ? 0.0f : 16.0f) - 1.05f * HomePressure - BusinessPressure
                - Cell.Damage * .15f - (Cell.Exposure > 0.0f ? 10.0f : 0.0f)
                + FMath::Clamp(Modifier(ECityModifier::Happiness), -20, 20), 0.0f, 100.0f);
        }
    }
    TaxHeadroom = ServedHomes > 0 ? HeadroomSum / ServedHomes : 0.0f;
}

bool FCityGrid::TracksMunicipalServices(ECityUse Use)
{
    return IsZone(Use) || CivicSpec(Use) || FreightModeFor(Use).IsSet() || IsTourismSite(Use);
}

void FCityGrid::RefreshDemandAndBudget()
{
    struct FDistrictDemand
    {
        FIntVector Finished{0, 0, 0};
        FIntVector Slots{0, 0, 0};
        TArray<int32> Candidates[4];
        int32 ExpandedJobs = 0;
        int32 HistoricResidents = 0;
    };
    TArray<FDistrictDemand> Districts;
    Districts.SetNum(DistrictCount);
    Demand = FIntVector(0, 0, 0);
    BudgetForecast = {};
    BudgetForecast.Month = Month;
    BudgetForecast.Construction = ConstructionThisMonth;
    BudgetForecast.EventCash = Politics.EventCash;
    BudgetForecast.NeighborCost = Policies.bNeighborWaste ? NeighborWasteRetainer + NeighborWasteCapacity : 0;
    FillTradeReport(BudgetForecast);
    FillTourismReport(BudgetForecast);
    LocalWasteCapacity = 0;
    int32 BaseCosts[CityDepartmentCount] = {};
    const auto Fund = [&](ECityDepartment Department, int32 Amount)
    {
        BaseCosts[static_cast<int32>(Department)] += Amount;
    };
    OccupiedLots = 0;
    ResidentHappiness.Reset();
    OccupiedHomes = 0;
    LocalFactories.Reset();
    LocalShops.Reset();
    LocalOffices.Reset();
    DistrictHouseholds.Init(0, DistrictCount);
    OnlineCivic = 0;
    float HomeHappiness = 0.0f;
    ServiceNeeds = {};
    for (TArray<FIntPoint>& Gaps : ServiceGaps)
    {
        Gaps.Reset();
    }
    for (const FIntPoint Home : VillageSites[0])
    {
        const int32 District = LotDistrict(Home);
        if (!Districts.IsValidIndex(District)) continue;
        const int32 Residents = Cells[Index(Home)].Residents();
        Districts[District].HistoricResidents += Residents;
        DistrictHouseholds[District] += Residents;
    }
    int32 Conduits = 0;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Cell = Cells[Tile];
        if (!IsVillageSite(Cell.Use)) Cell.bOccupied = false;
        Cell.bCanDevelop = false;
        Cell.Workers = Cell.Wages = 0;
        Cell.Rent = Cell.HouseholdIncome = 0;
        Conduits += int32(Cell.bLine) + int32(Cell.bPipe);
        if (Cell.Use == ECityUse::Road) Fund(ECityDepartment::Streets, 1);
        if (Cell.bTrafficSignal) Fund(ECityDepartment::Streets, SignalUpkeep);
        if (Cell.Use == ECityUse::Plant) Fund(ECityDepartment::Utilities, Cell.Development == ECityDevelopment::Solar ? 12 : 24);
        if (Cell.Use == ECityUse::Pump) Fund(ECityDepartment::Utilities, 18);
        if (Cell.Use == ECityUse::Park) Fund(ECityDepartment::Culture, 3);
        const int32 FreightUpkeep = TerminalUpkeep(Cell.Use);
        if (FreightUpkeep > 0) Fund(ECityDepartment::Utilities, FreightUpkeep);
        if (Cell.bRail) Fund(ECityDepartment::Streets, 1);
        const FCityCivicSpec* Spec = CivicSpec(Cell.Use);
        if (Spec)
        {
            Fund(CivicDepartments[CivicIndex(Cell.Use)], Spec->Upkeep);
            if (Cell.IsCivicOnline())
            {
                OnlineCivic |= CivicBit(CivicIndex(Cell.Use));
                LocalWasteCapacity += GetWasteFacilityCapacity(Cell.Use);
            }
        }
        const bool bVisitorSite = IsTourismSite(Cell.Use);
        if (Cell.Use == ECityUse::MarketGrounds) Fund(ECityDepartment::Culture, 4);
        if (!TracksMunicipalServices(Cell.Use))
        {
            continue;
        }
        ++ServiceNeeds.TrackedLots;
        const FIntPoint Position = PositionAt(Tile);
        ServiceNeeds.GarbageUnits += Cell.WasteTotal();
        if (Cell.WasteTotal() >= WasteWarningThreshold) ServiceGaps[static_cast<int32>(ECityService::Garbage)].Add(Position);
        if (!Cell.bRoadAccess) ServiceGaps[static_cast<int32>(ECityService::Road)].Add(Position);
        if (Cell.NeedsPower()) ServiceGaps[static_cast<int32>(ECityService::Power)].Add(Position);
        if (!Cell.bWatered) ServiceGaps[static_cast<int32>(ECityService::Water)].Add(Position);
        const bool bHasServices = Cell.HasServices();
        ServiceNeeds.MissingServices += !bHasServices;
        FIntPoint Road;
        if (Spec || FreightUpkeep > 0 || bVisitorSite || (!bHasServices && !Cell.IsInformalHome()) || !FindRoadAccess(Position, Road))
        {
            continue;
        }
        FDistrictDemand& District = Districts[RoadDistrict(Road)];
        const EBuildingStage Stage = Cell.BuildingStage();
        const bool bEstablished = Stage == EBuildingStage::Complete || Cell.Development != ECityDevelopment::Local;
        const int32 Priority = bEstablished ? 0 : (Stage == EBuildingStage::Unstarted ? 2 : 1);
        // Formal housing takes occupancy slots first when families can move into serviced homes.
        District.Candidates[Cell.IsInformalHome() ? 3 : Priority].Add(Tile);
        if (bEstablished && !Cell.IsInformalHome())
        {
            District.Finished[ZoneIndex(Cell.Use)] += Cell.HouseholdCount();
            if (Cell.Development == ECityDevelopment::MillbankFoods) District.ExpandedJobs += 2;
            if (Cell.Development == ECityDevelopment::AlderBasket) ++District.ExpandedJobs;
        }
    }
    ServiceNeeds.MissingRoad = GetServiceGaps(ECityService::Road).Num();
    ServiceNeeds.MissingPower = GetServiceGaps(ECityService::Power).Num();
    ServiceNeeds.MissingWater = GetServiceGaps(ECityService::Water).Num();
    ServiceNeeds.GarbageLots = GetServiceGaps(ECityService::Garbage).Num();
    Fund(ECityDepartment::Utilities, FMath::DivideAndRoundUp(Conduits, 8));
    if (HasEraCampaign()) Fund(ECityDepartment::Utilities, Village.Report.Upkeep);
    for (int32 Index = 0; Index < CityDepartmentCount; ++Index)
    {
        UnfundedDepartmentCosts[Index] = BaseCosts[Index];
        DepartmentCosts[Index] = (BaseCosts[Index] * Policies.Funding[Index] + 50) / 100;
        BudgetForecast.DepartmentCosts += DepartmentCosts[Index];
    }
    for (int32 Index = 0; Index < CityOrdinanceCount; ++Index)
    {
        if (IsOrdinanceActive(ECityOrdinance(Index)))
        {
            BudgetForecast.OrdinanceCosts += OrdinanceSpec(ECityOrdinance(Index)).MonthlyCost;
        }
    }

    constexpr int32 TaxPerLot[] = {16, 36, 48};
    FIntVector TaxableBase(0, 0, 0);
    for (int32 DistrictIndex = 0; DistrictIndex < Districts.Num(); ++DistrictIndex)
    {
        FDistrictDemand& District = Districts[DistrictIndex];
        // Starter slots let a new district bootstrap. Nearby supported workplaces and homes unlock more.
        const int32 StarterHomes = 4 + District.ExpandedJobs;
        const int32 Residents = FMath::Min(District.Finished.X, StarterHomes + 3 * District.Finished.Y + 4 * District.Finished.Z);
        const int32 Shops = 1 + (Residents + District.HistoricResidents) / 3;
        const int32 Factories = 1 + Residents / 4;
        District.Slots = FIntVector(
            StarterHomes + 3 * FMath::Min(Shops, District.Finished.Y) + 4 * FMath::Min(Factories, District.Finished.Z),
            Shops, Factories);
        for (int32 Priority = 0; Priority < UE_ARRAY_COUNT(District.Candidates); ++Priority)
        {
            if (Priority == 1)
            {
                for (int32 Zone = 0; Zone < 3; ++Zone)
                {
                    District.Slots[Zone] = FMath::RoundToInt(District.Slots[Zone] * FMath::Min(1.0f, TaxDevelopmentFactor(Zone)));
                }
            }
            for (const int32 Tile : District.Candidates[Priority])
            {
                FCityCell& Cell = Cells[Tile];
                const int32 Zone = ZoneIndex(Cell.Use);
                int32& Available = District.Slots[Zone];
                if (Available <= 0)
                {
                    continue;
                }
                --Available;
                if (Cell.BuildingStage() == EBuildingStage::Complete)
                {
                    if (Cell.Use == ECityUse::Residential && (Cell.Residents() == 0
                        || (PacesGrowth() && Cell.SettlingSeconds < MoveInDelay(PositionAt(Tile))))) continue;
                    Cell.bOccupied = true;
                    const float LandPremium = FMath::Max(0.0f, Cell.LandValue - 60.0f) * 0.005f;
                    const int32 BrandPremium = Cell.Development == ECityDevelopment::AlderBasket ? FMath::Min(14, 2 * Cell.LastGoodsMoved)
                        : Cell.Development == ECityDevelopment::MillbankFoods || Cell.Development == ECityDevelopment::Brickworks
                            ? FMath::Min(22, Cell.LastGoodsMoved) : Zone == 0 ? 0 : FMath::Min(8,Cell.LastGoodsMoved);
                    if (!Cell.IsInformalHome() && !Cell.IsOffice())
                    {
                        TaxableBase[Zone] += FMath::RoundToInt((TaxPerLot[Zone] * (Zone == 0 ? Cell.Residents() : 1) + BrandPremium) * (1.0f + LandPremium));
                    }
                    ++OccupiedLots;
                    if (Cell.Use == ECityUse::Residential)
                    {
                        HomeHappiness += Cell.Happiness * Cell.Residents();
                        OccupiedHomes += Cell.Residents();
                        DistrictHouseholds[DistrictIndex] += Cell.Residents();
                    }
                    else if (Cell.Use == ECityUse::Industrial) LocalFactories.Add(PositionAt(Tile));
                    else if (Cell.IsOffice()) LocalOffices.Add(PositionAt(Tile));
                    else if (Cell.Use == ECityUse::Commercial) LocalShops.Add(PositionAt(Tile));
                }
                else
                {
                    Cell.bCanDevelop = true;
                }
            }
        }
        Demand += District.Slots;
    }
    RefreshWorkforce();
    RefreshHousing();
    for (FIntPoint Office : LocalOffices) TaxableBase.Y += Cells[Index(Office)].Wages * 2;
    TaxableBase.Y = FMath::RoundToInt(TaxableBase.Y * ModifierScale(ECityModifier::ShopRevenue));
    TaxableBase.Z = FMath::RoundToInt(TaxableBase.Z * ModifierScale(ECityModifier::IndustryRevenue));
    if (HasEraCampaign()) TaxableBase += TownRevenueBase(Village.Report, Industry.LastMarketIncome);
    CurrentTaxBases = TaxableBase;
    for (int32 Zone = 0; Zone < 3; ++Zone)
    {
        BudgetForecast.Taxes[Zone] = TaxRevenue(CurrentTaxBases[Zone], Policies.TaxRates[Zone]);
    }
    if (OccupiedHomes > 0)
    {
        ResidentHappiness = HomeHappiness / OccupiedHomes;
    }
    if (HasEraCampaign()) RefreshVillageServices();
    for (int32 Index = 0; Index < CivicServiceCount; ++Index)
    {
        const FCityCivicSpec& Spec = CivicBuildings[Index];
        if (Spec.RequiredHomes > 0 && IndustrialHouseholds() >= Spec.RequiredHomes && HasOnlineCivic(Spec.RequiredFacility))
        {
            CivicUnlocks |= uint8(CivicBit(Index));
        }
    }
}

bool FCityGrid::AdvanceConstruction(float Seconds)
{
    if (Seconds <= 0.0f)
    {
        return false;
    }
    bool bStageChanged = false;
    bool bSourceFinished = false;
    bool bLocalEffectFinished = false;
    const bool bPacedGrowth = PacesGrowth();
    constexpr float SettlingLimit = FCityCell::OfficeJobCapacity * HireInterval;
    for (FCityCell& Cell : Cells)
    {
        const bool bUtility = IsUtilityBuilding(Cell.Use);
        const bool bCivic = CivicSpec(Cell.Use) != nullptr;
        const bool bDepot = FreightModeFor(Cell.Use).IsSet();
        const EBuildingStage Before = Cell.BuildingStage();
        const bool bVillageSite = IsVillageSite(Cell.Use);
        const bool bHome = Cell.Use == ECityUse::VillageCottage || Cell.Use == ECityUse::Residential;
        const bool bVillageTrade = Cell.Use >= ECityUse::Butcher && Cell.Use <= ECityUse::Smithy;
        if (bPacedGrowth && Before == EBuildingStage::Complete && Cell.SettlingSeconds < SettlingLimit
            && ((bVillageSite || Cell.IsInformalHome()) ? Cell.bRoadAccess && !Cell.IsDisabled() : Cell.HasServices())
            && (bHome || bVillageTrade || Cell.JobCapacity() > 0))
        {
            const float Old = Cell.SettlingSeconds;
            Cell.SettlingSeconds = FMath::Min(SettlingLimit, Old + Seconds);
            if (bHome)
            {
                const float Arrival = MoveInDelay(PositionAt(int32(&Cell - Cells.GetData())));
                bSourceFinished |= Old < Arrival && Cell.SettlingSeconds >= Arrival;
                if (Cell.Use == ECityUse::Residential)
                    bSourceFinished |= Old < Arrival + JobSearchDelay && Cell.SettlingSeconds >= Arrival + JobSearchDelay;
            }
            else if (!bVillageTrade && Old < Cell.JobCapacity() * HireInterval)
            {
                bSourceFinished |= int32(Old / HireInterval) != int32(Cell.SettlingSeconds / HireInterval);
            }
        }
        if (Before == EBuildingStage::Complete && HasEraCampaign() && !IsVillage())
        {
            const uint8 OldLevel = Cell.IndustryLevel;
            bStageChanged |= AdvanceIndustrialRetrofit(Cell, bPacedGrowth ? Seconds / 3.0f : Seconds);
            bSourceFinished |= Cell.IndustryLevel != OldLevel;
        }
        if (Before == EBuildingStage::Complete
            || !(Cell.bRepairing || bUtility || bCivic || bDepot || IsTourismSite(Cell.Use) || Cell.bCanDevelop
                || (bVillageSite && (Cell.bRoadAccess || Cell.Use == ECityUse::VillageWell))))
        {
            continue;
        }
        const float PolicyRate = bUtility ? GetFunding(ECityDepartment::Utilities) / 100.0f * ModifierScale(ECityModifier::UtilityBuild)
            : IsZone(Cell.Use) ? TaxDevelopmentFactor(ZoneIndex(Cell.Use)) : 1.0f;
        const float BuildRate = bPacedGrowth && !Cell.bRepairing ? 1.0f / 3.0f : 1.0f;
        Cell.ConstructionSeconds = FMath::Min(BuildDuration(Cell.Use, Cell.Development),
            Cell.ConstructionSeconds + Seconds * Cell.DevelopmentRate() * PolicyRate * BuildRate);
        const EBuildingStage After = Cell.BuildingStage();
        const bool bRepaired = Cell.bRepairing && After == EBuildingStage::Complete;
        if (bRepaired)
        {
            Cell.bRepairing = false;
            Cell.Damage = 0;
        }
        bStageChanged |= Before != After;
        bSourceFinished |= (bUtility || bDepot) && After == EBuildingStage::Complete;
        bSourceFinished |= bRepaired || (bVillageSite && After == EBuildingStage::Complete);
        bLocalEffectFinished |= (bCivic || Cell.Use == ECityUse::Industrial) && After == EBuildingStage::Complete;
    }
    if (bSourceFinished)
    {
        RefreshNetworks();
        bStageChanged = true;
    }
    else if (bStageChanged && !IsVillage())
    {
        if (bLocalEffectFinished)
        {
            RefreshEnvironment();
        }
        RefreshDemandAndBudget();
    }
    return bStageChanged;
}

int32 FCityGrid::IndustrialHappiness() const
{
    const int32 Total = OccupiedHomes + Village.Report.Households;
    if (Total <= 0) return 0;
    return FMath::DivideAndRoundNearest(GetResidentHappiness().Get(0) * OccupiedHomes
        + Village.Report.Happiness * Village.Report.Households, Total);
}

bool FCityGrid::AdvanceBudget(float Seconds)
{
    if (!FMath::IsFinite(Seconds) || Seconds <= 0.0f)
    {
        return false;
    }
    const double TotalTime = MonthTime + Seconds;
    if (TotalTime < MonthDuration)
    {
        MonthTime = float(TotalTime);
        return false;
    }
    const int32 Months = FMath::FloorToInt32(FMath::Min(TotalTime / MonthDuration, double(MAX_int32 - Month)));
    MonthTime = float(FMath::Fmod(TotalTime, double(MonthDuration)));
    if (IsVillage())
    {
        for (int32 Period = 0; Period < Months; ++Period)
        {
            SettleVillageMonth();
            const FCityVillageReport& Town = Village.Report;
            ++Month;
            if (Town.bFieldStanding)
            {
                // Start both harvests with identical stocks and wagons already on the road.
                FCityGrid WithoutField(*this);
                WithoutField.Apply(Village.FirstCropField, ECityTool::Bulldoze);
                WithoutField.RefreshNetworks();
                constexpr float Step = .125f;
                WithoutField.AdvanceConstruction(Step);
                for (int32 Tick = 1; Tick <= int32(MonthDuration / Step); ++Tick)
                {
                    WithoutField.AdvanceHazard(Step);
                    WithoutField.AdvanceVillage(Step);
                    if (Tick < int32(MonthDuration / Step)) WithoutField.AdvanceConstruction(Step);
                }
                WithoutField.SettleVillageMonth();
                const FCityVillageReport& Control = WithoutField.Village.Report;
                Village.Report.WithoutFieldFed = Control.Fed;
                Village.Report.WithoutFieldHouseholds = Control.Households;
                Village.Report.WithoutFieldBread = Control.BreadServed;
                Village.Report.WithoutFieldGrain = Control.Deliveries.X;
                Village.Report.WithoutFieldReserve = Control.ReserveGrain;
                Village.Report.WithoutFieldHappiness = Control.Happiness;
                Village.Report.WithoutFieldBalance = Control.Balance;
            }
        }
        return Months > 0;
    }
    StartPolitics();
    for (int32 Period = 0; Period < Months; ++Period)
    {
        FCityMonthlyReport Report = BudgetForecast;
        if (HasEraCampaign())
        {
            const auto OtherTaxBase = CurrentTaxBases - TownRevenueBase(Village.Report, Industry.LastMarketIncome);
            const int32 PreviousUpkeep = Village.Report.Upkeep;
            SettleVillageMonth(true);
            const auto ActualBase = OtherTaxBase + TownRevenueBase(Village.Report, Industry.LastMarketIncome);
            for (int32 Zone = 0; Zone < 3; ++Zone) Report.Taxes[Zone] = TaxRevenue(ActualBase[Zone], Policies.TaxRates[Zone]);
            const int32 UtilityIndex = static_cast<int32>(ECityDepartment::Utilities);
            const int32 ActualUtilities = UnfundedDepartmentCosts[UtilityIndex] - PreviousUpkeep + Village.Report.Upkeep;
            Report.DepartmentCosts += (ActualUtilities * Policies.Funding[UtilityIndex] + 50) / 100 - DepartmentCosts[UtilityIndex];
        }
        Report.Construction = ConstructionThisMonth;
        Report.EventCash = Politics.EventCash;
        Report.WasteBefore = ServiceNeeds.GarbageUnits;
        FillTourismReport(Report);
        ProcessWasteMonth(Report);
        ManufactureGoods();
        if (HasEraCampaign())
        {
            SettleIndustryMonth(Report);
            SettleIndustrialPetitions(Report);
        }
        RedevelopLots();
        const bool bHousingLotsChanged = RedevelopHousing();
        Cash = int32(FMath::Clamp<int64>(int64(Cash) + Report.OperatingBalance(), -1000000000, 1000000000));
        Report.Month = Month;
        Report.ClosingCash = Cash;
        LastBudget = Report;
        if (MarketWeekend.Month == Month)
        {
            MarketWeekend = {};
            ActiveVisitors.Reset();
        }
        ++Month;
        ConstructionThisMonth = 0;
        Politics.EventCash = 0;
        Trade.MaterialsImported = 0;
        Trade.GoodsExported = 0;
        Trade.FreightCash = 0;
        Trade.FreightByMode = {0, 0, 0};
        if (bHousingLotsChanged) RefreshNetworks();
        else
        {
            RefreshEnvironment();
            RefreshDemandAndBudget();
        }
        AdvancePolitics();
        if (HasEraCampaign())
        {
            RefreshVillageServices();
            if (GetEra() == ECityEra::Industrial)
            {
                RecordEraMonth(IndustrialHappiness(), IndustrialHouseholds() > 0);
            }
            else if (GetEra() == ECityEra::Modern)
                RecordEraMonth(IndustrialHappiness(), OccupiedHomes >= FutureCharterHomes
                    && MunicipalServiceCoverage() >= CharterCoverage && HasBalancedCharterBudget());
        }
        if (Politics.Programs.RemoveAll([this](const FCityProgram& Program) { return Program.EndMonth < Month; }) > 0)
        {
            RefreshModifiers();
            RefreshEnvironment();
            RefreshDemandAndBudget();
        }
    }
    return Months > 0;
}

void FCityGrid::ProcessWasteMonth(FCityMonthlyReport& Report)
{
    TArray<int32> Districts;
    Districts.Init(INDEX_NONE, Cells.Num());
    struct FWasteGeneration
    {
        int32 Trash;
        int32 Recyclables;
    };
    constexpr FWasteGeneration MonthlyWaste[] = {{2, 1}, {3, 2}, {5, 2}};
    const int32 Sorting = FMath::Max(0, Modifier(ECityModifier::RecyclingSort));
    const int32 Prevention = FMath::Max(0, Modifier(ECityModifier::WasteReduction));
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Cell = Cells[Tile];
        Cell.WasteHandled = 0;
        if (Cell.bOccupied && IsZone(Cell.Use))
        {
            const FWasteGeneration Generated = MonthlyWaste[ZoneIndex(Cell.Use)];
            const int32 MixedWaste = FMath::Max(0, Generated.Trash - Prevention);
            const int32 ExtraSorted = FMath::Min(MixedWaste, Sorting);
            Cell.Trash = FMath::Min(MaxWasteStock, Cell.Trash + MixedWaste - ExtraSorted);
            Cell.Recyclables = FMath::Min(MaxWasteStock, Cell.Recyclables + Generated.Recyclables + ExtraSorted);
        }
        FIntPoint Road;
        if (Cell.WasteTotal() > 0 && FindRoadAccess(PositionAt(Tile), Road))
        {
            Districts[Tile] = RoadDistrict(Road);
        }
    }

    TArray<int32, TInlineAllocator<256>> Candidates;
    const auto Collect = [this](TArrayView<const int32> Stops, int32 Capacity, bool bRecycling)
    {
        int32 Remaining = Capacity;
        for (int32 Tile : Stops)
        {
            if (Remaining <= 0) break;
            FCityCell& Lot = Cells[Tile];
            const int32 Trash = bRecycling ? 0 : FMath::Min(Lot.Trash, Remaining);
            const int32 Recovered = FMath::Min(Lot.Recyclables, Remaining - Trash);
            Lot.Trash -= Trash;
            Lot.Recyclables -= Recovered;
            Remaining -= Trash + Recovered;
        }
        return Capacity - Remaining;
    };
    for (ECityUse FacilityType : {ECityUse::Recycling, ECityUse::WasteTransfer})
    {
        const FCityCivicSpec& Spec = *CivicSpec(FacilityType);
        const bool bRecycling = FacilityType == ECityUse::Recycling;
        const auto EligibleWaste = [bRecycling](const FCityCell& Cell)
        {
            return bRecycling ? Cell.Recyclables : Cell.WasteTotal();
        };
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Facility = Cells[Tile];
            if (Facility.Use != FacilityType || !Facility.IsCivicOnline())
            {
                continue;
            }
            const FIntPoint Origin = PositionAt(Tile);
            FIntPoint Road;
            if (!FindRoadAccess(Origin, Road))
            {
                continue;
            }
            const int32 District = RoadDistrict(Road);
            Candidates.Reset();
            for (int32 Y = -Spec.Radius; Y <= Spec.Radius; ++Y)
            {
                for (int32 X = -Spec.Radius; X <= Spec.Radius; ++X)
                {
                    const FIntPoint Position = Origin + FIntPoint(X, Y);
                    if (Contains(Position) && InCivicRange(Origin, Position, Spec.Radius))
                    {
                        const int32 Other = Index(Position);
                        if (Districts[Other] == District && EligibleWaste(Cells[Other]) > 0)
                        {
                            Candidates.Add(Other);
                        }
                    }
                }
            }
            Candidates.Sort([&](int32 Left, int32 Right)
            {
                const int32 A = EligibleWaste(Cells[Left]);
                const int32 B = EligibleWaste(Cells[Right]);
                return A == B ? Left < Right : A > B;
            });
            Facility.WasteHandled = Collect(Candidates, GetWasteFacilityCapacity(FacilityType), bRecycling);
            Report.LocalCollected += Facility.WasteHandled;
        }
    }

    if (Policies.bNeighborWaste)
    {
        Candidates.Reset();
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            if (Districts[Tile] != INDEX_NONE && Cells[Tile].WasteTotal() > 0)
            {
                Candidates.Add(Tile);
            }
        }
        Candidates.Sort([this](int32 Left, int32 Right)
        {
            const int32 A = Cells[Left].WasteTotal();
            const int32 B = Cells[Right].WasteTotal();
            return A == B ? Left < Right : A > B;
        });
        Report.NeighborCollected = Collect(Candidates, NeighborWasteCapacity, false);
        Report.NeighborCost = NeighborWasteRetainer + Report.NeighborCollected;
    }
    for (const FCityCell& Cell : Cells)
    {
        Report.WasteAfter += Cell.WasteTotal();
    }
}

FCitySnapshot FCityGrid::Snapshot() const
{
    FCitySnapshot Data;
    Data.CivicUnlocks = CivicUnlocks;
    Data.Cash = Cash;
    Data.Month = Month;
    Data.MonthTime = MonthTime;
    Data.Policies = Policies;
    Data.Politics = Politics;
    Data.Trade = Trade;
    Data.MarketWeekend = MarketWeekend;
    Data.Village = Village;
    Data.CampaignEra = uint8(CampaignEra);
    Data.Architecture = uint8(Architecture);
    Data.EraGoodMonths = GetEraGoodMonths();
    Data.Hazard = Hazard;
    Data.Industry = Industry;
    Data.TransitLines = TransitLines;
    Data.bTransitOpen = bTransitOpen;
    Data.LastBudget = LastBudget;
    Data.ConstructionThisMonth = ConstructionThisMonth;
    Data.Tiles.Reserve(Cells.Num());
    for (const FCityCell& Cell : Cells)
    {
        FCitySavedTile& Saved = Data.Tiles.AddDefaulted_GetRef();
        Saved.Use = uint8(Cell.Use);
        Saved.Architecture = uint8(Cell.Architecture);
        Saved.bLine = Cell.bLine;
        Saved.bPipe = Cell.bPipe;
        Saved.bRail = Cell.bRail;
        Saved.bBusStop = Cell.bBusStop;
        Saved.bPassengerStation = Cell.bPassengerStation;
        Saved.bTrafficSignal = Cell.bTrafficSignal;
        Saved.Landscaping = uint8(Cell.Landscaping);
        Saved.Trash = Cell.Trash;
        Saved.Recyclables = Cell.Recyclables;
        Saved.WasteHandled = Cell.WasteHandled;
        Saved.Development = uint8(Cell.Development);
        Saved.GoodsStock = Cell.GoodsStock;
        Saved.LastGoodsMoved = Cell.LastGoodsMoved;
        Saved.VisitorSales = Cell.VisitorSales;
        Saved.VillageStock = Cell.VillageStock;
        Saved.Damage = Cell.Damage;
        Saved.Deaths = Cell.Deaths;
        Saved.FireTime = Cell.FireTime;
        Saved.Exposure = Cell.Exposure;
        Saved.bRepairing = Cell.bRepairing;
        Saved.bFlooded = Cell.bFlooded;
        Saved.bHistoricLane = Cell.bHistoricLane;
        Saved.bHistoricShop = Cell.bHistoricShop;
        Saved.IndustryLevel = Cell.IndustryLevel;
        Saved.RetrofitSeconds = Cell.RetrofitSeconds;
        Saved.Frontage = Cell.RoadFrontage;
        Saved.ConstructionSeconds = Cell.ConstructionSeconds;
        Saved.SettlingSeconds = Cell.SettlingSeconds;
    }
    return Data;
}

bool FCityGrid::Restore(const FCitySnapshot& Data)
{
    const bool bLegacy = Data.Tiles.Num() == LegacySize * LegacySize;
    if ((!bLegacy && Data.Tiles.Num() != Cells.Num()) || Data.Cash < -1000000000 || Data.Cash > 1000000000
        || Data.Month < 1 || !FMath::IsFinite(Data.MonthTime) || Data.MonthTime < 0 || Data.MonthTime >= MonthDuration
        || Data.ConstructionThisMonth < 0 || !ValidatePolicies(Data.Policies) || !ValidatePolitics(Data.Politics, Data.Month)
        || !ValidateTrade(Data.Trade) || Data.TransitLines.Num() > MaxTransitLines)
    {
        return false;
    }
    const FCityMarketWeekend& Weekend = Data.MarketWeekend;
    const FCityVillageSave& Era = Data.Village;
    if (Data.CampaignEra > uint8(ECityEra::Futuristic)
        || Data.EraGoodMonths > (Era.bEnabled && Data.CampaignEra <= uint8(ECityEra::Industrial) ? CharterReportWindow : 2)
        || !FMath::IsFinite(Era.MedievalPlaySeconds) || Era.MedievalPlaySeconds < -1.0f || Era.MedievalPlaySeconds > MedievalTimeRequired
        || Data.Hazard.Kind > uint8(ECityHazard::Plague) || Data.Hazard.LastKind > uint8(ECityHazard::Plague)
        || !FMath::IsFinite(Data.Hazard.Time) || Data.Hazard.Time < 0.0f || Data.Hazard.Time > 14.0f
        || Data.Hazard.NextMonth < 1 || Data.Hazard.Event < 0 || Data.Hazard.DamagedLots < 0 || Data.Hazard.Deaths < 0) return false;
    const ECityEra RestoredEra = Era.bEnabled ? ECityEra(Data.CampaignEra) : ECityEra::Modern;
    const auto Styles = ArchitectureStyles();
    const auto IsValidArchitecture = [Styles, RestoredEra](uint8 Style)
    {
        return Styles.IsValidIndex(Style) && Styles[Style].UnlockEra <= RestoredEra;
    };
    if (!IsValidArchitecture(Data.Architecture)) return false;
    if (!FMath::IsFinite(Data.Industry.CharterPlaySeconds) || Data.Industry.CharterPlaySeconds < -1.0f
        || Data.Industry.CharterPlaySeconds > IndustrialTimeRequired || Data.Industry.CharterReportHistory > 7
        || Data.Industry.CharterHappiness < INDEX_NONE || Data.Industry.CharterHappiness > 100
        || Data.Industry.Choice > uint8(ECityIndustryChoice::Brickworks)
        || Data.Industry.SmokeResponse > uint8(ECitySmokeResponse::Continue)
        || Data.Industry.Debt < 0 || Data.Industry.Debt > BrickworksLoan
        || Data.Industry.PendingPolicyCost < 0 || Data.Industry.PendingPolicyCost > SmokeFilterCost
        || Data.Industry.Petition > uint8(ECityIndustrialPetition::Safety)
        || (Data.Industry.Petition != 0 && !Contains(Data.Industry.PetitionFocus))
        || Data.Industry.WaterDecision > 2 || Data.Industry.SafetyDecision > 2 || Data.Industry.LastDecision > 4
        || Data.Industry.PendingCivicCost < 0 || Data.Industry.PendingCivicCost > WaterPetitionCost + SafetyPetitionCost
        || Data.Industry.MonthlyCivicCost < 0 || Data.Industry.MonthlyCivicCost > WaterPetitionCost + SafetyPetitionCost
        || (Data.Industry.Choice != 0 && (!Contains(Data.Industry.Site) || !Era.bEnabled
            || Data.CampaignEra < uint8(ECityEra::Industrial)))) return false;
    if (Era.bEnabled && (bLegacy || Era.Decision > uint8(ECityVillageDecision::HoldReserve)
        || (Era.SownField != FIntPoint(-1, -1) && !Contains(Era.SownField))
        || (Era.FirstCropField != FIntPoint(-1, -1) && !Contains(Era.FirstCropField))
        || Era.FirstCropDeliveries < 0 || Era.FirstCropDeliveries > 10000
        || Era.ThirdReportHappiness < INDEX_NONE || Era.ThirdReportHappiness > 100
        || Era.PreviousReport.Month < 0 || (Era.PreviousReport.Month && Era.PreviousReport.Month != Era.Report.Month - 1)
        || Era.Report.Decision > uint8(ECityVillageDecision::HoldReserve) || Era.ImportedGrain < 0 || Era.ImportedGrain > VillageImportGrain
        || Era.ReserveCartage < 0 || Era.ReserveCartage > 24 || Era.Report.ReserveCartage < 0 || Era.Report.ReserveCartage > 24
        || !FMath::IsFinite(Era.ProductionTime) || Era.ProductionTime < 0.0f || Era.ProductionTime >= 1.0f
        || Era.Deliveries.GetMin() < 0 || Era.Deliveries.GetMax() > 10000 || Era.Report.RetailDues < 0 || Era.Report.RetailDues > Size*Size*36 || Era.Report.WorkshopDues < 0 || Era.Report.WorkshopDues > Size*Size*36 || Era.Report.Month < 0 || Era.Report.Month > Data.Month)) return false;
    if ((Weekend.Month != 0 && (bLegacy || !Contains(Weekend.Venue) || Weekend.Month < Data.Month
        || int64(Weekend.Month) > int64(Data.Month) + 1 || (Weekend.Hotel != FIntPoint(-1, -1) && !Contains(Weekend.Hotel))))
        || Weekend.Visitors < 0 || Weekend.Visitors > WeekendLimit
        || Weekend.Purchases < 0 || Weekend.Purchases > Weekend.Visitors
        || Weekend.Stays < 0 || Weekend.Stays > HotelRooms || Weekend.Stays > Weekend.Visitors
        || (Weekend.Month != Data.Month && Weekend.Visitors != 0))
    {
        return false;
    }
    const FCityMonthlyReport& Report = Data.LastBudget;
    constexpr int32 MaxCityWaste = Size * Size * 2 * MaxWasteStock;
    if (Report.Month < 0 || Report.Month > Data.Month || (Report.Month == Data.Month && Data.Month < MAX_int32)
        || Report.Taxes.GetMin() < 0 || Report.Taxes.GetMax() > Size * Size * 300
        || Report.DepartmentCosts < 0 || Report.DepartmentCosts > Size * Size * 64
        || Report.OrdinanceCosts < -Size * Size || Report.OrdinanceCosts > Size * Size
        || Report.NeighborCost < 0 || Report.NeighborCost > NeighborWasteRetainer + NeighborWasteCapacity
        || Report.NeighborCollected < 0 || Report.NeighborCollected > NeighborWasteCapacity
        || Report.LocalCollected < 0 || Report.LocalCollected > MaxCityWaste
        || Report.WasteBefore < 0 || Report.WasteBefore > MaxCityWaste
        || Report.WasteAfter < 0 || Report.WasteAfter > MaxCityWaste || Report.Construction < 0
        || Report.ClosingCash < -1000000000 || Report.ClosingCash > 1000000000
        || Report.EventCash < -1000000 || Report.EventCash > 1000000
        || Report.UtilitiesBought.GetMin() < 0 || Report.UtilitiesBought.GetMax() > UtilityQuota
        || Report.UtilitiesSold.GetMin() < 0 || Report.UtilitiesSold.GetMax() > UtilityQuota
        || Report.UtilityTradeCost < -UtilityQuota * 3 || Report.UtilityTradeCost > UtilityQuota * 7
        || Report.FreightCash < -1000000 || Report.FreightCash > 1000000
        || Report.MaterialsImported < 0 || Report.MaterialsImported > 100000 || Report.GoodsExported < 0 || Report.GoodsExported > 100000
        || Report.FreightByMode.GetMin() < 0 || Report.FreightByMode.GetMax() > 200000
        || (Report.MarketCost != 0 && Report.MarketCost != WeekendCost)
        || Report.MarketVisitors < 0 || Report.MarketVisitors > WeekendLimit
        || Report.VisitorPurchases < 0 || Report.VisitorPurchases > Report.MarketVisitors
        || Report.HotelStays < 0 || Report.HotelStays > HotelRooms || Report.HotelStays > Report.MarketVisitors
        || Report.MarketFees != Report.MarketVisitors * MarketFeePerGuest
        || Report.VisitorTaxes != Report.VisitorPurchases + Report.HotelStays * HotelTaxPerGuest)
    {
        return false;
    }
    TArray<FCityCell> Restored;
    Restored.SetNum(Cells.Num());
    for (int32 Tile = 0; Tile < Data.Tiles.Num(); ++Tile)
    {
        const FCitySavedTile& Saved = Data.Tiles[Tile];
        if (Saved.Use > uint8(ECityUse::Smithy) || Saved.Landscaping > uint8(ECityLandscaping::Planted))
        {
            return false;
        }
        const ECityUse Use = ECityUse(Saved.Use);
        if (!IsValidArchitecture(Saved.Architecture) || (Saved.Architecture != 0 && !SupportsArchitecture(Use))) return false;
        const int32 LevelLimit = MaxIndustryLevel(Use);
        if ((IsVillageSite(Use) && !Era.bEnabled)
            || (Era.bEnabled && Data.CampaignEra == uint8(ECityEra::Medieval) && Use != ECityUse::Empty && Use != ECityUse::Road && !IsVillageSite(Use))
            || Saved.VillageStock.X < 0 || Saved.VillageStock.Y < 0 || Saved.VillageStock.X > VillageStockLimit
            || Saved.VillageStock.Y > VillageStockLimit || Saved.Damage > 100 || Saved.Deaths > 6
            || !FMath::IsFinite(Saved.FireTime) || !FMath::IsFinite(Saved.Exposure) || Saved.Exposure < 0.0f || Saved.Exposure > 8.0f
            || Saved.FireTime < 0.0f || Saved.FireTime > 8.0f
            || Saved.IndustryLevel > LevelLimit || !FMath::IsFinite(Saved.RetrofitSeconds) || Saved.RetrofitSeconds < 0.0f
            || Saved.RetrofitSeconds >= RetrofitDuration || (Saved.RetrofitSeconds > 0.0f && Saved.IndustryLevel >= LevelLimit)
            || ((Saved.IndustryLevel > 0 || Saved.RetrofitSeconds > 0.0f) && (!Era.bEnabled || Data.CampaignEra == 0))) return false;
        const ECityDevelopment Development = ECityDevelopment(Saved.Development);
        FCityCell Lot;
        Lot.Use = Use;
        Lot.Development = Development;
        if (Saved.Development > uint8(ECityDevelopment::BrickTerrace)
            || (Development == ECityDevelopment::Brickworks && Use != ECityUse::Industrial)
            || (Development == ECityDevelopment::BrickTerrace && Use != ECityUse::Residential)
            || (Development == ECityDevelopment::Solar && Use != ECityUse::Plant)
            || ((Development == ECityDevelopment::AlderBasket || Development == ECityDevelopment::Office) && Use != ECityUse::Commercial)
            || (Development == ECityDevelopment::MillbankFoods && Use != ECityUse::Industrial)
            || (Development >= ECityDevelopment::Townhomes && Development <= ECityDevelopment::InformalHome && Use != ECityUse::Residential)
            || Saved.GoodsStock < 0 || Saved.GoodsStock > Lot.GoodsCapacity()
            || Saved.LastGoodsMoved < 0 || Saved.LastGoodsMoved > Lot.GoodsCapacity()
            || Saved.VisitorSales < 0 || Saved.VisitorSales > (Lot.GoodsCapacity() > 0 && Use == ECityUse::Commercial ? WeekendLimit : 0))
        {
            return false;
        }
        const FCityCivicSpec* Spec = CivicSpec(Use);
        if (((Saved.bLine || Saved.bPipe || Saved.bRail) && Use != ECityUse::Road && Use != ECityUse::Empty)
            || (Saved.bTrafficSignal && Use != ECityUse::Road) || (Saved.bBusStop && (Use != ECityUse::Road || Saved.bRail))
            || (Saved.bPassengerStation && (Use != ECityUse::Empty || !Saved.bRail))
            || Saved.Trash < 0 || Saved.Trash > MaxWasteStock || Saved.Recyclables < 0 || Saved.Recyclables > MaxWasteStock
            || ((Saved.Trash > 0 || Saved.Recyclables > 0) && !IsZone(Use))
            || Saved.WasteHandled < 0 || Saved.WasteHandled > (Spec ? Spec->WasteCapacity * MaxFunding * 5 / 200 : 0)
            || !FMath::IsFinite(Saved.ConstructionSeconds) || Saved.ConstructionSeconds < 0
            || Saved.ConstructionSeconds > BuildDuration(Use, Development)
            || !FMath::IsFinite(Saved.SettlingSeconds) || Saved.SettlingSeconds < -1.0f
            || Saved.SettlingSeconds > FCityCell::OfficeJobCapacity * HireInterval
            || !Algo::AnyOf(Directions, [&](FIntPoint Direction) { return Saved.Frontage == Direction; }))
        {
            return false;
        }
        constexpr int32 Inset = (Size - LegacySize) / 2;
        const int32 TargetTile = bLegacy ? Index({Tile % LegacySize + Inset, Tile / LegacySize + Inset}) : Tile;
        if (Use == ECityUse::Shipyard && !FCityFreightRoutes::CanBerth(PositionAt(TargetTile))) return false;
        FCityCell& Cell = Restored[TargetTile];
        Cell.Use = Use;
        Cell.Architecture = ECityArchitecture(Saved.Architecture);
        Cell.Landscaping = ECityLandscaping(Saved.Landscaping);
        Cell.Trash = Saved.Trash;
        Cell.Recyclables = Saved.Recyclables;
        Cell.WasteHandled = Saved.WasteHandled;
        Cell.Development = Development;
        Cell.GoodsStock = Saved.GoodsStock;
        Cell.LastGoodsMoved = Saved.LastGoodsMoved;
        Cell.VisitorSales = Saved.VisitorSales;
        Cell.VillageStock = Saved.VillageStock;
        Cell.Damage = Saved.Damage;
        Cell.Deaths = Saved.Deaths;
        Cell.FireTime = Saved.FireTime;
        Cell.Exposure = Saved.Exposure;
        Cell.bRepairing = Saved.bRepairing;
        Cell.bFlooded = Saved.bFlooded;
        Cell.bHistoricLane = Use == ECityUse::Road && Saved.bHistoricLane;
        Cell.bHistoricShop = Use == ECityUse::Commercial && !Cell.IsOffice() && Era.bEnabled
            && (Saved.bHistoricShop || RestoredEra == ECityEra::Industrial);
        Cell.IndustryLevel = Saved.IndustryLevel;
        Cell.RetrofitSeconds = Saved.RetrofitSeconds;
        Cell.bLine = Saved.bLine;
        Cell.bPipe = Saved.bPipe;
        Cell.bRail = Saved.bRail;
        Cell.bBusStop = Saved.bBusStop;
        Cell.bPassengerStation = Saved.bPassengerStation;
        Cell.bTrafficSignal = Saved.bTrafficSignal;
        Cell.RoadFrontage = Saved.Frontage;
        Cell.ConstructionSeconds = Saved.ConstructionSeconds;
        Cell.SettlingSeconds = Saved.SettlingSeconds >= 0.0f ? Saved.SettlingSeconds
            : Cell.BuildingStage() == EBuildingStage::Complete ? FCityCell::OfficeJobCapacity * HireInterval : 0.0f;
    }
    for (int32 Index = 0; Index < Data.TransitLines.Num(); ++Index)
    {
        const FCityTransitLine& Line = Data.TransitLines[Index];
        const auto HasStop = [&Restored, &Line](FIntPoint Tile)
        {
            if (!Contains(Tile)) return false;
            const FCityCell& Cell = Restored[FCityStreets::TileIndex(Tile)];
            return Line.bRail ? Cell.bPassengerStation : Cell.bBusStop;
        };
        if (Line.Start == Line.End || !HasStop(Line.Start) || !HasStop(Line.End)
            || MakeArrayView(Data.TransitLines).Left(Index).Contains(Line)) return false;
    }
    Cells = MoveTemp(Restored);
    Village = Era;
    CampaignEra = ECityEra(Data.CampaignEra);
    Architecture = ECityArchitecture(Data.Architecture);
    EraGoodMonths = Data.EraGoodMonths;
    Hazard = Data.Hazard;
    Industry = Data.Industry;
    if (GetEra() == ECityEra::Industrial && Industry.CharterPlaySeconds < 0.0f)
    {
        // Existing Industrial saves already entered under rules with no active-play timer.
        Industry.CharterPlaySeconds = IndustrialTimeRequired;
        Industry.CharterReportHistory = uint8((1u << FMath::Min(Data.EraGoodMonths, uint8(2))) - 1u);
    }
    VillageCarts.Reset();
    VillageFood = FIntVector::ZeroValue;
    TransitLines = Data.TransitLines;
    bTransitOpen = Data.bTransitOpen;
    Cash = Data.Cash;
    CivicUnlocks = Data.CivicUnlocks;
    Month = Data.Month;
    MonthTime = Data.MonthTime;
    if (IsVillage() && Village.MedievalPlaySeconds < 0.0f)
    {
        // Older saves tracked calendar time. Credit the recorded time when starting the new active-play timer.
        Village.MedievalPlaySeconds = float(FMath::Min(double(MedievalTimeRequired), double(Month - 1) * MonthDuration + MonthTime));
    }
    Policies = Data.Policies;
    Policies.ActiveLaws |= Policies.Ordinances;
    Policies.Ordinances = 0;
    Politics = Data.Politics;
    Trade = Data.Trade;
    MarketWeekend = Weekend;
    ActiveVisitors.Reset();
    LocalDeliveries.Reset();
    for (auto& Mode : ActiveFreight)
    {
        for (TOptional<FCityFreightOrder>& Order : Mode) Order.Reset();
    }
    LastBudget = Data.LastBudget;
    ConstructionThisMonth = Data.ConstructionThisMonth;
    ClearPlacementHistory();
    RefreshModifiers();
    RefreshNetworks();
    return true;
}
