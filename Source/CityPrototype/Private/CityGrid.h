#pragma once

#include "CoreMinimal.h"
#include "CitySave.h"
#include "CityPolitics.h"
#include "CityTrade.h"
#include "CityFreightRoutes.h"

enum class ECityTool : uint8 {
    Road, Residential, Commercial, Industrial, Plant, Line, Bulldoze, Pump, Pipe, Park, Inspect, Signal,
    Clinic, Police, Fire, School, Library, Hospital, College, Museum, WasteTransfer, Recycling, ClearTrees, PlantTrees, TradeDepot,
    RailTrack, RailTerminal, Shipyard, BusStop, PassengerStation, BusRoute, PassengerRoute, MarketGrounds, Hotel,
    VillageCottage, VillageWell, VillageFarm, VillageMill, VillageBakery, VillageMarket, VillageHall,
    VillageChurch, VillageInfirmary, VillageFireWatch, Repair, SolarFarm, PaveRoad, Brickworks, BrickTerrace,
    VillageGranary, FoundersMonument, Butcher, Clothier, Tannery, Smithy, StyleBrush, Count
};
enum class ECityUse : uint8 {
    Empty, Road, Residential, Commercial, Industrial, Plant, Pump, Park, Clinic, Police, Fire, School, Library,
    Hospital, College, Museum, WasteTransfer, Recycling, TradeDepot, RailTerminal, Shipyard, MarketGrounds, Hotel,
    VillageCottage, VillageWell, VillageFarm, VillageMill, VillageBakery, VillageMarket, VillageHall,
    VillageChurch, VillageInfirmary, VillageFireWatch, VillageGranary, FoundersMonument, Butcher, Clothier, Tannery, Smithy
};
enum class ECityEra : uint8 { Medieval, Industrial, Modern, Futuristic };
enum class ECityArchitecture : uint8
{
    RegionalMix, ThatchedHamlet, TimberBorough, MillTown, CanalQuarter,
    GardenDistrict, BrickMainStreet, CanopyCity, GlassHorizon, Count
};
struct FCityArchitectureSpec
{
    ECityEra UnlockEra;
    const TCHAR* Name;
    const TCHAR* Description;
};
enum class ECityIndustryChoice : uint8 { None, Market, Brickworks };
enum class ECitySmokeResponse : uint8 { None, Filters, Continue };
enum class ECityIndustrialPetition : uint8 { None, Water, Safety };
enum class ECityHazard : uint8 { None, Drought, Flood, Plague };
enum class ECityVillageDecision : uint8 { None, ImportGrain, RationBread, ReleaseReserve, SowField, HoldReserve };

struct FCityVillageHealth
{
    int32 Households = 0;
    int32 Healthy = 0;

    int32 Percent() const { return Households > 0 ? 100 * Healthy / Households : 0; }
};

struct FCityVillageCart
{
    static constexpr double TravelSpeed = 178.0;
    FIntPoint From, To;
    int32 Amount = 0;
    int32 Cargo = 0;
    FCityFreightPath Route;
    double Distance = 0.0;
};
enum class EBuildingStage : uint8 { Unstarted, Foundation, Frame, Finishing, Complete };
enum class ECityDevelopment : uint8 { Local, AlderBasket, MillbankFoods, Townhomes, Apartments, InformalHome, Office, Solar, Brickworks, BrickTerrace };
enum class ECityOverlay : uint8 { None, Power, Water, LandValue, Pollution, Traffic, Waste };
enum class ECityService : uint8 { Road, Power, Water, Garbage, Count };
enum class ECityLandscaping : uint8 { Natural, Cleared, Planted };
enum class ECityCivicBenefit : uint8 { Health, Police, Fire, Education, Library, Culture, Count };
enum class ECityDepartment : uint8 { Streets, Utilities, Sanitation, Safety, Health, Education, Culture, Count };
constexpr int32 CivicServiceCount = 10;
constexpr int32 CityDepartmentCount = static_cast<int32>(ECityDepartment::Count);

struct FCityCivicSpec
{
    const TCHAR* Name;
    const TCHAR* Effect;
    int32 Cost;
    int32 Upkeep;
    int32 Radius;
    float BuildSeconds;
    float Happiness;
    ECityCivicBenefit Benefit;
    int32 RequiredHomes = 0;
    ECityUse RequiredFacility = ECityUse::Empty;
    int32 WasteCapacity = 0;
};

struct FCityCell
{
    ECityUse Use = ECityUse::Empty;
    ECityArchitecture Architecture = ECityArchitecture::RegionalMix;
    ECityLandscaping Landscaping = ECityLandscaping::Natural;
    bool bLine = false;
    bool bPipe = false;
    bool bRail = false;
    bool bBusStop = false;
    bool bPassengerStation = false;
    bool bTrafficSignal = false;
    bool bPowered = false;
    bool bPipedWater = false;
    bool bWatered = false;
    bool bRoadAccess = false;
    bool bCanDevelop = false;
    bool bOccupied = false;
    FIntPoint RoadFrontage = {0, 1};
    float ConstructionSeconds = 0.0f;
    float SettlingSeconds = 0.0f;
    float LandValue = 60.0f;
    float Pollution = 0.0f;
    float ParkBenefit = 0.0f;
    float Happiness = 60.0f;
    float CivicBenefit = 0.0f;
    float CivicCoverage[CivicServiceCount] = {};
    int32 Trash = 0;
    int32 Recyclables = 0;
    int32 WasteHandled = 0;
    ECityDevelopment Development = ECityDevelopment::Local;
    int32 GoodsStock = 0;
    int32 LastGoodsMoved = 0;
    int32 VisitorSales = 0;
    int32 Workers = 0;
    int32 Wages = 0;
    int32 Rent = 0;
    int32 HouseholdIncome = 0;
    FIntPoint VillageStock{0, 0};
    uint8 Damage = 0;
    uint8 Deaths = 0;
    float FireTime = 0.0f;
    float Exposure = 0.0f;
    bool bRepairing = false;
    bool bFlooded = false;
    bool bHistoricLane = false;
    bool bHistoricShop = false;
    uint8 IndustryLevel = 0;
    float RetrofitSeconds = 0.0f;
    bool IsDisabled() const { return bRepairing || Damage >= 50; }
    int32 Residents() const { return FMath::Max(0, HouseholdCount() - int32(Deaths)); }

    float ConstructionProgress() const;
    float DevelopmentRate() const;
    EBuildingStage BuildingStage() const;
    bool NeedsPower() const { return !bPowered && !bHistoricShop; }
    bool HasServices() const { return !NeedsPower() && bWatered && bRoadAccess && !IsDisabled(); }
    bool IsCivicOnline() const;
    bool IsDepotOnline() const;
    bool IsTourismOnline() const;
    int32 WasteTotal() const { return Trash + Recyclables; }
    int32 GoodsCapacity() const;
    int32 JobCapacity() const;
    static constexpr int32 OfficeJobCapacity = 8;
    bool IsOffice() const { return Development == ECityDevelopment::Office; }
    int32 WagePerWorker() const;
    int32 HouseholdCount() const;
    bool IsInformalHome() const { return Development == ECityDevelopment::InformalHome; }
    bool IsRentBurdened() const { return bOccupied && 2 * Rent > HouseholdIncome; }
};

struct FCityHousing
{
    int32 FormalUnits = 0;
    int32 Vacancies = 0;
    int32 AffordableVacancies = 0;
    int32 RentBurdened = 0;
    int32 Waiting = 0;
    int32 InformalHouseholds = 0;
    int32 AverageRent = 0;
    int32 AverageIncome = 0;
    TOptional<FIntPoint> Focus;
};

struct FCityEmployment
{
    int32 Workforce = 0;
    int32 Jobs = 0;
    int32 Filled = 0;
    int32 ReachedByTransit = 0;
    int32 MonthlyWages = 0;
};

struct FCityLocalDelivery
{
    FIntPoint Factory;
    FIntPoint Shop;
    int32 Goods = 0;
    uint32 Id = 0;
};

enum class ECityVisitorStop : uint8 { Market, Shop, Hotel };

struct FCityVisitor
{
    FIntPoint From;
    FIntPoint To;
    uint32 Id = 0;
    ECityVisitorStop Stop = ECityVisitorStop::Market;
    bool bOvernight = false;
};

struct FCityServiceNeeds
{
    int32 TrackedLots = 0;
    int32 MissingRoad = 0;
    int32 MissingPower = 0;
    int32 MissingWater = 0;
    int32 MissingServices = 0;
    int32 GarbageLots = 0;
    int32 GarbageUnits = 0;
};

class FCityGrid
{
public:
    static float ConstructionDuration(ECityUse Use, ECityDevelopment Development);
    static constexpr int32 Size = 64;
    static constexpr int32 LegacySize = 32;
    static constexpr int32 MaxTransitLines = 16;
    static constexpr double TileSize = 200.0;
    static constexpr float MonthDuration = 20.0f;
    static constexpr int32 SignalUpkeep = 2;
    static constexpr int32 WasteWarningThreshold = 3;
    static constexpr int32 MaxWasteStock = 512;
    static constexpr int32 MinTaxRate = 0;
    static constexpr int32 MaxTaxRate = 20;
    static constexpr int32 MinFunding = 50;
    static constexpr int32 MaxFunding = 150;
    static constexpr int32 NeighborWasteCapacity = 120;
    static constexpr int32 NeighborWasteRetainer = 6;
    static constexpr int32 UtilityQuota = 24;
    static constexpr int32 PlantCapacity = 40;
    static constexpr int32 PumpCapacity = 44;
    static constexpr int32 MaterialPrice = 5;
    static constexpr int32 GoodsPrice = 8;
    static constexpr int32 MaterialsStorage = 48;
    static constexpr int32 GoodsStorage = 64;
    static constexpr int32 TruckCapacity = 12;
    static constexpr int32 TradeDepotUpkeep = 15;
    static constexpr float TradeDepotBuildTime = 8.0f;
    static constexpr float RailTerminalBuildTime = 10.0f;
    static constexpr float ShipyardBuildTime = 12.0f;
    static constexpr float MarketBuildTime = 7.0f;
    static constexpr float HotelBuildTime = 9.0f;
    static constexpr int32 WeekendCost = 26;
    static constexpr int32 WeekendLimit = 10;
    static constexpr int32 HotelRooms = 6;
    static constexpr int32 MarketFeePerGuest = 3;
    static constexpr int32 HotelTaxPerGuest = 2;
    static const FIntPoint Directions[4];

    FCityGrid();
    static bool Contains(FIntPoint Position);
    static bool IsBorder(FIntPoint Position);
    static bool IsZone(ECityUse Use);
    static bool IsAreaTool(ECityTool Tool);
    static bool IsLandscapingTool(ECityTool Tool);
    static FIntRect AreaRectangle(FIntPoint From, FIntPoint To);
    static bool IsUtilityBuilding(ECityUse Use);
    static bool IsTourismSite(ECityUse Use) { return Use == ECityUse::MarketGrounds || Use == ECityUse::Hotel; }
    static bool IsVillageSite(ECityUse Use) { return Use >= ECityUse::VillageCottage && Use <= ECityUse::Smithy; }
    static constexpr int32 VillageSiteCount = int32(ECityUse::Smithy) - int32(ECityUse::VillageCottage) + 1;
    static constexpr float RetrofitDuration = 7.0f;
    static constexpr int32 FoundersMonumentCost = 165;
    static constexpr int32 WaterPetitionCost = 72;
    static constexpr int32 SafetyPetitionCost = 60;
    static int32 MaxIndustryLevel(ECityUse Use);
    bool HasCharterMonument() const;
    bool ResolveIndustryPetition(bool bFund);
    static constexpr int32 VillageWellRange = 4;
    static constexpr int32 VillageStockLimit = 48;
    static constexpr int32 VillageImportCost = 54;
    static constexpr int32 VillageImportGrain = 18;
    static constexpr int32 ReliefGrainLimit = 12;
    bool HasEraCampaign() const { return Village.bEnabled; }
    bool PacesGrowth() const { return HasEraCampaign() && Village.bFoundedOnEmptyLand; }
    static constexpr float VillageTradeDelay = 12.0f;
    static float MoveInDelay(FIntPoint Lot) { return 10.0f + float((Lot.X * 3 + Lot.Y * 5) % 9); }
    static constexpr float JobSearchDelay = 8.0f;
    static constexpr float HireInterval = 6.0f;
    ECityEra GetEra() const { return HasEraCampaign() ? CampaignEra : ECityEra::Modern; }
    static TConstArrayView<FCityArchitectureSpec> ArchitectureStyles();
    static bool SupportsArchitecture(ECityUse Use);
    static bool IsStyleableLot(const FCityCell& Cell);
    ECityArchitecture GetArchitecture() const { return Architecture; }
    bool IsArchitectureUnlocked(ECityArchitecture Style) const;
    bool SelectArchitecture(ECityArchitecture Style);
    bool IsVillage() const { return GetEra() == ECityEra::Medieval; }
    bool IsDirtRoad(const FCityCell& Cell) const { return Cell.Use == ECityUse::Road && (IsVillage() || Cell.bHistoricLane); }
    const FCityIndustrySave& GetIndustry() const { return Industry; }
    static constexpr int32 MarketInvestment = 95;
    static constexpr int32 BrickworksInvestment = 140;
    static constexpr int32 BrickworksLoan = 780;
    static constexpr int32 SmokeFilterCost = 95;
    bool CanChooseIndustry(ECityIndustryChoice Choice) const;
    bool ChooseIndustry(ECityIndustryChoice Choice);
    bool RespondToSmokePetition(ECitySmokeResponse Response);
    bool IsImprovedMarket(FIntPoint Position) const;
    bool IsToolAvailable(ECityTool Tool) const;
    bool CanAdvanceEra() const;
    int32 IndustrialHouseholds() const { return OccupiedHomes + GetVillageHouseholds(); }
    int32 GetVillageHouseholds() const { return VillageSites[0].Num(); }
    int32 IndustrialHappiness() const;
    bool AdvanceEra(bool bSkipCharter = false);
    static const TCHAR* EraName(ECityEra Era);
    int32 GetEraGoodMonths() const;
    int32 GetEraReportTarget() const { return 2; }
    static constexpr int32 CharterReportWindow = 3;
    static constexpr int32 CharterHouseholds = 8;
    static constexpr int32 FutureCharterHomes = 12;
    static constexpr int32 CharterCoverage = 80;
    static constexpr float MedievalTimeRequired = 600.0f;
    static constexpr float IndustrialTimeRequired = MedievalTimeRequired;
    static constexpr int32 MedievalHealthTarget = 80;
    bool LatestVillageReportQualifies() const;
    FCityVillageHealth GetVillageHealthStatus() const;
    int32 GetVillageHealth() const { return GetVillageHealthStatus().Percent(); }
    TOptional<FIntPoint> FindAffectedVillageHome(TOptional<FIntPoint> After = {}) const;
    TOptional<FIntPoint> FindCharterServiceGap(TOptional<FIntPoint> After = {}) const;
    int32 IndustrialServiceCoverage() const;
    int32 MunicipalServiceCoverage() const;
    bool HasBalancedCharterBudget() const;
    void AddEraPlayTime(float Seconds);
    int32 GetEraHappinessTarget() const;
    const FCityHazardSave& GetHazard() const { return Hazard; }
    bool StartHazard(ECityHazard Kind);
    bool AdvanceHazard(float Seconds);
    bool HasEmergencyCare(FIntPoint Lot, bool bFire) const;
    int32 CountUnrepaired() const;
    bool IsRainFloodplain(FIntPoint Lot) const;
    bool CanRespondToGrainPetition(ECityVillageDecision Choice) const;
    bool RespondToGrainPetition(ECityVillageDecision Choice);
    bool HasGrainPetition() const
    {
        return IsVillage() && (Village.Decision != 0 || (!Village.bFoundedOnEmptyLand && Month == 1)
            || (Village.bReservePolicy && Hazard.Kind == uint8(ECityHazard::Drought) && GetVillageHouseholds() > 0)
            || (Month % 12 == 7 && GetVillageHouseholds() > 0 && !VillageSites[int32(ECityUse::VillageFarm) - int32(ECityUse::VillageCottage)].IsEmpty())
            || (Village.Report.Month == Month - 1 && Village.Report.Households > 0
            && Village.Report.Fed * 5 < Village.Report.Households * 4 && Village.Report.Decision == 0));
    }
    const FCityVillageSave& GetVillage() const { return Village; }
    FIntVector GetVillageFood() const { return VillageFood; }
    TConstArrayView<FCityVillageCart> GetVillageCarts() const { return VillageCarts; }
    TOptional<FIntPoint> GetHarvestFocus() const { return HarvestFocus; }
    int32 GetLocalReliefGrain() const;
    FIntPoint GetGranaryReserve() const;
    int32 GetReserveCartage() const;
    bool SetGranaryReservePolicy(bool bEnabled);
    void AdvanceVillage(float Seconds);
    static TOptional<ECityFreightMode> FreightModeFor(ECityUse Use);
    static int32 TerminalUpkeep(ECityUse Use);
    static const FCityCivicSpec* CivicSpec(ECityUse Use);
    static const FCityCivicSpec* CivicSpec(ECityTool Tool);
    static bool InCivicRange(FIntPoint From, FIntPoint To, int32 Radius);
    static FIntPoint CellAt(FVector Location);
    static FVector Center(FIntPoint Position);
    const FCityCell* Find(FIntPoint Position) const;
    uint8 RoadConnections(FIntPoint Position) const;
    bool IsSignalJunction(FIntPoint Position) const;
    bool FindRoadAccess(FIntPoint Lot, FIntPoint& Road) const;
    int32 RoadDistrict(FIntPoint Road) const;
    int32 NumRoadDistricts() const { return DistrictCount; }
    bool CanApply(FIntPoint Position, ECityTool Tool) const;
    bool Apply(FIntPoint Position, ECityTool Tool);
    static int32 Cost(ECityTool Tool);
    int32 CostAt(FIntPoint Position, ECityTool Tool) const;
    static ECityUse PlacementUse(ECityTool Tool);
    bool PlanRoad(FIntPoint Start, FIntPoint End, bool bFlip, TArray<FIntPoint>& Route, int32& Price) const;
    void FindAreaLots(FIntRect Area, ECityTool Tool, TArray<FIntPoint>& Lots) const;
    bool ApplyAreaRectangle(FIntRect Area, ECityTool Tool);
    int32 GetCash() const { return Cash; }
    int32 GetMonth() const { return Month; }
    float GetMonthProgress() const { return MonthTime / MonthDuration; }
    int32 GetIncome() const { return BudgetForecast.TaxIncome(); }
    int32 GetUpkeep() const { return BudgetForecast.OperatingCosts(); }
    const FCityMonthlyReport& GetBudgetForecast() const { return BudgetForecast; }
    const FCityMonthlyReport& GetLastBudget() const { return LastBudget; }
    FIntVector GetTaxRates() const { return Policies.TaxRates; }
    float GetSupportedTaxRate() const { return CityStartingTaxRate + TaxHeadroom; }
    int32 GetFunding(ECityDepartment Department) const { return Policies.Funding[static_cast<int32>(Department)]; }
    int32 GetDepartmentCost(ECityDepartment Department) const { return DepartmentCosts[static_cast<int32>(Department)]; }
    float GetDrivingSpeedFactor() const;
    int32 GetLocalWasteCapacity() const { return LocalWasteCapacity; }
    int32 GetWasteFacilityCapacity(ECityUse Use) const;
    bool HasNeighborWasteContract() const { return Policies.bNeighborWaste; }
    bool IsOrdinanceActive(ECityOrdinance Ordinance) const;
    static const FCityOrdinanceSpec& OrdinanceSpec(ECityOrdinance Ordinance);
    bool SetTaxRate(int32 Zone, int32 Rate);
    bool SetFunding(ECityDepartment Department, int32 Funding);
    bool ToggleOrdinance(ECityOrdinance Ordinance);
    void SetNeighborWasteContract(bool bEnabled);
    const FCityTradeState& GetTradeState() const { return Trade; }
    ECityTradeMode GetTradeMode(ECityTradeUtility Utility) const;
    const FCityUtilityTrade& GetUtilityTrade(ECityTradeUtility Utility) const { return RegionalUtilities[static_cast<int32>(Utility)]; }
    static int32 ContractPrice(ECityTradeUtility Utility, ECityTradeMode Mode);
    bool SetTradeMode(ECityTradeUtility Utility, ECityTradeMode Mode);
    TConstArrayView<FCityFreightTerminal> GetFreightTerminals() const { return FreightTerminals; }
    TOptional<FIntPoint> GetTradeDepot() const { return GetFreightSite(ECityFreightMode::Road); }
    TOptional<FIntPoint> GetFreightSite(ECityFreightMode Mode) const { return FirstFreightSites[static_cast<int32>(Mode)]; }
    bool IsDepotConnected(FIntPoint Depot) const;
    bool IsFreightRouteConnected(const FCityFreightTerminal& Route) const;
    bool HasFreightRoute(ECityFreightMode Mode) const;
    ECityFreightSelection GetFreightSelection() const { return ECityFreightSelection(Trade.FreightSelection); }
    void SetFreightSelection(ECityFreightSelection Selection);
    static int32 FreightCapacity(ECityFreightMode Mode);
    int32 GetFreightStorage(bool bInbound) const;
    void SetFreightEnabled(bool bInbound, bool bEnabled);
    bool HasFreightInTransit(bool bInbound) const;
    bool QuoteFreight(bool bInbound, FCityFreightOrder& Out, ECityFreightMode Mode = ECityFreightMode::Road) const;
    bool DispatchFreight(FCityFreightOrder& Order);
    bool CompleteFreight(const FCityFreightOrder& Order);
    void CancelFreight(const FCityFreightOrder& Order);
    const FCityPoliticsState& GetPolitics() const { return Politics; }
    const FCityPolicies& GetBudgetDraft() const { return Politics.bBudgetDraft ? Politics.Draft : Policies; }
    FCityMonthlyReport GetDraftForecast() const;
    int32 GetDraftDepartmentCost(ECityDepartment Department) const;
    bool EditDraftTax(int32 Zone, int32 Rate);
    bool EditDraftFunding(ECityDepartment Department, int32 Funding);
    bool DiscardBudgetDraft();
    bool VoteBudget();
    bool VoteLaw(ECityOrdinance Law);
    bool TogglePledge(ECityPromise Promise);
    bool IsPromiseMet(ECityPromise Promise) const;
    FCityElectionPoll GetElectionPoll() const;
    bool CanChooseAgenda(int32 Card, int32 Choice) const;
    bool DecideAgenda(int32 Card, int32 Choice);
    static int32 CouncilYesCount(uint8 Mask);
    FIntVector GetDemand() const { return Demand; }
    int32 GetOccupiedLots() const { return OccupiedLots; }
    int32 GetOccupiedHomes() const { return OccupiedHomes; }
    const FCityEmployment& GetEmployment() const { return Employment; }
    const FCityHousing& GetHousing() const { return Housing; }
    int32 HousingShortageAt(FIntPoint Position) const;
    TConstArrayView<TPair<FIntPoint, FIntPoint>> GetTransitCommutes() const { return TransitCommutes; }
    bool HasOnlineCivic(ECityUse Use) const;
    bool IsCivicUnlocked(ECityTool Tool) const;
    TOptional<int32> GetResidentHappiness() const
    {
        return ResidentHappiness.IsSet() ? TOptional<int32>(FMath::RoundToInt(*ResidentHappiness)) : TOptional<int32>();
    }
    TOptional<float> GetResidentHappinessAverage() const { return ResidentHappiness; }
    const FCityServiceNeeds& GetServiceNeeds() const { return ServiceNeeds; }
    TConstArrayView<FIntPoint> GetServiceGaps(ECityService Service) const { return ServiceGaps[static_cast<int32>(Service)]; }
    TConstArrayView<FCityTransitLine> GetTransitLines() const { return TransitLines; }
    bool IsTransitOpen() const { return bTransitOpen; }
    void SetTransitOpen(bool bOpen);
    bool ToggleTransitLine(const FCityTransitLine& Line);
    bool HasTransitStop(FIntPoint Tile, bool bRail) const;
    bool HasConnectedBusRoad(FIntPoint Tile) const;
    TOptional<FIntPoint> BusStopPlacementAt(FIntPoint Tile) const;
    bool FindTransitCurb(FIntPoint Tile, bool bRail, FIntPoint& Road, FIntPoint& Side) const;
    void RefreshNetworks();
    bool AdvanceConstruction(float Seconds);
    bool AdvanceBudget(float Seconds);
    const FCityMarketWeekend& GetMarketWeekend() const { return MarketWeekend; }
    bool CanScheduleWeekend(FIntPoint Venue) const;
    bool ScheduleWeekend(FIntPoint Venue, bool bStartNow = false);
    bool FindVisitorGateway(FIntPoint Venue, FIntPoint& Gate) const;
    bool QuoteVisitor(FCityVisitor& Visit) const;
    void DispatchVisitor(FCityVisitor& Visit);
    bool CompleteVisitorLeg(const FCityVisitor& Visit, FCityVisitor& NextLeg);
    void CancelVisitor(const FCityVisitor& Visit) { ActiveVisitors.Remove(Visit.Id); }
    bool IsVisitorActive(uint32 Id) const { return ActiveVisitors.Contains(Id); }
    bool QuoteLocalDelivery(FCityLocalDelivery& Delivery) const;
    void DispatchLocalDelivery(FCityLocalDelivery& Delivery);
    void ResolveLocalDelivery(const FCityLocalDelivery& Delivery, bool bArrived);
    FCitySnapshot Snapshot() const;
    bool Restore(const FCitySnapshot& Data);

private:
    friend class ACityBoard;

    struct FPlacementLot
    {
        FIntPoint Site;
        FCityCell Before;
        FCityCell After;
    };
    struct FPlacementEdit
    {
        TArray<FPlacementLot> Lots;
        int32 Cost = 0;
        int32 PurchaseMonth = 0;
        bool bArchitectureOnly = false;
    };

    bool CanStyleLot(const FCityCell& Cell) const;
    void BeginPlacementEdit(bool bArchitectureOnly = false);
    void EndPlacementEdit();
    void ClearPlacementHistory();
    bool CanReplayPlacement(bool bRedo) const;
    bool ReplayPlacement(bool bRedo, bool& bArchitectureOnly);

    TOptional<FPlacementEdit> PendingPlacement;
    TArray<FPlacementEdit> UndoPlacements;
    TArray<FPlacementEdit> RedoPlacements;

    static int32 Index(FIntPoint Position) { return Position.Y * Size + Position.X; }
    static FIntPoint PositionAt(int32 CellIndex) { return {CellIndex % Size, CellIndex / Size}; }
    void RefreshDistricts();
    void PropagateUtility(ECityTradeUtility Utility, ECityUse Source, bool FCityCell::*HasConduit, bool FCityCell::*HasService, int32 Capacity);
    void RefreshFreightTerminals();
    void FillTradeReport(FCityMonthlyReport& Report) const;
    void FillTourismReport(FCityMonthlyReport& Report) const;
    void ManufactureGoods();
    void RefreshWorkforce();
    void RefreshVillageServices();
    void RefreshVillageFood();
    int32 GranaryCapacity(FIntPoint Site) const;
    bool ApplyGrainResponse(ECityVillageDecision Choice);
    void RefreshHarvestFocus();
    TOptional<FIntPoint> FindHarvestField() const;
    TOptional<FIntPoint> FindImportFarm() const;
    bool HasReliefMill() const;
    void SettleVillageMonth(bool bMixedBudget = false);
    void DispatchVillageCarts();
    void RecordEraMonth(int32 Happiness, bool bEligible);
    bool HasVillageWellWater(FIntPoint Position) const;
    static bool TracksMunicipalServices(ECityUse Use);
    int32 FindWorksPlan() const;
    void SettleIndustryMonth(FCityMonthlyReport& Report);
    bool AdvanceIndustrialRetrofit(FCityCell& Cell, float Seconds);
    void SettleIndustrialPetitions(FCityMonthlyReport& Report);
    void RefreshHousing();
    bool RedevelopHousing();
    void RedevelopLots();
    int32 LotDistrict(FIntPoint Position) const;
    static bool ValidateTrade(const FCityTradeState& State);
    void RefreshEnvironment();
    void RefreshDemandAndBudget();
    void ProcessWasteMonth(FCityMonthlyReport& Report);
    void ChargeConstruction(int32 Cost);
    float TaxDevelopmentFactor(int32 Zone) const;
    int32 Modifier(ECityModifier Kind) const { return LawAndProgramEffects[static_cast<int32>(Kind)]; }
    float ModifierScale(ECityModifier Kind) const;
    void RefreshModifiers();
    void StartPolitics();
    void AdvancePolitics();
    void DrawAgenda();
    void RunElection();
    void PublishNews(ECityNewsKind Kind, FString Title, FString Detail);
    void PublishCouncilVote(const FCityVoteRecord& Vote);
    bool IsAgendaEligible(ECityAgendaTrigger Trigger) const;
    FIntPoint AgendaLot(ECityAgendaTrigger Trigger) const;
    static bool ValidatePolicies(const FCityPolicies& Settings);
    static bool ValidatePolitics(const FCityPoliticsState& State, int32 Month);
    static int32 TaxRevenue(int32 TaxBase, int32 Rate);
    TArray<FCityCell> Cells;
    TArray<FCityTransitLine> TransitLines;
    bool bTransitOpen = true;
    TArray<int32> RoadDistricts;
    int32 DistrictCount = 0;
    int32 Cash = 6500;
    int32 Month = 1;
    float MonthTime = 0;
    FCityVillageSave Village;
    FIntVector VillageFood = FIntVector::ZeroValue;
    TOptional<FIntPoint> HarvestFocus;
    int32 HarvestDistrict = INDEX_NONE;
    TArray<FCityVillageCart> VillageCarts;
    TArray<FIntPoint> VillageSites[VillageSiteCount];
    ECityEra CampaignEra = ECityEra::Medieval;
    ECityArchitecture Architecture = ECityArchitecture::RegionalMix;
    uint8 EraGoodMonths = 0;
    FCityHazardSave Hazard;
    FCityIndustrySave Industry;
    FCityPolicies Policies;
    FCityPoliticsState Politics;
    FCityTradeState Trade;
    FCityMarketWeekend MarketWeekend;
    uint32 NextVisitorId = 0;
    TMap<uint32, FCityVisitor> ActiveVisitors;
    FCityUtilityTrade RegionalUtilities[2];
    TArray<FCityFreightTerminal> FreightTerminals;
    TOptional<FIntPoint> FirstFreightSites[CityFreightModeCount];
    TSet<int32> FreightDistricts;
    TOptional<FCityFreightOrder> ActiveFreight[CityFreightModeCount][2];
    uint32 NextFreightId = 0;
    uint32 NextLocalDeliveryId = 0;
    TArray<FCityLocalDelivery> LocalDeliveries;
    TArray<FIntPoint> LocalFactories;
    TArray<FIntPoint> LocalShops;
    TArray<FIntPoint> LocalOffices;
    TArray<int32> DistrictHouseholds;
    TArray<int32> DistrictWages;
    FCityEmployment Employment;
    struct FDistrictHousing
    {
        int32 Capacity = 0;
        int32 Affordable = 0;
        int32 Pending = 0;
        int32 Waiting = 0;
        int32 Target = 0;
        int32 Burdened = 0;
        TOptional<FIntPoint> Workplace;
        TOptional<FIntPoint> HousingSample;
        TOptional<FIntPoint> InformalSite;
    };
    FCityHousing Housing;
    TArray<FDistrictHousing> HousingDistricts;
    TArray<FIntPoint> HousingTransitStops;
    TArray<TPair<FIntPoint, FIntPoint>> TransitCommutes;
    int32 LawAndProgramEffects[static_cast<int32>(ECityModifier::Count)] = {};
    int32 UnfundedDepartmentCosts[CityDepartmentCount] = {};
    FIntVector CurrentTaxBases{0, 0, 0};
    FCityMonthlyReport BudgetForecast;
    FCityMonthlyReport LastBudget;
    int32 DepartmentCosts[CityDepartmentCount] = {};
    int32 LocalWasteCapacity = 0;
    int32 ConstructionThisMonth = 0;
    int32 OccupiedLots = 0;
    int32 OccupiedHomes = 0;
    uint16 OnlineCivic = 0;
    uint8 CivicUnlocks = 0;
    FIntVector Demand{0, 0, 0};
    TOptional<float> ResidentHappiness;
    float TaxHeadroom = 0.0f;
    FCityServiceNeeds ServiceNeeds;
    TArray<FIntPoint> ServiceGaps[static_cast<int32>(ECityService::Count)];
};
