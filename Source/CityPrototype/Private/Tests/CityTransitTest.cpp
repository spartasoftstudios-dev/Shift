#if WITH_DEV_AUTOMATION_TESTS

#include "CityTransit.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTransitGridTest, "CityPrototype.Grid.PublicTransport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityTransitGridTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint BusA(8, 11), BusB(14, 11), RailA(8, 12), RailB(14, 12);
    const FCityTransitLine Bus{false, BusA, BusB};
    const FCityTransitLine Train{true, RailA, RailB};
    for (int32 X = 7; X <= 15; ++X)
    {
        Grid.Apply({X, 11}, ECityTool::Road);
        Grid.Apply({X, 12}, ECityTool::RailTrack);
    }
    const FIntPoint CurbA(8, 10), IsolatedRoad(25, 24);
    Grid.Apply(IsolatedRoad, ECityTool::Road);
    Grid.RefreshNetworks();
    const int32 CashBeforeStop = Grid.GetCash();
    TestFalse(TEXT("An isolated road rejects a bus stop"), Grid.Apply(IsolatedRoad, ECityTool::BusStop));
    TestFalse(TEXT("Curbside placement cannot snap to an isolated road"), Grid.Apply({25, 25}, ECityTool::BusStop));
    TestEqual(TEXT("Rejected placement preserves cash"), Grid.GetCash(), CashBeforeStop);
    TestFalse(TEXT("Bus stops require a street"), Grid.Apply(RailA, ECityTool::BusStop));
    TestFalse(TEXT("Rail stations require rail"), Grid.Apply(BusB, ECityTool::PassengerStation));
    TestTrue(TEXT("The adjacent curb snaps to the connected road"),
        Grid.CanApply(CurbA, ECityTool::BusStop) && Grid.BusStopPlacementAt(CurbA) == BusA);
    TestTrue(TEXT("Two bus shelters and two platforms can be built"),
        Grid.Apply(CurbA, ECityTool::BusStop) && Grid.Apply(BusB, ECityTool::BusStop)
        && Grid.Apply(RailA, ECityTool::PassengerStation) && Grid.Apply(RailB, ECityTool::PassengerStation));
    TestTrue(TEXT("A snapped stop belongs to the road only"),
        Grid.HasTransitStop(BusA, false) && !Grid.HasTransitStop(CurbA, false) && !Grid.Apply(BusA, ECityTool::BusStop));
    TestTrue(TEXT("The player can publish one bus and one train line"), Grid.ToggleTransitLine(Bus) && Grid.ToggleTransitLine(Train));
    FCityTransitPlan Plan;
    TestTrue(TEXT("Trains run both ways along the connected track"), FCityTransitPlan::Build(Grid, Train, Plan)
        && Plan.Paths[0].TrackTiles.Contains(FIntPoint(11, 12)) && Plan.Paths[1].Length() > 1000);
    TestTrue(TEXT("Buses route both ways in street lanes"), FCityTransitPlan::Build(Grid, Bus, Plan)
        && Plan.RoadMasks.Num() == 7 && Plan.Paths[0].Length() > 1000 && Plan.Paths[1].Length() > 1000);
    Grid.Apply({7, 11}, ECityTool::Bulldoze);
    Grid.Apply({9, 11}, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Cutting the road suspends service and retains the stop and published route"),
        Grid.HasTransitStop(BusA, false) && Grid.GetTransitLines().Contains(Bus)
        && !Grid.HasConnectedBusRoad(BusA) && !FCityTransitPlan::Build(Grid, Bus, Plan));
    Grid.Apply({7, 11}, ECityTool::Road);
    Grid.Apply({9, 11}, ECityTool::Road);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Reconnecting the road restores bus service"), FCityTransitPlan::Build(Grid, Bus, Plan));
    Grid.Apply({11, 12}, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Track damage suspends the train while the bus still has a route"), !FCityTransitPlan::Build(Grid, Train, Plan)
        && FCityTransitPlan::Build(Grid, Bus, Plan));
    Grid.Apply({11, 12}, ECityTool::RailTrack);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Repairing a broken track restores a published route"), FCityTransitPlan::Build(Grid, Train, Plan));
    TestTrue(TEXT("Selecting both bus stops in reverse removes the route"), Grid.ToggleTransitLine({false, BusB, BusA})
        && Grid.GetTransitLines().Num() == 1);
    Grid.SetTransitOpen(false);
    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Data;
    TestTrue(TEXT("Save routes and stations"), UGameplayStatics::SaveGameToMemory(Save, Data));
    const UCityWorkshopSave* Loaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Data));
    FCityGrid Copy;
    if (!TestNotNull(TEXT("Reload the transit city"), Loaded) || !TestTrue(TEXT("Restore the saved city"), Copy.Restore(Loaded->City))) return false;
    TestTrue(TEXT("The route and operating mode survive a reload"), !Copy.IsTransitOpen() && Copy.GetTransitLines().Contains(Train)
        && Copy.HasTransitStop(RailA, true) && Copy.HasTransitStop(BusA, false));
    Copy.Apply(RailA, ECityTool::Bulldoze);
    TestTrue(TEXT("Removing a station removes its line"), Copy.GetTransitLines().IsEmpty());
    return true;
}

#endif
