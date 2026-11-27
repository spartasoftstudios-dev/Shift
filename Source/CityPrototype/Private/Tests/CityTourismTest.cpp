#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "CityTransit.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityMarketWeekendTest, "CityPrototype.Grid.MarketWeekend",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityMarketWeekendTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Gate(0, 8), Market(2, 9), Shop(3, 9), Hotel(4, 9);
    const FCityTransitLine Bus{false, {1, 8}, {7, 8}};
    Grid.Apply({6, 9}, ECityTool::Plant);
    Grid.Apply({7, 9}, ECityTool::Pump);
    for (int32 X = 0; X <= 9; ++X)
    {
        Grid.Apply({X, 8}, ECityTool::Road);
        Grid.Apply({X, 8}, ECityTool::Line);
        Grid.Apply({X, 8}, ECityTool::Pipe);
    }
    Grid.Apply({3, 7}, ECityTool::Residential);
    Grid.Apply({4, 7}, ECityTool::Residential);
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.Apply(Market, ECityTool::MarketGrounds);
    Grid.Apply(Hotel, ECityTool::Hotel);
    Grid.Apply(Bus.Start, ECityTool::BusStop);
    Grid.Apply(Bus.End, ECityTool::BusStop);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(20);
    Grid.AdvanceConstruction(20);
    if (!TestTrue(TEXT("Serviced venues can schedule a market with an open gateway"), Grid.CanScheduleWeekend(Market)
        && Grid.Find(Hotel)->IsTourismOnline())) return false;
    TestTrue(TEXT("The mayor can book the following month"), Grid.ScheduleWeekend(Market));
    TestFalse(TEXT("A city cannot book overlapping weekends"), Grid.ScheduleWeekend(Market));
    FCityVisitor Arrival;
    TestFalse(TEXT("Visitors wait for the scheduled weekend"), Grid.QuoteVisitor(Arrival));
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("The city pays in the host month"), Grid.GetLastBudget().MarketCost, 0);
    TestEqual(TEXT("The hosting cost appears in the current forecast"), Grid.GetBudgetForecast().MarketCost, FCityGrid::WeekendCost);

    FCitySnapshot Stocked = Grid.Snapshot();
    Stocked.Tiles[Shop.Y * FCityGrid::Size + Shop.X].GoodsStock = 3;
    TestTrue(TEXT("A booked event survives save and load"), Grid.Restore(Stocked));
    FCityStreetTrip Trip;
    if (!TestTrue(TEXT("A guest can drive in from outside and park at the market"),
        Grid.QuoteVisitor(Arrival) && Arrival.From == Gate && FCityStreets::BuildVisitorArrival(Grid, Gate, Market, Trip)
        && !FCityGrid::Contains(FCityGrid::CellAt(Trip.Points[0].Position)) && FCityStreets::IsValid(Grid, Trip))) return false;
    Grid.DispatchVisitor(Arrival);
    FCityVisitor Shopping, CheckIn, Done;
    if (!TestTrue(TEXT("An admitted visitor can walk to the stocked shop"), Grid.CompleteVisitorLeg(Arrival, Shopping)
        && Shopping.To == Shop && FCityStreets::BuildTrip(Grid, Market, Shop, true, Trip))) return false;
    TestFalse(TEXT("Arrival can only be recorded once"), Grid.CompleteVisitorLeg(Arrival, Done));
    if (!TestTrue(TEXT("An overnight visitor walks from the shop to the hotel"), Grid.CompleteVisitorLeg(Shopping, CheckIn)
        && CheckIn.To == Hotel && FCityStreets::BuildTrip(Grid, Shop, Hotel, true, Trip))) return false;
    TestFalse(TEXT("Check-in completes the visit"), Grid.CompleteVisitorLeg(CheckIn, Done));
    TestEqual(TEXT("The tourist purchase consumes one unit of actual stock"), Grid.Find(Shop)->GoodsStock, 2);
    TestEqual(TEXT("The shop records the tourist purchase"), Grid.Find(Shop)->VisitorSales, 1);

    FCityGrid Reloaded;
    TestTrue(TEXT("A save keeps admitted visitors, sales, and stays"), Reloaded.Restore(Grid.Snapshot())
        && Reloaded.GetMarketWeekend().Visitors == 1 && Reloaded.GetMarketWeekend().Purchases == 1
        && Reloaded.GetMarketWeekend().Stays == 1);
    TestFalse(TEXT("An arrival cannot be replayed after loading"), Reloaded.CompleteVisitorLeg(Arrival, Done));
    FCityGrid CutRoad;
    CutRoad.Restore(Stocked);
    CutRoad.Apply(Gate, ECityTool::Bulldoze);
    CutRoad.RefreshNetworks();
    TestFalse(TEXT("A disconnected market cannot admit incoming traffic"), CutRoad.QuoteVisitor(Arrival));

    const int32 OpeningCash = Reloaded.GetCash();
    const int32 ForecastBalance = Reloaded.GetBudgetForecast().OperatingBalance();
    Reloaded.AdvanceBudget(FCityGrid::MonthDuration);
    const FCityMonthlyReport& Closed = Reloaded.GetLastBudget();
    TestEqual(TEXT("Host cost is posted once"), Closed.MarketCost, FCityGrid::WeekendCost);
    TestEqual(TEXT("Visitor revenue includes admission and both taxes"), Closed.VisitorIncome(), 6);
    TestEqual(TEXT("The treasury settles the full reported balance"), Reloaded.GetCash(), OpeningCash + ForecastBalance);

    FCityTransitPlan Plan;
    if (!TestTrue(TEXT("The test road supports a shuttle line"), FCityTransitPlan::Build(Grid, Bus, Plan))) return false;
    for (int32 Stop = 0; Stop < 2; ++Stop)
    {
        const FVector Across(Plan.Stops[Stop].Side.X, Plan.Stops[Stop].Side.Y, 0);
        const FVector Offset = Plan.Stops[Stop].Shelter.GetLocation() - FCityGrid::Center(Plan.Stops[Stop].Tile);
        const double Edge = FVector::DotProduct(Offset, Across) + 21.5 * Plan.Stops[Stop].Shelter.GetScale3D().Y;
        TestTrue(TEXT("The shelter's authored footprint stays in the road tile"), Edge < FCityGrid::TileSize * .5);
        TestTrue(TEXT("The bus parks parallel to the curb"), FMath::Abs(FVector::DotProduct(
            Plan.Parked[Stop].GetRotation().GetForwardVector(), Across)) < .001);
    }
    return true;
}
#endif
