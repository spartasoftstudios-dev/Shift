#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "Misc/AutomationTest.h"

namespace
{
const FIntPoint HousingFactoryLot(11, 20);
const FIntPoint HousingShopLot(8, 20);
const FIntPoint Court(7, 22);

void BuildHousingStreet(FCityGrid& Grid, bool bExpansion)
{
    Grid.Apply({4, 20}, ECityTool::Plant);
    Grid.Apply({5, 20}, ECityTool::Pump);
    for (int32 X = 4; X <= 16; ++X)
    {
        Grid.Apply({X, 21}, ECityTool::Road);
        Grid.Apply({X, 21}, ECityTool::Line);
        Grid.Apply({X, 21}, ECityTool::Pipe);
    }
    for (int32 X = 6; X <= (bExpansion ? 11 : 8); ++X) Grid.Apply({X, 22}, ECityTool::Residential);
    Grid.Apply(HousingFactoryLot, ECityTool::Industrial);
    Grid.Apply(HousingShopLot, ECityTool::Commercial);
    if (bExpansion)
    {
        Grid.Apply({9, 20}, ECityTool::Commercial);
        Grid.Apply({14, 20}, ECityTool::Industrial);
        Grid.Apply({7, 23}, ECityTool::Park);
    }
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(20);
    Grid.AdvanceConstruction(20);
    Grid.AdvanceConstruction(20);
}

FCitySavedTile& At(FCitySnapshot& Save, FIntPoint Lot)
{
    return Save.Tiles[Lot.Y * FCityGrid::Size + Lot.X];
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityHousingSupplyTest, "CityPrototype.Grid.HousingSupply",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityHousingSupplyTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    BuildHousingStreet(Grid, false);
    const int32 BeforeExpansion = Grid.GetHousing().Waiting;
    FCitySnapshot Expanded = Grid.Snapshot();
    At(Expanded, HousingFactoryLot).Development = uint8(ECityDevelopment::MillbankFoods);
    if (!TestTrue(TEXT("A larger workplace can open in the existing neighborhood"), Grid.Restore(Expanded))) return false;
    TestTrue(TEXT("More jobs increase demand for affordable homes"), Grid.GetHousing().Waiting > BeforeExpansion);
    const int32 InitialRent = Grid.Find(Court)->Rent;
    TestTrue(TEXT("Housing pressure can point to the district"), Grid.GetHousing().Focus.IsSet()
        && Grid.HousingShortageAt(Court) > 0 && Grid.GetHousing().AverageIncome > 0);

    Grid.AdvanceBudget(FCityGrid::MonthDuration * 4);
    TOptional<FIntPoint> Shelter;
    for (int32 Y = 19; Y <= 24; ++Y)
    {
        for (int32 X = 4; X <= 16; ++X)
        {
            if (Grid.Find({X, Y})->IsInformalHome()) Shelter = FIntPoint(X, Y);
        }
    }
    if (!TestTrue(TEXT("An unresolved shortage leads to a self-built home on a free lot near work"), Shelter.IsSet())) return false;
    Grid.AdvanceConstruction(20);
    TestTrue(TEXT("A self-built home can house a worker"), Grid.Find(*Shelter)->bOccupied
        && Grid.GetHousing().InformalHouseholds == 1);
    FCityGrid Reloaded;
    TestTrue(TEXT("Self-built housing survives a save round trip"), Reloaded.Restore(Grid.Snapshot())
        && Reloaded.Find(*Shelter)->IsInformalHome() && Reloaded.Find(*Shelter)->bOccupied);

    for (int32 X = 4; X <= 15; ++X)
    {
        const FIntPoint Lot(X, 22);
        if (Reloaded.Find(Lot)->Use == ECityUse::Empty) Reloaded.Apply(Lot, ECityTool::Residential);
    }
    Reloaded.RefreshNetworks();
    Reloaded.AdvanceConstruction(20);
    TestEqual(TEXT("Adding affordable homes relieves the district shortage"), Reloaded.HousingShortageAt(Court), 0);
    TestTrue(TEXT("Increased supply reduces rent"), Reloaded.Find(Court)->Rent < InitialRent);
    Reloaded.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("The self-built site clears after affordable homes open"), Reloaded.Find(*Shelter)->Use == ECityUse::Empty);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityApartmentGrowthTest, "CityPrototype.Grid.ApartmentGrowth",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityApartmentGrowthTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    BuildHousingStreet(Grid, true);
    FCitySnapshot Neighbourhood = Grid.Snapshot();
    At(Neighbourhood, HousingFactoryLot).Development = uint8(ECityDevelopment::MillbankFoods);
    At(Neighbourhood, HousingShopLot).Development = uint8(ECityDevelopment::AlderBasket);
    At(Neighbourhood, Court).Development = uint8(ECityDevelopment::Townhomes);
    if (!TestTrue(TEXT("A growing neighborhood with townhomes loads"), Grid.Restore(Neighbourhood))) return false;
    const int32 PreviousRent = Grid.Find(Court)->Rent;
    Grid.AdvanceBudget(FCityGrid::MonthDuration * 4);
    if (!TestTrue(TEXT("A desirable, serviced townhome lot redevelops when it needs more affordable capacity"),
        Grid.Find(Court)->Development == ECityDevelopment::Apartments)) return false;
    Grid.AdvanceConstruction(2);
    TestEqual(TEXT("Apartment construction starts with a foundation"), Grid.Find(Court)->BuildingStage(), EBuildingStage::Foundation);
    Grid.AdvanceConstruction(20);
    TestTrue(TEXT("The finished apartment provides six household places at a lower rent"),
        Grid.Find(Court)->BuildingStage() == EBuildingStage::Complete && Grid.Find(Court)->bOccupied
        && Grid.Find(Court)->HouseholdCount() == 6 && Grid.Find(Court)->Rent < PreviousRent);
    return true;
}
#endif
