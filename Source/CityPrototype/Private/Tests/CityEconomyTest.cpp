#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "CityStreets.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityLocalEconomyTest, "CityPrototype.Grid.LocalEconomy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityLocalEconomyTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Shop(5, 11), Factory(11, 11), Junction(8, 12);
    Grid.Apply({3, 11}, ECityTool::Plant);
    Grid.Apply({4, 11}, ECityTool::Pump);
    for (int32 X = 3; X <= 13; ++X)
    {
        Grid.Apply({X, 12}, ECityTool::Road);
        Grid.Apply({X, 12}, ECityTool::Line);
        Grid.Apply({X, 12}, ECityTool::Pipe);
        if (X >= 4 && X <= 12) Grid.Apply({X, 13}, ECityTool::Residential);
    }
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.Apply(Factory, ECityTool::Industrial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(20.0f);
    Grid.AdvanceConstruction(6.5f);
    TestEqual(TEXT("Industry reaches the finishing stage before opening"), Grid.Find(Factory)->BuildingStage(), EBuildingStage::Finishing);
    Grid.AdvanceConstruction(15.0f);
    Grid.AdvanceConstruction(15.0f);
    TestEqual(TEXT("Nine households support both businesses"), Grid.GetOccupiedHomes(), 9);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("A local workshop makes goods without a regional freight terminal"), Grid.Find(Factory)->GoodsStock, 12);
    TestEqual(TEXT("An independently run shop starts with empty shelves"), Grid.Find(Shop)->GoodsStock, 0);

    FCityLocalDelivery Order;
    FCityStreetTrip Route;
    if (!TestTrue(TEXT("A delivery order can take the ordinary road network"), Grid.QuoteLocalDelivery(Order)
        && Order.Factory == Factory && Order.Shop == Shop
        && FCityStreets::BuildTrip(Grid, Factory, Shop, false, Route))) return false;
    Grid.DispatchLocalDelivery(Order);
    FCityLocalDelivery Duplicate;
    TestFalse(TEXT("An en-route order reserves both endpoints"), Grid.QuoteLocalDelivery(Duplicate));
    const FCitySnapshot Connected = Grid.Snapshot();
    Grid.Apply(Junction, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    Grid.ResolveLocalDelivery(Order, true);
    TestEqual(TEXT("A road cut leaves the cargo at the workshop"), Grid.Find(Factory)->GoodsStock, 12);
    TestEqual(TEXT("A road cut leaves the store empty"), Grid.Find(Shop)->GoodsStock, 0);
    if (!TestTrue(TEXT("Restoring a city preserves inventory and releases the in-progress trip"), Grid.Restore(Connected))) return false;

    for (int32 Delivery = 0; Delivery < 2; ++Delivery)
    {
        if (!TestTrue(TEXT("The restored workshop can dispatch a delivery"), Grid.QuoteLocalDelivery(Order))) return false;
        Grid.DispatchLocalDelivery(Order);
        Grid.ResolveLocalDelivery(Order, true);
        Grid.ResolveLocalDelivery(Order, true);
    }
    TestEqual(TEXT("Each arrival transfers its cargo exactly once"), Grid.Find(Shop)->GoodsStock, 10);
    TestEqual(TEXT("The same units leave the workshop"), Grid.Find(Factory)->GoodsStock, 2);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("Households consume the stock at the monthly close"), Grid.Find(Shop)->LastGoodsMoved, 10);

    for (int32 Delivery = 0; Delivery < 2; ++Delivery)
    {
        if (!TestTrue(TEXT("Local stores can restock next month"), Grid.QuoteLocalDelivery(Order))) return false;
        Grid.DispatchLocalDelivery(Order);
        Grid.ResolveLocalDelivery(Order, true);
    }
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("Alder Basket enters a district with a record of sales"), Grid.Find(Shop)->Development, ECityDevelopment::AlderBasket);
    TestEqual(TEXT("Millbank enters a district with enough households and output"), Grid.Find(Factory)->Development, ECityDevelopment::MillbankFoods);
    Grid.AdvanceConstruction(20);
    TestTrue(TEXT("A branded shop has more shelf capacity"), Grid.Find(Shop)->GoodsCapacity() > 12);
    TestTrue(TEXT("A branded plant has more storage"), Grid.Find(Factory)->GoodsCapacity() > 18);

    FCityGrid Reloaded;
    TestTrue(TEXT("Developed brands can be saved and loaded"), Reloaded.Restore(Grid.Snapshot()));
    TestEqual(TEXT("Brand survives reload"), Reloaded.Find(Shop)->Development, ECityDevelopment::AlderBasket);
    TestEqual(TEXT("Sales history survives reload"), Reloaded.Find(Shop)->LastGoodsMoved, 10);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityWorkforceTest, "CityPrototype.Grid.Workforce",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityWorkforceTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Shop(6, 11), Factory(18, 11);
    const FCityTransitLine Bus{false, {6, 12}, {17, 12}};
    Grid.Apply({4, 11}, ECityTool::Plant);
    Grid.Apply({5, 11}, ECityTool::Pump);
    for (int32 X = 4; X <= 19; ++X)
    {
        Grid.Apply({X, 12}, ECityTool::Road);
        Grid.Apply({X, 12}, ECityTool::Line);
        Grid.Apply({X, 12}, ECityTool::Pipe);
        if (X <= 6) Grid.Apply({X, 13}, ECityTool::Residential);
    }
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.Apply(Factory, ECityTool::Industrial);
    Grid.Apply(Bus.Start, ECityTool::BusStop);
    Grid.Apply(Bus.End, ECityTool::BusStop);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(20);
    Grid.AdvanceConstruction(20);
    FCitySnapshot Opening = Grid.Snapshot();
    Opening.Tiles[Shop.Y * FCityGrid::Size + Shop.X].GoodsStock = 12;
    if (!TestTrue(TEXT("Restore the stocked test neighborhood"), Grid.Restore(Opening))) return false;
    TestTrue(TEXT("The fully serviced factory still needs reachable workers"),
        Grid.Find(Factory)->bOccupied && Grid.Find(Factory)->Workers == 0);

    FCityGrid WithoutBus;
    if (!WithoutBus.Restore(Opening) || !TestTrue(TEXT("Connect the housing and industrial stops"), Grid.ToggleTransitLine(Bus))) return false;
    TestEqual(TEXT("The bus gives two residents access to factory jobs"), Grid.Find(Factory)->Workers, 2);
    TestEqual(TEXT("Growth advisor counts the jobs reachable through transit"), Grid.GetEmployment().ReachedByTransit, 2);
    TestEqual(TEXT("Factory wages go to households and the store's own worker also earns pay"),
        Grid.GetEmployment().MonthlyWages, 22);

    WithoutBus.AdvanceBudget(FCityGrid::MonthDuration);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("An unstaffed factory produces no new stock"), WithoutBus.Find(Factory)->GoodsStock, 0);
    TestEqual(TEXT("Two workers produce a full batch"), Grid.Find(Factory)->GoodsStock, 12);
    TestTrue(TEXT("More household wages translate into more sales"), Grid.Find(Shop)->LastGoodsMoved > WithoutBus.Find(Shop)->LastGoodsMoved);
    Grid.SetTransitOpen(false);
    TestEqual(TEXT("Suspending the only route removes remote staff"), Grid.Find(Factory)->Workers, 0);
    return true;
}
#endif
