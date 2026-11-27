#pragma once

#include "CityGrid.h"
#include "CityClock.h"
#include "GameFramework/Actor.h"
#include "CityBoard.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;
enum class ECitySignalPhase : uint8;
struct FCityTransitStats;

enum class ECityDowntownChoice : uint8 { Baseline, Apartments, Shuttle, Count };

struct FCityDowntownResult
{
    int32 OfficeJobs = 0;
    int32 OfficeCapacity = 0;
    int32 CarDepartures = 0;
    int32 TransitBoardings = 0;
    int32 ShopSales = 0;
    float AverageRent = 0.0f;
};

struct FCityLotWarning
{
    FVector Location;
    bool bNeedsPower;
    bool bNeedsWater;
    bool bGarbage;
};

UCLASS()
class ACityBoard : public AActor
{
    GENERATED_BODY()

public:
    ACityBoard();
    const FCityGrid& GetGrid() const { return Grid; }
    FCityClock& GetClock() { return Clock; }
    const FCityClock& GetClock() const { return Clock; }
    uint32 GetStreetRevision() const { return StreetRevision; }
    uint32 GetMapGeneration() const { return MapGeneration; }
    double GetSimulationElapsed() const { return SimulationElapsed; }
    void Paint(FIntPoint From, FIntPoint To, ECityTool Tool);
    bool BuildRoad(FIntPoint Start, FIntPoint End, bool bFlip);
    bool PlaceAreaRectangle(FIntRect Area, ECityTool Tool);
    bool CanReplayPlacement(bool bRedo) const { return Grid.CanReplayPlacement(bRedo); }
    bool ReplayPlacement(bool bRedo);
    bool SelectArchitecture(ECityArchitecture Style);
    bool EditDraftTax(int32 Zone, int32 Rate) { return Grid.EditDraftTax(Zone, Rate); }
    bool EditDraftFunding(ECityDepartment Department, int32 Funding) { return Grid.EditDraftFunding(Department, Funding); }
    bool DiscardBudgetDraft() { return Grid.DiscardBudgetDraft(); }
    bool TogglePledge(ECityPromise Promise) { return Grid.TogglePledge(Promise); }
    bool VoteBudget();
    bool VoteLaw(ECityOrdinance Ordinance);
    bool DecideAgenda(int32 Card, int32 Choice);
    void SetNeighborWasteContract(bool bEnabled) { Grid.SetNeighborWasteContract(bEnabled); }
    bool SetTradeMode(ECityTradeUtility Utility, ECityTradeMode Mode);
    void SetFreightEnabled(bool bInbound, bool bEnabled) { Grid.SetFreightEnabled(bInbound, bEnabled); }
    void SetFreightSelection(ECityFreightSelection Selection) { Grid.SetFreightSelection(Selection); }
    bool DispatchFreight(FCityFreightOrder& Order) { return Grid.DispatchFreight(Order); }
    bool CompleteFreight(const FCityFreightOrder& Order) { return Grid.CompleteFreight(Order); }
    bool ScheduleMarketWeekend(FIntPoint Venue) { return Grid.ScheduleWeekend(Venue); }
    void DispatchVisitor(FCityVisitor& Visit) { Grid.DispatchVisitor(Visit); }
    bool CompleteVisitorLeg(const FCityVisitor& Visit, FCityVisitor& NextLeg) { return Grid.CompleteVisitorLeg(Visit, NextLeg); }
    void CancelVisitor(const FCityVisitor& Visit) { Grid.CancelVisitor(Visit); }
    void CancelFreight(const FCityFreightOrder& Order) { Grid.CancelFreight(Order); }
    void DispatchLocalDelivery(FCityLocalDelivery& Delivery) { Grid.DispatchLocalDelivery(Delivery); }
    void ResolveLocalDelivery(const FCityLocalDelivery& Delivery, bool bArrived) { Grid.ResolveLocalDelivery(Delivery, bArrived); }
    TOptional<FIntPoint> PrepareTradeShowcase();
    TOptional<FIntPoint> PrepareMultimodalShowcase();
    TOptional<FIntPoint> PrepareTransitShowcase();
    TOptional<FIntPoint> PrepareEconomyShowcase();
    TOptional<FIntPoint> PrepareHousingShowcase();
    TOptional<FIntPoint> PrepareTourismShowcase();
    TOptional<FIntPoint> PrepareDowntownShowcase();
    bool PrepareVillageShowcase();
    bool PrepareTitleCity();
    bool PrepareIndustrialCharter();
    bool StartDisaster(ECityHazard Kind);
    static bool IsEraDebugEnabled();
    static constexpr float EraShiftDelay = 10.0f;
    bool RequestEraShift();
    float GetEraShiftRemaining() const { return EraShiftRemaining; }
    uint32 GetCompletedEraShifts() const { return CompletedEraShifts; }
    bool AdvanceCampaignEra(bool bDebug = false);
    bool ChooseIndustry(ECityIndustryChoice Choice);
    bool RespondToIndustrialSmoke(ECitySmokeResponse Response);
    bool ResolveIndustrialPetition(bool bFund);
    bool ResolveGrainPetition(ECityVillageDecision Choice);
    bool SetGranaryReservePolicy(bool bEnabled) { return Grid.SetGranaryReservePolicy(bEnabled); }
    bool HasDowntownTrial() const { return DowntownStart.IsSet(); }
    TOptional<ECityDowntownChoice> GetDowntownChoice() const { return DowntownChoice; }
    const TOptional<FCityDowntownResult>& GetDowntownResult(ECityDowntownChoice Choice) const
    { return DowntownResults[static_cast<int32>(Choice)]; }
    static int32 DowntownCost(ECityDowntownChoice Choice);
    bool StartDowntownTrial(ECityDowntownChoice Choice);
    float MobilitySeconds(float FrameSeconds) const { return DowntownChoice ? DowntownFrameSeconds : Clock.SimulationSeconds(FrameSeconds); }
    void FinishDowntownTrial(const FCityTransitStats& Traffic);
    bool ToggleTransitLine(const FCityTransitLine& Line);
    void SetTransitOpen(bool bOpen) { Grid.SetTransitOpen(bOpen); }
    void ShowAreaPreview(TConstArrayView<FIntPoint> Lots, ECityTool Tool, bool bAffordable);
    void ShowServiceGaps(TConstArrayView<FIntPoint> Lots, TOptional<FIntPoint> FocusedLot);
    void ShowCivicCoverage(TOptional<FIntPoint> Origin, const FCityCivicSpec* Spec, bool bLive);
    TConstArrayView<FCityLotWarning> GetLotWarnings() const { return LotWarnings; }
    void ShowCursor(TOptional<FIntPoint> Cell, ECityTool Tool);
    void ShowBusRoutePreview(TOptional<FIntPoint> Origin, TOptional<FIntPoint> Destination);
    void SetOverlay(ECityOverlay Choice);
    void UpdateTrafficOverlay(TConstArrayView<float> StopFractions);
    ECityOverlay GetOverlay() const { return Overlay; }
    bool RestoreCity(const FCitySnapshot& Snapshot);
    void SetNightLighting(float Blend);
    int32 GetDevelopedLots() const { return DevelopedLots; }
    int32 GetNeighborhoodWalkers() const { return VillageWalks.Num(); }
    int32 GetBuildingSites() const { return BuildingSites; }
    int32 GetZonedLots() const { return ZonedLots; }
    const TCHAR* GetBuildingName(FIntPoint Position, ECityUse Use) const;
    static FLinearColor AnalysisColor(ECityOverlay Choice, int32 Band);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

private:
    friend class FCityCatalogTest;

    bool bTitleCity = false;
    enum EStyle : uint8
    {
        Asphalt, Curb, RoadMark, Crosswalk,
        HomeLot, ShopLot, WorkLot, Foundation, Framing, SiteMarker, LineLive, LineIdle, PipeLive, PipeIdle,
        Land1, Land2, Land3, Land4, Land5, Air1, Air2, Air3, Air4, Air5,
        Traffic1, Traffic2, Traffic3, Traffic4, Traffic5,
        Waste1, Waste2, Waste3, Waste4, Waste5,
        SignalPost, SignalHousing, SignalRed, SignalAmber, SignalGreen, SignalWalk,
        MeadowRock, MeadowScrub, ZonePreview, ZoneTooExpensive, ServiceGap, ServiceFocus,
        CivicLive, CivicProjected,
        RailBallast, RailSleeper, RailSteel, RailCrossing, QuayDeck, QuayStripe, TransitRoutePreview,
        FloodRipple, Puddle, Mud, Debris,
        FootpathSoil, FootpathStone, FootpathBrick, FootpathConcrete, FootpathPorcelain,
        GardenBed, GardenLeaf, GardenBloom, YardTimber, YardStone, YardIron, StyleCount
    };

    enum class EEffect : uint8 { Exhaust, Mist, Fountain, RiverMist, Fireflies, ConstructionDust, Flame, Rain, Plague, Placement, Count };

    struct FEmitter
    {
        EEffect Effect;
        FVector Origin;
        float Seed;
    };

    struct FSignalFixture
    {
        FIntPoint Junction;
        uint8 Approaches;
        TOptional<ECitySignalPhase> Phase;
    };

    void BuildGround();
    void Redraw();
    void FinishCampaignTransition();
    void DrawAnalysis(FIntPoint Position, const FCityCell& Cell);
    void DrawWoodland(FIntPoint Position, ECityLandscaping Landscaping);
    void DrawShoreline();
    void RegisterEffects(FIntPoint Position, const FCityCell& Cell);
    struct FPlacementBurst { FIntPoint Site; double Started; bool bRoad; };
    TArray<FPlacementBurst> PlacementBursts;
    void QueuePlacement(FIntPoint Site, bool bRoad);
    void UpdateEffects(float Seconds);
    void InstallPoweredGlass(UInstancedStaticMeshComponent& Mesh, UMaterialInterface& Parent, bool bStreetlamp);
    void UpdateStreetLighting(float DeltaTime);
    void DrawRoad(FIntPoint Position);
    void DrawRail(FIntPoint Position, const FCityCell& Cell);
    void DrawHarbor(FIntPoint Port);
    void DrawSignal(FIntPoint Position, uint8 Approaches);
    void UpdateSignalLights();
    void DrawZone(FIntPoint Position, const FCityCell& Cell);
    void DrawUtility(FIntPoint Position, const FCityCell& Cell, bool bWater);
    void DrawBuilding(FIntPoint Position, const FCityCell& Cell);
    void DrawFrontage(FIntPoint Position, FIntPoint Road, int32 ModelIndex, const FCityCell& Cell);
    void DrawPlacementGhosts(TConstArrayView<FIntPoint> Lots, ECityTool Tool, bool bValid);
    void UpdateStylePreview(TConstArrayView<FIntPoint> Lots);
    void Box(EStyle Style, const FVector& Position, const FVector& Size);
    void OutlineLot(EStyle Style, FIntPoint Position, double Height, double Width);

    FCityGrid Grid;
    FCityClock Clock;
    TOptional<FCitySnapshot> DowntownStart;
    TOptional<ECityDowntownChoice> DowntownChoice;
    TOptional<FCityDowntownResult> DowntownResults[static_cast<int32>(ECityDowntownChoice::Count)];
    float DowntownFrameSeconds = 0.0f;
    float PendingSimulationSeconds = 0.0f;
    float EraShiftRemaining = 0.0f;
    uint32 CompletedEraShifts = 0;
    uint32 StreetRevision = 0;
    uint32 MapGeneration = 0;
    int32 DevelopedLots = 0;
    int32 BuildingSites = 0;
    int32 ZonedLots = 0;
    ECityOverlay Overlay = ECityOverlay::None;
    TArray<FEmitter> Emitters;
    double SimulationElapsed = 0.0;
    TArray<FSignalFixture> Signals;
    TArray<FCityLotWarning> LotWarnings;
    TOptional<FIntPoint> CoverageOrigin;
    const FCityCivicSpec* CoverageSpec = nullptr;
    bool bLiveCoverage = false;
    FRotator EffectView = FRotator::ZeroRotator;
    bool bEffectsDirty = true;
    float NightLighting = 0.0f;
    float StreetLightingRefresh = 0.0f;
    TArray<FTransform> PoweredLampHeads;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> BuildingMeshes;
    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> DirtLaneMeshes;
    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> StreetLifePoses;
    TArray<TPair<FVector, FVector>> VillageWalks;
    bool bRefreshNeighborhoodWalkers = true;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> QuayCranes;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Cursor;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> PlacementGhosts;
    struct FStylePreviewInstance
    {
        int32 Mesh;
        int32 Instance;
        FTransform Transform;
    };
    TMap<FIntPoint, FStylePreviewInstance> StylePreviewInstances;
    TSet<FIntPoint> StylePreviewLots;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PlacementGhostMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> ValidPlacementGhost;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> BlockedPlacementGhost;

    TOptional<FIntPoint> PreviewedLot;
    ECityTool PreviewedTool = ECityTool::Inspect;
    uint32 PreviewedRevision = MAX_uint32;
    bool bPreviewedValid = false;
    TOptional<FIntPoint> PreviewRouteStart;
    TOptional<FIntPoint> PreviewRouteEnd;
    uint32 PreviewRouteRevision = MAX_uint32;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Valley;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> RiverReeds;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> BankStones;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> MeadowTufts;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Park;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Trees;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> GridTrees;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Streetlamps;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> PoweredGlass;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> NightMaterials;

    UPROPERTY()
    TArray<TObjectPtr<USpotLightComponent>> StreetLights;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Effects;
};
