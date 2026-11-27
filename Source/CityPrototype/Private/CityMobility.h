#pragma once

#include "CityStreets.h"
#include "CityFreightRoutes.h"
#include "CityTransit.h"
#include "GameFramework/Actor.h"
#include "CityMobility.generated.h"

class ACityBoard;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;

struct FCityTransitStats
{
    int32 CarsStarted = 0;
    int32 BusTrips = 0;
    int32 RailTrips = 0;
    int32 Boarded = 0;
    int32 Waiting = 0;
    int32 Onboard = 0;
    int32 BusLines = 0;
    int32 RailLines = 0;
};

UCLASS()
class ACityMobility : public AActor
{
    GENERATED_BODY()

public:
    ACityMobility();
    void SetBoard(ACityBoard* InBoard);
    virtual void Tick(float DeltaTime) override;
    int32 NumCars() const { return Drivers.Num() - NumTrucks() - NumDeliveryVans(); }
    int32 NumDeliveryVans() const;
    int32 NumTrucks() const;
    int32 NumTrains() const { return RegionalFreight[0].IsSet() ? 1 : 0; }
    int32 NumFreightShips() const { return RegionalFreight[1].IsSet() ? 1 : 0; }
    int32 NumWalkers() const { return Walkers.Num(); }
    int32 NumVisitorCars() const;
    int32 NumVisitorWalkers() const;
    FCityTransitStats GetTransitStats() const;
    void GetTransitPlans(TArray<const FCityTransitPlan*>& Plans) const;
    float GetRoadStopFraction(FIntPoint Road) const;

protected:
    virtual void BeginPlay() override;

private:
    friend class FCityPublicTransportTest;
    struct FStep
    {
        FVector At;
        FVector Heading;
        int32 NextPoint = 1;
    };

    struct FTraveler
    {
        FCityStreetTrip Trip;
        FStep Motion;
        int32 Variant = 0;
        double Speed = 0;
        double Stride = 0;
        float Brake = 0.0f;
        TOptional<FCityFreightOrder> Freight;
        TOptional<FCityLocalDelivery> Delivery;
        TOptional<FCityVisitor> Visitor;

        FStep Ahead(double Distance, bool bStopBeforeCrosswalk = false) const;
        bool IsCrossing() const;
        bool IsAtCrosswalkEntrance() const;
    };

    struct FDistrict
    {
        TArray<FIntPoint> Homes;
        TArray<FIntPoint> Shops;
        TArray<FIntPoint> Workplaces;
    };

    struct FRoadSample
    {
        float VehicleSeconds = 0.0f;
        float StoppedSeconds = 0.0f;
    };

    struct FRegionalMover
    {
        FCityFreightOrder Order;
        FCityFreightPath Path;
        double Distance = 0;
        float Dwell = 0;
        bool bDelivered = false;
    };

    enum class ERiderStage : uint8 { Approach, Wait, Board, Ride, Alight, Exit };
    struct FTransitRider
    {
        FTraveler Walking;
        FCityStreetTrip ExitTrip;
        FVector Queue;
        int32 Origin = 0;
        ERiderStage Stage = ERiderStage::Approach;
        double StepTime = 0.0;
    };

    struct FTransitService
    {
        FCityTransitPlan Plan;
        TArray<FTransitRider> Riders;
        int32 Stop = 0;
        bool bMoving = false;
        double Distance = 0.0;
        double Dwell = 0.0;

        FTransform Pose() const { return bMoving ? Plan.Paths[Stop].Pose(Distance) : Plan.Parked[Stop]; }
        int32 Capacity() const { return Plan.Line.bRail ? 14 : 8; }
    };

    void RefreshTransit();
    bool TryBookTransit(FIntPoint From, FIntPoint To);
    void AdvanceTransit(float Seconds, double SignalTime);
    void DrawTransit();
    bool PassengerUsesTracks(TConstArrayView<FIntPoint> Tiles, const FTransitService* Ignore = nullptr) const;
    bool PassengerBlocksRoad(FIntPoint Tile) const;
    bool RoadUsersInCrossing(FIntPoint Tile) const;
    bool BusBlocksRoad(FVector Position, FVector Heading, double LookAhead, const FTransitService* Ignore = nullptr) const;
    void WalkTransitRider(FTraveler& Walker, float Seconds, double SignalTime);

    void RebuildDestinations();
    void TryDepart(bool bWalker, double SignalTime);
    void TryDepartFreight(bool bInbound, double SignalTime);
    void TryDepartVisitor();
    void FinishVisitorLeg(const FCityVisitor& Visit);
    void LaunchVisitorWalks();
    void TryDepartDelivery(double SignalTime);
    void TryDepartRegional(ECityFreightMode Mode);
    void AdvanceRegional(float Seconds);
    bool RailBlocksRoad(FIntPoint Tile) const;
    void DrawRegional();
    void AdvanceWalkers(float Seconds, double SignalTime);
    void AdvanceDrivers(float Seconds, double SignalTime);
    bool CanEnterSignal(FIntPoint Junction, bool bAlongX, double SignalTime) const;
    bool MustWait(const FTraveler& Driver, const FStep& Candidate, double SignalTime) const;
    void DrawTravelers();
    void UpdateCarLamps();
    void UpdateTrafficReadings();

    UPROPERTY()
    TObjectPtr<ACityBoard> Board;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Visuals;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> RegionalVisuals;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> IndustrialStreetPoses;

    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> TransitVisuals;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> VisitorSatchels;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> FrontLampMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> RearLampMaterial;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> FrontLamps;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> RearLamps;

    UPROPERTY()
    TArray<TObjectPtr<USpotLightComponent>> HeadlightBeams;

    TArray<FTransitService> TransitServices;
    FCityTransitStats TransitTotals;
    TArray<FTraveler> Drivers;
    TArray<FTraveler> Walkers;
    TArray<FCityVisitor> VisitorTransfers;
    TOptional<FRegionalMover> RegionalFreight[2];
    bool RegionalInboundNext[2] = {false, true};
    TArray<FDistrict> Districts;
    TArray<int32> ActiveDistricts;
    FRandomStream Random{32683};
    uint32 LastRevision = MAX_uint32;
    uint32 LastGeneration = 0;
    int32 HomeCount = 0;
    double NextCar = 0.2;
    double NextWalker = 0.1;
    double NextFreight = 0.15;
    bool bHadTravelers = false;
    TArray<FRoadSample> RoadSamples;
    TArray<float> RoadStopFractions;
    float SampleSeconds = 0.0f;
    float LastLampBlend = -1.0f;
    bool bTrafficOverlayWasShown = false;
};
