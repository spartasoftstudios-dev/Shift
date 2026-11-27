#if WITH_DEV_AUTOMATION_TESTS
#include "CityBoard.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CityPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityFreshCampaignTest, "CityPrototype.UI.FreshCampaign",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityFreshCampaignTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestTrue(TEXT("Title screen offers a new campaign"), HUD && Controller->IsAtTitle())) return false;
    if (!Controller->FoundCity(TEXT("Elm Reach"),TEXT("Rowan"))) return false;
    if (!TestTrue(TEXT("Default founding opens unsettled Medieval land"), Board
        && !Controller->IsAtTitle() && !Board->IsEraDebugEnabled() && Board->GetGrid().GetMonth() == 1 && !Board->GetGrid().HasGrainPetition())) return false;
    const FCityGrid& Grid = Board->GetGrid();

    FCitySnapshot StalledSave = Grid.Snapshot();
    StalledSave.Month = 58;
    StalledSave.Village.MedievalPlaySeconds = -1.0f;
    StalledSave.Hazard.NextMonth = 59;
    StalledSave.ConstructionThisMonth = 250;
    FCityVillageReport& LastReport = StalledSave.Village.Report;
    LastReport.Month = 57;
    LastReport.Households = 5;
    LastReport.Fed = 2;
    LastReport.Watered = 4;
    LastReport.Happiness = 80;
    LastReport.Balance = -25;
    StalledSave.Village.PreviousReport = LastReport;
    StalledSave.Village.PreviousReport.Month = 56;
    const auto Place = [&StalledSave](FIntPoint Position, ECityUse Use) -> FCitySavedTile&
    {
        auto& Lot = StalledSave.Tiles[Position.X + Position.Y * FCityGrid::Size];
        Lot.Use = uint8(Use);
        Lot.ConstructionSeconds = FCityGrid::ConstructionDuration(Use, ECityDevelopment::Local);
        Lot.SettlingSeconds = -1.0f;
        return Lot;
    };
    for (int32 X = 8; X <= 13; ++X) Place({X, 33}, ECityUse::Road);
    for (int32 X : {8, 9, 10, 12, 13}) Place({X, 34}, ECityUse::VillageCottage);
    Place({10, 32}, ECityUse::VillageWell);
    Place({11, 34}, ECityUse::VillageMarket).VillageStock.X = 20;

    FCityGrid Recovery;
    if (!TestTrue(TEXT("The month 58 save recovers two 80 percent town reports despite low food coverage and a deficit"),
        Recovery.Restore(StalledSave) && Recovery.GetEraGoodMonths() == 2)) return false;
    TestFalse(TEXT("Earned happiness progress still needs a connected monument"), Recovery.CanAdvanceEra());
    Place({11, 32}, ECityUse::FoundersMonument);
    TestTrue(TEXT("Calendar credit keeps existing cities from restarting the minimum timer"),
        Recovery.Restore(StalledSave) && Recovery.GetVillage().MedievalPlaySeconds == FCityGrid::MedievalTimeRequired
        && Recovery.GetEraGoodMonths() == 2 && Recovery.CanAdvanceEra());

    StalledSave.Village.PreviousReport.Happiness = 64;
    if (!TestTrue(TEXT("A legacy save counts both known reports without inventing an older report"),
        Recovery.Restore(StalledSave) && Recovery.GetEraGoodMonths() == 1 && !Recovery.CanAdvanceEra())) return false;

    StalledSave.Village.Report.Happiness = 64;
    StalledSave.Village.PreviousReport.Happiness = 80;
    StalledSave.Village.ThirdReportHappiness = 80;
    if (!TestTrue(TEXT("Two qualifying older reports still require a qualifying latest report"),
        Recovery.Restore(StalledSave) && Recovery.GetEraGoodMonths() == 2 && !Recovery.CanAdvanceEra())) return false;
    Recovery.AdvanceBudget(FCityGrid::MonthDuration);
    const auto& Settlement = Recovery.GetVillage().Report;
    TestTrue(TEXT("A new qualifying report and the one before the bad month earn the charter"),
        Settlement.Month == 58 && Settlement.Happiness >= 70 && Settlement.Balance < 0
        && Recovery.GetVillage().ThirdReportHappiness == 80 && Recovery.GetEraGoodMonths() == 2 && Recovery.CanAdvanceEra());

    FCitySnapshot Waiting = Recovery.Snapshot();
    Waiting.Village.MedievalPlaySeconds = 599.0f;
    TestTrue(TEXT("All other requirements leave the charter locked below ten minutes"),
        Recovery.Restore(Waiting) && Recovery.GetVillageHealth() >= 80 && Recovery.GetEraGoodMonths() == 2 && !Recovery.CanAdvanceEra());
    Recovery.AddEraPlayTime(1.0f);
    TestTrue(TEXT("The active timer unlocks the charter and survives a save"),
        Recovery.Restore(Recovery.Snapshot()) && Recovery.CanAdvanceEra() && Recovery.AdvanceEra()
        && Recovery.GetEra() == ECityEra::Industrial);

    Place({10, 32}, ECityUse::Empty);
    Place({11, 34}, ECityUse::Empty).VillageStock = FIntPoint::ZeroValue;
    if (!Recovery.Restore(StalledSave)) return false;
    Recovery.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("A low latest report blocks the charter as the oldest qualifying report expires"),
        Recovery.GetVillage().Report.Happiness < 70 && Recovery.GetEraGoodMonths() == 1
        && Recovery.GetVillageHealth() == 0 && !Recovery.CanAdvanceEra());

    Board->GetClock().SetSpeed(ECitySpeed::Paused);
    static_cast<AActor&>(*Board).Tick(.125f);
    TestEqual(TEXT("Pause stops the era timer"), Grid.GetVillage().MedievalPlaySeconds, 0.0f);
    Board->GetClock().SetSpeed(ECitySpeed::Quadruple);
    static_cast<AActor&>(*Board).Tick(.125f);
    TestEqual(TEXT("Four times speed adds only one frame of active time"), Grid.GetVillage().MedievalPlaySeconds, .125f);
    Board->GetClock().SetSpeed(ECitySpeed::Normal);

    auto Build = [Board](FIntPoint Tile, ECityTool Tool){ Board->Paint(Tile, Tile, Tool); };
    auto RunMonth = [this, Board, &Grid]()
    {
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        const int32 OpeningMonth = Grid.GetMonth();
        for (int32 Step = 0; Step < 164 && Grid.GetMonth() == OpeningMonth; ++Step)
            static_cast<AActor&>(*Board).Tick(.125f);
        AddInfo(FString::Printf(TEXT("M%d %s: fed %d/%d, happiness %d, cash %d, repairs %d, qualifying reports %d"), OpeningMonth,
            Grid.EraName(Grid.GetEra()), Grid.GetVillage().Report.Fed, Grid.GetVillage().Report.Households,
            Grid.GetVillage().Report.Happiness, Grid.GetCash(), Grid.CountUnrepaired(), Grid.GetEraGoodMonths()));
    };
    auto Repair = [&Grid, Build]()
    {
        for (int32 Y = 30; Y <= 37; ++Y)
            for (int32 X = 4; X <= 18; ++X)
                if (Grid.CanApply({X,Y}, ECityTool::Repair)) Build({X,Y}, ECityTool::Repair);
    };
    Board->Paint({5,33},{17,33},ECityTool::Road);
    Board->Paint({9,31},{9,36},ECityTool::Road);
    Board->Paint({13,32},{13,36},ECityTool::Road);
    Board->Paint({9,36},{13,36},ECityTool::Road);
    for (FIntPoint Site : {FIntPoint(8,34),FIntPoint(10,32),FIntPoint(12,34),FIntPoint(14,34),FIntPoint(15,32),FIntPoint(16,34)})
        Build(Site,ECityTool::VillageCottage);
    Build({8,35},ECityTool::VillageWell);
    Build({13,31},ECityTool::VillageWell);
    Build({6,32},ECityTool::VillageFarm);
    Build({8,32},ECityTool::VillageMill);
    Build({12,32},ECityTool::VillageBakery);
    Build({11,34},ECityTool::VillageMarket);
    Build({7,34},ECityTool::VillageGranary);
    Build({11,32},ECityTool::VillageHall);
    Build({17,34}, ECityTool::VillageWell);
    Build({11,35}, ECityTool::FoundersMonument);
    Build({5,32}, ECityTool::VillageFireWatch);

    FCityGrid Paced;
    const FIntPoint FirstCottage(8, 34);
    if (!Paced.Restore(Grid.Snapshot())) return false;
    Paced.AdvanceConstruction(4.5f);
    TestTrue(TEXT("A cottage is still under construction at the former build time"),
        Paced.Find(FirstCottage)->BuildingStage() != EBuildingStage::Complete);
    Paced.AdvanceConstruction(9.5f);
    TestTrue(TEXT("The finished cottage waits for a household"), Paced.Find(FirstCottage)->BuildingStage() == EBuildingStage::Complete
        && !Paced.Find(FirstCottage)->bOccupied);
    Paced.AdvanceConstruction(6.f);
    const auto PendingArrival = Paced.Snapshot();
    TestTrue(TEXT("A move-in in progress survives save and load"),
        Paced.Restore(PendingArrival) && !Paced.Find(FirstCottage)->bOccupied && Paced.Find(FirstCottage)->SettlingSeconds == 6.f);
    Paced.AdvanceConstruction(14.f);
    Paced.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("Settled residents bring in revenue on the regular monthly report"),
        Paced.Find(FirstCottage)->bOccupied && Paced.GetVillage().Report.Households > 0 && Paced.GetLastBudget().Taxes.X > 0);

    FCitySnapshot Hiring = Grid.Snapshot();
    Hiring.CampaignEra = uint8(ECityEra::Modern);
    Hiring.Tiles.Init(FCitySavedTile{}, FCityGrid::Size * FCityGrid::Size);
    const auto HiringTile = [&Hiring](FIntPoint Site, ECityUse Use) -> FCitySavedTile&
    {
        FCitySavedTile& Lot = Hiring.Tiles[Site.X + Site.Y * FCityGrid::Size];
        Lot.Use = uint8(Use);
        Lot.ConstructionSeconds = FCityGrid::ConstructionDuration(Use, ECityDevelopment::Local);
        return Lot;
    };
    HiringTile({3, 11}, ECityUse::Plant);
    HiringTile({4, 11}, ECityUse::Pump);
    for (int32 X = 3; X <= 8; ++X)
    {
        FCitySavedTile& Lane = HiringTile({X, 12}, ECityUse::Road);
        Lane.bLine = Lane.bPipe = true;
        if (X >= 5) HiringTile({X, 13}, ECityUse::Residential).SettlingSeconds = FCityGrid::MoveInDelay({X, 13});
    }
    const FIntPoint Factory(7, 11);
    HiringTile(Factory, ECityUse::Industrial).SettlingSeconds = 0.0f;
    if (!TestTrue(TEXT("The hiring test neighborhood opens with housed job seekers"),
        Paced.Restore(Hiring) && Paced.GetOccupiedHomes() >= 2 && Paced.Find(Factory)->bOccupied)) return false;
    Paced.AdvanceConstruction(6.f);
    TestEqual(TEXT("New residents still need time to find their first job"), Paced.Find(Factory)->Workers, 0);
    Paced.AdvanceConstruction(2.f);
    TestEqual(TEXT("The first job is filled after the search"), Paced.Find(Factory)->Workers, 1);
    Paced.AdvanceConstruction(4.f);
    TestEqual(TEXT("The second hire arrives later"), Paced.Find(Factory)->Workers, 2);
    Paced.AdvanceBudget(FCityGrid::MonthDuration);
    TestTrue(TEXT("The staffed factory produces goods and pays wages"), Paced.Find(Factory)->GoodsStock > 0
        && Paced.GetEmployment().MonthlyWages > 0);

    Board->ResolveGrainPetition(ECityVillageDecision::RationBread);
    bool bFrameMovement = false;
    for (int32 Step=0; Step<240 && !bFrameMovement; ++Step)
    {
        static_cast<AActor&>(*Board).Tick(.125f);
        if (Grid.GetVillageCarts().IsEmpty()) continue;
        const auto Before = Grid.GetVillageCarts()[0];
        static_cast<AActor&>(*Board).Tick(.025f);
        const double Sample = FMath::Min(Before.Route.Length(), Before.Distance + Before.TravelSpeed * .025);
        const FVector Expected = Before.Route.Pose(Sample).GetLocation();
        TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
        for (const auto* Mesh : Meshes)
        {
            if (!Mesh->GetName().StartsWith(TEXT("SM_Cart"))) continue;
            for (int Instance=0; Instance<Mesh->GetInstanceCount(); ++Instance)
            {
                FTransform Actual;
                Mesh->GetInstanceTransform(Instance,Actual);
                bFrameMovement |= Actual.GetLocation().Equals(Expected,.1) &&
                    !Actual.GetLocation().Equals(Before.Route.Pose(Before.Distance).GetLocation(),.5);
            }
        }
        break;
    }
    TestTrue(TEXT("A rendered wagon moves between fixed simulation updates"),bFrameMovement);
    for (int32 Month = 0; Month < 48 && !Grid.CanAdvanceEra(); ++Month)
    {
        Repair();
        if (Grid.HasGrainPetition()) Board->ResolveGrainPetition(ECityVillageDecision::RationBread);
        RunMonth();
    }
    Controller->CheckTutorial();
    TestTrue(TEXT("Actual bread deliveries and a fed town report release the guide to free play"),
        Grid.GetVillage().Report.Fed > 0 && Controller->GetTutorialStep() == INDEX_NONE);
    const auto SaveAndReload = [this, Controller, &Grid](const TCHAR* Label)
    {
        const auto Checkpoint = Grid.Snapshot();
        Controller->SaveCity();
        return TestTrue(Label, Controller->GetNotice() == TEXT("City saved") && Controller->RestoreSavedCity()
            && uint8(Grid.GetEra()) == Checkpoint.CampaignEra && Grid.GetMonth() == Checkpoint.Month
            && Grid.GetCash() == Checkpoint.Cash && Grid.GetEraGoodMonths() == Checkpoint.EraGoodMonths
            && Grid.GetVillage().ThirdReportHappiness == Checkpoint.Village.ThirdReportHappiness
            && Grid.GetVillage().MedievalPlaySeconds == Checkpoint.Village.MedievalPlaySeconds
            && Grid.GetIndustry().Choice == Checkpoint.Industry.Choice
            && Grid.GetIndustry().CharterPlaySeconds == Checkpoint.Industry.CharterPlaySeconds
            && Grid.GetIndustry().CharterReportHistory == Checkpoint.Industry.CharterReportHistory);
    };
    if (!SaveAndReload(TEXT("The earned Medieval charter survives an actual save and reload"))) return false;
    if (!TestTrue(TEXT("Unseeded village can earn its Industrial charter through player decisions"), Board->AdvanceCampaignEra())) return false;
    TestTrue(TEXT("Modern passenger transport is locked until Modern"), !Grid.IsToolAvailable(ECityTool::PassengerRoute));
    bool bSavedIndustrialStreak = false;
    for (int32 Month = 0; Month < 40 && !Grid.CanAdvanceEra(); ++Month)
    {
        Repair();
        if (!Grid.GetIndustry().Choice) Board->ChooseIndustry(ECityIndustryChoice::Market);
        for (FIntPoint Site : {FIntPoint(7,32), FIntPoint(14,32), FIntPoint(15,34), FIntPoint(16,32)})
            if (Grid.CanApply(Site, ECityTool::VillageCottage) && Grid.IndustrialHouseholds() < 9) Build(Site, ECityTool::VillageCottage);
        if (!bSavedIndustrialStreak && Grid.GetEraGoodMonths() == 1)
        {
            bSavedIndustrialStreak = SaveAndReload(TEXT("One qualifying Industrial report and the investment survive reload"));
            if (!bSavedIndustrialStreak) return false;
            Build({4, 33}, ECityTool::Road);
            Controller->SelectTool(ECityTool::VillageFarm);
            Board->SetOverlay(ECityOverlay::Water);
            TestTrue(TEXT("An Industrial undo, selected tool and overlay are present before the transition"),
                Board->CanReplayPlacement(false) && Controller->GetTool() == ECityTool::VillageFarm && Board->GetOverlay() == ECityOverlay::Water);
        }
        RunMonth();
    }
    if (!TestTrue(TEXT("The same fresh town earns and accepts the Modern Charter without a debug skip"),
        Grid.GetEra() == ECityEra::Industrial && Grid.CanAdvanceEra() && Board->AdvanceCampaignEra()
        && Grid.GetEra() == ECityEra::Modern)) return false;
    TestTrue(TEXT("Accepting the Modern Charter clears Industrial editing state and unlocks Modern services"),
        bSavedIndustrialStreak && !Board->CanReplayPlacement(false) && !Board->CanReplayPlacement(true)
        && Controller->GetTool() == ECityTool::Inspect && Board->GetOverlay() == ECityOverlay::None
        && Grid.IsToolAvailable(ECityTool::BusRoute) && Grid.IsToolAvailable(ECityTool::PassengerRoute) && Grid.IsToolAvailable(ECityTool::Hospital));
    TestTrue(TEXT("The original home and monument remain available after entering Modern"),
        Grid.Find({8,34})->Use == ECityUse::VillageCottage && Grid.Find({11,35})->Use == ECityUse::FoundersMonument);
    if (!SaveAndReload(TEXT("The upgraded Modern town is loadable through the normal save entry point"))) return false;
    FCityGrid LongSession;
    if (!LongSession.Restore(Grid.Snapshot())) return false;
    for (int32 Month = 0; Month < 60; ++Month)
    {
        for (int32 Step = 0; Step < 160; ++Step)
        {
            LongSession.AdvanceHazard(.125f);
            LongSession.AdvanceVillage(.125f);
            LongSession.AdvanceBudget(.125f);
            LongSession.AdvanceConstruction(.125f);
        }
        if (Month % 6 == 5)
        {
            const auto Checkpoint = LongSession.Snapshot();
            if (!TestTrue(TEXT("Extended Modern session can resume after each six-month period"), LongSession.Restore(Checkpoint))) return false;
        }
    }
    AddInfo(FString::Printf(TEXT("20 simulated minutes in Modern: month %d, disaster cycles %d, last election month %d"),
        LongSession.GetMonth(), LongSession.GetHazard().Event, LongSession.GetPolitics().LastElection.Month));
    TestTrue(TEXT("Disasters and elections continued during the extended run"), LongSession.GetHazard().Event >= 3
        && LongSession.GetPolitics().LastElection.Month > 0);
    return true;
}
#endif
