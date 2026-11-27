#include "CityMobility.h"

#include "CityBoard.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 CarVariants = 3;
constexpr int32 WalkerVariants = 2;
constexpr int32 LegMesh = CarVariants + WalkerVariants;
constexpr int32 InboundMesh = LegMesh + 1;
constexpr int32 OutboundMesh = InboundMesh + 1;
constexpr int32 DeliveryMesh = OutboundMesh + 1;
constexpr double CarSpacing = 46.0;
constexpr double FreightSpacing = 69.0;
constexpr double WalkerSpacing = 14.0;
constexpr int32 BeamLimit = 14;
constexpr float TrafficSamplePeriod = 0.5f;
constexpr int32 RailcarCount = 2;

bool IsVehicleMesh(int32 Index)
{
    return Index < CarVariants || Index >= InboundMesh;
}

double FlatDistanceSquared(FVector A, FVector B)
{
    return FVector::DistSquaredXY(A, B);
}

void SetInstances(UInstancedStaticMeshComponent& Mesh, const TArray<FTransform>& Instances)
{
    if (Mesh.GetInstanceCount() != Instances.Num())
    {
        Mesh.ClearInstances();
        Mesh.AddInstances(Instances, false, false, false);
    }
    else if (!Instances.IsEmpty())
    {
        Mesh.BatchUpdateInstancesTransforms(0, Instances, false, true, false);
    }
}
}

ACityMobility::ACityMobility()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("TrafficOrigin")));
    VisitorSatchels = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VisitorSatchels"));
    VisitorSatchels->SetupAttachment(RootComponent);
    VisitorSatchels->SetMobility(EComponentMobility::Movable);
    VisitorSatchels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    VisitorSatchels->SetCanEverAffectNavigation(false);
    VisitorSatchels->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Satchel(
        TEXT("/Game/City/Diorama/Tourism/SM_VisitorSatchel.SM_VisitorSatchel"));
    VisitorSatchels->SetStaticMesh(Satchel.Object);
    RoadSamples.SetNum(FCityStreets::TileCount);
    RoadStopFractions.Init(0.0f, FCityStreets::TileCount);

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Front(
        TEXT("/Game/City/Diorama/Materials/M_CityLitGlass.M_CityLitGlass"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rear(
        TEXT("/Game/City/Diorama/Materials/M_CityBrakeGlass.M_CityBrakeGlass"));
    FrontLampMaterial = Front.Object;
    RearLampMaterial = Rear.Object;

    constexpr const TCHAR* Models[] = {
        TEXT("SM_Car_Sedan"), TEXT("SM_Car_Estate"), TEXT("SM_Car_Compact"),
        TEXT("SM_Walker_Jacket"), TEXT("SM_Walker_Coat"), TEXT("SM_Walker_Leg"),
        TEXT("SM_TradeTruckInbound"), TEXT("SM_TradeTruckOutbound"), TEXT("SM_MillbankVan")
    };
    static_assert(UE_ARRAY_COUNT(Models) == DeliveryMesh + 1);
    for (const TCHAR* Name : Models)
    {
        UInstancedStaticMeshComponent* Visual = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Visual->SetupAttachment(RootComponent);
        Visual->SetMobility(EComponentMobility::Movable);
        const TCHAR* Folder = Visuals.Num() == DeliveryMesh ? TEXT("/Game/City/Diorama/Economy")
            : Visuals.Num() >= InboundMesh ? TEXT("/Game/City/Diorama/Trade") : TEXT("/Game/City/Traffic");
        const FString Asset = FString::Printf(TEXT("%s/%s.%s"), Folder, Name, Name);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(*Asset);
        Visual->SetStaticMesh(Mesh.Object);
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCanEverAffectNavigation(false);
        if (IsVehicleMesh(Visuals.Num()))
        {
            Visual->SetNumCustomDataFloats(2);
        }
        Visuals.Add(Visual);
    }
    for (const TCHAR* Name : {TEXT("SM_CityBus"), TEXT("SM_PassengerTrain"), TEXT("SM_BusShelter"), TEXT("SM_RailPlatform")})
    {
        UInstancedStaticMeshComponent* Visual = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Visual->SetupAttachment(RootComponent);
        Visual->SetMobility(EComponentMobility::Movable);
        const FString Asset = FString::Printf(TEXT("/Game/City/Diorama/Transit/%s.%s"), Name, Name);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(*Asset);
        Visual->SetStaticMesh(Mesh.Object);
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCanEverAffectNavigation(false);
        TransitVisuals.Add(Visual);
    }
    for (const TCHAR* Name : {TEXT("SM_FreightLocomotive"), TEXT("SM_FreightRailcar"), TEXT("SM_FreightCargoShip"), TEXT("SM_SteamFreightEngine")})
    {
        UInstancedStaticMeshComponent* Visual = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Visual->SetupAttachment(RootComponent);
        Visual->SetMobility(EComponentMobility::Movable);
        const TCHAR* Folder = RegionalVisuals.Num() == 3 ? TEXT("IndustrialEra") : TEXT("Freight");
        const FString Asset = FString::Printf(TEXT("/Game/City/Diorama/%s/%s.%s"), Folder, Name, Name);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(*Asset);
        Visual->SetStaticMesh(Mesh.Object);
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCanEverAffectNavigation(false);
        RegionalVisuals.Add(Visual);
    }
    for (const TCHAR* ModelRole : {TEXT("Worker"), TEXT("Wagon"), TEXT("Porter"), TEXT("Omnibus"), TEXT("Cistern"), TEXT("Cyclist")})
    {
        for (int32 Frame = 0; Frame < 8; ++Frame)
        {
            const FString Name = FString::Printf(TEXT("SM_%s%d"), ModelRole, Frame);
            auto* Pose = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(*Name));
            Pose->SetupAttachment(RootComponent);
            const TCHAR* Folder = IndustrialStreetPoses.Num() < 16 ? TEXT("EraLife") : TEXT("Founding");
            ConstructorHelpers::FObjectFinder<UStaticMesh> Model(*FString::Printf(TEXT("/Game/City/Diorama/%s/%s.%s"), Folder, *Name, *Name));
            Pose->SetStaticMesh(Model.Object);
            Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Pose->SetCanEverAffectNavigation(false);
            IndustrialStreetPoses.Add(Pose);
        }
    }
}

int32 ACityMobility::NumTrucks() const
{
    int32 Count = 0;
    for (const FTraveler& Driver : Drivers) Count += Driver.Freight.IsSet();
    return Count;
}

int32 ACityMobility::NumDeliveryVans() const
{
    int32 Count = 0;
    for (const FTraveler& Driver : Drivers) Count += Driver.Delivery.IsSet();
    return Count;
}

void ACityMobility::SetBoard(ACityBoard* InBoard)
{
    Board = InBoard;
    if (Board)
    {
        AddTickPrerequisiteActor(Board);
    }
}

void ACityMobility::BeginPlay()
{
    Super::BeginPlay();
    for (int32 Variant = 0; Variant < Visuals.Num(); ++Variant)
    {
        if (!IsVehicleMesh(Variant)) continue;
        UInstancedStaticMeshComponent* Visual = Visuals[Variant];
        if (!Visual->GetStaticMesh())
        {
            continue;
        }
        const TArray<FStaticMaterial>& Slots = Visual->GetStaticMesh()->GetStaticMaterials();
        for (int32 Index = 0; Index < Slots.Num(); ++Index)
        {
            const UMaterialInterface* Original = Slots[Index].MaterialInterface;
            const FName Name = Original ? Original->GetFName() : NAME_None;
            const bool bHeadlight = Name == TEXT("MI_TR_Headlight") || Name == TEXT("MI_EconomyHeadlight");
            const bool bTaillight = Name == TEXT("MI_TR_Taillight") || Name == TEXT("MI_EconomyTaillight");
            if (!bHeadlight && !bTaillight)
            {
                continue;
            }
            UMaterialInterface* Parent = bHeadlight ? FrontLampMaterial.Get() : RearLampMaterial.Get();
            FLinearColor Color;
            if (Parent && Original->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Color))
            {
                if (UMaterialInstanceDynamic* Material = Visual->CreateDynamicMaterialInstance(Index, Parent))
                {
                    Material->SetVectorParameterValue(TEXT("Color"), Color);
                    Material->SetVectorParameterValue(TEXT("GlowTint"), bHeadlight
                        ? FLinearColor(1.0f, 0.90f, 0.70f) : FLinearColor(1.0f, 0.026f, 0.014f));
                    (bHeadlight ? FrontLamps : RearLamps).Add(Material);
                }
            }
        }
    }
}

void ACityMobility::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!Board)
    {
        return;
    }
    if (LastGeneration != Board->GetMapGeneration())
    {
        LastGeneration = Board->GetMapGeneration();
        TransitServices.Reset();
        TransitTotals = {};
        Drivers.Reset();
        Walkers.Reset();
        VisitorTransfers.Reset();
        for (TOptional<FRegionalMover>& Mover : RegionalFreight) Mover.Reset();
        RegionalInboundNext[0] = false;
        RegionalInboundNext[1] = true;
        Random.Reset();
        NextCar = 0.2;
        NextWalker = 0.1;
        NextFreight = 0.15;
        RoadSamples.Init(FRoadSample(), FCityStreets::TileCount);
        RoadStopFractions.Init(0.0f, FCityStreets::TileCount);
        SampleSeconds = 0.0f;
    }
    const bool bRoutesChanged = LastRevision != Board->GetStreetRevision();
    if (bRoutesChanged)
    {
        LastRevision = Board->GetStreetRevision();
        RebuildDestinations();
        RefreshTransit();
    }
    const bool bShowTraffic = Board->GetOverlay() == ECityOverlay::Traffic;
    if (bShowTraffic && (!bTrafficOverlayWasShown || bRoutesChanged))
    {
        Board->UpdateTrafficOverlay(RoadStopFractions);
    }
    bTrafficOverlayWasShown = bShowTraffic;
    if (ActiveDistricts.IsEmpty() && Board->GetGrid().GetFreightTerminals().IsEmpty() && TransitServices.IsEmpty()
        && Board->GetGrid().GetMarketWeekend().Month != Board->GetGrid().GetMonth() && !bHadTravelers)
    {
        if (Board->GetDowntownChoice()) Board->FinishDowntownTrial(TransitTotals);
        return;
    }

    const float SimulationTime = Board->MobilitySeconds(DeltaTime);
    if (SimulationTime <= 0 && !bRoutesChanged)
    {
        UpdateCarLamps();
        return;
    }

    for (float Remaining = SimulationTime; Remaining > 0; )
    {
        const float Step = FMath::Min(Remaining, 0.04f);
        const double SignalTime = Board->GetSimulationElapsed() - Remaining + Step;
        NextCar -= Step;
        NextWalker -= Step;
        NextFreight -= Step;
        if (NextCar <= 0)
        {
            TryDepart(false, SignalTime);
            NextCar += Random.FRandRange(0.50f, 1.10f);
        }
        if (NextWalker <= 0)
        {
            TryDepart(true, SignalTime);
            NextWalker += Random.FRandRange(0.35f, 0.80f);
        }
        if (NextFreight <= 0)
        {
            TryDepartRegional(ECityFreightMode::Rail);
            TryDepartRegional(ECityFreightMode::River);
            TryDepartFreight(true, SignalTime);
            TryDepartFreight(false, SignalTime);
            TryDepartDelivery(SignalTime);
            TryDepartVisitor();
            NextFreight += 0.8;
        }
        AdvanceWalkers(Step, SignalTime);
        AdvanceTransit(Step, SignalTime);
        AdvanceRegional(Step);
        AdvanceDrivers(Step, SignalTime);
        LaunchVisitorWalks();
        SampleSeconds += Step;
        if (SampleSeconds >= TrafficSamplePeriod)
        {
            SampleSeconds -= TrafficSamplePeriod;
            UpdateTrafficReadings();
        }
        Remaining -= Step;
    }
    DrawTravelers();
    DrawRegional();
    DrawTransit();
    UpdateCarLamps();
    bHadTravelers = !Drivers.IsEmpty() || !Walkers.IsEmpty() || NumTrains() > 0 || NumFreightShips() > 0 || !TransitServices.IsEmpty();
    if (Board->GetDowntownChoice()) Board->FinishDowntownTrial(TransitTotals);
}

float ACityMobility::GetRoadStopFraction(FIntPoint Road) const
{
    return FCityGrid::Contains(Road) ? RoadStopFractions[FCityStreets::TileIndex(Road)] : 0.0f;
}

void ACityMobility::UpdateTrafficReadings()
{
    for (int32 Index = 0; Index < RoadSamples.Num(); ++Index)
    {
        FRoadSample& Sample = RoadSamples[Index];
        const float StopFraction = Sample.VehicleSeconds > 0.0f ? Sample.StoppedSeconds / Sample.VehicleSeconds : 0.0f;
        RoadStopFractions[Index] = FMath::Lerp(RoadStopFractions[Index], StopFraction, 0.32f);
        Sample = FRoadSample();
    }
    if (bTrafficOverlayWasShown)
    {
        Board->UpdateTrafficOverlay(RoadStopFractions);
    }
}

ACityMobility::FStep ACityMobility::FTraveler::Ahead(double Distance, bool bStopBeforeCrosswalk) const
{
    FStep Result = Motion;
    while (Distance > UE_SMALL_NUMBER && Trip.Points.IsValidIndex(Result.NextPoint))
    {
        if (bStopBeforeCrosswalk && Result.NextPoint != Motion.NextPoint && Trip.Points[Result.NextPoint].bCrossing)
        {
            break;
        }
        const FVector Target = Trip.Points[Result.NextPoint].Position;
        const FVector Offset = Target - Result.At;
        const double Remaining = Offset.Size();
        if (Remaining > UE_SMALL_NUMBER)
        {
            Result.Heading = Offset / Remaining;
        }
        if (Distance < Remaining)
        {
            Result.At += Result.Heading * Distance;
            break;
        }
        Result.At = Target;
        Distance -= Remaining;
        ++Result.NextPoint;
    }
    return Result;
}

bool ACityMobility::FTraveler::IsCrossing() const
{
    return Trip.Points.IsValidIndex(Motion.NextPoint) && Trip.Points[Motion.NextPoint].bCrossing;
}

bool ACityMobility::FTraveler::IsAtCrosswalkEntrance() const
{
    return IsCrossing() && FlatDistanceSquared(Motion.At, Trip.Points[Motion.NextPoint - 1].Position) < 0.0001;
}

void ACityMobility::RebuildDestinations()
{
    const FCityGrid& Grid = Board->GetGrid();
    const auto IsInvalid = [&Grid](const FTraveler& Agent)
    {
        return (Agent.Visitor && !Grid.IsVisitorActive(Agent.Visitor->Id)) || !FCityStreets::IsValid(Grid, Agent.Trip);
    };
    const auto RemoveInvalid = [&](const FTraveler& Agent)
    {
        if (!IsInvalid(Agent)) return false;
        if (Agent.Freight) Board->CancelFreight(*Agent.Freight);
        if (Agent.Delivery) Board->ResolveLocalDelivery(*Agent.Delivery, false);
        if (Agent.Visitor) Board->CancelVisitor(*Agent.Visitor);
        return true;
    };
    Drivers.RemoveAll(RemoveInvalid);
    Walkers.RemoveAll(RemoveInvalid);
    for (TOptional<FRegionalMover>& Mover : RegionalFreight)
    {
        if (Mover && (!Grid.IsFreightRouteConnected(Mover->Order.Route) || Mover->Path.TrackTiles.ContainsByPredicate([&](FIntPoint Tile)
        {
            const FCityCell* Track = Grid.Find(Tile);
            return !Track || !Track->bRail;
        })))
        {
            Board->CancelFreight(Mover->Order);
            Mover.Reset();
        }
    }

    Districts.Reset();
    Districts.SetNum(Grid.NumRoadDistricts());
    ActiveDistricts.Reset();
    HomeCount = 0;

    for (int32 Index = 0; Index < FCityStreets::TileCount; ++Index)
    {
        const FIntPoint Lot = FCityStreets::TilePosition(Index);
        if (Grid.Find(Lot)->Use != ECityUse::Road)
        {
            RoadSamples[Index] = FRoadSample();
            RoadStopFractions[Index] = 0.0f;
        }
        FIntPoint Road;
        if (!FCityStreets::FindFrontage(Grid, Lot, Road))
        {
            continue;
        }
        FDistrict& District = Districts[Grid.RoadDistrict(Road)];
        switch (Grid.Find(Lot)->Use)
        {
        case ECityUse::Residential: District.Homes.Add(Lot); break;
        case ECityUse::Commercial:
            (Grid.Find(Lot)->IsOffice() ? District.Workplaces : District.Shops).Add(Lot);
            break;
        case ECityUse::Industrial: District.Workplaces.Add(Lot); break;
        default: break;
        }
    }
    for (int32 Index = 0; Index < Districts.Num(); ++Index)
    {
        const FDistrict& District = Districts[Index];
        if (!District.Homes.IsEmpty() && (!District.Shops.IsEmpty() || !District.Workplaces.IsEmpty()))
        {
            ActiveDistricts.Add(Index);
            HomeCount += District.Homes.Num();
        }
    }
    if (ActiveDistricts.IsEmpty())
    {
        RoadSamples.Init(FRoadSample(), FCityStreets::TileCount);
        RoadStopFractions.Init(0.0f, FCityStreets::TileCount);
    }
}

void ACityMobility::TryDepart(bool bWalker, double SignalTime)
{
    const auto Commutes = Board->GetGrid().GetTransitCommutes();
    if (!bWalker && !Commutes.IsEmpty() && Random.RandRange(0, 2) == 0)
    {
        const auto& Job = Commutes[Random.RandRange(0, Commutes.Num() - 1)];
        if (TryBookTransit(Job.Key, Job.Value)) return;
    }
    TArray<FTraveler>& Fleet = bWalker ? Walkers : Drivers;
    const int32 Limit = bWalker ? FMath::Min(3 * HomeCount, 42) : FMath::Min(2 * HomeCount, 28);
    if (ActiveDistricts.IsEmpty() || Fleet.Num() >= Limit)
    {
        return;
    }
    for (int32 Attempt = 0; Attempt < 10; ++Attempt)
    {
        const FDistrict& District = Districts[ActiveDistricts[Random.RandRange(0, ActiveDistricts.Num() - 1)]];
        const bool bGoShopping = District.Workplaces.IsEmpty() || (!District.Shops.IsEmpty() && Random.RandRange(0, 1) == 0);
        const TArray<FIntPoint>& Places = bGoShopping ? District.Shops : District.Workplaces;
        FIntPoint Start = District.Homes[Random.RandRange(0, District.Homes.Num() - 1)];
        FIntPoint End = Places[Random.RandRange(0, Places.Num() - 1)];
        if (Random.RandRange(0, 2) == 0)
        {
            Swap(Start, End);
        }
        if (!bWalker && TryBookTransit(Start, End)) return;
        FTraveler Agent;
        if (!FCityStreets::BuildTrip(Board->GetGrid(), Start, End, bWalker, Agent.Trip, RoadStopFractions))
        {
            continue;
        }
        const FVector At = Agent.Trip.Points[0].Position;
        if (RailBlocksRoad(FCityGrid::CellAt(At))) continue;
        if (!bWalker && BusBlocksRoad(At, (Agent.Trip.Points[1].Position - At).GetSafeNormal(), 51.0)) continue;
        const double Space = bWalker ? WalkerSpacing : CarSpacing;
        const bool bOccupied = Fleet.ContainsByPredicate([&](const FTraveler& Other)
        {
            return FlatDistanceSquared(At, Other.Motion.At) < FMath::Square(Other.Freight ? FreightSpacing : Space);
        });
        if (bOccupied)
        {
            continue;
        }
        Agent.Motion = {At, (Agent.Trip.Points[1].Position - At).GetSafeNormal(), 1};
        if (!bWalker)
        {
            const FIntPoint Tile = FCityGrid::CellAt(At);
            const FCityCell* Cell = Board->GetGrid().Find(Tile);
            if (Cell && Cell->bTrafficSignal
                && (!CanEnterSignal(Tile, FMath::Abs(Agent.Motion.Heading.X) > 0.5, SignalTime)
                    || Drivers.ContainsByPredicate([Tile](const FTraveler& Driver)
                        { return FCityGrid::CellAt(Driver.Motion.At) == Tile; })))
            {
                continue;
            }
        }
        Agent.Variant = Random.RandRange(0, (bWalker ? WalkerVariants : CarVariants) - 1);
        Agent.Speed = bWalker ? Random.FRandRange(43.0f, 57.0f) : Random.FRandRange(118.0f, 155.0f);
        Agent.Stride = Random.FRandRange(0.0f, 24.0f);
        Fleet.Add(MoveTemp(Agent));
        if (!bWalker) ++TransitTotals.CarsStarted;
        return;
    }
}

void ACityMobility::TryDepartFreight(bool bInbound, double SignalTime)
{
    const FCityGrid& Grid = Board->GetGrid();
    FCityFreightOrder Order;
    if (!Grid.QuoteFreight(bInbound, Order)) return;
    FTraveler Driver;
    if (!FCityStreets::BuildFreightTrip(Grid, Order, Driver.Trip, RoadStopFractions)) return;
    const FVector At = Driver.Trip.Points[0].Position;
    Driver.Motion = {At, (Driver.Trip.Points[1].Position - At).GetSafeNormal(), 1};
    if (Drivers.ContainsByPredicate([At](const FTraveler& Other)
        { return FlatDistanceSquared(At, Other.Motion.At) < FMath::Square(FreightSpacing); })) return;
    const FIntPoint Tile = FCityGrid::CellAt(At);
    const FCityCell* Cell = Grid.Find(Tile);
    if (Cell && Cell->bRail && RailBlocksRoad(Tile)) return;
    if (Cell && Cell->bTrafficSignal && !CanEnterSignal(Tile, FMath::Abs(Driver.Motion.Heading.X) > 0.5, SignalTime)) return;
    if (!Board->DispatchFreight(Order)) return;
    Driver.Speed = 115.0;
    Driver.Freight = Order;
    Drivers.Add(MoveTemp(Driver));
}

void ACityMobility::TryDepartRegional(ECityFreightMode Mode)
{
    const int32 Index = static_cast<int32>(Mode) - 1;
    if (RegionalFreight[Index]) return;
    const FCityGrid& Grid = Board->GetGrid();
    FRegionalMover Mover;
    if (!Grid.QuoteFreight(RegionalInboundNext[Index], Mover.Order, Mode)
        && !Grid.QuoteFreight(!RegionalInboundNext[Index], Mover.Order, Mode)) return;
    if (!FCityFreightRoutes::Build(Grid, Mover.Order, Mover.Path) || PassengerUsesTracks(Mover.Path.TrackTiles)
        || !Board->DispatchFreight(Mover.Order)) return;
    RegionalInboundNext[Index] = !Mover.Order.bInbound;
    RegionalFreight[Index] = MoveTemp(Mover);
}

void ACityMobility::TryDepartDelivery(double SignalTime)
{
    const FCityGrid& Grid = Board->GetGrid();
    FCityLocalDelivery Delivery;
    if (!Grid.QuoteLocalDelivery(Delivery)) return;
    FTraveler Driver;
    // Businesses sharing a street tile can transfer a small order on foot.
    const bool bCarryOnFoot = !FCityStreets::BuildTrip(Grid, Delivery.Factory, Delivery.Shop, false, Driver.Trip, RoadStopFractions);
    if (bCarryOnFoot && !FCityStreets::BuildTrip(Grid, Delivery.Factory, Delivery.Shop, true, Driver.Trip)) return;
    if (Driver.Trip.Points.Num() < 2) return;
    const FVector At = Driver.Trip.Points[0].Position;
    Driver.Motion = {At, (Driver.Trip.Points[1].Position - At).GetSafeNormal(), 1};
    TArray<FTraveler>& Fleet = bCarryOnFoot ? Walkers : Drivers;
    const double Spacing = bCarryOnFoot ? 25.0 : FreightSpacing;
    if (Fleet.ContainsByPredicate([At, Spacing](const FTraveler& Other)
        { return FlatDistanceSquared(At, Other.Motion.At) < FMath::Square(Spacing); })) return;
    const FIntPoint Tile = FCityGrid::CellAt(At);
    const FCityCell* Cell = Grid.Find(Tile);
    if (!bCarryOnFoot && Cell && Cell->bRail && RailBlocksRoad(Tile)) return;
    if (!bCarryOnFoot && Cell && Cell->bTrafficSignal && !CanEnterSignal(Tile, FMath::Abs(Driver.Motion.Heading.X) > 0.5, SignalTime)) return;
    if (bCarryOnFoot) Delivery.Goods = FMath::Min(Delivery.Goods, 3);
    Board->DispatchLocalDelivery(Delivery);
    Driver.Speed = bCarryOnFoot ? 42.0 : 112.0;
    Driver.Variant = bCarryOnFoot ? 0 : Grid.Find(Delivery.Factory)->Development == ECityDevelopment::MillbankFoods ? DeliveryMesh : 1;
    Driver.Delivery = Delivery;
    Fleet.Add(MoveTemp(Driver));
}

bool ACityMobility::RailBlocksRoad(FIntPoint Tile) const
{
    if (PassengerBlocksRoad(Tile)) return true;
    if (!RegionalFreight[0]) return false;
    const FRegionalMover& Train = *RegionalFreight[0];
    const double Tail = Train.Distance - FCityFreightRoutes::RailcarSpacing * RailcarCount - 42.0;
    for (double Distance = Tail; Distance <= Train.Distance + 115.0; Distance += 38.0)
    {
        if (!Train.Order.bInbound && Distance < 0.0) continue;
        if (FCityGrid::CellAt(Train.Path.Pose(Distance).GetLocation()) == Tile) return true;
    }
    return false;
}

void ACityMobility::AdvanceRegional(float Seconds)
{
    for (TOptional<FRegionalMover>& Active : RegionalFreight)
    {
        if (!Active) continue;
        FRegionalMover& Mover = *Active;
        if (Mover.bDelivered)
        {
            Mover.Dwell -= Seconds;
            if (Mover.Dwell <= 0.0f) Active.Reset();
            continue;
        }
        const bool bRail = Mover.Order.Route.Mode == ECityFreightMode::Rail;
        const double End = Mover.Path.Length() + (bRail && !Mover.Order.bInbound ? FCityFreightRoutes::RailcarSpacing * RailcarCount : 0.0);
        const double Proposed = FMath::Min(End, Mover.Distance + Seconds * (bRail ? 170.0 : 174.0));
        if (bRail)
        {
            const FIntPoint Crossing = FCityGrid::CellAt(Mover.Path.Pose(Proposed + 49.0).GetLocation());
            if (RoadUsersInCrossing(Crossing)) continue;
        }
        Mover.Distance = Proposed;
        if (Proposed >= End)
        {
            Mover.bDelivered = Board->CompleteFreight(Mover.Order);
            Mover.Dwell = 1.15f;
            if (!Mover.bDelivered || !Mover.Order.bInbound) Active.Reset();
        }
    }
}

void ACityMobility::DrawRegional()
{
    TArray<FTransform> Engine, Cars, Ships, SteamEngine;
    if (RegionalFreight[0])
    {
        const FRegionalMover& Train = *RegionalFreight[0];
        const FTransform Pose = Train.Path.Pose(Train.Distance);
        if (Board && Board->GetGrid().GetEra() == ECityEra::Industrial)
        {
            SteamEngine.Emplace(Pose.GetRotation() * FRotator(0, 90, 0).Quaternion(), Pose.GetLocation(), FVector(.79));
        }
        else Engine.Add(Pose);
        for (int32 Car = 1; Car <= RailcarCount; ++Car)
        {
            const double Position = Train.Distance - Car * FCityFreightRoutes::RailcarSpacing;
            if (Position >= 0 || Train.Order.bInbound) Cars.Add(Train.Path.Pose(Position));
        }
    }
    if (RegionalFreight[1])
    {
        const FRegionalMover& Ship = *RegionalFreight[1];
        Ships.Add(Ship.Path.Pose(Ship.Distance));
    }
    SetInstances(*RegionalVisuals[0], Engine);
    SetInstances(*RegionalVisuals[1], Cars);
    SetInstances(*RegionalVisuals[2], Ships);
    SetInstances(*RegionalVisuals[3], SteamEngine);
}

void ACityMobility::AdvanceWalkers(float Seconds, double SignalTime)
{
    for (FTraveler& Walker : Walkers)
    {
        const FStep Candidate = Walker.Ahead(Walker.Speed * Seconds, true);
        const FIntPoint CurrentTile = FCityGrid::CellAt(Walker.Motion.At);
        const FIntPoint ProposedTile = FCityGrid::CellAt(Candidate.At);
        const FCityCell* Track = Board->GetGrid().Find(ProposedTile);
        if (CurrentTile != ProposedTile && Track && Track->bRail && RailBlocksRoad(ProposedTile)) continue;
        const bool bPersonAhead = Walkers.ContainsByPredicate([&](const FTraveler& Other)
        {
            if (&Walker == &Other || FVector::DotProduct(Walker.Motion.Heading, Other.Motion.Heading) < 0.8)
            {
                return false;
            }
            const FVector Offset = Other.Motion.At - Walker.Motion.At;
            const double Ahead = FVector::DotProduct(Offset, Walker.Motion.Heading);
            return Ahead > 0 && Ahead < WalkerSpacing
                && (Offset - Ahead * Walker.Motion.Heading).SizeSquared() < FMath::Square(5.0);
        });
        if (bPersonAhead)
        {
            continue;
        }
        if (Walker.IsAtCrosswalkEntrance())
        {
            const FVector Start = Walker.Trip.Points[Walker.Motion.NextPoint - 1].Position;
            const FIntPoint Junction = FCityGrid::CellAt(Start);
            const FCityCell* Cell = Board->GetGrid().Find(Junction);
            if (Cell && Cell->bTrafficSignal
                && (!FCityStreets::SignalTiming(Junction, SignalTime).AllowsWalking()
                    || Drivers.ContainsByPredicate([Junction](const FTraveler& Driver)
                        { return FCityGrid::CellAt(Driver.Motion.At) == Junction; })))
            {
                continue;
            }
            // Let a vehicle already on the paint clear the crossing before the next walker enters.
            const FVector End = Walker.Trip.Points[Walker.Motion.NextPoint].Position;
            const bool bOccupied = Drivers.ContainsByPredicate([&](const FTraveler& Driver)
            {
                return FMath::PointDistToSegment(Driver.Motion.At, Start, End) < 18.0;
            });
            if (bOccupied)
            {
                continue;
            }
        }
        Walker.Stride += FVector::Distance(Candidate.At, Walker.Motion.At);
        Walker.Motion = Candidate;
    }
    Walkers.RemoveAll([this](const FTraveler& Agent)
    {
        if (Agent.Motion.NextPoint < Agent.Trip.Points.Num()) return false;
        if (Agent.Delivery) Board->ResolveLocalDelivery(*Agent.Delivery, true);
        if (Agent.Visitor) FinishVisitorLeg(*Agent.Visitor);
        return true;
    });
}

bool ACityMobility::CanEnterSignal(FIntPoint Junction, bool bAlongX, double SignalTime) const
{
    return FCityStreets::SignalTiming(Junction, SignalTime).AllowsCars(bAlongX)
        && !Walkers.ContainsByPredicate([Junction](const FTraveler& Walker)
            { return FCityGrid::CellAt(Walker.Motion.At) == Junction && Walker.IsCrossing() && !Walker.IsAtCrosswalkEntrance(); });
}

bool ACityMobility::MustWait(const FTraveler& Driver, const FStep& Candidate, double SignalTime) const
{
    const FVector At = Driver.Motion.At;
    const FVector Heading = Driver.Motion.Heading;
    const FIntPoint Tile = FCityGrid::CellAt(At);
    const FIntPoint NextTile = FCityGrid::CellAt(Candidate.At);
    const FCityCell* NextCell = Board->GetGrid().Find(NextTile);
    if (Tile != NextTile && NextCell && NextCell->bRail && RailBlocksRoad(NextTile))
    {
        return true;
    }
    if (Tile != NextTile && NextCell && NextCell->bTrafficSignal
        && !CanEnterSignal(NextTile, Tile.X != NextTile.X, SignalTime))
    {
        return true;
    }
    const bool bEnteringJunction = Tile != NextTile && FCityStreets::HasCrosswalk(FCityStreets::RoadMask(Board->GetGrid(), NextTile));
    for (const FTraveler& Other : Drivers)
    {
        if (&Driver == &Other)
        {
            continue;
        }
        const FVector Offset = Other.Motion.At - At;
        const double Ahead = FVector::DotProduct(Offset, Heading);
        const double HeadingAgreement = FVector::DotProduct(Heading, Other.Motion.Heading);
        const double Spacing = Driver.Freight || Other.Freight || Driver.Delivery || Other.Delivery ? FreightSpacing : CarSpacing;
        if (HeadingAgreement > 0.7 && Ahead > 0 && Ahead < Spacing
            && (Offset - Ahead * Heading).SizeSquared() < FMath::Square(17.0))
        {
            return true;
        }
        if (bEnteringJunction && HeadingAgreement < 0.7 && FCityGrid::CellAt(Other.Motion.At) == NextTile)
        {
            return true;
        }
    }

    if (BusBlocksRoad(At, Heading, Driver.Freight ? 79.0 : 65.0)) return true;

    const FVector StopAhead = Driver.Ahead(44.0).At;
    for (const FTraveler& Walker : Walkers)
    {
        if (Walker.IsCrossing() && FVector::DotProduct(Walker.Motion.At - At, Heading) >= -1.0
            && FMath::PointDistToSegment(Walker.Motion.At, At, StopAhead) < 18.0)
        {
            const FCityCell* WalkCell = Board->GetGrid().Find(FCityGrid::CellAt(Walker.Motion.At));
            if (WalkCell && WalkCell->bTrafficSignal && Walker.IsAtCrosswalkEntrance())
            {
                continue;
            }
            return true;
        }
    }
    return false;
}

void ACityMobility::AdvanceDrivers(float Seconds, double SignalTime)
{
    const float TravelSeconds = Seconds * Board->GetGrid().GetDrivingSpeedFactor();
    for (FTraveler& Driver : Drivers)
    {
        const FStep Candidate = Driver.Ahead(Driver.Speed * TravelSeconds);
        const bool bWaiting = MustWait(Driver, Candidate, SignalTime);
        const FIntPoint Tile = FCityGrid::CellAt(Driver.Motion.At);
        if (FCityGrid::Contains(Tile))
        {
            FRoadSample& Sample = RoadSamples[FCityStreets::TileIndex(Tile)];
            Sample.VehicleSeconds += Seconds;
            Sample.StoppedSeconds += bWaiting ? Seconds : 0.0f;
        }
        Driver.Brake = FMath::FInterpTo(Driver.Brake, bWaiting ? 1.0f : 0.0f, Seconds, bWaiting ? 16.0f : 8.0f);
        if (!bWaiting)
        {
            Driver.Stride += FVector::Distance(Candidate.At, Driver.Motion.At);
            Driver.Motion = Candidate;
        }
    }
    Drivers.RemoveAll([this](const FTraveler& Agent)
    {
        if (Agent.Motion.NextPoint < Agent.Trip.Points.Num()) return false;
        if (Agent.Freight) Board->CompleteFreight(*Agent.Freight);
        if (Agent.Delivery) Board->ResolveLocalDelivery(*Agent.Delivery, true);
        if (Agent.Visitor) FinishVisitorLeg(*Agent.Visitor);
        return true;
    });
}

void ACityMobility::DrawTravelers()
{
    const bool bIndustrial = Board && Board->GetGrid().GetEra() == ECityEra::Industrial;
    TArray<FTransform> PeriodPoses[48];
    TArray<FTransform> Transforms[DeliveryMesh + 1];
    TArray<float> LampData[DeliveryMesh + 1];
    TArray<FTransform> Satchels;
    for (const FTraveler& Driver : Drivers)
    {
        if (bIndustrial)
        {
            const int32 Base = Driver.Freight || Driver.Delivery ? 32 : Driver.Variant == 2 ? 24 : 8;
            const int32 Pose = Base + (FMath::FloorToInt(Driver.Stride / 5.0) % 8);
            PeriodPoses[Pose].Emplace(Driver.Motion.Heading.Rotation() + FRotator(0,-90,0), Driver.Motion.At, FVector(.65));
            continue;
        }
        const int32 Variant = Driver.Freight ? (Driver.Freight->bInbound ? InboundMesh : OutboundMesh) : Driver.Variant;
        Transforms[Variant].Emplace(Driver.Motion.Heading.Rotation(), Driver.Motion.At);
        // The front and rear materials read custom data slots zero and one, respectively.
        LampData[Variant].Add(1.0f);
        LampData[Variant].Add(0.55f + 1.45f * Driver.Brake);
    }
    for (const FTraveler& Walker : Walkers)
    {
        const FRotator Facing = Walker.Motion.Heading.Rotation();
        if (bIndustrial || (Walker.Variant == 1 && !Walker.Visitor && Walker.Trip.Points.Num()%2 == 1))
        {
            const int32 Base = bIndustrial ? (Walker.Variant ? 16 : 0) : 40;
            const int32 Pose = Base + FMath::FloorToInt(Walker.Stride / 2.7) % 8;
            PeriodPoses[Pose].Emplace(Facing + FRotator(0,-90,0), Walker.Motion.At, FVector(.48));
            continue;
        }
        const FVector Right = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);
        const double Swing = FMath::Sin(Walker.Stride * (UE_TWO_PI / 28.0));
        const FVector Body = Walker.Motion.At + FVector(0, 0, FMath::Abs(Swing) * 0.85);
        Transforms[CarVariants + Walker.Variant].Emplace(Facing, Body);
        if (Walker.Visitor) Satchels.Emplace(Facing, Body - Facing.Vector() * 5.0 + FVector(0, 0, 10.0));
        for (const double Side : {-1.0, 1.0})
        {
            Transforms[LegMesh].Emplace(FRotator(Swing * Side * 24.0, Facing.Yaw, 0.0),
                Body + Right * (Side * 2.3) + FVector(0, 0, 10.0));
        }
    }
    for (const FTransitService& Service : TransitServices)
    {
        if (bIndustrial && !Service.Plan.Line.bRail)
        {
            const FTransform Bus = Service.Pose();
            const int32 Frame = FMath::FloorToInt(Service.Distance/5.0)%8;
            PeriodPoses[24+Frame].Emplace(Bus.GetRotation()*FRotator(0,-90,0).Quaternion(),Bus.GetLocation(),FVector(.8));
        }
        for (const FTransitRider& Rider : Service.Riders)
        {
            if (Rider.Stage == ERiderStage::Ride) continue;
            const FTraveler& Person = Rider.Walking;
            const FRotator Facing = Person.Motion.Heading.Rotation();
            if (bIndustrial)
            {
                const int Pose = (Person.Variant ? 16 : 0) + FMath::FloorToInt(Person.Stride/2.7)%8;
                PeriodPoses[Pose].Emplace(Facing+FRotator(0,-90,0),Person.Motion.At,FVector(.48));
                continue;
            }
            const FVector Right = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);
            const double Swing = FMath::Sin(Person.Stride * (UE_TWO_PI / 28.0));
            const FVector Body = Person.Motion.At + FVector(0, 0, FMath::Abs(Swing) * 0.85);
            Transforms[CarVariants + Person.Variant].Emplace(Facing, Body);
            for (const double Side : {-1.0, 1.0})
            {
                Transforms[LegMesh].Emplace(FRotator(Swing * Side * 24.0, Facing.Yaw, 0.0),
                    Body + Right * (Side * 2.3) + FVector(0, 0, 10.0));
            }
        }
    }
    for (int32 Index = 0; Index < Visuals.Num(); ++Index)
    {
        SetInstances(*Visuals[Index], Transforms[Index]);
        if (IsVehicleMesh(Index) && !LampData[Index].IsEmpty())
        {
            Visuals[Index]->SetCustomData(0, Transforms[Index].Num() - 1, LampData[Index], false);
        }
    }
    SetInstances(*VisitorSatchels, Satchels);
    for (int32 Index = 0; Index < IndustrialStreetPoses.Num(); ++Index)
        SetInstances(*IndustrialStreetPoses[Index], PeriodPoses[Index]);
}

void ACityMobility::UpdateCarLamps()
{
    const float Night = Board->GetClock().NightBlend();
    if (!FMath::IsNearlyEqual(Night, LastLampBlend, 0.002f))
    {
        LastLampBlend = Night;
        for (UMaterialInstanceDynamic* Material : FrontLamps)
        {
            Material->SetScalarParameterValue(TEXT("NightGlow"), 3.1f * Night);
        }
        for (UMaterialInstanceDynamic* Material : RearLamps)
        {
            Material->SetScalarParameterValue(TEXT("NightGlow"), 2.15f * Night);
        }
    }

    TArray<const FTraveler*, TInlineAllocator<28>> Nearby;
    const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (Night > 0.02f && Controller && Board->GetGrid().GetEra() >= ECityEra::Modern)
    {
        FVector ViewLocation;
        FRotator View;
        Controller->GetPlayerViewPoint(ViewLocation, View);
        const FVector Forward = View.Vector();
        const FVector Focus = ViewLocation - Forward * (ViewLocation.Z / FMath::Min(Forward.Z, -0.1));
        for (const FTraveler& Driver : Drivers)
        {
            if (FlatDistanceSquared(Driver.Motion.At, Focus) < FMath::Square(7600.0))
            {
                Nearby.Add(&Driver);
            }
        }
        Nearby.Sort([&Focus](const FTraveler& A, const FTraveler& B)
        {
            return FlatDistanceSquared(A.Motion.At, Focus) < FlatDistanceSquared(B.Motion.At, Focus);
        });
    }

    const int32 Beams = FMath::Min(Nearby.Num(), BeamLimit);
    while (HeadlightBeams.Num() < Beams)
    {
        USpotLightComponent* Beam = NewObject<USpotLightComponent>(this);
        Beam->SetupAttachment(GetRootComponent());
        Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetCastShadows(false);
        Beam->SetUseInverseSquaredFalloff(false);
        Beam->SetLightFalloffExponent(2.6f);
        Beam->SetAttenuationRadius(112.0f);
        Beam->SetInnerConeAngle(15.0f);
        Beam->SetOuterConeAngle(33.0f);
        Beam->SetLightColor(FLinearColor(1.0f, 0.93f, 0.80f));
        Beam->SetVisibility(false);
        Beam->RegisterComponent();
        HeadlightBeams.Add(Beam);
    }
    for (int32 Index = 0; Index < HeadlightBeams.Num(); ++Index)
    {
        USpotLightComponent* Beam = HeadlightBeams[Index];
        if (Index < Beams)
        {
            const FStep& Motion = Nearby[Index]->Motion;
            const bool bFreight = Nearby[Index]->Freight.IsSet();
            const FVector Source = Motion.At + Motion.Heading * (bFreight ? 31.0 : 19.0) + FVector(0, 0, bFreight ? 13.9 : 8.1);
            Beam->SetRelativeLocationAndRotation(Source, FRotator(-13.0, Motion.Heading.Rotation().Yaw, 0.0));
            Beam->SetIntensity(9.0f * Night);
        }
        Beam->SetVisibility(Index < Beams);
    }
}
