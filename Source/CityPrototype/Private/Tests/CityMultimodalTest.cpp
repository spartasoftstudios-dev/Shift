#if WITH_DEV_AUTOMATION_TESTS

#include "CityFreightRoutes.h"
#include "CityGrid.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityMultimodalFreightTest, "CityPrototype.Grid.MultimodalFreight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityMultimodalFreightTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint WestGate(0, 8), Crossing(1, 8), Port(0, 9), Terminal(3, 9), Depot(4, 11);
    Grid.Apply({7, 9}, ECityTool::Plant);
    Grid.Apply({8, 10}, ECityTool::Pump);
    for (int32 X = 0; X <= 7; ++X)
    {
        Grid.Apply({X, 10}, ECityTool::Road);
        Grid.Apply({X, 10}, ECityTool::Line);
        Grid.Apply({X, 10}, ECityTool::Pipe);
    }
    Grid.Apply({1, 9}, ECityTool::Road);
    Grid.Apply(Crossing, ECityTool::Road);
    for (int32 X = 0; X <= 5; ++X)
    {
        TestTrue(TEXT("Tracks can be placed across open land and streets"), Grid.Apply({X, 8}, ECityTool::RailTrack));
    }
    TestTrue(TEXT("A grade crossing carries both lines"), Grid.Find(Crossing)->bRail && Grid.Find(Crossing)->Use == ECityUse::Road);
    TestFalse(TEXT("Shipyards require a riverbank lot"), Grid.Apply({2, 9}, ECityTool::Shipyard));
    TestTrue(TEXT("All three freight buildings can be placed"), Grid.Apply(Terminal, ECityTool::RailTerminal)
        && Grid.Apply(Port, ECityTool::Shipyard) && Grid.Apply(Depot, ECityTool::TradeDepot));
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(15.0f);
    Grid.AdvanceConstruction(15.0f);
    if (!TestTrue(TEXT("Utilities and their regional links put the freight terminals into service"),
        Grid.IsDepotConnected(Port) && Grid.IsDepotConnected(Terminal) && Grid.IsDepotConnected(Depot))) return false;

    FCitySnapshot Initial = Grid.Snapshot();
    Initial.Trade.Goods = 54;
    Initial.Trade.bImportMaterials = true;
    Initial.Trade.bExportGoods = true;
    if (!TestTrue(TEXT("Restore the shared stockpile"), Grid.Restore(Initial))) return false;
    TestTrue(TEXT("Online terminals expand shared storage"), Grid.GetFreightStorage(true) > FCityGrid::MaterialsStorage
        && Grid.GetFreightStorage(false) > FCityGrid::GoodsStorage);
    FCityFreightOrder Truck, Train, Ship, Reserved;
    TestFalse(TEXT("Automatic diverts new orders from trucks to regional rail or river links"), Grid.QuoteFreight(true, Truck));
    Grid.SetFreightSelection(ECityFreightSelection::Road);
    TestTrue(TEXT("Road selection can still dispatch a smaller 12-unit load"), Grid.QuoteFreight(true, Truck) && Truck.Units == 12);
    Grid.SetFreightSelection(ECityFreightSelection::Automatic);

    FCityFreightPath RailPath, RiverPath;
    if (!TestTrue(TEXT("A loaded train departs along the connected tracks to the edge"),
        Grid.QuoteFreight(false, Train, ECityFreightMode::Rail) && Train.Units == 24 && Train.Route.Gate == WestGate
        && FCityFreightRoutes::Build(Grid, Train, RailPath) && RailPath.TrackTiles.Contains(Crossing)
        && !FCityGrid::Contains(FCityGrid::CellAt(RailPath.Points.Last())) && Grid.DispatchFreight(Train))) return false;
    TestTrue(TEXT("A second export can reserve only the stock that the train has left unclaimed"),
        Grid.QuoteFreight(false, Reserved, ECityFreightMode::River) && Reserved.Units == 30);
    if (!TestTrue(TEXT("A 36-unit ship enters from the river and can berth while the train is en route"),
        Grid.QuoteFreight(true, Ship, ECityFreightMode::River) && Ship.Units == 36 && Ship.Route.Depot == Port
        && FCityFreightRoutes::Build(Grid, Ship, RiverPath) && RiverPath.Length() > 1500
        && RiverPath.Pose(RiverPath.Length()).GetLocation().Equals(FCityFreightRoutes::Berth(Port)) && Grid.DispatchFreight(Ship))) return false;
    const int32 Cash = Grid.GetCash();
    TestTrue(TEXT("Cargo is billed once on arrival and volume is credited to the mode that carried it"),
        Grid.CompleteFreight(Train) && Grid.CompleteFreight(Ship) && !Grid.CompleteFreight(Ship)
        && Grid.GetCash() == Cash + 24 * FCityGrid::GoodsPrice - 36 * FCityGrid::MaterialPrice
        && Grid.GetTradeState().Materials == 36 && Grid.GetTradeState().Goods == 30
        && Grid.GetTradeState().FreightByMode == FIntVector(0, 24, 36));
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("Monthly trade reports capture the completed cargo by mode"), Grid.GetLastBudget().FreightByMode, FIntVector(0, 24, 36));
    TestEqual(TEXT("A new month begins with a fresh modal ledger"), Grid.GetTradeState().FreightByMode, FIntVector::ZeroValue);

    Grid.SetFreightSelection(ECityFreightSelection::Rail);
    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize tracks, terminals and freight preferences"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Deserialize a rail and river city"), Reloaded) || !Restored.Restore(Reloaded->City)) return false;
    TestTrue(TEXT("The reloaded city retains its crossing, mode, shipyard and closed ledger"),
        Restored.Find(Crossing)->bRail && Restored.GetFreightSelection() == ECityFreightSelection::Rail
        && Restored.IsDepotConnected(Port) && Restored.GetLastBudget().FreightByMode == FIntVector(0, 24, 36));
    if (!TestTrue(TEXT("Dispatch another train before disconnecting its track"),
        Restored.QuoteFreight(false, Train, ECityFreightMode::Rail) && Restored.DispatchFreight(Train))) return false;
    const int32 CashBeforeCut = Restored.GetCash();
    Restored.Apply(Crossing, ECityTool::Bulldoze);
    Restored.RefreshNetworks();
    TestTrue(TEXT("A cut track stops the delivery without selling stock or affecting the shipyard"),
        !Restored.IsDepotConnected(Terminal) && Restored.IsDepotConnected(Port)
        && !Restored.CompleteFreight(Train) && Restored.GetCash() == CashBeforeCut);
    Restored.SetFreightSelection(ECityFreightSelection::Automatic);
    TestTrue(TEXT("Automatic can continue shipping by river after the railway is cut"),
        Restored.QuoteFreight(false, Ship, ECityFreightMode::River));
    return true;
}

#endif
