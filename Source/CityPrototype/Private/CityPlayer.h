#pragma once

#include "CityGrid.h"
#include "CityClock.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "CityPlayer.generated.h"

class ACameraActor;
class UAudioComponent;
class ACityBoard;
class ACityMobility;
class ADirectionalLight;
class AExponentialHeightFog;
class APostProcessVolume;
class ASkyLight;
class USoundBase;
class UTextureCube;
class UTexture2D;

enum class ECityBuildMenu : uint8 {
    None, Streets, Zoning, Utilities, Power, Water, Civic, Health, Safety, Education, Culture, Sanitation, Wonders,
    Landscaping, Housing, Shops, Industry, Parks, Surfaces, Transport, Architecture
};
enum class ECityAdvisor : uint8 { None, Needs, Planning, Treasury, Transport };
enum class ECityHallPage : uint8 { Budget, Taxes, Funding, Laws, Petitions, Trade, Council, Elections, Inbox };
enum class ECityRegionalPage : uint8 { Power, Water, Goods, Waste };
inline constexpr int32 CityStartingObjectiveCount = 8;

UCLASS()
class ACityGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ACityGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY()
    TObjectPtr<ACityBoard> Board;

    UPROPERTY()
    TObjectPtr<ACityMobility> Mobility;

private:
    void UpdateDaylight();

    UPROPERTY()
    TObjectPtr<UTextureCube> SkyCubemap;

    UPROPERTY()
    TObjectPtr<ADirectionalLight> Sun;

    UPROPERTY()
    TObjectPtr<ASkyLight> Sky;

    UPROPERTY()
    TObjectPtr<APostProcessVolume> Grade;

    UPROPERTY()
    TObjectPtr<AExponentialHeightFog> ValleyFog;

    float LastLitHour = -1.0f;
    float LastWindowGlow = -1.0f;
    bool bLastFloodLighting = false;
};

UCLASS()
class ACityController : public APlayerController
{
    GENERATED_BODY()

public:
    ECityTool GetTool() const { return Tool; }
    TOptional<FIntPoint> GetTransitOrigin() const { return TransitOrigin; }
    const FString& GetTransitHint() const { return TransitHint; }
    bool PickTransitStop(FIntPoint Position);
    TOptional<FIntPoint> GetHoveredCell() const { return HoveredCell; }
    TOptional<FIntPoint> GetInspectedCell() const { return InspectedCell.IsSet() ? InspectedCell : HoveredCell; }
    bool HasPinnedCell() const { return InspectedCell.IsSet(); }
    ACityBoard* GetBoard() const;
    bool FoundCity(FString City, FString Mayor);
    void CheckTutorial();
    int32 GetTutorialStep() const { return TutorialStep; }
    bool IsAtTitle() const { return bAtTitle; }
    const ACityMobility* GetMobility() const;
    const FString& GetNotice() const { return Notice; }
    bool IsDraggingArea() const { return AreaAnchor.IsSet(); }
    int32 GetAreaLotCount() const { return AreaLots.Num(); }
    bool IsAreaAffordable() const { return bAreaAffordable; }
    TOptional<FIntPoint> GetServiceTarget() const { return ServiceTarget; }

protected:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;

private:
    friend class ACityBoard;
    friend class ACityHUD;
    friend class FCityIndustryChapterTest;
    friend class FCityModernCampaignTest;
    friend class FCityFreshCampaignTest;
    friend class FCityFrontageTest;
    friend class FCityTitleMenuTest;

    void SetToolKey(FKey Key);
    void SelectTool(ECityTool Choice);
    void ToggleCityNeeds();
    void DismissPanels();
    bool JumpToServiceGap(ECityService Service, TOptional<FIntPoint> PreferredLot = {});
    void FocusOnLot(FIntPoint Lot);
    void UpdateServiceMarkers();
    void UpdateCivicCoverage(ACityBoard& Board);
    void TogglePowerOverlay();
    void ToggleWaterOverlay();
    void ToggleLandOverlay();
    void TogglePollutionOverlay();
    void ToggleTrafficOverlay();
    void ToggleWasteOverlay();
    void ToggleSimulationPause();
    void JumpDayNight();
    void SlowSimulation();
    void SpeedUpSimulation();
    void ToggleOverlay(ECityOverlay Choice);
    void SaveCity();
    void LoadCity();
    bool ChangePlacementHistory(bool bRedo);
    bool RestoreSavedCity();
    static bool HasSavedCity();
    FString CityName = TEXT("River Valley");
    FString MayorName;
    int32 TutorialStep = INDEX_NONE;
    uint8 TutorialChecklist = 0;
    uint32 TutorialRevision = MAX_uint32;
    bool bAtTitle = false;
    bool bTitleSaveAvailable = false;
    void ShowNotice(const TCHAR* Message);
    void BeginStroke();
    void ReleaseStroke();
    void EndStroke();
    void UpdateHover();
    void ExtendStroke();
    void UpdateCamera();
    void UpdateCameraControls(float DeltaTime);
    bool GroundUnderScreen(FVector2D Screen, FVector& Ground);
    void ChangeZoom(float Factor);
    void ResetCamera();
    void RotateLeft();
    void RotateRight();
    void ZoomIn();
    void ZoomOut();

    UPROPERTY()
    TObjectPtr<ACameraActor> CityCamera;

    FVector Focus = FVector::ZeroVector;
    float Yaw = 45.0f, TargetYaw = 45.0f;
    float Pitch = 35.264f, TargetPitch = 35.264f;
    float Zoom = 5200.0f, TargetZoom = 5200.0f;
    TOptional<FVector> ZoomAnchorOffset;
    TOptional<FVector2D> CameraDragPosition;
    bool bOrbitDrag = false;
    ECityTool Tool = ECityTool::Road;
    TOptional<FIntPoint> HoveredCell;
    TOptional<FIntPoint> TransitOrigin;
    FString TransitHint;
    TOptional<FIntPoint> InspectedCell;
    TOptional<FIntPoint> PreviousCell;
    TOptional<FIntPoint> AreaAnchor;
    TArray<FIntPoint> AreaLots;
    uint32 BrushPreviewRevision = 0;
    bool bAreaAffordable = false;
    bool bRoadClear = true;
    bool bFlipBend = false;
    bool bPlaceOnRelease = false;
    int32 RoadQuote = 0;
    TOptional<ECityService> SelectedService;
    TOptional<FIntPoint> ServiceTarget;
    uint32 ServiceRevision = 0;
    bool bDrawing = false;
    FString Notice;
    double NoticeUntil = 0;
};

UCLASS()
class ACityHUD : public AHUD
{
    GENERATED_BODY()

public:
    ACityHUD();
    virtual void DrawHUD() override;
    bool HandleClick(FVector2D Mouse);
    void HandleTitleKey(FKey Key);
    bool IsOverPanel(FVector2D Mouse) const;
    bool IsOverWarning(FVector2D Mouse) const;
    void ToggleAdvisors();
    void CloseMenus();
    void BackMenu();
    bool IsShowingNeeds() const { return Advisor == ECityAdvisor::Needs; }
    bool IsShowingServiceAlerts() const
    {
        return IsShowingNeeds() || (Advisor == ECityAdvisor::Treasury
            && (CityHallPage == ECityHallPage::Petitions || CityHallPage == ECityHallPage::Inbox));
    }

private:
    friend class FCityHUDNavigationTest;
    friend class FCityCatalogTest;
    friend class FCityTitleMenuTest;
    friend class FCityTradeShowcaseTest;
    friend class FCityMultimodalShowcaseTest;
    friend class FCityPublicTransportTest;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    struct FWarningHit
    {
        FBox2D Bounds;
        FIntPoint Lot;
        ECityService Service;
    };

    const FWarningHit* FindWarning(FVector2D Point, FIntPoint Viewport) const;
    void SetBuildMenu(ECityBuildMenu Menu);
    void SetAdvisor(ECityAdvisor Page);
    void PlayInterfaceSound(USoundBase* Sound) const;
    void ActivateTitleRow(int32 Row);
    void OpenCharter();
    void SubmitCharter();
    void CloseCharter();
    TSharedPtr<class SWidget> CharterWidget;
    TSharedPtr<class SEditableTextBox> CityField, MayorField;
    TSharedPtr<class STextBlock> CharterHint;
    void ToggleAudioOption(bool bMusicOption);
    bool bTitleOptions = false;
    int32 HowToPlayPage = INDEX_NONE;
    int32 TitleSelection = 0;
    FString TitleMessage;

    UPROPERTY()
    TObjectPtr<USoundBase> OpenSound;

    UPROPERTY()
    TObjectPtr<USoundBase> BackSound;

    UPROPERTY()
    TObjectPtr<USoundBase> SelectSound;

    UPROPERTY()
    TObjectPtr<USoundBase> BackgroundMusic;

    UPROPERTY()
    TObjectPtr<UTexture2D> BuildCatalogArt;

    UPROPERTY()
    TObjectPtr<UAudioComponent> MusicPlayer;

    ECityBuildMenu BuildMenu = ECityBuildMenu::None;
    bool bDowntownPanelOpen = true;
    bool bEraPanelOpen = true;
    int32 EraPanelPage = 0;
    int32 EraBuildPage = 0;
    int32 LastObservedEra = INDEX_NONE;
    int32 LastDisasterEvent = INDEX_NONE;
    uint8 LastDisasterKind = 0;
    bool bCharterReadyNotice = false;
    uint32 EraFeedbackMap = 0;
    uint32 LastCompletedEraShift = 0;
    double EraOfferStartedAt = 0.0;
    double EraCelebrationStartedAt = 0.0;
    uint8 LastIndustrialPetition = 0;
    ECityAdvisor Advisor = ECityAdvisor::None;
    ECityHallPage CityHallPage = ECityHallPage::Budget;
    ECityRegionalPage RegionalPage = ECityRegionalPage::Power;
    int32 LawPage = 0;
    int32 PromisePage = 0;
    int32 InboxIndex = 0;
    int32 NewsPage = 0;
    int32 HeadlineOffset = INDEX_NONE;
    int32 LastReadNews = 0;
    int32 LastHeardNews = 0;
    uint32 NewsGame = 0;
    bool bCouncilLaw = false;
    bool bShowNewsHistory = false;
    int32 CivicItem = 0;
    bool bLayersOpen = false;
    bool bClockOpen = false;
    bool bObjectivesExpanded = true;
    bool bCityMenuOpen = false;
    bool bInterfaceSound = true;
    bool bMusic = true;
    bool bMusicStarted = false;
    double TrayOpenedAt = 0;
    double AdvisorOpenedAt = 0;
    double HoverStartedAt = 0;
    double HappinessChangedAt = 0;
    int32 HappinessChangeMonth = 0;
    uint32 HappinessChangeMap = 0;
    TOptional<float> RecentHappinessChange;
    TOptional<FIntPoint> HoveredButton;
    TArray<FWarningHit> WarningHits;
    FIntPoint WarningViewport = FIntPoint::ZeroValue;
};
