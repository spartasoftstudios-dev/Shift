#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "CityClock.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityUtilityNetworkTest, "CityPrototype.Grid.UtilityNetwork",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityUtilityNetworkTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Plant(1, 2);
    const FIntPoint Crossing(3, 2);
    const FIntPoint Home(4, 1);
    const FIntPoint Shop(5, 1);
    const FIntPoint Industry(4, 3);

    TestTrue(TEXT("Power plant is placeable"), Grid.Apply(Plant, ECityTool::Plant));
    for (int32 X = 2; X <= 5; ++X)
    {
        TestTrue(TEXT("Road is placeable"), Grid.Apply({X, 2}, ECityTool::Road));
    }
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.Apply(Industry, ECityTool::Industrial);
    Grid.Apply({3, 1}, ECityTool::Residential);
    Grid.Apply({2, 1}, ECityTool::Line);
    Grid.Apply(Crossing, ECityTool::Line);
    Grid.Apply({4, 2}, ECityTool::Line);
    Grid.Apply({5, 2}, ECityTool::Line);
    Grid.RefreshNetworks();
    const FCityServiceNeeds& Needs = Grid.GetServiceNeeds();
    TestEqual(TEXT("Four zoned lots are tracked for City Needs"), Needs.TrackedLots, 4);
    TestEqual(TEXT("All four lots have road access"), Needs.MissingRoad, 0);
    TestEqual(TEXT("All four lots still require power"), Needs.MissingPower, 4);
    TestEqual(TEXT("Multiple missing services count each lot once"), Needs.MissingServices, 4);
    TestTrue(TEXT("The warning identifies the lot missing power"), Grid.GetServiceGaps(ECityService::Power).Contains(Home));
    TestFalse(TEXT("A plant under construction supplies no power"), Grid.Find(Plant)->bPowered);
    TestTrue(TEXT("A new plant has a visible foundation"), Grid.Find(Plant)->BuildingStage() == EBuildingStage::Foundation);
    TestTrue(TEXT("The plant progresses to framing"), Grid.AdvanceConstruction(4.0f));
    TestTrue(TEXT("A framed plant is still offline"), Grid.Find(Plant)->BuildingStage() == EBuildingStage::Frame && !Grid.Find(Plant)->bPowered);
    Grid.AdvanceConstruction(6.0f);
    TestTrue(TEXT("Completing the plant turns it on"), Grid.Find(Plant)->bPowered);

    TestFalse(TEXT("Diagonal adjacency is insufficient"), Grid.Find(Crossing)->bPowered);
    TestFalse(TEXT("Disconnected lots are dark"), Grid.Find(Home)->bPowered);
    TestTrue(TEXT("Power overlay preserves the underlying road"), Grid.Find(Crossing)->Use == ECityUse::Road);
    TestFalse(TEXT("Zoning cannot replace a road or its line"), Grid.Apply(Crossing, ECityTool::Industrial));

    TestTrue(TEXT("A line can close the gap beside the plant"), Grid.Apply({2, 2}, ECityTool::Line));
    Grid.RefreshNetworks();
    for (FIntPoint Lot : {Home, Shop, Industry})
    {
        TestTrue(TEXT("Each lot receives power"), Grid.Find(Lot)->bPowered);
        TestTrue(TEXT("Each lot retains separate road access"), Grid.Find(Lot)->bRoadAccess);
    }
    TestFalse(TEXT("A powered lot cannot develop without water"), Grid.AdvanceConstruction(1.0f));
    TestFalse(TEXT("Power does not supply water"), Grid.Find(Home)->bWatered);
    const FIntPoint Pump(6, 2);
    TestTrue(TEXT("Water station is placeable"), Grid.Apply(Pump, ECityTool::Pump));
    for (int32 X = 3; X <= 5; ++X)
    {
        TestTrue(TEXT("A road tile can carry a cable and a water pipe"), Grid.Apply({X, 2}, ECityTool::Pipe));
    }
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(4.0f);
    TestFalse(TEXT("A water station under construction supplies nothing"), Grid.Find(Home)->bWatered);
    Grid.AdvanceConstruction(4.0f);
    TestTrue(TEXT("A finished water station supplies the road pipes and lots"), Grid.Find(Home)->bWatered);
    TestEqual(TEXT("A finished water station clears the water need"), Needs.MissingWater, 0);
    TestEqual(TEXT("All four zoned lots now have services"), Needs.MissingServices, 0);
    TestTrue(TEXT("The resolved water warning removes the markers' source lots"), Grid.GetServiceGaps(ECityService::Water).IsEmpty());
    TestTrue(TEXT("Serviced zones first show a foundation"), Grid.AdvanceConstruction(1.0f));
    TestTrue(TEXT("Residential construction is visible"), Grid.Find(Home)->BuildingStage() == EBuildingStage::Foundation);
    Grid.AdvanceConstruction(2.5f);
    TestTrue(TEXT("Residential construction moves to framing"), Grid.Find(Home)->BuildingStage() == EBuildingStage::Frame);

    Grid.Apply(Pump, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestEqual(TEXT("A water outage immediately shows the affected lots"), Needs.MissingWater, 4);
    const float WaterPause = Grid.Find(Home)->ConstructionProgress();
    Grid.AdvanceConstruction(3.0f);
    TestTrue(TEXT("A water outage pauses building without affecting power"), Grid.Find(Home)->bPowered
        && !Grid.Find(Home)->bWatered && Grid.Find(Home)->ConstructionProgress() == WaterPause);
    Grid.Apply(Pump, ECityTool::Pump);
    Grid.Apply({2, 2}, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestFalse(TEXT("Removing a connection cuts power downstream"), Grid.Find(Home)->bPowered);
    TestTrue(TEXT("Downstream roads still give access"), Grid.Find(Home)->bRoadAccess);
    TestTrue(TEXT("Bulldozing clears the road and overlay"), Grid.Find({2, 2})->Use == ECityUse::Empty && !Grid.Find({2, 2})->bLine);
    const float PausedAt = Grid.Find(Home)->ConstructionProgress();
    Grid.AdvanceConstruction(8.0f);
    TestEqual(TEXT("Construction pauses during the outage"), Grid.Find(Home)->ConstructionProgress(), PausedAt);

    Grid.Apply({4, 0}, ECityTool::Plant);
    Grid.Apply({5, 0}, ECityTool::Industrial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10.0f);
    TestTrue(TEXT("An adjacent plant can directly serve a lot"), Grid.Find(Home)->bPowered);
    TestFalse(TEXT("A powered lot cannot relay power"), Grid.Find(Shop)->bPowered);
    TestTrue(TEXT("An industrial lot can have power without a road"), Grid.Find({5, 0})->bPowered);
    TestFalse(TEXT("Power alone does not give road access"), Grid.Find({5, 0})->bRoadAccess);
    Grid.AdvanceConstruction(4.0f);
    TestTrue(TEXT("Restored service lets the home finish"), Grid.Find(Home)->BuildingStage() == EBuildingStage::Complete);
    Grid.Apply({4, 0}, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("A finished home remains built during an outage"),
        Grid.Find(Home)->BuildingStage() == EBuildingStage::Complete && !Grid.Find(Home)->bPowered && !Grid.Find(Home)->bOccupied);
    TestFalse(TEXT("Out of bounds placement is rejected"), Grid.Apply({FCityGrid::Size, 0}, ECityTool::Plant));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityCivicServicesTest, "CityPrototype.Grid.CivicServices",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityCivicServicesTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Home(11, 21), Outside(24, 21), Pump(25, 20), Plant(4, 20);
    Grid.Apply(Pump, ECityTool::Pump);
    Grid.Apply(Plant, ECityTool::Plant);
    for (int32 X = 5; X <= 24; ++X)
    {
        Grid.Apply({X, 20}, ECityTool::Road);
        Grid.Apply({X, 20}, ECityTool::Line);
        Grid.Apply({X, 20}, ECityTool::Pipe);
    }
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply(Outside, ECityTool::Residential);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceConstruction(8.0f);
    TestTrue(TEXT("A house in the test district is occupied"), Grid.Find(Home)->bOccupied);
    const float Baseline = Grid.Find(Home)->Happiness;
    const int32 BaseCityHappiness = Grid.GetResidentHappiness().Get(0);
    const float OutlyingHappiness = Grid.Find(Outside)->Happiness;
    const int32 BaseCash = Grid.GetCash();
    const int32 BaseUpkeep = Grid.GetUpkeep();
    const FIntPoint Positions[] = {{8, 19}, {10, 19}, {12, 19}, {14, 19}, {11, 19}};
    const ECityTool Tools[] = {ECityTool::Clinic, ECityTool::Police, ECityTool::Fire, ECityTool::School, ECityTool::Library};
    int32 Price = 0, Upkeep = 0;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Tools); ++Index)
    {
        TestTrue(TEXT("The civic building can be placed"), Grid.Apply(Positions[Index], Tools[Index]));
        const FCityCivicSpec& Spec = *FCityGrid::CivicSpec(Tools[Index]);
        Price += Spec.Cost;
        Upkeep += Spec.Upkeep;
    }
    Grid.RefreshNetworks();
    TestEqual(TEXT("Civic construction charges the five purchase prices"), Grid.GetCash(), BaseCash - Price);
    TestEqual(TEXT("Civic sites add their monthly upkeep"), Grid.GetUpkeep(), BaseUpkeep + Upkeep);
    TestEqual(TEXT("Civic construction has a visible foundation"), Grid.Find(Positions[0])->BuildingStage(), EBuildingStage::Foundation);
    TestEqual(TEXT("Unfinished services do not raise happiness"), Grid.Find(Home)->Happiness, Baseline);
    Grid.AdvanceConstruction(3.8f);
    TestEqual(TEXT("The clinic moves from foundation to framing"), Grid.Find(Positions[0])->BuildingStage(), EBuildingStage::Frame);
    Grid.AdvanceConstruction(6.0f);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Positions); ++Index)
    {
        TestTrue(TEXT("A finished civic building with all three services opens"), Grid.Find(Positions[Index])->IsCivicOnline());
        TestTrue(TEXT("Each service reaches the house independently"), Grid.Find(Home)->CivicCoverage[Index] > 0.0f);
    }
    TestTrue(TEXT("Local service boosts the covered home's happiness"), Grid.Find(Home)->Happiness > Baseline);
    TestTrue(TEXT("The planning advisor's occupied-home average rises"), Grid.GetResidentHappiness().Get(0) > BaseCityHappiness);
    TestEqual(TEXT("A home outside every range gets no boost"), Grid.Find(Outside)->Happiness, OutlyingHappiness);
    TestTrue(TEXT("Coverage includes the advertised edge"), FCityGrid::InCivicRange({8, 19}, {13, 19}, 5));
    TestFalse(TEXT("Coverage excludes the next tile"), FCityGrid::InCivicRange({8, 19}, {14, 19}, 5));

    const FCitySnapshot Online = Grid.Snapshot();
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("Civic upkeep is paid at the budget settlement"), Grid.GetCash(),
        Online.Cash + Grid.GetIncome() - BaseUpkeep - Upkeep);
    Grid.Apply(Pump, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("A water outage leaves power intact but shuts a clinic down"), Grid.Find(Positions[0])->bPowered
        && !Grid.Find(Positions[0])->IsCivicOnline());
    TestTrue(TEXT("City Needs lists the disconnected clinic"), Grid.GetServiceGaps(ECityService::Water).Contains(Positions[0]));
    TestEqual(TEXT("An inactive service stops boosting happiness"), Grid.Find(Home)->CivicBenefit, 0.0f);
    TestTrue(TEXT("Reload a save with civic buildings"), Grid.Restore(Online));
    TestTrue(TEXT("Reload rebuilds civic coverage"), Grid.Find(Positions[0])->IsCivicOnline() && Grid.Find(Home)->Happiness > Baseline);
    Grid.Apply(Plant, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    TestTrue(TEXT("A power outage leaves water intact but shuts a clinic down"), Grid.Find(Positions[0])->bWatered
        && !Grid.Find(Positions[0])->IsCivicOnline());
    TestEqual(TEXT("The cost of an offline civic site remains in the budget"), Grid.GetUpkeep(), BaseUpkeep + Upkeep - 24);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityCivicUpgradeTest, "CityPrototype.Grid.CivicUpgrades",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityCivicUpgradeTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Clinic(12, 19), School(14, 19), Library(15, 18), Spur(15, 19);
    const FIntPoint Hospital(13, 19), College(16, 19), Museum(17, 19), Home(13, 21);
    Grid.Apply({8, 20}, ECityTool::Plant);
    Grid.Apply({27, 20}, ECityTool::Pump);
    for (int32 X = 9; X <= 26; ++X)
    {
        Grid.Apply({X, 20}, ECityTool::Road);
        Grid.Apply({X, 20}, ECityTool::Line);
        Grid.Apply({X, 20}, ECityTool::Pipe);
    }
    Grid.Apply({10, 19}, ECityTool::Commercial);
    Grid.Apply({11, 19}, ECityTool::Industrial);
    Grid.ApplyAreaRectangle(FCityGrid::AreaRectangle({10, 21}, {16, 21}), ECityTool::Residential);
    Grid.Apply(Spur, ECityTool::Road);
    Grid.Apply(Clinic, ECityTool::Clinic);
    Grid.Apply(School, ECityTool::School);
    Grid.Apply(Library, ECityTool::Library);
    Grid.RefreshNetworks();

    const int32 BeforeLocked = Grid.GetCash();
    TestFalse(TEXT("Locked upgrades cannot spend money through the grid"), Grid.Apply(Hospital, ECityTool::Hospital));
    TestEqual(TEXT("A locked click leaves the budget intact"), Grid.GetCash(), BeforeLocked);
    TestFalse(TEXT("A school under construction cannot unlock college"), Grid.IsCivicUnlocked(ECityTool::College));
    for (int32 Step = 0; Step < 16; ++Step)
    {
        Grid.AdvanceConstruction(2.0f);
    }
    TestEqual(TEXT("Seven homes have moved in"), Grid.GetOccupiedHomes(), 7);
    TestTrue(TEXT("The online school and six homes unlock college"), Grid.IsCivicUnlocked(ECityTool::College));
    TestFalse(TEXT("Hospital still requires an eighth occupied home"), Grid.IsCivicUnlocked(ECityTool::Hospital));
    TestFalse(TEXT("A finished but offline library does not unlock the museum"), Grid.IsCivicUnlocked(ECityTool::Museum));

    Grid.Apply({17, 21}, ECityTool::Residential);
    Grid.Apply(Spur, ECityTool::Line);
    Grid.RefreshNetworks();
    TestFalse(TEXT("The library needs both utilities for the museum unlock"), Grid.IsCivicUnlocked(ECityTool::Museum));
    Grid.Apply(Spur, ECityTool::Pipe);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Connecting the library unlocks the museum"), Grid.IsCivicUnlocked(ECityTool::Museum));
    TestFalse(TEXT("Zoning an eighth home is not enough"), Grid.IsCivicUnlocked(ECityTool::Hospital));
    Grid.AdvanceConstruction(10.0f);
    TestTrue(TEXT("The eighth household and the online clinic unlock hospital"),
        Grid.GetOccupiedHomes() == 8 && Grid.IsCivicUnlocked(ECityTool::Hospital));

    const int32 UpkeepBefore = Grid.GetUpkeep();
    const float HappinessBefore = Grid.Find(Home)->Happiness;
    const ECityTool Upgrades[] = {ECityTool::Hospital, ECityTool::College, ECityTool::Museum};
    const FIntPoint Locations[] = {Hospital, College, Museum};
    int32 AddedUpkeep = 0;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Upgrades); ++Index)
    {
        TestTrue(TEXT("An unlocked upgrade is placeable"), Grid.Apply(Locations[Index], Upgrades[Index]));
        AddedUpkeep += FCityGrid::CivicSpec(Upgrades[Index])->Upkeep;
    }
    Grid.RefreshNetworks();
    TestEqual(TEXT("The upgrades add their own monthly upkeep"), Grid.GetUpkeep(), UpkeepBefore + AddedUpkeep);
    TestEqual(TEXT("Construction does not supply an upgrade's benefits"), Grid.Find(Home)->Happiness, HappinessBefore);
    Grid.AdvanceConstruction(15.0f);
    TestTrue(TEXT("All three civic upgrades open"), Grid.Find(Hospital)->IsCivicOnline()
        && Grid.Find(College)->IsCivicOnline() && Grid.Find(Museum)->IsCivicOnline());
    const FCityCell* House = Grid.Find(Home);
    TestTrue(TEXT("The three services increase local happiness"), House->Happiness > HappinessBefore);
    const float* Coverage = House->CivicCoverage;
    const float StrongestHealth = FMath::Max(Coverage[0] * FCityGrid::CivicSpec(ECityUse::Clinic)->Happiness,
        Coverage[5] * FCityGrid::CivicSpec(ECityUse::Hospital)->Happiness);
    const float StrongestEducation = FMath::Max(Coverage[3] * FCityGrid::CivicSpec(ECityUse::School)->Happiness,
        Coverage[6] * FCityGrid::CivicSpec(ECityUse::College)->Happiness);
    const float CultureAndLibrary = Coverage[4] * FCityGrid::CivicSpec(ECityUse::Library)->Happiness
        + Coverage[7] * FCityGrid::CivicSpec(ECityUse::Museum)->Happiness;
    TestTrue(TEXT("Overlapping health and education tiers use the strongest benefit, and culture adds its own"),
        FMath::IsNearlyEqual(House->CivicBenefit, StrongestHealth + StrongestEducation + CultureAndLibrary, 0.01f));

    Grid.Apply(Clinic, ECityTool::Bulldoze);
    Grid.Apply(School, ECityTool::Bulldoze);
    Grid.Apply(Library, ECityTool::Bulldoze);
    Grid.RefreshNetworks();
    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize earned unlocks"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Deserialize the civic upgrade city"), Reloaded)
        || !TestTrue(TEXT("Restore the city with earned unlocks"), Restored.Restore(Reloaded->City)))
    {
        return false;
    }
    TestTrue(TEXT("All three unlocks survive losing the prerequisite buildings and reloading"),
        Restored.IsCivicUnlocked(ECityTool::Hospital) && Restored.IsCivicUnlocked(ECityTool::College)
        && Restored.IsCivicUnlocked(ECityTool::Museum));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityGovernanceTest, "CityPrototype.Grid.Governance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityGovernanceTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Home(10, 21), Industry(15, 21), Transfer(11, 19), Isolated(22, 20);
    Grid.Apply({7, 20}, ECityTool::Plant);
    Grid.Apply({17, 20}, ECityTool::Pump);
    for (int32 X = 8; X <= 16; ++X)
    {
        Grid.Apply({X, 20}, ECityTool::Road);
        Grid.Apply({X, 20}, ECityTool::Line);
        Grid.Apply({X, 20}, ECityTool::Pipe);
    }
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply({12, 21}, ECityTool::Commercial);
    Grid.Apply(Industry, ECityTool::Industrial);
    Grid.Apply(Isolated, ECityTool::Residential);
    Grid.Apply(Transfer, ECityTool::WasteTransfer);
    Grid.Apply({9, 19}, ECityTool::Clinic);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(15);
    Grid.AdvanceConstruction(15);
    const FCityMonthlyReport Initially = Grid.GetBudgetForecast();
    TestTrue(TEXT("Construction receipts track the money already paid"), Initially.Construction > 0);
    TestEqual(TEXT("Base rates preserve the three tax sources"), Initially.Taxes, FIntVector(16, 36, 48));
    const float InitialHappiness = Grid.Find(Home)->Happiness;
    const float InitialPollution = Grid.Find(Industry)->Pollution;
    const float InitialHealth = Grid.Find(Home)->CivicBenefit;
    const int32 CashBefore = Grid.GetCash();
    TestTrue(TEXT("All three tax rates can be set"), Grid.SetTaxRate(0, 12) && Grid.SetTaxRate(1, 0) && Grid.SetTaxRate(2, 16));
    TestEqual(TEXT("Forecast separates each zone and reflects the chosen rate"), Grid.GetBudgetForecast().Taxes, FIntVector(24, 0, 96));
    TestEqual(TEXT("Changing taxes does not immediately debit cash"), Grid.GetCash(), CashBefore);
    TestTrue(TEXT("Higher home tax affects happiness"), Grid.Find(Home)->Happiness < InitialHappiness);
    TestFalse(TEXT("Tax rejects an out-of-range rate"), Grid.SetTaxRate(0, FCityGrid::MaxTaxRate + 1));
    TestTrue(TEXT("Clinic access improves the health benefit"), Grid.ToggleOrdinance(ECityOrdinance::ClinicAccess)
        && Grid.Find(Home)->CivicBenefit > InitialHealth);
    TestTrue(TEXT("Clean industry lowers emissions"), Grid.ToggleOrdinance(ECityOrdinance::CleanIndustry)
        && Grid.Find(Industry)->Pollution < InitialPollution);
    TestTrue(TEXT("Recycling pickup and the other two programs contribute to costs"),
        Grid.ToggleOrdinance(ECityOrdinance::RecyclingPickup) && Grid.GetBudgetForecast().OrdinanceCosts == 24);
    TestTrue(TEXT("An ordinance can be repealed"), Grid.ToggleOrdinance(ECityOrdinance::ClinicAccess)
        && !Grid.IsOrdinanceActive(ECityOrdinance::ClinicAccess) && Grid.GetBudgetForecast().OrdinanceCosts == 18);

    FCitySnapshot Backlog = Grid.Snapshot();
    Backlog.Tiles[Home.Y * FCityGrid::Size + Home.X].Trash = 150;
    Backlog.Tiles[Isolated.Y * FCityGrid::Size + Isolated.X].Trash = 9;
    FCityGrid Local;
    FCityGrid Regional;
    if (!TestTrue(TEXT("Both policy options start from the same city"), Local.Restore(Backlog) && Regional.Restore(Backlog)))
    {
        return false;
    }
    Local.SetFunding(ECityDepartment::Sanitation, 150);
    Regional.SetFunding(ECityDepartment::Sanitation, 50);
    Regional.SetNeighborWasteContract(true);
    TestEqual(TEXT("High sanitation funding enlarges service capacity"), Local.GetLocalWasteCapacity(), 105);
    TestTrue(TEXT("Higher sanitation funding costs more"), Local.GetDepartmentCost(ECityDepartment::Sanitation)
        > Regional.GetDepartmentCost(ECityDepartment::Sanitation));
    TestEqual(TEXT("The neighbor forecast reserves the maximum price"),
        Regional.GetBudgetForecast().NeighborCost, FCityGrid::NeighborWasteRetainer + FCityGrid::NeighborWasteCapacity);
    Local.AdvanceBudget(FCityGrid::MonthDuration);
    Regional.AdvanceBudget(FCityGrid::MonthDuration);
    const FCityMonthlyReport& LocalReport = Local.GetLastBudget();
    const FCityMonthlyReport& RegionalReport = Regional.GetLastBudget();
    TestEqual(TEXT("Local collection uses funded capacity"), LocalReport.LocalCollected, 105);
    TestEqual(TEXT("A signed contract still lets local collectors work first"), RegionalReport.LocalCollected, 35);
    TestEqual(TEXT("Local-only collection has no separate contract bill"), LocalReport.NeighborCost, 0);
    TestEqual(TEXT("The invoice charges the retainer plus actual units handled"), RegionalReport.NeighborCost,
        FCityGrid::NeighborWasteRetainer + RegionalReport.NeighborCollected);
    TestTrue(TEXT("The neighbor option leaves less waste in this scenario"), RegionalReport.NeighborCollected > 0
        && RegionalReport.WasteBefore == 159 && RegionalReport.WasteAfter < LocalReport.WasteAfter);
    TestEqual(TEXT("Waste without road access stays on the petition list"), Regional.Find(Isolated)->Trash, 9);
    TestEqual(TEXT("Month close applies operating costs once after construction"), Regional.GetCash(),
        Backlog.Cash + RegionalReport.OperatingBalance());
    TestEqual(TEXT("Month close records the construction spending separately"), RegionalReport.Construction, Initially.Construction);

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Local.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize policies, high-capacity activity and the closed statement"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Read the governance save"), Reloaded)
        || !TestTrue(TEXT("Load a station that handled more than its baseline capacity"), Restored.Restore(Reloaded->City)))
    {
        return false;
    }
    TestEqual(TEXT("Tax rates survive save and load"), Restored.GetTaxRates(), FIntVector(12, 0, 16));
    TestEqual(TEXT("Department funding survives save and load"), Restored.GetFunding(ECityDepartment::Sanitation), 150);
    TestEqual(TEXT("A closed report survives save and load"), Restored.GetLastBudget().LocalCollected, 105);
    TestTrue(TEXT("An active ordinance survives save and load"), Restored.IsOrdinanceActive(ECityOrdinance::RecyclingPickup));
    TestEqual(TEXT("Recycling pickup sends an extra unit to sorting"), Local.Find(Home)->Recyclables, 2);
    FCitySnapshot Invalid = Regional.Snapshot();
    Invalid.Policies.Funding.Reset();
    TestFalse(TEXT("A malformed funding table cannot replace the city"), Restored.Restore(Invalid));
    TestEqual(TEXT("The failed restore leaves the city intact"), Restored.GetTaxRates(), FIntVector(12, 0, 16));

    FCityGrid Repeat;
    FCityGrid Batch;
    Repeat.Restore(Regional.Snapshot());
    Batch.Restore(Regional.Snapshot());
    Repeat.AdvanceBudget(FCityGrid::MonthDuration);
    Repeat.AdvanceBudget(FCityGrid::MonthDuration);
    Batch.AdvanceBudget(2 * FCityGrid::MonthDuration);
    TestTrue(TEXT("The waste contract survives save and restore"), Batch.HasNeighborWasteContract());
    TestEqual(TEXT("Batched month closures pay exactly the same as individual closures"), Batch.GetCash(), Repeat.GetCash());
    TestEqual(TEXT("Batched month closures report the same ending stock"), Batch.GetLastBudget().WasteAfter, Repeat.GetLastBudget().WasteAfter);

    const float SupportedRate = Grid.GetSupportedTaxRate();
    const float HappinessUnderTax = Grid.GetResidentHappinessAverage().Get(0.0f);
    Grid.SetFunding(ECityDepartment::Health, 150);
    TestTrue(TEXT("Better funded civic services allow a higher tax rate"), Grid.GetSupportedTaxRate() > SupportedRate);
    TestTrue(TEXT("The same elevated rates leave households happier with better services"),
        Grid.GetResidentHappinessAverage().Get(0.0f) > HappinessUnderTax);
    const int32 BeforePark = Grid.GetIncome();
    Grid.Apply({10, 22}, ECityTool::Park);
    Grid.RefreshNetworks();
    TestTrue(TEXT("Improved land values raise the tax base"), Grid.GetIncome() > BeforePark);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityWasteManagementTest, "CityPrototype.Grid.WasteManagement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityWasteManagementTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Home(10, 21), DistantHome(24, 21), IsolatedHome(11, 15), Shop(12, 21);
    const FIntPoint Recycler(11, 19), Transfer(12, 19), Pump(27, 20);
    Grid.Apply({7, 20}, ECityTool::Plant);
    Grid.Apply(Pump, ECityTool::Pump);
    for (int32 X = 8; X <= 26; ++X)
    {
        Grid.Apply({X, 20}, ECityTool::Road);
        Grid.Apply({X, 20}, ECityTool::Line);
        Grid.Apply({X, 20}, ECityTool::Pipe);
    }
    Grid.Apply({11, 16}, ECityTool::Road);
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply(DistantHome, ECityTool::Residential);
    Grid.Apply(IsolatedHome, ECityTool::Residential);
    Grid.Apply(Shop, ECityTool::Commercial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceConstruction(10.0f);
    const int32 InitialUpkeep = Grid.GetUpkeep();
    const float CleanHappiness = Grid.Find(Home)->Happiness;
    TestTrue(TEXT("Only completed occupied lots produce waste"), Grid.Find(Home)->bOccupied && !Grid.Find(IsolatedHome)->bOccupied);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("A household produces mixed waste and recyclables"), Grid.Find(Home)->Trash == 2
        && Grid.Find(Home)->Recyclables == 1 && Grid.Find(IsolatedHome)->WasteTotal() == 0);
    TestTrue(TEXT("Buildup appears in the adviser and lowers local happiness"), Grid.GetServiceGaps(ECityService::Garbage).Contains(Home)
        && Grid.Find(Home)->Happiness < CleanHappiness);

    TestTrue(TEXT("Build the recycling centre"), Grid.Apply(Recycler, ECityTool::Recycling));
    Grid.RefreshNetworks();
    TestEqual(TEXT("The recycling centre costs monthly upkeep"), Grid.GetUpkeep(),
        InitialUpkeep + FCityGrid::CivicSpec(ECityUse::Recycling)->Upkeep);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("A facility under construction handles nothing"), Grid.Find(Recycler)->WasteHandled, 0);
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("The recycler removes recyclables within reach"), Grid.Find(Home)->Recyclables, 0);
    TestEqual(TEXT("A recycler leaves mixed garbage behind"), Grid.Find(Home)->Trash, 6);
    TestTrue(TEXT("A recycler records the amount it recovered"), Grid.Find(Recycler)->WasteHandled > 0);
    TestTrue(TEXT("Outside its radius, recyclables stay at the lot"), Grid.Find(DistantHome)->Recyclables > 0);

    FCitySnapshot Backlog = Grid.Snapshot();
    Backlog.Tiles[Home.Y * FCityGrid::Size + Home.X].Trash = 105;
    Backlog.Tiles[IsolatedHome.Y * FCityGrid::Size + IsolatedHome.X].Trash = 9;
    TestTrue(TEXT("Restore an existing backlog"), Grid.Restore(Backlog));
    TestTrue(TEXT("A disconnected home can be inside the collection radius"),
        FCityGrid::InCivicRange(IsolatedHome, Transfer, FCityGrid::CivicSpec(ECityUse::WasteTransfer)->Radius));
    Grid.Apply(Transfer, ECityTool::WasteTransfer);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10.0f);
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    const int32 Capacity = FCityGrid::CivicSpec(ECityUse::WasteTransfer)->WasteCapacity;
    TestEqual(TEXT("Transfer stations are limited by monthly capacity"), Grid.Find(Transfer)->WasteHandled, Capacity);
    TestEqual(TEXT("A large pile uses the station first and carries over"), Grid.Find(Home)->Trash, 107 - Capacity);
    TestEqual(TEXT("A disconnected road district cannot be reached"), Grid.Find(IsolatedHome)->Trash, 9);
    TestTrue(TEXT("Recycling runs before transfer and the unused backlog remains visible"), Grid.Find(Recycler)->WasteHandled > 0
        && Grid.GetServiceGaps(ECityService::Garbage).Contains(Home));
    Grid.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("A second collection can finish a covered backlog"), Grid.Find(Home)->WasteTotal(), 0);
    TestFalse(TEXT("Clearing the backlog removes that lot's alarm"), Grid.GetServiceGaps(ECityService::Garbage).Contains(Home));
    TestTrue(TEXT("Distant and disconnected warnings remain"), Grid.GetServiceGaps(ECityService::Garbage).Contains(DistantHome)
        && Grid.GetServiceGaps(ECityService::Garbage).Contains(IsolatedHome));

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize waste and facility activity"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Deserialize a city with waste"), Reloaded)
        || !TestTrue(TEXT("Restore the sanitation facilities and their backlog"), Restored.Restore(Reloaded->City)))
    {
        return false;
    }
    TestEqual(TEXT("Recyclables survive reload"), Restored.Find(DistantHome)->Recyclables, Grid.Find(DistantHome)->Recyclables);
    TestEqual(TEXT("Last month's facility activity survives reload"), Restored.Find(Transfer)->WasteHandled, Grid.Find(Transfer)->WasteHandled);
    TestEqual(TEXT("The restored warning retains the isolated pile"), Restored.Find(IsolatedHome)->Trash, 9);
    Restored.Apply(Pump, ECityTool::Bulldoze);
    Restored.RefreshNetworks();
    Restored.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("A station without water stops collection"), Restored.Find(Transfer)->WasteHandled, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityLandscapingTest, "CityPrototype.Grid.Landscaping",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityLandscapingTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Road(2, 2), Conduit(1, 2), Planted(1, 1), Empty(3, 3);
    Grid.Apply(Road, ECityTool::Road);
    Grid.Apply(Conduit, ECityTool::Pipe);
    const FIntRect Clearing = FCityGrid::AreaRectangle({3, 3}, {1, 1});
    const int32 Before = Grid.GetCash();
    TestTrue(TEXT("Clear an area of meadow"), Grid.ApplyAreaRectangle(Clearing, ECityTool::ClearTrees));
    TestEqual(TEXT("Clearing costs nothing"), Grid.GetCash(), Before);
    TestTrue(TEXT("Clearing respects the road and buried utility"), Grid.Find(Road)->Use == ECityUse::Road && Grid.Find(Conduit)->bPipe);
    TestTrue(TEXT("The selected empty plot remembers being cleared"), Grid.Find(Empty)->Landscaping == ECityLandscaping::Cleared);
    TestTrue(TEXT("Plant trees over a cleared area"), Grid.ApplyAreaRectangle(FCityGrid::AreaRectangle(Planted, Conduit), ECityTool::PlantTrees));
    TestEqual(TEXT("Planting charges per newly planted lot"), Grid.GetCash(), Before - 2 * FCityGrid::Cost(ECityTool::PlantTrees));
    TestFalse(TEXT("A planted tile cannot be charged a second time"), Grid.Apply(Planted, ECityTool::PlantTrees));
    FCityGrid Restored;
    TestTrue(TEXT("Restore a landscaped city"), Restored.Restore(Grid.Snapshot()));
    TestTrue(TEXT("The cleared and planted states survive reload"), Restored.Find(Empty)->Landscaping == ECityLandscaping::Cleared
        && Restored.Find(Planted)->Landscaping == ECityLandscaping::Planted && Restored.Find(Conduit)->bPipe);
    Restored.Apply(Planted, ECityTool::Road);
    Restored.Apply(Planted, ECityTool::Bulldoze);
    TestTrue(TEXT("Development clears previously planted trees"), Restored.Find(Planted)->Landscaping == ECityLandscaping::Cleared);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityZoneRectangleTest, "CityPrototype.Grid.ZoneRectangle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityZoneRectangleTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    Grid.Apply({2, 1}, ECityTool::Road);
    Grid.Apply({2, 2}, ECityTool::Pipe);
    Grid.Apply({2, 3}, ECityTool::Residential);
    const FIntRect Area = FCityGrid::AreaRectangle({3, 3}, {1, 1});
    TArray<FIntPoint> Preview;
    Grid.FindAreaLots(Area, ECityTool::Residential, Preview);
    TestEqual(TEXT("A backwards drag previews each eligible tile in the 3 by 3 rectangle"), Preview.Num(), 6);
    TestTrue(TEXT("Preview includes an interior tile off the drag diagonal"), Preview.Contains(FIntPoint(3, 2)));
    TestTrue(TEXT("Preview does not place the zone"), Grid.Find({3, 2})->Use == ECityUse::Empty);
    const int32 Cash = Grid.GetCash();
    TestTrue(TEXT("Confirm the residential rectangle"), Grid.ApplyAreaRectangle(Area, ECityTool::Residential));
    TestEqual(TEXT("Only newly zoned lots are charged"), Grid.GetCash(), Cash - 6 * FCityGrid::Cost(ECityTool::Residential));
    TestTrue(TEXT("Both corners and the side tiles receive zoning"), Grid.Find({1, 1})->Use == ECityUse::Residential
        && Grid.Find({1, 3})->Use == ECityUse::Residential && Grid.Find({3, 3})->Use == ECityUse::Residential);
    TestTrue(TEXT("A zone preserves streets and conduits in the rectangle"), Grid.Find({2, 1})->Use == ECityUse::Road
        && Grid.Find({2, 2})->Use == ECityUse::Empty && Grid.Find({2, 2})->bPipe);
    TestTrue(TEXT("Commercial can rezone a rectangle"), Grid.ApplyAreaRectangle(Area, ECityTool::Commercial));
    TestTrue(TEXT("Industrial can rezone a rectangle"), Grid.ApplyAreaRectangle(Area, ECityTool::Industrial));

    FCitySnapshot Budget = Grid.Snapshot();
    Budget.Cash = 12;
    TestTrue(TEXT("Restore a low-budget city"), Grid.Restore(Budget));
    TestFalse(TEXT("The city cannot partially purchase an unaffordable rectangle"),
        Grid.ApplyAreaRectangle(FCityGrid::AreaRectangle({10, 10}, {11, 10}), ECityTool::Industrial));
    TestTrue(TEXT("Both unpurchased lots remain empty"), Grid.Find({10, 10})->Use == ECityUse::Empty && Grid.Find({11, 10})->Use == ECityUse::Empty);
    TestEqual(TEXT("The failed purchase leaves the treasury intact"), Grid.GetCash(), 12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityMoneyDemandSaveTest, "CityPrototype.Grid.BudgetDemandAndSave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityMoneyDemandSaveTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const int32 Initial = Grid.GetCash();
    Grid.Apply({2, 8}, ECityTool::Road);
    TestEqual(TEXT("Building a road charges once"), Grid.GetCash(), Initial - FCityGrid::Cost(ECityTool::Road));
    TestFalse(TEXT("A repeated placement makes no edit"), Grid.Apply({2, 8}, ECityTool::Road));
    TestEqual(TEXT("Repeated placement costs nothing"), Grid.GetCash(), Initial - FCityGrid::Cost(ECityTool::Road));
    Grid.Apply({1, 8}, ECityTool::Plant);
    Grid.Apply({11, 8}, ECityTool::Pump);
    for (int32 X = 2; X <= 10; ++X)
    {
        Grid.Apply({X, 8}, ECityTool::Road);
        Grid.Apply({X, 8}, ECityTool::Line);
        Grid.Apply({X, 8}, ECityTool::Pipe);
        Grid.Apply({X, 7}, ECityTool::Residential);
    }
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(10);
    Grid.AdvanceConstruction(7);
    TestEqual(TEXT("Starter demand fills four homes"), Grid.GetOccupiedLots(), 4);
    const FIntPoint WaitingHome(6, 7);
    TestTrue(TEXT("The fifth home has services and still waits for demand"),
        Grid.Find(WaitingHome)->HasServices() && !Grid.Find(WaitingHome)->bCanDevelop
        && Grid.Find(WaitingHome)->BuildingStage() == EBuildingStage::Unstarted);

    Grid.Apply({8, 9}, ECityTool::Commercial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(7);
    TestTrue(TEXT("Finishing a shop supplies jobs and unlocks more homes"),
        Grid.Find({8, 9})->bOccupied && Grid.Find(WaitingHome)->bCanDevelop);
    Grid.AdvanceConstruction(3);
    TestTrue(TEXT("A new home starts visibly developing"), Grid.Find(WaitingHome)->BuildingStage() == EBuildingStage::Frame);
    const int32 BeforeMonth = Grid.GetCash();
    const int32 ExpectedNet = Grid.GetIncome() - Grid.GetUpkeep();
    Grid.AdvanceBudget(FCityGrid::MonthDuration + 4.0f);
    TestEqual(TEXT("The monthly report uses occupancy and infrastructure costs"), Grid.GetCash(), BeforeMonth + ExpectedNet);
    TestEqual(TEXT("One month elapsed"), Grid.GetMonth(), 2);

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    Save->Focus = FVector(210, -170, 0);
    Save->Yaw = 90.0f;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Save serializes to Unreal's save format"), UGameplayStatics::SaveGameToMemory(Save, Bytes)))
    {
        return false;
    }
    const UCityWorkshopSave* RoundTrip = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestNotNull(TEXT("Save deserializes with its version and camera"), RoundTrip))
    {
        return false;
    }
    FCityGrid Loaded;
    if (!TestTrue(TEXT("Saved tiles and budget restore"), Loaded.Restore(RoundTrip->City)))
    {
        return false;
    }
    TestEqual(TEXT("Camera focus survives serialization"), RoundTrip->Focus, Save->Focus);
    TestEqual(TEXT("The saved construction stage retains its exact progress"),
        Loaded.Find(WaitingHome)->ConstructionSeconds, Grid.Find(WaitingHome)->ConstructionSeconds);
    TestEqual(TEXT("Cash survives save and load"), Loaded.GetCash(), Grid.GetCash());
    TestEqual(TEXT("The month clock survives save and load"), Loaded.Snapshot().MonthTime, 4.0f);
    TestTrue(TEXT("Pipes, cables, and occupancy recompute after load"),
        Loaded.Find({8, 8})->bLine && Loaded.Find({8, 8})->bPipe && Loaded.Find({8, 9})->bOccupied);

    FCitySnapshot Invalid = RoundTrip->City;
    Invalid.Tiles[0].Use = 255;
    TestFalse(TEXT("An unsupported tile rejects a save"), Loaded.Restore(Invalid));
    TestTrue(TEXT("A failed load leaves the live city unchanged"), Loaded.Find({8, 9})->bOccupied);

    FCitySnapshot Legacy;
    Legacy.Month = 1;
    Legacy.Cash = 2400;
    Legacy.Tiles.SetNum(FCityGrid::LegacySize * FCityGrid::LegacySize);
    const FIntPoint OldRoad(4, 5);
    Legacy.Tiles[OldRoad.Y * FCityGrid::LegacySize + OldRoad.X].Use = uint8(ECityUse::Road);
    TestTrue(TEXT("The former 32 by 32 map still loads"), Loaded.Restore(Legacy));
    constexpr int32 Inset = (FCityGrid::Size - FCityGrid::LegacySize) / 2;
    const FIntPoint NewRoad = OldRoad + FIntPoint(Inset, Inset);
    TestTrue(TEXT("The road retains its world position on the expanded map"), Loaded.Find(NewRoad)->Use == ECityUse::Road
        && FCityGrid::Center(NewRoad) == FVector((OldRoad.X + 0.5 - FCityGrid::LegacySize / 2) * FCityGrid::TileSize,
            (OldRoad.Y + 0.5 - FCityGrid::LegacySize / 2) * FCityGrid::TileSize, 0));
    TestEqual(TEXT("The expanded map has 4,096 tiles"), Loaded.Snapshot().Tiles.Num(), 4096);
    TestTrue(TEXT("New land beyond the old boundary can be built on"), Loaded.Apply({2, 2}, ECityTool::Road));

    FCitySnapshot Broke = RoundTrip->City;
    Broke.Cash = 0;
    Loaded.Restore(Broke);
    TestFalse(TEXT("An empty treasury blocks paid building"), Loaded.Apply({1, 12}, ECityTool::Road));
    TestTrue(TEXT("Bulldozing remains free so the city can reduce upkeep"), Loaded.Apply({2, 8}, ECityTool::Bulldoze));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityEnvironmentTest, "CityPrototype.Grid.ParksAndPollution",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityEnvironmentTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Plant(3, 6), Factory(3, 5), NearHome(4, 5), FarHome(8, 5), Park(8, 4);
    Grid.Apply(Plant, ECityTool::Plant);
    Grid.Apply({9, 6}, ECityTool::Pump);
    Grid.Apply({3, 7}, ECityTool::Line);
    Grid.Apply({3, 7}, ECityTool::Pipe);
    for (int32 X = 4; X <= 8; ++X)
    {
        Grid.Apply({X, 6}, ECityTool::Road);
        Grid.Apply({X, 6}, ECityTool::Line);
        Grid.Apply({X, 6}, ECityTool::Pipe);
        Grid.Apply({X, 7}, ECityTool::Line);
        Grid.Apply({X, 7}, ECityTool::Pipe);
    }
    Grid.Apply({3, 4}, ECityTool::Road);
    Grid.Apply({3, 4}, ECityTool::Pipe);
    for (const FIntPoint Position : {FIntPoint(4, 4), FIntPoint(5, 4), FIntPoint(5, 5)})
    {
        Grid.Apply(Position, ECityTool::Pipe);
    }
    Grid.Apply(Factory, ECityTool::Industrial);
    Grid.Apply(NearHome, ECityTool::Residential);
    Grid.Apply(FarHome, ECityTool::Residential);
    Grid.RefreshNetworks();
    TestEqual(TEXT("An unfinished plant emits no pollution"), Grid.Find(NearHome)->Pollution, 0.0f);
    const int32 Cash = Grid.GetCash();
    const int32 Upkeep = Grid.GetUpkeep();
    TestTrue(TEXT("A fountain square can be placed on empty land"), Grid.Apply(Park, ECityTool::Park));
    Grid.RefreshNetworks();
    TestEqual(TEXT("Park placement is charged once"), Grid.GetCash(), Cash - FCityGrid::Cost(ECityTool::Park));
    TestEqual(TEXT("Park upkeep is included"), Grid.GetUpkeep(), Upkeep + 3);
    TestTrue(TEXT("A nearby park raises land value"), Grid.Find(FarHome)->LandValue > 60.0f);
    Grid.AdvanceConstruction(10);
    TestTrue(TEXT("Both sites have the same access to services"), Grid.Find(NearHome)->HasServices() && Grid.Find(FarHome)->HasServices());
    TestTrue(TEXT("An online plant affects nearby land value"), Grid.Find(NearHome)->LandValue < 60.0f);
    Grid.AdvanceConstruction(3);
    TestTrue(TEXT("The home near the park builds faster"), Grid.Find(FarHome)->ConstructionProgress()
        > Grid.Find(NearHome)->ConstructionProgress());
    const float BeforeFactory = Grid.Find(NearHome)->Pollution;
    Grid.AdvanceConstruction(5);
    TestTrue(TEXT("A finished, serviced factory contributes pollution"),
        Grid.Find(Factory)->HasServices() && Grid.Find(NearHome)->Pollution > BeforeFactory);
    FCityGrid Loaded;
    TestTrue(TEXT("A city with a park saves and restores"), Loaded.Restore(Grid.Snapshot()));
    TestEqual(TEXT("Environmental scores are recomputed on load"), Loaded.Find(FarHome)->LandValue, Grid.Find(FarHome)->LandValue);
    Loaded.Apply(Factory, ECityTool::Bulldoze);
    Loaded.RefreshNetworks();
    TestEqual(TEXT("Removing a factory removes its pollution"), Loaded.Find(NearHome)->Pollution, BeforeFactory);
    Loaded.Apply(Park, ECityTool::Bulldoze);
    Loaded.RefreshNetworks();
    TestEqual(TEXT("Removing a park removes its benefit"), Loaded.Find(FarHome)->ParkBenefit, 0.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityDayNightTest, "CityPrototype.Clock.DayNight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityDayNightTest::RunTest(const FString& Parameters)
{
    FCityClock Clock;
    TestEqual(TEXT("A new city starts in daylight"), Clock.NightBlend(), 0.0f);
    Clock.SetHourOfDay(FCityClock::NightHour);
    TestEqual(TEXT("The night shortcut turns on the night lighting"), Clock.NightBlend(), 1.0f);
    Clock.SetSpeed(ECitySpeed::Paused);
    Clock.AdvanceTimeOfDay(Clock.SimulationSeconds(0.2f));
    TestEqual(TEXT("Pausing holds the time of day"), Clock.GetHourOfDay(), FCityClock::NightHour);
    Clock.SetSpeed(ECitySpeed::Quadruple);
    Clock.SetHourOfDay(23.9f);
    for (int32 Step = 0; Step < 4; ++Step)
        Clock.AdvanceTimeOfDay(Clock.SimulationSeconds(0.1875f));
    TestTrue(TEXT("Fast forward advances the hour and wraps past midnight"),
        FMath::IsNearlyEqual(Clock.GetHourOfDay(), 0.1f, 0.001f));
    Clock.SetHourOfDay(18.0f);
    TestTrue(TEXT("Dusk blends the light without a hard switch"), Clock.NightBlend() > 0.0f && Clock.NightBlend() < 1.0f);
    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    TestEqual(TEXT("Saves without an hour use the afternoon default"), Save->HourOfDay, FCityClock::AfternoonHour);
    Save->HourOfDay = FCityClock::NightHour;
    TArray<uint8> Bytes;
    TestTrue(TEXT("The hour can be serialized"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Loaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (TestNotNull(TEXT("The save reloads"), Loaded))
    {
        TestEqual(TEXT("The saved time of day is restored"), Loaded->HourOfDay, FCityClock::NightHour);
    }
    return true;
}

#endif
