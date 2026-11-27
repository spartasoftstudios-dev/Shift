#include "CityGrid.h"

namespace
{
constexpr float HazardLength = 14.0f;

bool IsHome(const FCityCell& Cell)
{
    return Cell.Use == ECityUse::Residential || Cell.Use == ECityUse::VillageCottage;
}

bool CanBeDamaged(const FCityCell& Cell)
{
    return Cell.Use != ECityUse::Empty && Cell.Use != ECityUse::Road && Cell.Use != ECityUse::Park
        && Cell.BuildingStage() == EBuildingStage::Complete;
}
}

const TCHAR* FCityGrid::EraName(ECityEra Era)
{
    const TCHAR* Names[] = {TEXT("Medieval"), TEXT("Industrial Revolution"), TEXT("Modern"), TEXT("Futuristic")};
    return Names[static_cast<int32>(Era)];
}

bool FCityGrid::IsToolAvailable(ECityTool Tool) const
{
    if (Tool >= ECityTool::Count) return false;
    const ECityEra Era = GetEra();
    if (Tool >= ECityTool::Butcher && Tool <= ECityTool::Smithy)
        return IsVillage();
    if (Tool == ECityTool::FoundersMonument) return IsVillage();
    if (Tool == ECityTool::VillageGranary) return HasEraCampaign() && Era <= ECityEra::Industrial;
    if (Tool >= ECityTool::VillageCottage && Tool <= ECityTool::VillageFireWatch)
    {
        return HasEraCampaign() && (Era <= ECityEra::Industrial || Tool == ECityTool::VillageChurch);
    }
    if (Tool == ECityTool::SolarFarm) return Era == ECityEra::Futuristic;
    if (Tool == ECityTool::PaveRoad) return Era >= ECityEra::Industrial;
    if (Tool == ECityTool::Brickworks || Tool == ECityTool::BrickTerrace) return Era == ECityEra::Industrial;
    if (Era == ECityEra::Medieval)
    {
        return Tool == ECityTool::Road || Tool == ECityTool::Inspect || Tool == ECityTool::Bulldoze
            || Tool == ECityTool::Repair || Tool == ECityTool::StyleBrush || IsLandscapingTool(Tool);
    }
    if (Era == ECityEra::Industrial)
    {
        switch (Tool)
        {
        case ECityTool::Signal: case ECityTool::Clinic: case ECityTool::Fire: case ECityTool::Police: case ECityTool::Hospital: case ECityTool::College:
        case ECityTool::Museum: case ECityTool::Recycling: case ECityTool::BusStop: case ECityTool::BusRoute:
        case ECityTool::PassengerStation: case ECityTool::PassengerRoute: case ECityTool::MarketGrounds: case ECityTool::Hotel:
            return false;
        default:
            break;
        }
    }
    return true;
}

int32 FCityGrid::GetEraHappinessTarget() const
{
    return FMath::Max(70, 65 + 5 * static_cast<int32>(GetEra()));
}

namespace
{
bool QualifiesForCharter(const FCityVillageReport& Report, int32 ExpectedMonth, int32 Target)
{
    return Report.Month > 0 && Report.Month == ExpectedMonth && Report.Households > 0
        && Report.Happiness >= Target && Report.Happiness <= 100;
}

bool IsHealthyVillageHome(const FCityCell& Home)
{
    return Home.bWatered && Home.Exposure <= 0.0f;
}
}

bool FCityGrid::LatestVillageReportQualifies() const
{
    return QualifiesForCharter(Village.Report, Month - 1, GetEraHappinessTarget());
}

int32 FCityGrid::GetEraGoodMonths() const
{
    if (GetEra() == ECityEra::Industrial)
    {
        const uint8 Reports = Industry.CharterReportHistory;
        return (Reports & 1) + ((Reports >> 1) & 1) + ((Reports >> 2) & 1);
    }
    if (!IsVillage()) return EraGoodMonths;
    const int32 Target = GetEraHappinessTarget();
    const auto& Prior = Village.PreviousReport;
    const bool bThirdQualifies = Month > CharterReportWindow && Prior.Month == Month - 2
        && Village.ThirdReportHappiness >= Target;
    return int32(LatestVillageReportQualifies()) + int32(QualifiesForCharter(Prior, Month - 2, Target))
        + int32(bThirdQualifies);
}

FCityVillageHealth FCityGrid::GetVillageHealthStatus() const
{
    const auto& Homes = VillageSites[0];
    FCityVillageHealth Health;
    Health.Households = Homes.Num();
    for (FIntPoint Home : Homes) Health.Healthy += IsHealthyVillageHome(Cells[Index(Home)]);
    return Health;
}

TOptional<FIntPoint> FCityGrid::FindAffectedVillageHome(TOptional<FIntPoint> After) const
{
    const auto& Homes = VillageSites[0];
    const int32 Start = After ? Homes.Find(*After) + 1 : 0;
    for (int32 Offset = 0; Offset < Homes.Num(); ++Offset)
    {
        const FIntPoint Home = Homes[(Start + Offset) % Homes.Num()];
        if (!IsHealthyVillageHome(Cells[Index(Home)])) return Home;
    }
    return {};
}

int32 FCityGrid::IndustrialServiceCoverage() const
{
    const FCityVillageHealth Historic = GetVillageHealthStatus();
    const int32 Total = Historic.Households + ServiceNeeds.TrackedLots;
    const int32 Served = Historic.Healthy + ServiceNeeds.TrackedLots - ServiceNeeds.MissingServices;
    return Total > 0 ? 100 * Served / Total : 0;
}

int32 FCityGrid::MunicipalServiceCoverage() const
{
    return ServiceNeeds.TrackedLots > 0
        ? 100 * (ServiceNeeds.TrackedLots - ServiceNeeds.MissingServices) / ServiceNeeds.TrackedLots : 0;
}

bool FCityGrid::HasBalancedCharterBudget() const
{
    return LastBudget.Month > 0 && LastBudget.Month == Month - 1 && LastBudget.OperatingBalance() >= 0;
}

TOptional<FIntPoint> FCityGrid::FindCharterServiceGap(TOptional<FIntPoint> After) const
{
    const bool bIncludeHistoric = GetEra() == ECityEra::Industrial;
    const int32 Start = After && Contains(*After) ? Index(*After) + 1 : 0;
    for (int32 Offset = 0; Offset < Cells.Num(); ++Offset)
    {
        const int32 Tile = (Start + Offset) % Cells.Num();
        const FCityCell& Cell = Cells[Tile];
        if ((TracksMunicipalServices(Cell.Use) && !Cell.HasServices())
            || (bIncludeHistoric && Cell.Use == ECityUse::VillageCottage && Cell.bOccupied && !IsHealthyVillageHome(Cell)))
            return PositionAt(Tile);
    }
    return {};
}

void FCityGrid::AddEraPlayTime(float Seconds)
{
    if (IsVillage())
        Village.MedievalPlaySeconds = FMath::Min(MedievalTimeRequired, Village.MedievalPlaySeconds + Seconds);
    else if (GetEra() == ECityEra::Industrial)
        Industry.CharterPlaySeconds = FMath::Min(IndustrialTimeRequired, Industry.CharterPlaySeconds + Seconds);
}

void FCityGrid::RecordEraMonth(int32 Happiness, bool bEligible)
{
    if (!HasEraCampaign() || GetEra() == ECityEra::Futuristic) return;
    const bool bQualified = bEligible && Happiness >= GetEraHappinessTarget();
    if (GetEra() == ECityEra::Industrial)
    {
        Industry.CharterHappiness = Happiness;
        Industry.CharterReportHistory = uint8(((Industry.CharterReportHistory << 1) | int32(bQualified)) & 7);
        return;
    }
    EraGoodMonths = bQualified ? FMath::Min(GetEraReportTarget(), EraGoodMonths + 1) : 0;
}

bool FCityGrid::CanAdvanceEra() const
{
    if (!HasEraCampaign() || GetEra() == ECityEra::Futuristic || GetEraGoodMonths() < GetEraReportTarget() || Hazard.Kind != 0)
        return false;
    if (IsVillage())
        return LatestVillageReportQualifies() && HasCharterMonument() && GetVillageHealth() >= MedievalHealthTarget
            && Village.MedievalPlaySeconds >= MedievalTimeRequired;
    if (GetEra() == ECityEra::Industrial)
        return (Industry.CharterReportHistory & 1) && Industry.CharterPlaySeconds >= IndustrialTimeRequired
            && Industry.Choice != 0 && IndustrialHouseholds() >= CharterHouseholds && IndustrialServiceCoverage() >= CharterCoverage
            && HasBalancedCharterBudget();
    return OccupiedHomes >= FutureCharterHomes && MunicipalServiceCoverage() >= CharterCoverage && HasBalancedCharterBudget();
}

bool FCityGrid::AdvanceEra(bool bSkipCharter)
{
    if (!HasEraCampaign() || GetEra() == ECityEra::Futuristic || (!bSkipCharter && !CanAdvanceEra())) return false;
    const bool bWasVillage = IsVillage();
    for (FCityCell& Cell : Cells)
    {
        Cell.Architecture = ECityArchitecture::RegionalMix;
        if (!bWasVillage) continue;
        Cell.bHistoricLane = Cell.Use == ECityUse::Road;
        if (MaxIndustryLevel(Cell.Use) > 0 && Cell.BuildingStage() == EBuildingStage::Complete)
            Cell.RetrofitSeconds = .01f;
    }
    Architecture = ECityArchitecture::RegionalMix;
    CampaignEra = ECityEra(uint8(CampaignEra) + 1);
    if (bWasVillage)
    {
        Industry.CharterPlaySeconds = 0.0f;
        Industry.CharterReportHistory = 0;
        Industry.CharterHappiness = INDEX_NONE;
    }
    else if (CampaignEra == ECityEra::Modern)
    {
        PublishNews(ECityNewsKind::Council, TEXT("Your city enters the Modern era"),
            TEXT("The city charter is in force. Bus routes, passenger rail and hospitals are now available."));
    }
    EraGoodMonths = 0;
    ClearPlacementHistory();
    bTransitOpen = CampaignEra >= ECityEra::Modern;
    RefreshNetworks();
    return true;
}

bool FCityGrid::HasEmergencyCare(FIntPoint Position, bool bFire) const
{
    constexpr int32 MaxRange = 8;
    for (int32 Y = -MaxRange; Y <= MaxRange; ++Y)
    {
        for (int32 X = -MaxRange; X <= MaxRange; ++X)
        {
            const FIntPoint Site = Position + FIntPoint(X, Y);
            const FCityCell* Cell = Find(Site);
            if (!Cell || Cell->IsDisabled() || Cell->BuildingStage() != EBuildingStage::Complete) continue;
            if (bFire)
            {
                if (Cell->Use == ECityUse::VillageFireWatch && Cell->bRoadAccess
                    && InCivicRange(Position, Site, Industry.SafetyDecision == 1 ? 8 : 6)) return true;
                if (Cell->Use == ECityUse::Fire && Cell->IsCivicOnline() && InCivicRange(Position, Site, CivicSpec(Cell->Use)->Radius)) return true;
            }
            else
            {
                if (Cell->Use == ECityUse::VillageInfirmary && Cell->bRoadAccess && InCivicRange(Position, Site, 6)) return true;
                if ((Cell->Use == ECityUse::Clinic || Cell->Use == ECityUse::Hospital) && Cell->IsCivicOnline()
                    && InCivicRange(Position, Site, CivicSpec(Cell->Use)->Radius)) return true;
            }
        }
    }
    return false;
}

bool FCityGrid::IsRainFloodplain(FIntPoint Lot) const
{
    const FVector Location = Center(Lot);
    const double RiverEdge = FCityFreightRoutes::RiverBank(-Location.Y / 100.0) * 100.0;
    const double FromRiver = Location.X - RiverEdge;
    return FromRiver >= -260.0 && FromRiver <= 2460.0;
}

int32 FCityGrid::CountUnrepaired() const
{
    int32 Total = 0;
    for (const FCityCell& Cell : Cells) Total += Cell.Damage > 0;
    return Total;
}

bool FCityGrid::StartHazard(ECityHazard Kind)
{
    if (!HasEraCampaign() || Hazard.Kind != 0 || Kind <= ECityHazard::None || Kind > ECityHazard::Plague) return false;
    int32 BestTile = INDEX_NONE;
    int32 BestScore = MIN_int32;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const FCityCell& Cell = Cells[Tile];
        if (!CanBeDamaged(Cell)) continue;
        const FIntPoint Position = PositionAt(Tile);
        int32 Score = -Cell.Damage;
        if (Kind == ECityHazard::Drought) Score += Cell.Use == ECityUse::VillageFarm ? 120 : 0;
        if (Kind == ECityHazard::Flood) Score += IsRainFloodplain(Position) ? 120 : 0;
        if (Kind == ECityHazard::Plague)
        {
            if (!IsHome(Cell) || Cell.Residents() == 0) continue;
            Score += Cell.Residents() * 4;
        }
        if (Score > BestScore)
        {
            BestScore = Score;
            BestTile = Tile;
        }
    }
    if (BestTile == INDEX_NONE || (Kind == ECityHazard::Flood && !IsRainFloodplain(PositionAt(BestTile)))) return false;
    Hazard.Kind = uint8(Kind);
    Hazard.Focus = PositionAt(BestTile);
    Hazard.Time = 0.0f;
    Hazard.DamagedLots = 0;
    Hazard.Deaths = 0;
    if (Kind == ECityHazard::Drought) Cells[BestTile].FireTime = 7.0f;
    if (Kind == ECityHazard::Plague) Cells[BestTile].Exposure = 2.0f;
    RefreshNetworks();
    return true;
}

bool FCityGrid::AdvanceHazard(float Seconds)
{
    if (!HasEraCampaign() || Seconds <= 0.0f) return false;
    if (Hazard.Kind == 0)
    {
        if (Month < Hazard.NextMonth) return false;
        if (StartHazard(ECityHazard(1 + Hazard.Event % 3))) return true;
        Hazard.NextMonth = Month + 1;
        ++Hazard.Event;
        return false;
    }
    const int32 Before = FMath::FloorToInt(Hazard.Time);
    Hazard.Time = FMath::Min(Hazard.Time + Seconds, HazardLength);
    const int32 Age = FMath::FloorToInt(Hazard.Time);
    if (Age == Before) return false;

    const auto DamageLot = [this](FCityCell& Cell, int32 Amount)
    {
        if (Cell.Damage == 0) ++Hazard.DamagedLots;
        Cell.Damage = uint8(FMath::Min(100, Cell.Damage + Amount));
    };
    const ECityHazard Kind = ECityHazard(Hazard.Kind);
    if (Kind == ECityHazard::Drought)
    {
        TOptional<FIntPoint> Spread;
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Cell = Cells[Tile];
            if (Cell.FireTime <= 0.0f) continue;
            const FIntPoint Position = PositionAt(Tile);
            const bool bProtected = HasEmergencyCare(Position, true);
            DamageLot(Cell, bProtected ? 4 : 13);
            Cell.FireTime = FMath::Max(0.0f, Cell.FireTime - (bProtected ? 3.0f : 1.0f));
            if (bProtected || Age % 3 != 0 || Spread) continue;
            for (int32 Other = 0; Other < Cells.Num(); ++Other)
            {
                const FCityCell& Near = Cells[Other];
                if (!CanBeDamaged(Near) || Near.Damage > 0 || !InCivicRange(Position, PositionAt(Other), 2)) continue;
                Spread = PositionAt(Other);
                break;
            }
        }
        if (Spread) Cells[Index(*Spread)].FireTime = 6.0f;
    }
    else if (Kind == ECityHazard::Flood)
    {
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Cell = Cells[Tile];
            if (!CanBeDamaged(Cell) || !IsRainFloodplain(PositionAt(Tile)) || !InCivicRange(PositionAt(Tile), Hazard.Focus, 13)) continue;
            Cell.bFlooded = true;
            if (Age <= 8 && Age % 2 == 0) DamageLot(Cell, 16);
        }
    }
    else if (Kind == ECityHazard::Plague)
    {
        for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
        {
            FCityCell& Home = Cells[Tile];
            if (!IsHome(Home) || Home.Residents() == 0 || Home.BuildingStage() != EBuildingStage::Complete) continue;
            const FIntPoint Position = PositionAt(Tile);
            if (HasEmergencyCare(Position, false))
            {
                Home.Exposure = FMath::Max(0.0f, Home.Exposure - 3.0f);
                continue;
            }
            if (!InCivicRange(Position, Hazard.Focus, 2 + Age / 4)) continue;
            Home.Exposure += 1.0f;
            if (Home.Exposure >= 6.0f)
            {
                Home.Exposure = 2.0f;
                ++Home.Deaths;
                ++Hazard.Deaths;
            }
        }
    }
    if (Hazard.Time >= HazardLength)
    {
        for (FCityCell& Cell : Cells)
        {
            Cell.FireTime = Cell.Exposure = 0.0f;
            Cell.bFlooded = false;
        }
        Hazard.LastKind = Hazard.Kind;
        Hazard.Kind = 0;
        Hazard.Time = 0.0f;
        Hazard.NextMonth = Month + (IsVillage() ? 6 : 8);
        ++Hazard.Event;
    }
    RefreshNetworks();
    return true;
}
