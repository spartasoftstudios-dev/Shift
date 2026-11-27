#include "CityPlayer.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CityBoard.h"
#include "CityMobility.h"
#include "InputKeyEventArgs.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FKey ToolKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
    EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero, EKeys::I, EKeys::K};
constexpr float MinZoom = 520.0f;
constexpr float MaxZoom = 20500.0f;
const TCHAR* SaveSlot = TEXT("CityWorkshop");
}

ACityGameMode::ACityGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = nullptr;
    PlayerControllerClass = ACityController::StaticClass();
    HUDClass = ACityHUD::StaticClass();
    static ConstructorHelpers::FObjectFinder<UTextureCube> Daylight(
        TEXT("/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap"));
    SkyCubemap = Daylight.Object;
}

void ACityGameMode::StartPlay()
{
    Board = GetWorld()->SpawnActor<ACityBoard>();
    if (Board)
    {
        AddTickPrerequisiteActor(Board);
    }
    Mobility = GetWorld()->SpawnActor<ACityMobility>();
    if (Mobility)
    {
        Mobility->SetBoard(Board);
    }
    Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-47, -131, 0));
    if (Sun)
    {
        UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetLightSourceAngle(7.2f);
        Light->SetLightSourceSoftAngle(1.65f);
        Light->SetShadowBias(0.32f);
        Light->SetShadowSlopeBias(0.60f);
        Light->SetShadowAmount(0.64f);
        // Distance-field shadows follow the geometry instead of the orthographic frustum.
        Light->SetDynamicShadowDistanceMovableLight(0.0f);
        Light->DistanceFieldShadowDistance = 40000.0f;
        Light->TraceDistance = 3500.0f;
        Light->SetUseRayTracedDistanceFieldShadows(true);
        Light->ContactShadowLengthInWS = true;
        Light->ContactShadowLength = 9.0f;
        Light->ContactShadowCastingIntensity = 0.33f;
        Light->ContactShadowNonCastingIntensity = 0.08f;
        Light->SetVolumetricScatteringIntensity(0.45f);
        Light->SetForwardShadingPriority(1);
    }
    Sky = GetWorld()->SpawnActor<ASkyLight>();
    if (Sky)
    {
        USkyLightComponent* Light = Sky->GetLightComponent();
        Light->SetMobility(EComponentMobility::Movable);
        Light->SourceType = SLS_SpecifiedCubemap;
        Light->SetCubemap(SkyCubemap);
        Light->SetLowerHemisphereColor(FLinearColor(0.39f, 0.48f, 0.55f));
    }
    Grade = GetWorld()->SpawnActor<APostProcessVolume>();
    if (Grade)
    {
        Grade->bUnbound = true;
        Grade->Settings.bOverride_BloomIntensity = true;
        Grade->Settings.BloomIntensity = 0.12f;
        Grade->Settings.bOverride_BloomThreshold = true;
        Grade->Settings.BloomThreshold = 1.25f;
        Grade->Settings.bOverride_VignetteIntensity = true;
        Grade->Settings.VignetteIntensity = 0.0f;
        Grade->Settings.bOverride_ColorSaturation = true;
        Grade->Settings.ColorSaturation = FVector4(1.01, 1.02, 1.02, 1.0);
        Grade->Settings.bOverride_ColorGainShadows = true;
        Grade->Settings.bOverride_ColorOffsetShadows = true;
        Grade->Settings.bOverride_AmbientOcclusionIntensity = true;
        Grade->Settings.AmbientOcclusionIntensity = 0.48f;
        Grade->Settings.bOverride_AmbientOcclusionRadiusInWS = true;
        Grade->Settings.AmbientOcclusionRadiusInWS = true;
        Grade->Settings.bOverride_AmbientOcclusionRadius = true;
        Grade->Settings.AmbientOcclusionRadius = 46.0f;
    }
    ValleyFog = GetWorld()->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 60), FRotator::ZeroRotator);
    if (ValleyFog)
    {
        UExponentialHeightFogComponent* Mist = ValleyFog->GetComponent();
        Mist->SetFogHeightFalloff(0.48f);
        Mist->SetFogMaxOpacity(0.16f);
        Mist->SetVolumetricFog(true);
        Mist->SetVolumetricFogDistance(26000.0f);
        Mist->SetVolumetricFogScatteringDistribution(0.20f);
        Mist->SetVolumetricFogAlbedo(FColor(229, 240, 255));
        Mist->SetVolumetricFogExtinctionScale(0.65f);
    }
    Super::StartPlay();
    UpdateDaylight();
}

void ACityGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateDaylight();
}

void ACityGameMode::UpdateDaylight()
{
    if (!Board)
    {
        return;
    }
    const FCityClock& Clock = Board->GetClock();
    const float Hour = Clock.GetHourOfDay();
    const bool bStorm = Board->GetGrid().GetHazard().Kind == uint8(ECityHazard::Flood);
    if (FMath::IsNearlyEqual(Hour, LastLitHour, 0.025f) && bStorm == bLastFloodLighting)
    {
        return;
    }
    LastLitHour = Hour;
    bLastFloodLighting = bStorm;
    const float Height = Clock.SunHeight();
    const float DirectDay = FMath::SmoothStep(-0.075f, 0.54f, Height);
    const float SkyDay = FMath::SmoothStep(-0.29f, 0.40f, Height);
    const float WarmLight = FMath::SmoothStep(-0.24f, 0.18f, Height);
    // Interior light starts rising while the horizon still holds daylight.
    const float WindowGlow = 1.0f - FMath::SmoothStep(-0.22f, 0.30f, Height);
    if (Sun)
    {
        const float Pitch = -17.0f - FMath::Lerp(18.0f, 46.0f, DirectDay) * FMath::Abs(Height);
        Sun->SetActorRotation(FRotator(Pitch, -131.0f + (Hour - 14.0f) * 15.0f, 0));
        ULightComponent* Key = Sun->GetLightComponent();
        const FLinearColor SunColor = FMath::Lerp(FLinearColor(1.0f, 0.74f, 0.57f),
            FLinearColor(1.0f, 0.96f, 0.87f), FMath::SmoothStep(0.02f, 0.58f, Height));
        Key->SetLightColor(FMath::Lerp(FLinearColor(0.52f, 0.69f, 1.0f), SunColor, WarmLight));
        Key->SetIntensity(FMath::Lerp(0.42f, 2.27f, DirectDay) * (bStorm ? .53f : 1.0f));
    }
    if (Sky)
    {
        USkyLightComponent* Fill = Sky->GetLightComponent();
        Fill->SetIntensity(FMath::Lerp(.83f, 1.43f, SkyDay) * (bStorm ? .84f : 1.0f));
        Fill->SetLightColor(FMath::Lerp(FLinearColor(0.44f, 0.66f, 1.0f),
            FLinearColor(0.94f, 1.0f, 1.0f), SkyDay));
    }
    if (Grade)
    {
        const double BlueHour = 1.0 - SkyDay;
        Grade->Settings.BloomIntensity = FMath::Lerp(0.12f, 0.30f, WindowGlow);
        Grade->Settings.AmbientOcclusionIntensity = FMath::Lerp(0.35f, 0.48f, SkyDay);
        Grade->Settings.ColorSaturation.W = FMath::Lerp(1.085, 1.015, static_cast<double>(WindowGlow));
        Grade->Settings.ColorGainShadows = FMath::Lerp(FVector4(1, 1, 1, 1), FVector4(.97, 1.04, 1.15, 1), BlueHour);
        Grade->Settings.ColorOffsetShadows = FVector4(.007 * BlueHour, .012 * BlueHour, .052 * BlueHour, 0);
    }
    if (ValleyFog)
    {
        UExponentialHeightFogComponent* Mist = ValleyFog->GetComponent();
        const float Twilight = 1.0f - FMath::SmoothStep(0.0f, 0.40f, FMath::Abs(Height));
        Mist->SetFogDensity(0.009f + 0.018f * Twilight + (bStorm ? 0.018f : 0.0f));
        Mist->SetFogInscatteringColor(FMath::Lerp(FLinearColor(0.20f, 0.29f, 0.46f),
            FLinearColor(0.62f, 0.72f, 0.76f), SkyDay));
    }
    if (!FMath::IsNearlyEqual(WindowGlow, LastWindowGlow, 0.002f))
    {
        LastWindowGlow = WindowGlow;
        Board->SetNightLighting(WindowGlow);
    }
}

void ACityController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController())
    {
        return;
    }
    bShowMouseCursor = true;
    bAutoManageActiveCameraTarget = false;
    FInputModeGameAndUI InputMode;
    InputMode.SetHideCursorDuringCapture(false);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    SetInputMode(InputMode);
    CityCamera = GetWorld()->SpawnActor<ACameraActor>();
    if (CityCamera)
    {
        UCameraComponent* Camera = CityCamera->GetCameraComponent();
        Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
        Camera->SetAutoCalculateOrthoPlanes(false);
        Camera->SetOrthoNearClipPlane(10.0f);
        Camera->SetOrthoFarClipPlane(44000.0f);
        Camera->SetUpdateOrthoPlanes(true);
        Camera->SetUseCameraHeightAsViewTarget(true);
        Camera->SetConstraintAspectRatio(false);
        UpdateCamera();
        SetViewTarget(CityCamera);
    }
    const bool bVillageShowcase = FParse::Param(FCommandLine::Get(), TEXT("CityVillageShowcase"));
    bAtTitle = FParse::Param(FCommandLine::Get(), TEXT("CityMainMenu")) || (!bVillageShowcase
        && !FParse::Param(FCommandLine::Get(), TEXT("CityShowcase")) && !FParse::Param(FCommandLine::Get(), TEXT("CitySandbox")));
    if (bAtTitle && GetBoard() && GetBoard()->PrepareTitleCity())
    {
        Focus = FCityGrid::Center({14,32});
        Pitch = TargetPitch = 34.f;
        Yaw = TargetYaw = 32.f;
        Zoom = TargetZoom = 5750.f;
        UpdateCamera();
        bTitleSaveAvailable = HasSavedCity();
        UE_LOG(LogTemp, Display, TEXT("River Valley main menu ready"));
        return;
    }
    if (bVillageShowcase && GetBoard() && GetBoard()->PrepareVillageShowcase())
    {
        if (!bAtTitle && FParse::Param(FCommandLine::Get(), TEXT("CityIndustryCharter")) && GetBoard()->PrepareIndustrialCharter())
        {
            UE_LOG(LogTemp, Display, TEXT("River Valley Industrial charter ready"));
        }
        if (!bAtTitle && FParse::Param(FCommandLine::Get(), TEXT("CityIndustrialStart")) && GetBoard()->GetGrid().IsVillage()
            && GetBoard()->AdvanceCampaignEra(true))
        {
            UE_LOG(LogTemp, Display, TEXT("Industrial to Modern playtest ready"));
        }
        const bool bNextHarvest = FParse::Param(FCommandLine::Get(), TEXT("CityNextHarvest"));
        Focus = FCityGrid::Center(bNextHarvest ? FIntPoint(11, 35) : FIntPoint(11, 33));
        Zoom = TargetZoom = bNextHarvest ? 3500.0f : 2730.0f;
        Tool = ECityTool::Inspect;
        GetBoard()->GetClock().SetHourOfDay(15.4f);
        GetBoard()->GetClock().SetSpeed(ECitySpeed::Paused);
        UpdateCamera();
        UE_LOG(LogTemp, Display, TEXT("River Valley village ready"));
    }
    else if (FParse::Param(FCommandLine::Get(), TEXT("CityShowcase")) && GetBoard())
    {
        LoadCity();
        if (FParse::Param(FCommandLine::Get(), TEXT("CityTradeShowcase")))
        {
            if (const TOptional<FIntPoint> Depot = GetBoard()->PrepareTradeShowcase(); Depot)
            {
                const TOptional<FIntPoint> Port = FParse::Param(FCommandLine::Get(), TEXT("CityMultimodalShowcase"))
                    ? GetBoard()->PrepareMultimodalShowcase() : TOptional<FIntPoint>();
                Focus = Port ? FCityGrid::Center(*Port) + FVector(-1360, -110, 0) : FCityGrid::Center(*Depot + FIntPoint(-3, -1));
                Zoom = TargetZoom = Port ? 4150.0f : 2750.0f;
                GetBoard()->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
                UpdateCamera();
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("CityTransitShowcase")))
        {
            if (const TOptional<FIntPoint> Center = GetBoard()->PrepareTransitShowcase())
            {
                Focus = FCityGrid::Center(*Center) + FVector(145, 80, 0);
                Zoom = TargetZoom = 3300.0f;
                GetBoard()->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
                UpdateCamera();
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("CityStartAtNight")))
        {
            GetBoard()->GetClock().SetHourOfDay(FCityClock::NightHour);
        }
        const bool bHousingShowcase = FParse::Param(FCommandLine::Get(), TEXT("CityHousingShowcase"));
        const bool bTourismShowcase = FParse::Param(FCommandLine::Get(), TEXT("CityTourismShowcase"));
        if (bTourismShowcase || bHousingShowcase || FParse::Param(FCommandLine::Get(), TEXT("CityEconomyShowcase")))
        {
            if (const TOptional<FIntPoint> Center = GetBoard()->PrepareEconomyShowcase())
            {
                const TOptional<FIntPoint> HousingCenter = bHousingShowcase ? GetBoard()->PrepareHousingShowcase() : TOptional<FIntPoint>();
                Focus = FCityGrid::Center(HousingCenter.Get(*Center));
                Zoom = TargetZoom = 2550.0f;
                UpdateCamera();
            }
        }
        ECitySpeed StartSpeed = FParse::Param(FCommandLine::Get(), TEXT("CityTransitShowcase")) ? ECitySpeed::Normal : ECitySpeed::Half;
        if (bTourismShowcase)
        {
            if (const TOptional<FIntPoint> Market = GetBoard()->PrepareTourismShowcase())
            {
                Focus = FCityGrid::Center(*Market) + FVector(-440, 0, 0);
                Zoom = TargetZoom = 2950.0f;
                Tool = ECityTool::Inspect;
                InspectedCell = *Market;
                StartSpeed = ECitySpeed::Paused;
                GetBoard()->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
                UpdateCamera();
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("CityDowntownShowcase")))
        {
            if (const TOptional<FIntPoint> Center = GetBoard()->PrepareDowntownShowcase())
            {
                Focus = FCityGrid::Center(*Center) + FVector(240, 30, 0);
                Zoom = TargetZoom = 2900.0f;
                Tool = ECityTool::Inspect;
                StartSpeed = ECitySpeed::Paused;
                GetBoard()->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
                UpdateCamera();
            }
        }
        GetBoard()->GetClock().SetSpeed(StartSpeed);
    }
}

ACityBoard* ACityController::GetBoard() const
{
    const ACityGameMode* Mode = GetWorld()->GetAuthGameMode<ACityGameMode>();
    return Mode ? Mode->Board.Get() : nullptr;
}

const ACityMobility* ACityController::GetMobility() const
{
    const ACityGameMode* Mode = GetWorld()->GetAuthGameMode<ACityGameMode>();
    return Mode ? Mode->Mobility.Get() : nullptr;
}

void ACityController::SetupInputComponent()
{
    Super::SetupInputComponent();
    for (const FKey& Key : ToolKeys)
    {
        InputComponent->BindKey(Key, IE_Pressed, this, &ACityController::SetToolKey);
    }
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ACityController::BeginStroke);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ACityController::ReleaseStroke);
    InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ACityController::ZoomIn);
    InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ACityController::ZoomOut);
    InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ACityController::RotateLeft);
    InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ACityController::RotateRight);
    InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ACityController::TogglePowerOverlay);
    InputComponent->BindKey(EKeys::V, IE_Pressed, this, &ACityController::ToggleWaterOverlay);
    InputComponent->BindKey(EKeys::L, IE_Pressed, this, &ACityController::ToggleLandOverlay);
    InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ACityController::TogglePollutionOverlay);
    InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ACityController::ToggleTrafficOverlay);
    InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ACityController::ToggleWasteOverlay);
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACityController::ToggleSimulationPause);
    InputComponent->BindKey(EKeys::N, IE_Pressed, this, &ACityController::JumpDayNight);
    InputComponent->BindKey(EKeys::LeftBracket, IE_Pressed, this, &ACityController::SlowSimulation);
    InputComponent->BindKey(EKeys::RightBracket, IE_Pressed, this, &ACityController::SpeedUpSimulation);
    InputComponent->BindKey(EKeys::F5, IE_Pressed, this, &ACityController::SaveCity);
    InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ACityController::LoadCity);
    InputComponent->BindKey(EKeys::Home, IE_Pressed, this, &ACityController::ResetCamera);
    InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &ACityController::ToggleCityNeeds);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ACityController::DismissPanels);
}

void ACityController::SetToolKey(FKey Key)
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ToolKeys); ++Index)
    {
        if (ToolKeys[Index] == Key)
        {
            SelectTool(static_cast<ECityTool>(Index));
            break;
        }
    }
}

void ACityController::SelectTool(ECityTool Choice)
{
    if (const ACityBoard* Board = GetBoard(); Board && !Board->GetGrid().IsToolAvailable(Choice)) return;
    Tool = Choice;
    TransitOrigin.Reset();
    TransitHint.Reset();
    EndStroke();
    if (ACityHUD* HUD = GetHUD<ACityHUD>())
    {
        HUD->CloseMenus();
    }
    if (Choice == ECityTool::Inspect)
    {
        return;
    }
    InspectedCell.Reset();
    if (ACityBoard* Board = GetBoard())
    {
        const FCityCivicSpec* Spec = FCityGrid::CivicSpec(Choice);
        if (Board->GetOverlay() == ECityOverlay::Waste && Spec && Spec->WasteCapacity > 0)
        {
            return;
        }
        if (Board->GetOverlay() == ECityOverlay::Traffic
            && (Choice == ECityTool::Road || Choice == ECityTool::Bulldoze || Choice == ECityTool::Signal))
        {
            return;
        }
        Board->SetOverlay(Choice == ECityTool::Line ? ECityOverlay::Power
            : Choice == ECityTool::Pipe ? ECityOverlay::Water : ECityOverlay::None);
    }
}

void ACityController::ToggleCityNeeds()
{
    EndStroke();
    if (ACityHUD* HUD = GetHUD<ACityHUD>())
    {
        HUD->ToggleAdvisors();
    }
}

void ACityController::DismissPanels()
{
    TransitOrigin.Reset();
    TransitHint.Reset();
    EndStroke();
    if (ACityHUD* HUD = GetHUD<ACityHUD>())
    {
        HUD->BackMenu();
    }
}

bool ACityController::JumpToServiceGap(ECityService Service, TOptional<FIntPoint> PreferredLot)
{
    ACityBoard* Board = GetBoard();
    if (!Board)
    {
        return false;
    }
    const TConstArrayView<FIntPoint> Lots = Board->GetGrid().GetServiceGaps(Service);
    if (Lots.IsEmpty())
    {
        return false;
    }
    EndStroke();
    const int32 Previous = SelectedService == Service && ServiceTarget.IsSet() ? Lots.Find(*ServiceTarget) : INDEX_NONE;
    SelectedService = Service;
    ServiceTarget = PreferredLot.IsSet() && Lots.Contains(*PreferredLot) ? *PreferredLot : Lots[(Previous + 1) % Lots.Num()];
    constexpr ECityOverlay ServiceLayers[] = {ECityOverlay::None, ECityOverlay::Power, ECityOverlay::Water, ECityOverlay::Waste};
    static_assert(UE_ARRAY_COUNT(ServiceLayers) == static_cast<int32>(ECityService::Count));
    Board->SetOverlay(ServiceLayers[static_cast<int32>(Service)]);
    Board->ShowServiceGaps(Lots, ServiceTarget);
    ServiceRevision = Board->GetStreetRevision();
    FocusOnLot(*ServiceTarget);
    return true;
}

void ACityController::FocusOnLot(FIntPoint Lot)
{
    Focus = FCityGrid::Center(Lot);
    Zoom = TargetZoom = FMath::Min(Zoom, 2400.0f);
    ZoomAnchorOffset.Reset();
    CameraDragPosition.Reset();
    UpdateCamera();
}

void ACityController::UpdateServiceMarkers()
{
    if (!SelectedService.IsSet())
    {
        return;
    }
    ACityBoard* Board = GetBoard();
    const ACityHUD* HUD = GetHUD<ACityHUD>();
    if (!Board)
    {
        return;
    }
    const TConstArrayView<FIntPoint> Lots = Board->GetGrid().GetServiceGaps(*SelectedService);
    if (!HUD || !HUD->IsShowingServiceAlerts() || Lots.IsEmpty())
    {
        SelectedService.Reset();
        ServiceTarget.Reset();
        Board->ShowServiceGaps({}, {});
    }
    else if (ServiceRevision != Board->GetStreetRevision())
    {
        if (ServiceTarget.IsSet() && !Lots.Contains(*ServiceTarget))
        {
            ServiceTarget.Reset();
        }
        Board->ShowServiceGaps(Lots, ServiceTarget);
        ServiceRevision = Board->GetStreetRevision();
    }
}

void ACityController::UpdateCivicCoverage(ACityBoard& Board)
{
    if (Board.GetGrid().HasEraCampaign())
    {
        static const FCityCivicSpec Well{TEXT("Stone well"), TEXT("Well water"), 0, 0, FCityGrid::VillageWellRange,
            0.0f, 0.0f, ECityCivicBenefit::Count};
        static const FCityCivicSpec DryWell{TEXT("Stone well"), TEXT("Drought-reduced water"), 0, 0, FCityGrid::VillageWellRange - 2,
            0.0f, 0.0f, ECityCivicBenefit::Count};
        static const FCityCivicSpec Infirmary{TEXT("Infirmary"), TEXT("Medical care"), 0, 0, 6, 0, 0, ECityCivicBenefit::Health};
        static const FCityCivicSpec FireWatch{TEXT("Fire watch"), TEXT("Fire protection"), 0, 0, 6, 0, 0, ECityCivicBenefit::Fire};
        static const FCityCivicSpec Church{TEXT("Church"), TEXT("Parish"), 0, 0, 5, 0, 0, ECityCivicBenefit::Culture};
        const TOptional<FIntPoint> Position = Tool == ECityTool::Inspect ? GetInspectedCell() : HoveredCell;
        if (Position)
        {
            const FCityCell& Cell = *Board.GetGrid().Find(*Position);
            const ECityUse Use = Tool == ECityTool::Inspect ? Cell.Use : FCityGrid::PlacementUse(Tool);
            const bool bDry = Board.GetGrid().GetHazard().Kind == uint8(ECityHazard::Drought);
            const FCityCivicSpec* Spec = Use == ECityUse::VillageWell ? (bDry ? &DryWell : &Well)
                : Use == ECityUse::VillageInfirmary ? &Infirmary : Use == ECityUse::VillageFireWatch ? &FireWatch
                : Use == ECityUse::VillageChurch ? &Church : nullptr;
            if (Spec && (Tool == ECityTool::Inspect || Board.GetGrid().CanApply(*Position, Tool)))
            {
                Board.ShowCivicCoverage(Position, Spec, Tool == ECityTool::Inspect && Cell.bOccupied);
                return;
            }
        }
    }
    const FCityGrid& Grid = Board.GetGrid();
    if (const FCityCivicSpec* Preview = FCityGrid::CivicSpec(Tool))
    {
        if (HoveredCell.IsSet() && Grid.CanApply(*HoveredCell, Tool))
        {
            Board.ShowCivicCoverage(HoveredCell, Preview, false);
            return;
        }
    }
    const TOptional<FIntPoint> Position = Tool == ECityTool::Inspect ? GetInspectedCell() : HoveredCell;
    if (Position.IsSet())
    {
        if (const FCityCell* Cell = Grid.Find(*Position))
        {
            if (const FCityCivicSpec* Spec = FCityGrid::CivicSpec(Cell->Use))
            {
                Board.ShowCivicCoverage(Position, Spec, Cell->IsCivicOnline());
                return;
            }
        }
    }
    Board.ShowCivicCoverage({}, nullptr, false);
}

void ACityController::TogglePowerOverlay()
{
    ToggleOverlay(ECityOverlay::Power);
}

void ACityController::ToggleWaterOverlay()
{
    ToggleOverlay(ECityOverlay::Water);
}

void ACityController::ToggleLandOverlay() { ToggleOverlay(ECityOverlay::LandValue); }
void ACityController::TogglePollutionOverlay() { ToggleOverlay(ECityOverlay::Pollution); }
void ACityController::ToggleTrafficOverlay() { ToggleOverlay(ECityOverlay::Traffic); }
void ACityController::ToggleWasteOverlay() { ToggleOverlay(ECityOverlay::Waste); }

void ACityController::ToggleSimulationPause()
{
    if (ACityBoard* Board = GetBoard())
    {
        Board->GetClock().TogglePause();
    }
}

void ACityController::SlowSimulation()
{
    if (ACityBoard* Board = GetBoard())
    {
        Board->GetClock().StepSpeed(-1);
    }
}

void ACityController::SpeedUpSimulation()
{
    if (ACityBoard* Board = GetBoard())
    {
        Board->GetClock().StepSpeed(1);
    }
}

void ACityController::ToggleOverlay(ECityOverlay Choice)
{
    if (ACityBoard* Board = GetBoard())
    {
        if (Board->GetGrid().IsVillage() && Choice != ECityOverlay::None && Choice != ECityOverlay::Water
            && Choice != ECityOverlay::LandValue) return;
        Board->SetOverlay(Board->GetOverlay() == Choice ? ECityOverlay::None : Choice);
    }
}

void ACityController::ShowNotice(const TCHAR* Message)
{
    Notice = Message;
    NoticeUntil = GetWorld()->GetTimeSeconds() + 3.5;
}

void ACityController::SaveCity()
{
    const ACityBoard* Board = GetBoard();
    if (!Board) return;
    EndStroke();
    UCityWorkshopSave* Save = CastChecked<UCityWorkshopSave>(UGameplayStatics::CreateSaveGameObject(UCityWorkshopSave::StaticClass()));
    Save->City = Board->GetGrid().Snapshot();
    Save->CityName = CityName;
    Save->MayorName = MayorName;
    Save->TutorialStep = TutorialStep;
    Save->Focus = Focus;
    Save->Yaw = Yaw;
    Save->Pitch = Pitch;
    Save->Zoom = Zoom;
    Save->HourOfDay = Board->GetClock().GetHourOfDay();
    ShowNotice(UGameplayStatics::SaveGameToSlot(Save, SaveSlot, 0) ? TEXT("City saved") : TEXT("Could not save the city"));
}

void ACityController::LoadCity()
{
    RestoreSavedCity();
}

bool ACityController::HasSavedCity()
{
    return UGameplayStatics::DoesSaveGameExist(SaveSlot, 0);
}

bool ACityController::RestoreSavedCity()
{
    TransitOrigin.Reset();
    TransitHint.Reset();
    ACityBoard* Board = GetBoard();
    if (!Board) return false;
    EndStroke();
    if (!HasSavedCity())
    {
        ShowNotice(TEXT("No saved city yet"));
        return false;
    }
    const UCityWorkshopSave* Save = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
    if (!Save || Save->Version != UCityWorkshopSave::CurrentVersion || Save->Focus.ContainsNaN()
        || !FMath::IsFinite(Save->Yaw) || !FMath::IsFinite(Save->Pitch) || !FMath::IsFinite(Save->Zoom)
        || !FMath::IsFinite(Save->HourOfDay) || Save->HourOfDay < 0.0f || Save->HourOfDay >= 24.0f
        || !Board->RestoreCity(Save->City))
    {
        ShowNotice(TEXT("Could not load the saved city"));
        return false;
    }
    constexpr double Limit = FCityGrid::Size * FCityGrid::TileSize * 0.5;
    CityName = Save->CityName;
    MayorName = Save->MayorName;
    TutorialStep = Save->TutorialStep >= 0 && Save->TutorialStep < CityStartingObjectiveCount ? Save->TutorialStep : INDEX_NONE;
    TutorialChecklist = 0;
    TutorialRevision = MAX_uint32;
    Board->GetClock().SetHourOfDay(Save->HourOfDay);
    Focus = FVector(FMath::Clamp(Save->Focus.X, -Limit, Limit), FMath::Clamp(Save->Focus.Y, -Limit, Limit), 0);
    Yaw = TargetYaw = FRotator::NormalizeAxis(Save->Yaw);
    Pitch = TargetPitch = FMath::Clamp(Save->Pitch, 24.0f, 72.0f);
    Zoom = TargetZoom = FMath::Clamp(Save->Zoom, MinZoom, MaxZoom);
    ZoomAnchorOffset.Reset();
    CameraDragPosition.Reset();
    InspectedCell.Reset();
    if (!Board->GetGrid().IsToolAvailable(Tool)) SelectTool(ECityTool::Inspect);
    UpdateCamera();
    ShowNotice(TEXT("City loaded"));
    return true;
}

bool ACityController::InputKey(const FInputKeyEventArgs& Params)
{
    if (!bAtTitle)
    {
        if (Params.Event == IE_Pressed && (Params.Key == EKeys::Z || Params.Key == EKeys::Y)
            && (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl)))
        {
            const bool bRedo = Params.Key == EKeys::Y || IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
            ChangePlacementHistory(bRedo);
            return true;
        }
        return Super::InputKey(Params);
    }
    if (Params.Event == IE_Pressed)
    {
        if (ACityHUD* HUD = GetHUD<ACityHUD>())
        {
            if (Params.Key == EKeys::LeftMouseButton)
            {
                FVector2D Mouse;
                if (GetMousePosition(Mouse.X, Mouse.Y)) HUD->HandleClick(Mouse);
            }
            else HUD->HandleTitleKey(Params.Key);
        }
    }
    return true;
}

bool ACityController::ChangePlacementHistory(bool bRedo)
{
    ACityBoard* Board = GetBoard();
    if (!Board || !Board->CanReplayPlacement(bRedo)) return false;
    EndStroke();
    if (!Board->ReplayPlacement(bRedo)) return false;
    CheckTutorial();
    ShowNotice(bRedo ? TEXT("Placement redone") : TEXT("Placement undone"));
    return true;
}

void ACityController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    if (bAtTitle && CityCamera)
    {
        const double T = GetWorld()->GetTimeSeconds();
        Focus = FCityGrid::Center({14,32}) + FVector(300.*FMath::Sin(T*.041),620.*FMath::Sin(T*.029),0);
        Yaw = TargetYaw = 32.f + 6.f*FMath::Sin(T*.025);
        UpdateCamera();
    }
    if (!bAtTitle) CheckTutorial();
    if (bAtTitle || !CityCamera)
    {
        return;
    }
    if (!Notice.IsEmpty() && GetWorld()->GetTimeSeconds() >= NoticeUntil)
    {
        Notice.Reset();
    }
    UpdateCameraControls(DeltaTime);
    UpdateHover();
    if (bDrawing && IsInputKeyDown(EKeys::LeftMouseButton))
    {
        ExtendStroke();
    }
    else if (bDrawing)
    {
        ReleaseStroke();
    }
    if (ACityBoard* Board = GetBoard())
    {
        if (!AreaAnchor.IsSet()) Board->ShowCursor(HoveredCell, Tool);
        Board->ShowBusRoutePreview(Tool == ECityTool::BusRoute ? TransitOrigin : TOptional<FIntPoint>(),
            Tool == ECityTool::BusRoute && TransitOrigin ? HoveredCell : TOptional<FIntPoint>());
        UpdateCivicCoverage(*Board);
    }
    UpdateServiceMarkers();
}

void ACityController::JumpDayNight()
{
    if (ACityBoard* Board = GetBoard())
    {
        EndStroke();
        FCityClock& Clock = Board->GetClock();
        Clock.SetHourOfDay(Clock.NightBlend() > 0.5f ? FCityClock::AfternoonHour : FCityClock::NightHour);
    }
}

void ACityController::UpdateHover()
{
    HoveredCell.Reset();
    FVector2D Mouse;
    if (CameraDragPosition.IsSet() || !GetMousePosition(Mouse.X, Mouse.Y))
    {
        return;
    }
    if (const ACityHUD* HUD = GetHUD<ACityHUD>(); HUD && (HUD->IsOverPanel(Mouse) || HUD->IsOverWarning(Mouse)))
    {
        return;
    }
    FVector Ground;
    if (GroundUnderScreen(Mouse, Ground))
    {
        const FIntPoint Position = FCityGrid::CellAt(Ground);
        if (FCityGrid::Contains(Position))
        {
            HoveredCell = Position;
        }
    }
}

bool ACityController::PickTransitStop(FIntPoint Position)
{
    ACityBoard* Board = GetBoard();
    const bool bRail = Tool == ECityTool::PassengerRoute;
    if (!Board || (Tool != ECityTool::BusRoute && !bRail) || !Board->GetGrid().HasTransitStop(Position, bRail)) return false;
    if (!TransitOrigin)
    {
        TransitOrigin = Position;
        TransitHint = bRail ? TEXT("Choose a second station on the same tracks.") : TEXT("Choose a second stop on the same road network.");
        return true;
    }
    if (*TransitOrigin == Position)
    {
        TransitOrigin.Reset();
        TransitHint.Reset();
        return true;
    }
    const FCityTransitLine Line{bRail, *TransitOrigin, Position};
    const bool bRemoving = Board->GetGrid().GetTransitLines().Contains(Line);
    if (!Board->ToggleTransitLine(Line))
    {
        TransitHint = TEXT("These stops need a continuous route and must be free to use.");
        return false;
    }
    TransitOrigin.Reset();
    TransitHint = bRemoving ? TEXT("Line removed. Choose a stop to start a new line.")
        : TEXT("Line opened. Choose the same two stops again to remove it.");
    return true;
}

void ACityController::BeginStroke()
{
    if (IsInputKeyDown(EKeys::MiddleMouseButton) || IsInputKeyDown(EKeys::RightMouseButton))
    {
        return;
    }
    FVector2D Mouse;
    if (ACityHUD* HUD = GetHUD<ACityHUD>(); HUD && GetMousePosition(Mouse.X, Mouse.Y) && HUD->HandleClick(Mouse))
    {
        EndStroke();
        return;
    }
    UpdateHover();
    if (Tool == ECityTool::Inspect)
    {
        InspectedCell = InspectedCell == HoveredCell ? TOptional<FIntPoint>() : HoveredCell;
        return;
    }
    if (HoveredCell.IsSet())
    {
        if (Tool == ECityTool::BusRoute || Tool == ECityTool::PassengerRoute)
        {
            PickTransitStop(*HoveredCell);
            return;
        }
        bDrawing = true;
        if (FCityGrid::IsAreaTool(Tool) || Tool == ECityTool::Road)
        {
            AreaAnchor = HoveredCell;
        }
        if (!FCityGrid::IsAreaTool(Tool) && (Tool == ECityTool::Plant || Tool == ECityTool::Pump || Tool == ECityTool::Park
            || Tool == ECityTool::TradeDepot || Tool == ECityTool::RailTerminal || Tool == ECityTool::Shipyard
            || Tool == ECityTool::Signal || Tool == ECityTool::BusStop || Tool == ECityTool::PassengerStation || FCityGrid::CivicSpec(Tool)
            || FCityGrid::IsTourismSite(FCityGrid::PlacementUse(Tool)) || FCityGrid::IsVillageSite(FCityGrid::PlacementUse(Tool))
            || Tool == ECityTool::Repair || Tool == ECityTool::SolarFarm || Tool == ECityTool::Brickworks))
        {
            bPlaceOnRelease = true;
        }
        ExtendStroke();
    }
}

void ACityController::ReleaseStroke()
{
    if (bDrawing)
    {
        UpdateHover();
        ExtendStroke();
        if (bPlaceOnRelease && HoveredCell && GetBoard())
        {
            if (GetBoard()->GetGrid().CanApply(*HoveredCell,Tool)) GetBoard()->Paint(*HoveredCell,*HoveredCell,Tool);
            else ShowNotice(TEXT("This site is unavailable or exceeds the treasury."));
        }
        else if (AreaAnchor && HoveredCell && Tool == ECityTool::Road && GetBoard())
        {
            if (!bRoadClear) ShowNotice(TEXT("Road blocked. Hold Shift to change the bend."));
            else if (!bAreaAffordable) ShowNotice(TEXT("Not enough funds for this road"));
            else GetBoard()->BuildRoad(*AreaAnchor,*HoveredCell,bFlipBend);
        }
        else if (AreaAnchor && HoveredCell)
        {
            if (AreaLots.IsEmpty())
            {
                if (Tool == ECityTool::StyleBrush) ShowNotice(TEXT("No lots in this area can take the selected style."));
            }
            else if (bAreaAffordable)
            {
                if (ACityBoard* Board = GetBoard())
                {
                    Board->PlaceAreaRectangle(FCityGrid::AreaRectangle(*AreaAnchor, *HoveredCell), Tool);
                }
            }
            else
            {
                ShowNotice(TEXT("Not enough funds for this area"));
            }
        }
    }
    EndStroke();
}

void ACityController::EndStroke()
{
    bDrawing = false;
    bPlaceOnRelease = false;
    PreviousCell.Reset();
    if (AreaAnchor.IsSet())
    {
        AreaAnchor.Reset();
        AreaLots.Reset();
        bAreaAffordable = false;
        if (ACityBoard* Board = GetBoard())
        {
            Board->ShowAreaPreview({}, Tool, false);
        }
    }
}

void ACityController::ExtendStroke()
{
    ACityBoard* Board = GetBoard();
    if (!Board || !HoveredCell.IsSet())
    {
        if (Board && AreaAnchor.IsSet() && PreviousCell.IsSet())
        {
            AreaLots.Reset();
            Board->ShowAreaPreview({}, Tool, false);
        }
        PreviousCell.Reset();
        return;
    }
    if (AreaAnchor.IsSet())
    {
        const FCityGrid& Grid = Board->GetGrid();
        if (Tool == ECityTool::Road)
        {
            const bool bFlip = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
            const bool bChanged = PreviousCell != HoveredCell || bFlip != bFlipBend;
            if (bChanged)
            {
                bRoadClear = Grid.PlanRoad(*AreaAnchor,*HoveredCell,bFlip,AreaLots,RoadQuote);
                PreviousCell = HoveredCell;
                bFlipBend = bFlip;
            }
            const bool bAffordable = RoadQuote <= Grid.GetCash();
            if (bChanged || bAffordable != bAreaAffordable)
                Board->ShowAreaPreview(AreaLots,Tool,bRoadClear && bAffordable);
            bAreaAffordable = bAffordable;
            return;
        }
        const bool bChanged = PreviousCell != HoveredCell
            || (Tool == ECityTool::StyleBrush && BrushPreviewRevision != Board->GetStreetRevision());
        if (bChanged)
        {
            Grid.FindAreaLots(FCityGrid::AreaRectangle(*AreaAnchor, *HoveredCell), Tool, AreaLots);
            PreviousCell = HoveredCell;
            BrushPreviewRevision = Board->GetStreetRevision();
        }
        const int32 Cost = FCityGrid::Cost(Tool) * AreaLots.Num();
        const bool bAffordable = Cost == 0 || Grid.GetCash() >= Cost;
        if (bChanged || bAffordable != bAreaAffordable)
        {
            Board->ShowAreaPreview(AreaLots, Tool, bAffordable);
            bAreaAffordable = bAffordable;
        }
        return;
    }
    if (bPlaceOnRelease) return;
    if (!PreviousCell.IsSet() || *PreviousCell != *HoveredCell)
    {
        const int32 Cost = Board->GetGrid().CostAt(*HoveredCell, Tool);
        if (Cost > 0 && Board->GetGrid().GetCash() < Cost)
        {
            ShowNotice(TEXT("Not enough funds for this tool"));
        }
        else
        {
            Board->Paint(PreviousCell.Get(*HoveredCell), *HoveredCell, Tool);
        }
        PreviousCell = HoveredCell;
    }
}

void ACityController::UpdateCamera()
{
    if (CityCamera)
    {
        const FRotator Angle(-Pitch, Yaw, 0.0f);
        const double CameraDistance = FMath::Max(8000.0, Zoom * 0.82);
        CityCamera->SetActorLocationAndRotation(Focus - Angle.Vector() * CameraDistance, Angle);
        CityCamera->GetCameraComponent()->SetOrthoWidth(Zoom);
    }
}

bool ACityController::GroundUnderScreen(FVector2D Screen, FVector& Ground)
{
    FVector Origin;
    FVector Direction;
    if (!DeprojectScreenPositionToWorld(Screen.X, Screen.Y, Origin, Direction) || Direction.Z >= -KINDA_SMALL_NUMBER)
    {
        return false;
    }
    const double Distance = -Origin.Z / Direction.Z;
    Ground = Origin + Distance * Direction;
    return Distance >= 0;
}

void ACityController::UpdateCameraControls(float DeltaTime)
{
    FVector2D Mouse;
    const bool bOrbit = IsInputKeyDown(EKeys::RightMouseButton);
    const bool bPan = IsInputKeyDown(EKeys::MiddleMouseButton);
    if ((bOrbit || bPan) && GetMousePosition(Mouse.X, Mouse.Y))
    {
        if (!CameraDragPosition.IsSet() || bOrbitDrag != bOrbit)
        {
            EndStroke();
            ZoomAnchorOffset.Reset();
        }
        else if (bOrbit)
        {
            const FVector2D Delta = Mouse - *CameraDragPosition;
            TargetYaw = FRotator::NormalizeAxis(TargetYaw + Delta.X * 0.38);
            TargetPitch = FMath::Clamp(TargetPitch - float(Delta.Y * 0.27), 24.0f, 72.0f);
        }
        else
        {
            FVector PreviousGround;
            FVector CurrentGround;
            if (GroundUnderScreen(*CameraDragPosition, PreviousGround) && GroundUnderScreen(Mouse, CurrentGround))
            {
                Focus += PreviousGround - CurrentGround;
            }
        }
        CameraDragPosition = Mouse;
        bOrbitDrag = bOrbit;
    }
    else
    {
        CameraDragPosition.Reset();
    }

    const double Horizontal = IsInputKeyDown(EKeys::D) - IsInputKeyDown(EKeys::A);
    const double Vertical = IsInputKeyDown(EKeys::W) - IsInputKeyDown(EKeys::S);
    if (Horizontal != 0 || Vertical != 0)
    {
        const FRotationMatrix Orientation(FRotator(0, Yaw, 0));
        const FVector Offset = Orientation.GetUnitAxis(EAxis::Y) * Horizontal
            + Orientation.GetUnitAxis(EAxis::X) * Vertical;
        Focus += Offset.GetSafeNormal() * Zoom * 0.62 * DeltaTime;
        ZoomAnchorOffset.Reset();
    }

    const float Blend = 1.0f - FMath::Exp(-13.0f * DeltaTime);
    Yaw = FRotator::NormalizeAxis(Yaw + FMath::FindDeltaAngleDegrees(Yaw, TargetYaw) * Blend);
    Pitch = FMath::Lerp(Pitch, TargetPitch, Blend);
    const float NewZoom = FMath::IsNearlyEqual(Zoom, TargetZoom, 0.25f)
        ? TargetZoom : FMath::Lerp(Zoom, TargetZoom, Blend);
    if (ZoomAnchorOffset.IsSet())
    {
        const float Ratio = NewZoom / Zoom;
        Focus += *ZoomAnchorOffset * (1.0f - Ratio);
        *ZoomAnchorOffset *= Ratio;
        if (NewZoom == TargetZoom)
        {
            ZoomAnchorOffset.Reset();
        }
    }
    Zoom = NewZoom;
    constexpr double Limit = FCityGrid::Size * FCityGrid::TileSize * 0.5;
    Focus.X = FMath::Clamp(Focus.X, -Limit, Limit);
    Focus.Y = FMath::Clamp(Focus.Y, -Limit, Limit);
    Focus.Z = 0;
    UpdateCamera();
}

void ACityController::ChangeZoom(float Factor)
{
    TargetZoom = FMath::Clamp(TargetZoom * Factor, MinZoom, MaxZoom);
    ZoomAnchorOffset.Reset();
    FVector2D Mouse;
    FVector Ground;
    const ACityHUD* HUD = GetHUD<ACityHUD>();
    if (!CameraDragPosition.IsSet() && GetMousePosition(Mouse.X, Mouse.Y)
        && (!HUD || !HUD->IsOverPanel(Mouse)) && GroundUnderScreen(Mouse, Ground))
    {
        ZoomAnchorOffset = Ground - Focus;
    }
}

void ACityController::ResetCamera()
{
    Focus = FVector::ZeroVector;
    TargetYaw = 45.0f;
    TargetPitch = 35.264f;
    TargetZoom = 5200.0f;
    ZoomAnchorOffset.Reset();
}

void ACityController::RotateLeft()
{
    TargetYaw = FRotator::NormalizeAxis(TargetYaw - 45.0f);
    ZoomAnchorOffset.Reset();
}

void ACityController::RotateRight()
{
    TargetYaw = FRotator::NormalizeAxis(TargetYaw + 45.0f);
    ZoomAnchorOffset.Reset();
}

void ACityController::ZoomIn() { ChangeZoom(1.0f / 1.22f); }
void ACityController::ZoomOut() { ChangeZoom(1.22f); }
