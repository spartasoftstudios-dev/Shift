#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "CityStreets.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityRegionalTradeTest, "CityPrototype.Grid.RegionalTrade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityRegionalTradeTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const auto BuildServicedRoad = [&Grid](int32 X, int32 Y)
    {
        Grid.Apply({X, Y}, ECityTool::Road);
        Grid.Apply({X, Y}, ECityTool::Line);
        Grid.Apply({X, Y}, ECityTool::Pipe);
    };
    const FIntPoint Home(3, 10), Depot(4, 8), GuestHome(1, 16), WestGate(0, 9);
    Grid.Apply({7, 8}, ECityTool::Plant);
    Grid.Apply({8, 9}, ECityTool::Pump);
    for (int32 X = 0; X <= 7; ++X) BuildServicedRoad(X, 9);
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply({4, 10}, ECityTool::Commercial);
    Grid.Apply({5, 10}, ECityTool::Industrial);
    TestTrue(TEXT("A trade depot can be built with the placement tool"), Grid.Apply(Depot, ECityTool::TradeDepot));
    for (int32 X = 0; X <= 13; ++X)
    {
        BuildServicedRoad(X, 17);
        if (X > 0)
        {
            Grid.Apply({X, 16}, ECityTool::Residential);
            Grid.Apply({X, 18}, ECityTool::Residential);
        }
    }
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(15.0f);
    Grid.AdvanceConstruction(15.0f);
    if (!TestTrue(TEXT("The depot links to a road gateway after completing construction"), Grid.IsDepotConnected(Depot)
        && Grid.Find(Home)->HasServices() && !Grid.Find(GuestHome)->bPowered && !Grid.Find(GuestHome)->bWatered))
    {
        return false;
    }

    Grid.SetTradeMode(ECityTradeUtility::Power, ECityTradeMode::Sell);
    Grid.SetTradeMode(ECityTradeUtility::Water, ECityTradeMode::Sell);
    TestTrue(TEXT("Both networks sell capped surplus without taking service from existing lots"),
        Grid.Find(Home)->HasServices() && Grid.GetUtilityTrade(ECityTradeUtility::Power).Exports == FCityGrid::UtilityQuota
        && Grid.GetUtilityTrade(ECityTradeUtility::Water).Exports == FCityGrid::UtilityQuota);
    const int32 BeforeSale = Grid.GetCash();
    const FCityMonthlyReport ExpectedSale = Grid.GetBudgetForecast();
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("The treasury receives the utility credits once at close"), Grid.GetCash(), BeforeSale + ExpectedSale.OperatingBalance());
    TestEqual(TEXT("The monthly report itemizes sold power and water"), Grid.GetLastBudget().UtilitiesSold, FIntPoint(24, 24));
    TestEqual(TEXT("Both export tariffs appear on the closed budget"), Grid.GetLastBudget().UtilityTradeCost, -72);

    Grid.SetTradeMode(ECityTradeUtility::Power, ECityTradeMode::Buy);
    Grid.SetTradeMode(ECityTradeUtility::Water, ECityTradeMode::Buy);
    const FCityUtilityTrade& Power = Grid.GetUtilityTrade(ECityTradeUtility::Power);
    const FCityUtilityTrade& Water = Grid.GetUtilityTrade(ECityTradeUtility::Water);
    TestTrue(TEXT("Buying supplies the separate border network and enforces the shared import quota"),
        Grid.Find(GuestHome)->HasServices() && Power.Imports == 24 && Water.Imports == 24
        && Power.Served < Power.Demand && Water.Served < Water.Demand);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("Imports of both utilities are billed at the quoted rates"), Grid.GetLastBudget().UtilityTradeCost, 168);
    Grid.Apply({0, 17}, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Removing the feeder's border tile disconnects regional service and stops charges"),
        !Grid.Find(GuestHome)->bPowered && !Grid.Find(GuestHome)->bWatered && Grid.GetBudgetForecast().UtilityTradeCost == 0);

    Grid.SetFreightEnabled(true, true);
    Grid.SetFreightEnabled(false, true);
    FCityFreightOrder Inbound;
    FCityStreetTrip Route;
    if (!TestTrue(TEXT("A material order has a drivable path from the boundary to the loading yard"),
        Grid.QuoteFreight(true, Inbound) && Inbound.Route.Gate == WestGate
        && FCityStreets::BuildFreightTrip(Grid, Inbound, Route) && FCityStreets::IsValid(Grid, Route)))
    {
        return false;
    }
    TestFalse(TEXT("The inbound vehicle enters from beyond the map"), FCityGrid::Contains(FCityGrid::CellAt(Route.Points[0].Position)));
    const int32 CashAtDispatch = Grid.GetCash();
    TestTrue(TEXT("Dispatch reserves one inbound truck without charging the treasury"), Grid.DispatchFreight(Inbound)
        && Grid.HasFreightInTransit(true) && Grid.GetCash() == CashAtDispatch && Grid.GetTradeState().Materials == 0);
    FCityFreightOrder Second;
    TestFalse(TEXT("The same lane of trade cannot issue a duplicate order while its truck is active"), Grid.QuoteFreight(true, Second));
    TestTrue(TEXT("Arrival charges for materials and adds them to storage"), Grid.CompleteFreight(Inbound)
        && Grid.GetTradeState().Materials == Inbound.Units && Grid.GetCash() == CashAtDispatch - Inbound.Units * FCityGrid::MaterialPrice);
    TestFalse(TEXT("A truck cannot report the same delivery twice"), Grid.CompleteFreight(Inbound));
    const int32 GoodsBefore = Grid.GetTradeState().Goods;
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("Connected factories use imported materials to make finished goods"),
        Grid.GetTradeState().Materials < Inbound.Units && Grid.GetTradeState().Goods > GoodsBefore);
    TestEqual(TEXT("Completed inbound charges are recorded without charging them again"), Grid.GetLastBudget().FreightCash,
        -Inbound.Units * FCityGrid::MaterialPrice);

    FCityFreightOrder Outbound;
    TestTrue(TEXT("The depot can dispatch goods for export"), Grid.QuoteFreight(false, Outbound)
        && FCityStreets::BuildFreightTrip(Grid, Outbound, Route) && Grid.DispatchFreight(Outbound));
    const int32 GoodsBeforeCut = Grid.GetTradeState().Goods;
    const int32 CashBeforeCut = Grid.GetCash();
    Grid.Apply(WestGate, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("A broken border route cancels the export without charging or unloading it"),
        !FCityStreets::IsValid(Grid, Route) && !Grid.CompleteFreight(Outbound)
        && Grid.GetTradeState().Goods == GoodsBeforeCut && Grid.GetCash() == CashBeforeCut);
    BuildServicedRoad(WestGate.X, WestGate.Y);
    Grid.RefreshNetworks();
    const int32 CashBeforeExport = Grid.GetCash();
    TestTrue(TEXT("Delivering across a restored border pays for the exported units"), Grid.QuoteFreight(false, Outbound)
        && Grid.DispatchFreight(Outbound) && Grid.CompleteFreight(Outbound)
        && Grid.GetTradeState().Goods == GoodsBeforeCut - Outbound.Units
        && Grid.GetCash() == CashBeforeExport + Outbound.Units * FCityGrid::GoodsPrice);
    TestTrue(TEXT("New orders may depart after a settled trade"), Grid.QuoteFreight(true, Second) && Grid.DispatchFreight(Second));

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize the new warehouse, inventory, and completed trade ledger"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Deserialize trade settings"), Reloaded)
        || !TestTrue(TEXT("Restore the regional trade city"), Restored.Restore(Reloaded->City))) return false;
    TestTrue(TEXT("Reload keeps settled cargo and restarts unpaid in-flight shipments"),
        Restored.GetTradeState().Goods == Grid.GetTradeState().Goods && Restored.GetTradeState().GoodsExported == Outbound.Units
        && Restored.GetTradeState().FreightCash == Grid.GetTradeState().FreightCash
        && !Restored.HasFreightInTransit(true) && Restored.QuoteFreight(true, Second));
    return true;
}

#endif
