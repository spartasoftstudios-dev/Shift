#if WITH_DEV_AUTOMATION_TESTS
#include "CityBoard.h"
#include "CityPlayer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityBoroughTest,"CityPrototype.UI.Borough",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityBoroughTest::RunTest(const FString&)
{
    auto* World=GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC=World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* Board=PC ? PC->GetBoard() : nullptr;
    if (!TestTrue(TEXT("Open the Medieval test village"), Board && Board->GetGrid().IsVillage())) return false;
    const auto& Grid=Board->GetGrid();
    const auto Original=Grid.Snapshot();
    TArray<FIntPoint> Path;
    int32 Price=0;
    TestTrue(TEXT("A bend crosses an existing lane without charging for it"),
        Grid.PlanRoad({17,33},{20,35},false,Path,Price) && Price==125 && Path.Contains(FIntPoint(20,33)) && Path.Num()==6);
    TestTrue(TEXT("Shift previews the alternate bend"),
        Grid.PlanRoad({17,33},{20,35},true,Path,Price) && Path.Contains(FIntPoint(17,35)));
    const int32 OpeningCash=Grid.GetCash();
    TestFalse(TEXT("A route through an occupied home is rejected"),Board->BuildRoad({15,32},{20,32},false));
    TestTrue(TEXT("Rejected route changes neither cash nor terrain"),Grid.GetCash()==OpeningCash && Grid.Find({20,32})->Use==ECityUse::Empty);
    TestTrue(TEXT("Valid stroke charges exactly its preview price"), Board->BuildRoad({17,33},{20,35},false) && Grid.GetCash()==OpeningCash-125);
    static_cast<AActor&>(*Board).Tick(.016f);
    TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    TestTrue(TEXT("A paused builder still sees the road placement dust"), Meshes.ContainsByPredicate([](const auto* M){
        return M->GetName()==TEXT("PlacementPuffs") && M->GetInstanceCount()>0;
    }));
    for (int Era=0; Era<4; ++Era)
    {
        auto Snapshot=Original;
        Snapshot.CampaignEra=Era;
        if (!Board->RestoreCity(Snapshot)) return false;
        TSet<FString> Homes,Shops,Works;
        for (int X=0;X<30;++X)
        {
            const FIntPoint P(X,7);
            Homes.Add(Board->GetBuildingName(P,Era ? ECityUse::Residential : ECityUse::VillageCottage));
            if (Era)
            {
                Shops.Add(Board->GetBuildingName(P,ECityUse::Commercial));
                Works.Add(Board->GetBuildingName(P,ECityUse::Industrial));
            }
        }
        if (!Era)
        {
            for (auto Use : {ECityUse::VillageMarket,ECityUse::Butcher,ECityUse::Clothier}) Shops.Add(Board->GetBuildingName({1,1},Use));
            for (auto Use : {ECityUse::VillageFarm,ECityUse::Tannery,ECityUse::Smithy}) Works.Add(Board->GetBuildingName({1,1},Use));
        }
        TestTrue(FString::Printf(TEXT("Era %d offers five homes and three of each business"),Era),Homes.Num()>=5 && Shops.Num()>=3 && Works.Num()>=3);
    }
    if (!Board->RestoreCity(Original)) return false;
    const FIntPoint Sites[]={{6,34},{7,32},{10,34},{14,32}};
    const ECityTool Trades[]={ECityTool::Butcher,ECityTool::Clothier,ECityTool::Tannery,ECityTool::Smithy};
    for (int I=0;I<4;++I)
    {
        Board->Paint(Sites[I],Sites[I],Trades[I]);
        TestTrue(TEXT("Trade starts in construction"), Grid.Find(Sites[I])->Use==FCityGrid::PlacementUse(Trades[I]) &&
            Grid.Find(Sites[I])->BuildingStage()!=EBuildingStage::Complete);
    }
    for (int I=0;I<8*8;++I)
    {
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        static_cast<AActor&>(*Board).Tick(.125f);
    }
    for (auto Site : Sites) TestTrue(TEXT("Connected trade opens after construction"),Grid.Find(Site)->bOccupied);
    const auto Saved=Grid.Snapshot();
    auto Settle=[&](FCitySnapshot S)
    {
        FCityGrid Local;
        TestTrue(TEXT("The district survives restoring its snapshot"),Local.Restore(S));
        for (int I=0;I<320;++I) {Local.AdvanceVillage(.125f);Local.AdvanceBudget(.125f);}
        return Local.GetVillage().Report;
    };
    const auto Open=Settle(Saved);
    auto Baseline=Saved;
    for (FIntPoint P : Sites) Baseline.Tiles[P.X+P.Y*FCityGrid::Size]={};
    const auto Plain=Settle(Baseline);
    auto Isolated=Saved;
    for (auto& Tile:Isolated.Tiles) if (Tile.Use==uint8(ECityUse::Road)) Tile={};
    const auto Cut=Settle(Isolated);
    TestTrue(TEXT("Both branches earn dues only where routes support customers and production"),
        Open.RetailDues>0 && Open.WorkshopDues>0 && Cut.RetailDues==0 && Cut.WorkshopDues==0);
    TestTrue(TEXT("A healthy six-home town can fund a new cottage within two months"),
        Plain.Balance*2 >= FCityGrid::Cost(ECityTool::VillageCottage));
    TestTrue(TEXT("Working trades increase the surplus after their upkeep"),Open.Balance>Plain.Balance);
    AddInfo(FString::Printf(TEXT("Six-home month: basic surplus %d, with trades %d, retail dues %d, workshop dues %d, operating costs %d."),
        Plain.Balance,Open.Balance,Open.RetailDues,Open.WorkshopDues,Open.Upkeep));
    FString Folder;
    if (FParse::Value(FCommandLine::Get(),TEXT("CityHUDCapture="),Folder))
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,TEXT("Borough.png")),false,false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityFrontageTest, "CityPrototype.UI.Frontage",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityFrontageTest::RunTest(const FString&)
{
    auto* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* Board = PC ? PC->GetBoard() : nullptr;
    if (!TestTrue(TEXT("The River Valley showcase is open"), Board && Board->GetGrid().IsVillage())) return false;
    const FCitySnapshot Original = Board->GetGrid().Snapshot();
    const FIntPoint Lot(12, 31);
    const auto At = [](FCitySnapshot& Snapshot, FIntPoint Point) -> FCitySavedTile&
    {
        return Snapshot.Tiles[Point.X + Point.Y * FCityGrid::Size];
    };
    const auto FindPose = [Board](const FString& Name, FIntPoint Point) -> TOptional<FTransform>
    {
        const FVector Center = FCityGrid::Center(Point);
        for (const auto* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (Mesh->GetName() != Name) continue;
            for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
            {
                FTransform Pose;
                if (Mesh->GetInstanceTransform(Index, Pose) && FVector::DistSquaredXY(Pose.GetLocation(), Center) < 1.0)
                    return Pose;
            }
        }
        return {};
    };
    static const TCHAR* Homes[] = {TEXT("SM_JettyHouse"), TEXT("SM_OverseerVilla"), TEXT("SM_CourtyardHome"), TEXT("SM_CanopyHome")};
    for (int32 Era = 0; Era < 4; ++Era)
    {
        for (const FIntPoint& Direction : FCityGrid::Directions)
        {
            FCitySnapshot Setup = Original;
            Setup.CampaignEra = Era;
            Setup.Tiles.Reset();
            Setup.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
            At(Setup, Lot + Direction).Use = uint8(ECityUse::Road);
            if (!Board->RestoreCity(Setup)) return false;
            const ECityTool Tool = Era ? ECityTool::Residential : ECityTool::VillageCottage;
            Board->ShowCursor(Lot, Tool);
            const TOptional<FTransform> Ghost = FindPose(FString(TEXT("Ghost_")) + Homes[Era], Lot);
            const FVector Roadward(Direction.X, Direction.Y, 0);
            TestTrue(TEXT("Each era's placement ghost faces an adjacent road on any side"),
                Ghost && Ghost->TransformVectorNoScale(FVector(0, -1, 0)).Equals(Roadward, .001));

            FCitySavedTile& House = At(Setup, Lot);
            House.Use = uint8(FCityGrid::PlacementUse(Tool));
            House.ConstructionSeconds = FCityGrid::ConstructionDuration(ECityUse(House.Use), ECityDevelopment::Local);
            if (!Board->RestoreCity(Setup)) return false;
            const TOptional<FTransform> Building = FindPose(Homes[Era], Lot);
            TestTrue(TEXT("The completed facade matches the placement preview"),
                Building && Ghost && Building->GetRotation().Equals(Ghost->GetRotation(), .001));
            TestTrue(TEXT("The live lot also records the correct frontage"),
                Board->GetGrid().Find(Lot)->RoadFrontage == Direction);
        }
    }

    FCitySnapshot Corner = Original;
    Corner.CampaignEra = uint8(ECityEra::Modern);
    Corner.Cash = 3000;
    Corner.Tiles.Reset();
    Corner.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
    const FIntPoint FirstSide(1, 0);
    const FIntPoint SecondSide(0, -1);
    At(Corner, Lot + FirstSide).Use = uint8(ECityUse::Road);
    if (!Board->RestoreCity(Corner)) return false;
    Board->ShowCursor(Lot, ECityTool::Pump);
    const TOptional<FTransform> PumpGhost = FindPose(TEXT("Ghost_SM_WaterPump"), Lot);
    TestTrue(TEXT("The legacy water station uses its native facade orientation"),
        PumpGhost && PumpGhost->TransformVectorNoScale(FVector(0, 1, 0)).Equals(FVector(1, 0, 0), .001));
    FCitySavedTile& Pump = At(Corner, Lot);
    Pump.Use = uint8(ECityUse::Pump);
    Pump.ConstructionSeconds = FCityGrid::ConstructionDuration(ECityUse::Pump, ECityDevelopment::Local);
    if (!Board->RestoreCity(Corner)) return false;
    TestTrue(TEXT("A utility keeps its entrance when another road is added"),
        Board->BuildRoad(Lot + SecondSide, Lot + SecondSide, false) && Board->GetGrid().Find(Lot)->RoadFrontage == FirstSide);
    Board->Paint(Lot + FirstSide, Lot + FirstSide, ECityTool::Bulldoze);
    const TOptional<FTransform> Reconnected = FindPose(TEXT("SM_WaterPump"), Lot);
    TestTrue(TEXT("Removing the frontage road redirects the utility to the remaining road"),
        Reconnected && Reconnected->TransformVectorNoScale(FVector(0, 1, 0)).Equals(FVector(0, -1, 0), .001));

    if (!Board->RestoreCity(Original)) return false;
    auto NearRiver = Original;
    NearRiver.Tiles.Reset();
    NearRiver.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
    for (int32 Y = 23; Y < 43; ++Y)
    {
        for (int32 X = 5; X <= 17; ++X)
        {
            const int32 RiverX = X - 5;
            At(NearRiver, {RiverX, Y}) = Original.Tiles[X + Y * FCityGrid::Size];
        }
    }
    if (!Board->RestoreCity(NearRiver)) return false;
    int32 PathStones = 0, Fences = 0, Reeds = 0;
    for (const auto* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
    {
        if (Mesh->GetName() == TEXT("FootpathStone")) PathStones += Mesh->GetInstanceCount();
        if (Mesh->GetName() == TEXT("YardTimber")) Fences += Mesh->GetInstanceCount();
        if (Mesh->GetName() == TEXT("SM_RiverReeds")) Reeds += Mesh->GetInstanceCount();
    }
    TestTrue(TEXT("Roadside homes draw walkways, fences and river reeds"),
        PathStones > 0 && Fences > 0 && Reeds > 0);
    Board->ShowCursor({}, ECityTool::Inspect);
    PC->FocusOnLot({4, 33});
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, TEXT("Riverfront.png")), false, false);
    return true;
}
#endif

