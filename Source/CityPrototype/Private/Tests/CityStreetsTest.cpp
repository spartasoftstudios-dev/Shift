#if WITH_DEV_AUTOMATION_TESTS

#include "CityStreets.h"
#include "CityBoard.h"
#include "CityMobility.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityStreetRoutesTest, "CityPrototype.Traffic.StreetRoutes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityStreetRoutesTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint House(9, 9);
    const FIntPoint Shop(13, 11);
    const FIntPoint Factory(12, 12);
    const FIntPoint Junction(11, 10);
    Grid.Apply({7, 10}, ECityTool::Plant);
    Grid.Apply({15, 10}, ECityTool::Pump);
    for (int32 X = 8; X <= 14; ++X)
    {
        Grid.Apply({X, 10}, ECityTool::Road);
        Grid.Apply({X, 10}, ECityTool::Line);
        Grid.Apply({X, 10}, ECityTool::Pipe);
    }
    for (int32 Y = 11; Y <= 12; ++Y)
    {
        Grid.Apply({11, Y}, ECityTool::Road);
        Grid.Apply({11, Y}, ECityTool::Line);
        Grid.Apply({11, Y}, ECityTool::Pipe);
    }
    Grid.Apply(House, ECityTool::Residential);
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.Apply(Factory, ECityTool::Industrial);
    Grid.RefreshNetworks();

    FCityStreetTrip East;
    TestFalse(TEXT("Unfinished lots cannot start trips"), FCityStreets::BuildTrip(Grid, House, Shop, false, East));
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceConstruction(8.0f);

    if (!TestTrue(TEXT("Cars can drive from home to a connected shop"), FCityStreets::BuildTrip(Grid, House, Shop, false, East)))
    {
        return false;
    }
    FCityStreetTrip West;
    if (!TestTrue(TEXT("The return trip is connected"), FCityStreets::BuildTrip(Grid, Shop, House, false, West)))
    {
        return false;
    }
    const double StreetCenterY = FCityGrid::Center({9, 10}).Y;
    TestEqual(TEXT("The outbound car starts in the right-hand lane"), East.Points[0].Position.Y,
        StreetCenterY + FCityStreets::LaneOffset);
    TestEqual(TEXT("Opposing traffic starts in the opposite lane"), West.Points[0].Position.Y,
        StreetCenterY - FCityStreets::LaneOffset);
    TestTrue(TEXT("A cable under a street does not invalidate driving"), FCityStreets::IsValid(Grid, East));

    FCityStreetTrip Commute;
    if (TestTrue(TEXT("Cars can turn at the junction to reach the factory"),
        FCityStreets::BuildTrip(Grid, House, Factory, false, Commute)))
    {
        TestTrue(TEXT("Turning geometry includes intermediate curve samples"), Commute.Points.Num() > Commute.RoadMasks.Num());
        for (const FCityStreetPoint& Point : Commute.Points)
        {
            TestTrue(TEXT("Driving waypoints remain on the road grid"),
                Grid.Find(FCityGrid::CellAt(Point.Position))->Use == ECityUse::Road);
        }
    }

    FCityStreetTrip Walk;
    if (!TestTrue(TEXT("People can walk from a house to a shop on the opposite side"),
        FCityStreets::BuildTrip(Grid, House, Shop, true, Walk)))
    {
        return false;
    }
    TestTrue(TEXT("The route uses a marked crossing"), Walk.Points.ContainsByPredicate(
        [](const FCityStreetPoint& Point) { return Point.bCrossing; }));
    TestTrue(TEXT("A walk starts on the building lot and ends on the destination lot"),
        FCityGrid::CellAt(Walk.Points[0].Position) == House && FCityGrid::CellAt(Walk.Points.Last().Position) == Shop);
    TestTrue(TEXT("The factory can also be reached on foot"), FCityStreets::BuildTrip(Grid, House, Factory, true, Commute));

    Grid.Apply(Junction, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestFalse(TEXT("Bulldozing a street invalidates its active driving route"), FCityStreets::IsValid(Grid, East));
    TestFalse(TEXT("Bulldozing a street invalidates its active sidewalk route"), FCityStreets::IsValid(Grid, Walk));
    TestFalse(TEXT("Cars cannot cross disconnected road tiles"), FCityStreets::BuildTrip(Grid, House, Shop, false, East));
    TestFalse(TEXT("Pedestrians cannot teleport across a gap"), FCityStreets::BuildTrip(Grid, House, Shop, true, Walk));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCitySignalTest, "CityPrototype.Traffic.Signals",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCitySignalTest::RunTest(const FString& Parameters)
{
    const FIntPoint Junction(11, 10);
    const FIntPoint Branch(11, 11);
    FCityGrid Grid;
    for (int32 X = 8; X <= 15; ++X)
    {
        Grid.Apply({X, 10}, ECityTool::Road);
    }
    TestFalse(TEXT("A straight road cannot take a signal"), Grid.CanApply(Junction, ECityTool::Signal));
    Grid.Apply(Branch, ECityTool::Road);
    Grid.Apply(Junction, ECityTool::Line);
    Grid.Apply(Junction, ECityTool::Pipe);
    Grid.RefreshNetworks();
    const int32 Cash = Grid.GetCash();
    const int32 Upkeep = Grid.GetUpkeep();
    TestTrue(TEXT("A three-way junction takes a signal"), Grid.Apply(Junction, ECityTool::Signal));
    Grid.RefreshNetworks();
    TestEqual(TEXT("Install charges the treasury once"), Grid.GetCash(), Cash - FCityGrid::Cost(ECityTool::Signal));
    TestEqual(TEXT("A signal adds fixed monthly upkeep"), Grid.GetUpkeep(), Upkeep + FCityGrid::SignalUpkeep);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("The monthly settlement includes signal upkeep"), Grid.GetCash(), Cash - FCityGrid::Cost(ECityTool::Signal) - Grid.GetUpkeep());

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    Save->City.Cash = -10;
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize a city with signals"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Loaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Reloaded;
    if (!TestNotNull(TEXT("Deserialize the save"), Loaded) || !TestTrue(TEXT("Restore the city"), Reloaded.Restore(Loaded->City)))
    {
        return false;
    }
    const FCityCell& Road = *Reloaded.Find(Junction);
    TestTrue(TEXT("The saved junction keeps its signal and buried utilities"), Road.bTrafficSignal && Road.bLine && Road.bPipe);
    TestTrue(TEXT("Removal works with a negative treasury"), Reloaded.Apply(Junction, ECityTool::Signal));
    Reloaded.RefreshNetworks();
    TestEqual(TEXT("Removal is free"), Reloaded.GetCash(), -10);
    TestEqual(TEXT("Removal drops monthly upkeep"), Reloaded.GetUpkeep(), Upkeep);
    TestFalse(TEXT("The city cannot purchase a signal while over budget"), Reloaded.Apply(Junction, ECityTool::Signal));
    Grid.Apply(Branch, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestFalse(TEXT("A signal is removed when the junction loses its third arm"), Grid.Find(Junction)->bTrafficSignal);

    const auto Timing = [](double Seconds) { return FCityStreets::SignalTiming(FIntPoint::ZeroValue, Seconds); };
    TestTrue(TEXT("East-west green admits east-west cars only"), Timing(1).AllowsCars(true) && !Timing(1).AllowsCars(false) && !Timing(1).AllowsWalking());
    TestTrue(TEXT("North-south green admits north-south cars only"), !Timing(8).AllowsCars(true) && Timing(8).AllowsCars(false) && !Timing(8).AllowsWalking());
    TestTrue(TEXT("Amber stops new traffic from entering"), Timing(5).Phase == ECitySignalPhase::EastWestAmber
        && !Timing(5).AllowsCars(true) && !Timing(5).AllowsCars(false) && !Timing(5).AllowsWalking());
    TestTrue(TEXT("The protected phase admits pedestrians only"), Timing(14).AllowsWalking() && !Timing(14).AllowsCars(true) && !Timing(14).AllowsCars(false));
    TestTrue(TEXT("Signals repeat after clearance"), Timing(19).Phase == ECitySignalPhase::EastWest);

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Create a signal test world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    ACityBoard* Board = World->SpawnActor<ACityBoard>();
    ACityMobility* Mobility = World->SpawnActor<ACityMobility>();
    if (!TestNotNull(TEXT("Spawn the board"), Board) || !TestNotNull(TEXT("Spawn the travelers"), Mobility))
    {
        return false;
    }
    Mobility->SetBoard(Board);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Road);
    Board->Paint(Branch, Branch, ECityTool::Road);
    Board->Paint({7, 10}, {7, 10}, ECityTool::Plant);
    Board->Paint({16, 10}, {16, 10}, ECityTool::Pump);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Line);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Pipe);
    Board->Paint({9, 9}, {9, 9}, ECityTool::Residential);
    Board->Paint({14, 11}, {14, 11}, ECityTool::Commercial);
    Board->Paint(Junction, Junction, ECityTool::Signal);
    AActor& BoardActor = *Board;
    Board->GetClock().SetSpeed(ECitySpeed::Quadruple);
    for (int32 Frame = 0; Frame < 36; ++Frame)
    {
        BoardActor.Tick(0.125f);
    }
    Board->GetClock().SetSpeed(ECitySpeed::Normal);

    const FVector Center = FCityGrid::Center(Junction);
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Mobility);
    bool bSawVehicle = false;
    bool bSawCrossing = false;
    bool bSharedJunction = false;
    bool bSawQueue = false;
    for (int32 Frame = 0; Frame < 400; ++Frame)
    {
        BoardActor.Tick(0.125f);
        Mobility->Tick(0.125f);
        bool bVehicleInside = false;
        bool bInsideCrosswalk = false;
        for (const UInstancedStaticMeshComponent* Mesh : Meshes)
        {
            const bool bCar = Mesh->GetName().StartsWith(TEXT("SM_Car_"));
            const bool bWalker = Mesh->GetFName() == TEXT("SM_Walker_Jacket") || Mesh->GetFName() == TEXT("SM_Walker_Coat");
            if (!bCar && !bWalker)
            {
                continue;
            }
            for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
            {
                FTransform Transform;
                if (!Mesh->GetInstanceTransform(Index, Transform))
                {
                    continue;
                }
                const FVector At = Transform.GetLocation();
                bVehicleInside |= bCar && FCityGrid::CellAt(At) == Junction;
                // The crosswalk interior excludes pedestrians following the sidewalks around its edges.
                const FVector Offset = At - Center;
                const double WalkOffset = FCityStreets::WalkOffset;
                bInsideCrosswalk |= bWalker && ((FMath::Abs(Offset.X) < WalkOffset - 10 && FMath::IsNearlyEqual(Offset.Y, WalkOffset, 2.0))
                    || (FMath::Abs(Offset.Y) < WalkOffset - 10 && FMath::IsNearlyEqual(FMath::Abs(Offset.X), WalkOffset, 2.0)));
            }
        }
        bSawVehicle |= bVehicleInside;
        bSawCrossing |= bInsideCrosswalk;
        bSharedJunction |= bVehicleInside && bInsideCrosswalk;
        bSawQueue |= Mobility->GetRoadStopFraction({10, 10}) > 0.1f || Mobility->GetRoadStopFraction({12, 10}) > 0.1f;
    }
    TestTrue(TEXT("Cars pass through the signalized junction"), bSawVehicle);
    TestTrue(TEXT("Signal queues appear in the traffic readings"), bSawQueue);
    TestTrue(TEXT("Pedestrians use the signalized crosswalk"), bSawCrossing);
    TestFalse(TEXT("Crossing pedestrians and cars have separate access to the junction"), bSharedJunction);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTravelersTest, "CityPrototype.Traffic.Travelers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityTravelersTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Create a standalone simulation world"), World))
    {
        return false;
    }
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    ACityBoard* Board = World->SpawnActor<ACityBoard>();
    ACityMobility* Mobility = World->SpawnActor<ACityMobility>();
    if (!TestNotNull(TEXT("Spawn the board"), Board) || !TestNotNull(TEXT("Spawn the travelers"), Mobility))
    {
        return false;
    }
    Mobility->SetBoard(Board);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Road);
    Board->Paint({7, 10}, {7, 10}, ECityTool::Plant);
    Board->Paint({16, 10}, {16, 10}, ECityTool::Pump);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Line);
    Board->Paint({8, 10}, {15, 10}, ECityTool::Pipe);
    Board->Paint({9, 9}, {9, 9}, ECityTool::Residential);
    Board->Paint({14, 11}, {14, 11}, ECityTool::Commercial);
    AActor& BoardActor = *Board;
    FCityClock& Clock = Board->GetClock();
    Clock.SetSpeed(ECitySpeed::Quadruple);
    for (int32 Frame = 0; Frame < 36; ++Frame)
    {
        BoardActor.Tick(0.125f);
    }
    Clock.SetSpeed(ECitySpeed::Normal);

    for (int32 Frame = 0; Frame < 10; ++Frame)
    {
        Mobility->Tick(0.1f);
    }
    TestTrue(TEXT("An actual board spawns moving cars"), Mobility->NumCars() > 0);
    TestTrue(TEXT("An actual board spawns walking people"), Mobility->NumWalkers() > 0);
    TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Mobility);
    UInstancedStaticMeshComponent* CarVisual = nullptr;
    UInstancedStaticMeshComponent* Legs = nullptr;
    for (UInstancedStaticMeshComponent* Mesh : Meshes)
    {
        if (!CarVisual && Mesh->GetName().StartsWith(TEXT("SM_Car_")) && Mesh->GetInstanceCount() > 0)
        {
            CarVisual = Mesh;
        }
        if (Mesh->GetFName() == TEXT("SM_Walker_Leg"))
        {
            Legs = Mesh;
        }
    }
    FTransform CarAfter, LegAfter;
    double NormalTravel = 0.0;
    const bool bHasVisuals = TestNotNull(TEXT("There is an instance for an imported car mesh"), CarVisual)
        && TestNotNull(TEXT("There are instances for animated walking legs"), Legs);
    if (bHasVisuals)
    {
        FTransform CarBefore, LegBefore;
        const bool bBefore = CarVisual->GetInstanceTransform(0, CarBefore) && Legs->GetInstanceTransform(0, LegBefore);
        Mobility->Tick(0.1f);
        const bool bAfter = CarVisual->GetInstanceTransform(0, CarAfter) && Legs->GetInstanceTransform(0, LegAfter);
        if (TestTrue(TEXT("Traffic and pedestrian instances are present on both ticks"), bBefore && bAfter))
        {
            TestFalse(TEXT("The car translates along the road between ticks"),
                CarBefore.GetLocation().Equals(CarAfter.GetLocation()));
            TestFalse(TEXT("The walking leg swings between ticks"), LegBefore.GetRotation().Equals(LegAfter.GetRotation()));
            NormalTravel = FVector::Distance(CarBefore.GetLocation(), CarAfter.GetLocation());
        }
    }

    const FIntPoint NewHome(10, 9);
    Board->Paint(NewHome, NewHome, ECityTool::Residential);
    const FCitySnapshot BeforePause = Board->GetGrid().Snapshot();
    Clock.SetSpeed(ECitySpeed::Half);
    Clock.TogglePause();
    for (int32 Frame = 0; Frame < 16; ++Frame)
    {
        BoardActor.Tick(0.125f);
        Mobility->Tick(0.125f);
    }
    TestEqual(TEXT("Pause freezes the monthly clock"), Board->GetGrid().Snapshot().MonthTime, BeforePause.MonthTime);
    TestEqual(TEXT("Pause freezes construction"), Board->GetGrid().Find(NewHome)->ConstructionSeconds, 0.0f);
    const auto CountTrafficMarks = [Board](const TCHAR* Prefix)
    {
        int32 Count = 0;
        for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (Mesh->GetName().StartsWith(Prefix))
            {
                Count += Mesh->GetInstanceCount();
            }
        }
        return Count;
    };
    Board->SetOverlay(ECityOverlay::Traffic);
    Mobility->Tick(0.1f);
    TestTrue(TEXT("Opening the Traffic layer shows the road network while paused"), CountTrafficMarks(TEXT("Traffic")) > 0);
    TArray<float> Stopped;
    Stopped.Init(0.0f, FCityStreets::TileCount);
    Stopped[FCityStreets::TileIndex({11, 10})] = 1.0f;
    Board->UpdateTrafficOverlay(Stopped);
    TestTrue(TEXT("A regularly stopped road is marked in the highest congestion band"), CountTrafficMarks(TEXT("Traffic5")) > 0);
    Board->SetOverlay(ECityOverlay::None);
    TestEqual(TEXT("Closing the Traffic layer clears its road marks"), CountTrafficMarks(TEXT("Traffic")), 0);
    if (bHasVisuals && NormalTravel > 0.0)
    {
        FTransform CarPaused, LegPaused;
        if (TestTrue(TEXT("The paused city keeps its travelers visible"),
            CarVisual->GetInstanceTransform(0, CarPaused) && Legs->GetInstanceTransform(0, LegPaused)))
        {
            TestTrue(TEXT("Pause freezes the car position and pedestrian gait"), CarPaused.Equals(CarAfter) && LegPaused.Equals(LegAfter));
        }
    }

    Clock.TogglePause();
    TestTrue(TEXT("Resuming restores the selected half speed"), Clock.GetSpeed() == ECitySpeed::Half);
    Mobility->Tick(0.1f);
    if (bHasVisuals && NormalTravel > 0.0)
    {
        FTransform CarAtHalfSpeed;
        if (TestTrue(TEXT("The same car can move at half speed"), CarVisual->GetInstanceTransform(0, CarAtHalfSpeed)))
        {
            TestTrue(TEXT("Half speed covers half the distance for the same real time"),
                FMath::IsNearlyEqual(FVector::Distance(CarAfter.GetLocation(), CarAtHalfSpeed.GetLocation()), NormalTravel * 0.5, 0.05));
        }
    }
    for (int32 Frame = 0; Frame < 8; ++Frame)
    {
        BoardActor.Tick(0.125f);
        Mobility->Tick(0.125f);
    }
    TestEqual(TEXT("One real second at half speed advances construction by half a second"),
        Board->GetGrid().Find(NewHome)->ConstructionSeconds, 0.5f);

    Clock.SetSpeed(ECitySpeed::Quadruple);
    for (int32 Frame = 0; Frame < 13; ++Frame)
    {
        BoardActor.Tick(0.125f);
        Mobility->Tick(0.125f);
    }
    TestTrue(TEXT("Fast-forward finishes the new construction"), Board->GetGrid().Find(NewHome)->bOccupied);
    TestEqual(TEXT("Fast-forward crosses the budget month boundary"), Board->GetGrid().GetMonth(), BeforePause.Month + 1);
    TestTrue(TEXT("The monthly settlement changes the treasury"), Board->GetGrid().GetCash() != BeforePause.Cash);

    Board->Paint({11, 10}, {11, 10}, ECityTool::Bulldoze);
    Mobility->Tick(0.1f);
    TestEqual(TEXT("A disconnected road clears the affected cars"), Mobility->NumCars(), 0);
    TestEqual(TEXT("A disconnected sidewalk clears the affected walkers"), Mobility->NumWalkers(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTrafficDetourTest, "CityPrototype.Traffic.CongestionDetours",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityTrafficDetourTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Home(9, 9), Shop(13, 9), Bottleneck(11, 10);
    Grid.Apply({7, 10}, ECityTool::Plant);
    Grid.Apply({15, 10}, ECityTool::Pump);
    for (int32 X = 8; X <= 14; ++X)
    {
        Grid.Apply({X, 10}, ECityTool::Road);
        Grid.Apply({X, 10}, ECityTool::Line);
        Grid.Apply({X, 10}, ECityTool::Pipe);
    }
    for (int32 X = 9; X <= 13; ++X)
    {
        Grid.Apply({X, 11}, ECityTool::Road);
    }
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceConstruction(8.0f);

    const auto UsesBottleneck = [Bottleneck](const FCityStreetTrip& Trip)
    {
        return Trip.RoadMasks.ContainsByPredicate([Bottleneck](const TPair<FIntPoint, uint8>& Road)
        {
            return Road.Key == Bottleneck;
        });
    };
    FCityStreetTrip Direct;
    TestTrue(TEXT("Clear roads use the shorter route"), FCityStreets::BuildTrip(Grid, Home, Shop, false, Direct)
        && UsesBottleneck(Direct));

    TArray<float> Delays;
    Delays.Init(0.0f, FCityStreets::TileCount);
    Delays[FCityStreets::TileIndex(Bottleneck)] = 1.0f;
    FCityStreetTrip Detour;
    if (TestTrue(TEXT("A car can still reach the shop when the direct road is backed up"),
        FCityStreets::BuildTrip(Grid, Home, Shop, false, Detour, Delays)))
    {
        TestTrue(TEXT("A heavy queue makes the bypass worth taking"),
            !UsesBottleneck(Detour) && Detour.RoadMasks.Num() > Direct.RoadMasks.Num());
        TestTrue(TEXT("The alternate route is a valid connected street trip"), FCityStreets::IsValid(Grid, Detour));
    }
    return true;
}

#endif
