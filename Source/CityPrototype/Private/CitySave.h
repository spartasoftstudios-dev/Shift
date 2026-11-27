#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "CitySave.generated.h"

constexpr int32 CityStartingTaxRate = 8;

UCLASS()
class UCityAudioPreferences : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY()
    bool bMusic = true;
    UPROPERTY()
    bool bInterfaceSound = true;
};

USTRUCT()
struct FCityPolicies
{
    GENERATED_BODY()

    UPROPERTY()
    FIntVector TaxRates{CityStartingTaxRate, CityStartingTaxRate, CityStartingTaxRate};
    UPROPERTY()
    TArray<int32> Funding{100, 100, 100, 100, 100, 100, 100};
    UPROPERTY()
    uint8 Ordinances = 0;
    UPROPERTY()
    uint64 ActiveLaws = 0;
    UPROPERTY()
    bool bNeighborWaste = false;
};

USTRUCT()
struct FCityMonthlyReport
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    FIntVector Taxes{0, 0, 0};
    UPROPERTY()
    int32 DepartmentCosts = 0;
    UPROPERTY()
    int32 OrdinanceCosts = 0;
    UPROPERTY()
    int32 NeighborCost = 0;
    UPROPERTY()
    int32 Construction = 0;
    UPROPERTY()
    int32 LocalCollected = 0;
    UPROPERTY()
    int32 NeighborCollected = 0;
    UPROPERTY()
    int32 WasteBefore = 0;
    UPROPERTY()
    int32 WasteAfter = 0;
    UPROPERTY()
    int32 ClosingCash = 0;
    UPROPERTY()
    int32 EventCash = 0;
    UPROPERTY()
    FIntPoint UtilitiesBought{0, 0};
    UPROPERTY()
    FIntPoint UtilitiesSold{0, 0};
    UPROPERTY()
    int32 UtilityTradeCost = 0;
    UPROPERTY()
    int32 FreightCash = 0;
    UPROPERTY()
    int32 MaterialsImported = 0;
    UPROPERTY()
    int32 GoodsExported = 0;
    UPROPERTY()
    FIntVector FreightByMode{0, 0, 0};
    UPROPERTY()
    int32 MarketCost = 0;
    UPROPERTY()
    int32 MarketFees = 0;
    UPROPERTY()
    int32 VisitorTaxes = 0;
    UPROPERTY()
    int32 MarketVisitors = 0;
    UPROPERTY()
    int32 VisitorPurchases = 0;
    UPROPERTY()
    int32 HotelStays = 0;

    int32 TaxIncome() const { return Taxes.X + Taxes.Y + Taxes.Z; }
    int32 VisitorIncome() const { return MarketFees + VisitorTaxes; }
    int32 OperatingCosts() const { return DepartmentCosts + OrdinanceCosts + NeighborCost + UtilityTradeCost + MarketCost; }
    int32 OperatingBalance() const { return TaxIncome() + VisitorIncome() - OperatingCosts(); }
};

USTRUCT()
struct FCityMarketWeekend
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    FIntPoint Venue{-1, -1};
    UPROPERTY()
    FIntPoint Hotel{-1, -1};
    UPROPERTY()
    int32 Visitors = 0;
    UPROPERTY()
    int32 Purchases = 0;
    UPROPERTY()
    int32 Stays = 0;
};

USTRUCT()
struct FCityTradeState
{
    GENERATED_BODY()

    UPROPERTY()
    uint8 PowerMode = 0;
    UPROPERTY()
    uint8 WaterMode = 0;
    UPROPERTY()
    bool bImportMaterials = false;
    UPROPERTY()
    bool bExportGoods = false;
    UPROPERTY()
    int32 Materials = 0;
    UPROPERTY()
    int32 Goods = 0;
    UPROPERTY()
    int32 MaterialsImported = 0;
    UPROPERTY()
    int32 GoodsExported = 0;
    UPROPERTY()
    int32 FreightCash = 0;
    UPROPERTY()
    uint8 FreightSelection = 0;
    UPROPERTY()
    FIntVector FreightByMode{0, 0, 0};
};

USTRUCT()
struct FCityVoteRecord
{
    GENERATED_BODY()
    UPROPERTY()
    uint8 Kind = 0;
    UPROPERTY()
    uint8 Law = 0;
    UPROPERTY()
    uint8 YesMask = 0;
    UPROPERTY()
    int32 Month = 0;
};

USTRUCT()
struct FCityPledge
{
    GENERATED_BODY()
    UPROPERTY()
    uint8 Promise = 0;
    UPROPERTY()
    int32 ClosesReviewed = 0;
    UPROPERTY()
    int32 ClosesKept = 0;
};

USTRUCT()
struct FCityElectionResult
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    int32 Voters = 0;
    UPROPERTY()
    int32 ForMayor = 0;
    UPROPERTY()
    int32 Kept = 0;
    UPROPERTY()
    int32 Broken = 0;
    bool Won() const { return ForMayor * 2 > Voters; }
};

USTRUCT()
struct FCityAgendaItem
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Card = 0;
    UPROPERTY()
    int32 Deadline = 0;
    UPROPERTY()
    FIntPoint Lot{-1, -1};
};

USTRUCT()
struct FCityProgram
{
    GENERATED_BODY()
    UPROPERTY()
    uint8 Modifier = 0;
    UPROPERTY()
    int32 Amount = 0;
    UPROPERTY()
    int32 EndMonth = 0;
};

USTRUCT()
struct FCityNewsItem
{
    GENERATED_BODY()
    UPROPERTY()
    int32 Sequence = 0;
    UPROPERTY()
    uint8 Kind = 0;
    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    FString Title;
    UPROPERTY()
    FString Detail;
};

USTRUCT()
struct FCityPoliticsState
{
    GENERATED_BODY()
    UPROPERTY()
    bool bBudgetDraft = false;
    UPROPERTY()
    FCityPolicies Draft;
    UPROPERTY()
    FCityVoteRecord LastBudgetVote;
    UPROPERTY()
    FCityVoteRecord LastLawVote;
    UPROPERTY()
    int32 NextElection = 0;
    UPROPERTY()
    int32 NextAgenda = 0;
    UPROPERTY()
    int32 Trust = 0;
    UPROPERTY()
    int32 RandomSeed = 0;
    UPROPERTY()
    uint64 AgendaSeen = 0;
    UPROPERTY()
    int32 EventCash = 0;
    UPROPERTY()
    int32 NewsSequence = 0;
    UPROPERTY()
    TArray<FCityPledge> Pledges;
    UPROPERTY()
    FCityElectionResult LastElection;
    UPROPERTY()
    TArray<FCityAgendaItem> Agenda;
    UPROPERTY()
    TArray<FCityProgram> Programs;
    UPROPERTY()
    TArray<FCityNewsItem> News;
};

USTRUCT()
struct FCitySavedTile
{
    GENERATED_BODY()

    UPROPERTY()
    FIntPoint VillageStock{0, 0};
    UPROPERTY()
    uint8 Damage = 0;
    UPROPERTY()
    uint8 Deaths = 0;
    UPROPERTY()
    float FireTime = 0.0f;
    UPROPERTY()
    float Exposure = 0.0f;
    UPROPERTY()
    bool bRepairing = false;
    UPROPERTY()
    bool bFlooded = false;
    UPROPERTY()
    bool bHistoricLane = false;
    UPROPERTY()
    bool bHistoricShop = false;
    UPROPERTY()
    uint8 IndustryLevel = 0;
    UPROPERTY()
    float RetrofitSeconds = 0.0f;

    UPROPERTY()
    uint8 Use = 0;
    UPROPERTY()
    uint8 Architecture = 0;
    UPROPERTY()
    bool bLine = false;
    UPROPERTY()
    bool bPipe = false;
    UPROPERTY()
    bool bRail = false;
    UPROPERTY()
    bool bBusStop = false;
    UPROPERTY()
    bool bPassengerStation = false;
    UPROPERTY()
    FIntPoint Frontage = {0, 1};
    UPROPERTY()
    float ConstructionSeconds = 0.0f;
    UPROPERTY()
    float SettlingSeconds = -1.0f;
    UPROPERTY()
    bool bTrafficSignal = false;
    UPROPERTY()
    uint8 Landscaping = 0;
    UPROPERTY()
    int32 Trash = 0;
    UPROPERTY()
    int32 Recyclables = 0;
    UPROPERTY()
    int32 WasteHandled = 0;
    UPROPERTY()
    uint8 Development = 0;
    UPROPERTY()
    int32 GoodsStock = 0;
    UPROPERTY()
    int32 LastGoodsMoved = 0;
    UPROPERTY()
    int32 VisitorSales = 0;
};

USTRUCT()
struct FCityTransitLine
{
    GENERATED_BODY()

    UPROPERTY()
    bool bRail = false;
    UPROPERTY()
    FIntPoint Start{0, 0};
    UPROPERTY()
    FIntPoint End{0, 0};

    bool operator==(const FCityTransitLine& Other) const
    {
        return bRail == Other.bRail && ((Start == Other.Start && End == Other.End) || (Start == Other.End && End == Other.Start));
    }
};

USTRUCT()
struct FCityReserveComparison
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Households = 0;
    UPROPERTY()
    int32 Fed = 0;
    UPROPERTY()
    int32 BreadServed = 0;
    UPROPERTY()
    int32 ClosingGrain = 0;
    UPROPERTY()
    int32 Cartage = 0;
    UPROPERTY()
    int32 NetCoin = 0;
};

USTRUCT()
struct FCityVillageReport
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    uint8 Decision = 0;
    UPROPERTY()
    int32 ImportCost = 0;
    UPROPERTY()
    int32 ImportedGrain = 0;
    UPROPERTY()
    FIntVector Deliveries{0, 0, 0};
    UPROPERTY()
    int32 Households = 0;
    UPROPERTY()
    int32 Fed = 0;
    UPROPERTY()
    int32 Watered = 0;
    UPROPERTY()
    int32 BreadServed = 0;
    UPROPERTY()
    int32 Upkeep = 0;
    UPROPERTY()
    int32 ArrivingHouseholds = 0;
    UPROPERTY()
    int32 Happiness = 0;
    UPROPERTY()
    int32 Balance = 0;
    UPROPERTY()
    int32 MarketBread = 0;
    UPROPERTY()
    int32 ChurchIncome = 0;
    UPROPERTY()
    int32 RetailDues = 0;
    UPROPERTY()
    int32 WorkshopDues = 0;
    FIntVector Revenue(int32 ImprovedMarket) const
    {
        return {Households * 9 + Fed * 2 + Watered * 2 + ChurchIncome,
            BreadServed * 2 + ImprovedMarket + RetailDues, WorkshopDues};
    }
    UPROPERTY()
    int32 ReserveGrain = 0;
    UPROPERTY()
    bool bFieldStanding = false;
    UPROPERTY()
    int32 WithoutFieldFed = INDEX_NONE;
    UPROPERTY()
    int32 WithoutFieldHouseholds = 0;
    UPROPERTY()
    int32 WithoutFieldBread = INDEX_NONE;
    UPROPERTY()
    int32 WithoutFieldGrain = INDEX_NONE;
    UPROPERTY()
    int32 WithoutFieldReserve = INDEX_NONE;
    UPROPERTY()
    int32 WithoutFieldHappiness = INDEX_NONE;
    UPROPERTY()
    int32 WithoutFieldBalance = 0;
    UPROPERTY()
    int32 FirstCropDelivered = INDEX_NONE;
    UPROPERTY()
    int32 GrainReleased = 0;
    UPROPERTY()
    int32 ReserveCartage = 0;
    UPROPERTY()
    FCityReserveComparison ReserveAlternative;
};

USTRUCT()
struct FCityVillageSave
{
    GENERATED_BODY()
    UPROPERTY()
    float MedievalPlaySeconds = -1.0f;
    UPROPERTY()
    FIntPoint SownField{-1, -1};
    UPROPERTY()
    FIntPoint ReliefFocus{-1, -1};

    UPROPERTY()
    bool bFoundedOnEmptyLand = false;

    UPROPERTY()
    bool bEnabled = false;
    UPROPERTY()
    uint8 Decision = 0;
    UPROPERTY()
    int32 ImportedGrain = 0;
    UPROPERTY()
    float ProductionTime = 0.0f;
    UPROPERTY()
    FIntVector Deliveries{0, 0, 0};
    UPROPERTY()
    FCityVillageReport Report;
    UPROPERTY()
    FCityVillageReport PreviousReport;
    UPROPERTY()
    int32 ThirdReportHappiness = INDEX_NONE;
    UPROPERTY()
    FIntPoint FirstCropField{-1, -1};
    UPROPERTY()
    int32 FirstCropDeliveries = 0;
    UPROPERTY()
    int32 GrainReleased = 0;
    UPROPERTY()
    bool bReservePolicy = false;
    UPROPERTY()
    int32 ReserveCartage = 0;
    UPROPERTY()
    FCityReserveComparison ReserveAlternative;
};

USTRUCT()
struct FCityHazardSave
{
    GENERATED_BODY()

    UPROPERTY()
    uint8 Kind = 0;
    UPROPERTY()
    uint8 LastKind = 0;
    UPROPERTY()
    float Time = 0.0f;
    UPROPERTY()
    int32 NextMonth = 3;
    UPROPERTY()
    int32 Event = 0;
    UPROPERTY()
    int32 DamagedLots = 0;
    UPROPERTY()
    int32 Deaths = 0;
    UPROPERTY()
    FIntPoint Focus{-1, -1};
};

USTRUCT()
struct FCityIndustrySave
{
    GENERATED_BODY()

    UPROPERTY()
    float CharterPlaySeconds = -1.0f;
    UPROPERTY()
    uint8 CharterReportHistory = 0;
    UPROPERTY()
    int32 CharterHappiness = INDEX_NONE;
    UPROPERTY()
    uint8 Choice = 0;
    UPROPERTY()
    uint8 SmokeResponse = 0;
    UPROPERTY()
    FIntPoint Site{-1, -1};
    UPROPERTY()
    FIntPoint SmokeFocus{-1, -1};
    UPROPERTY()
    bool bSmokePetition = false;
    UPROPERTY()
    int32 Debt = 0;
    UPROPERTY()
    int32 PendingPolicyCost = 0;
    UPROPERTY()
    int32 ReportMonth = 0;
    UPROPERTY()
    int32 LastJobs = 0;
    UPROPERTY()
    int32 LastBricks = 0;
    UPROPERTY()
    int32 LastGoodsShipped = 0;
    UPROPERTY()
    int32 LastRailIncome = 0;
    UPROPERTY()
    int32 LastPayment = 0;
    UPROPERTY()
    int32 LastMarketIncome = 0;
    UPROPERTY()
    int32 LastPolicyCost = 0;
    UPROPERTY()
    int32 LastAirPollution = 0;
    UPROPERTY()
    uint8 Petition = 0;
    UPROPERTY()
    FIntPoint PetitionFocus{-1, -1};
    UPROPERTY()
    uint8 WaterDecision = 0;
    UPROPERTY()
    uint8 SafetyDecision = 0;
    UPROPERTY()
    uint8 LastDecision = 0;
    UPROPERTY()
    int32 PendingCivicCost = 0;
    UPROPERTY()
    int32 MonthlyCivicCost = 0;
};

USTRUCT()
struct FCitySnapshot
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FCitySavedTile> Tiles;
    UPROPERTY()
    int32 Cash = 0;
    UPROPERTY()
    int32 Month = 0;
    UPROPERTY()
    float MonthTime = 0;
    UPROPERTY()
    uint8 CivicUnlocks = 0;
    UPROPERTY()
    FCityPolicies Policies;
    UPROPERTY()
    FCityMonthlyReport LastBudget;
    UPROPERTY()
    int32 ConstructionThisMonth = 0;
    UPROPERTY()
    FCityPoliticsState Politics;
    UPROPERTY()
    FCityTradeState Trade;
    UPROPERTY()
    TArray<FCityTransitLine> TransitLines;
    UPROPERTY()
    bool bTransitOpen = true;
    UPROPERTY()
    FCityMarketWeekend MarketWeekend;
    UPROPERTY()
    FCityVillageSave Village;
    UPROPERTY()
    uint8 CampaignEra = 0;
    UPROPERTY()
    uint8 Architecture = 0;
    UPROPERTY()
    uint8 EraGoodMonths = 0;
    UPROPERTY()
    FCityHazardSave Hazard;
    UPROPERTY()
    FCityIndustrySave Industry;
};

UCLASS()
class UCityWorkshopSave : public USaveGame
{
    GENERATED_BODY()

public:
    static constexpr int32 CurrentVersion = 1;

    UPROPERTY()
    int32 Version = CurrentVersion;
    UPROPERTY()
    FString CityName = TEXT("River Valley");
    UPROPERTY()
    FString MayorName;
    UPROPERTY()
    int32 TutorialStep = INDEX_NONE;
    UPROPERTY()
    FCitySnapshot City;
    UPROPERTY()
    FVector Focus = FVector::ZeroVector;
    UPROPERTY()
    float Yaw = 45;
    UPROPERTY()
    float Pitch = 35.264f;
    UPROPERTY()
    float Zoom = 5200;
    UPROPERTY()
    float HourOfDay = 14.0f;
};
