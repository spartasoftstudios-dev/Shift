#include "CityBoard.h"
#include "CityPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"

#include <initializer_list>

namespace
{
class SFoundingIcon : public SLeafWidget
{
public:
    enum class ESubject { Town, House, Mayor };
    SLATE_BEGIN_ARGS(SFoundingIcon) {}
        SLATE_ARGUMENT(ESubject, Subject)
        SLATE_ARGUMENT(FLinearColor, Ink)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args) { Subject = Args._Subject; Ink = Args._Ink; }
    virtual FVector2D ComputeDesiredSize(float) const override
    {
        return Subject == ESubject::Town ? FVector2D(58, 31) : FVector2D(29, 30);
    }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const auto Line = [&](std::initializer_list<FVector2f> Points)
        {
            TArray<FVector2f> Shape;
            Shape.Append(Points.begin(), static_cast<int32>(Points.size()));
            FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Shape, ESlateDrawEffect::None, Ink, true, 1.55f);
        };
        if (Subject == ESubject::Town)
        {
            Line({{1,28},{57,28}});
            Line({{4,28},{4,23},{12,17},{20,23},{20,28},{20,18},{28,11},{36,18},{36,28}});
            Line({{12,17},{12,13},{19,7},{25,13}});
            Line({{36,28},{36,11},{41,3},{46,11},{46,22},{50,22},{55,25},{55,28}});
            Line({{34,11},{48,11}});
            Line({{25,28},{25,22},{30,22},{30,28}});
            Line({{41,15},{41,18}});
        }
        else if (Subject == ESubject::House)
        {
            Line({{1,16},{14,5},{27,16}});
            Line({{4,14},{4,26},{24,26},{24,14}});
            Line({{11,26},{11,19},{17,19},{17,26}});
        }
        else
        {
            Line({{8,9},{9,5},{12,3},{17,3},{20,6},{21,10},{19,14},{15,16},{11,15},{8,12},{8,9}});
            Line({{3,27},{4,23},{7,19},{11,17},{18,17},{22,19},{25,23},{26,27},{3,27}});
        }
        return Layer;
    }

private:
    ESubject Subject = ESubject::Town;
    FLinearColor Ink = FLinearColor::Black;
};
}

bool ACityBoard::PrepareTitleCity()
{
    FCitySnapshot City;
    City.Month = 24;
    City.Cash = 90000;
    City.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
    auto Tile = [&](int X, int Y) -> FCitySavedTile& { return City.Tiles[X + Y * FCityGrid::Size]; };
    auto Place = [&](int X, int Y, ECityUse Use, ECityDevelopment Type = ECityDevelopment::Local)
    {
        auto& Lot = Tile(X,Y);
        Lot = FCitySavedTile();
        Lot.Use = uint8(Use);
        Lot.Development = uint8(Type);
        Lot.ConstructionSeconds = FCityGrid::ConstructionDuration(Use, Type);
        Lot.Landscaping = uint8(ECityLandscaping::Cleared);
        if (Use == ECityUse::Road) Lot.bLine = Lot.bPipe = true;
    };
    // Three waterfront avenues serve short cross streets. Park squares break up the downtown blocks.
    for (int Y = 10; Y <= 53; ++Y)
    for (int X = 1; X <= 41; ++X)
    {
        if (X % 8 == 1 || (Y - 10) % 4 == 0) Place(X,Y,ECityUse::Road);
    }
    for (int Y = 11; Y < 53; ++Y)
    for (int X = 2; X < 41; ++X)
    {
        if (Tile(X,Y).Use || ((Y-10)%4 == 2 && X%8 != 2 && X%8 != 0)) continue;
        const int Block = (X-1)/8 + 5*((Y-10)/4);
        const int Pattern = (X*13 + Y*7) % 19;
        const int Core = FMath::Abs(X-17) + FMath::Abs(Y-32);
        if ((Block == 21 || Block == 33 || Pattern == 18) && Core > 3)
            Place(X,Y,ECityUse::Park);
        else if (Y < 19 && X < 25)
            Place(X,Y,ECityUse::Industrial, Pattern%4 ? ECityDevelopment::Local : ECityDevelopment::MillbankFoods);
        else if (Core < 13 && Pattern%3 != 0)
            Place(X,Y,ECityUse::Commercial, ECityDevelopment::Office);
        else if (X < 9 || Pattern%6 == 0)
            Place(X,Y,ECityUse::Commercial, Pattern%3 ? ECityDevelopment::Local : ECityDevelopment::AlderBasket);
        else
            Place(X,Y,ECityUse::Residential, Core < 18 ? ECityDevelopment::Apartments :
                Pattern%3 ? ECityDevelopment::Townhomes : ECityDevelopment::Local);
    }
    // Concentrate the utility yards on the industrial and inland edges. Solar stations serve the suburbs.
    for (int Y : {11,13,15,17,19,47,49,51})
    for (int X : {3,11,19,35})
    {
        Place(X,Y,ECityUse::Plant, X==19 ? ECityDevelopment::Solar : ECityDevelopment::Local);
        Place(X+1,Y,ECityUse::Pump);
    }
    Place(0,18,ECityUse::Shipyard);
    Place(0,42,ECityUse::Shipyard);
    Place(8,31,ECityUse::Museum);
    Place(10,35,ECityUse::College);
    Place(16,29,ECityUse::Hotel);
    Place(8,25,ECityUse::MarketGrounds);
    Place(24,39,ECityUse::Hospital);
    Place(32,47,ECityUse::School);
    Place(8,17,ECityUse::TradeDepot);
    for (int Y : {18,30,42}) for (int X : {9,17,25}) Tile(X,Y).bTrafficSignal = true;
    Tile(6,30).bBusStop = Tile(23,30).bBusStop = true;
    City.TransitLines.Add({false,{6,30},{23,30}});
    // Face the entrance of each finished lot toward an adjacent street.
    for (int Y=10; Y<=53; ++Y)
    for (int X=0; X<=41; ++X)
    {
        auto& Lot = Tile(X,Y);
        if (!Lot.Use || Lot.Use==uint8(ECityUse::Road)) continue;
        for (const auto& Direction : FCityGrid::Directions)
        {
            const FIntPoint Neighbor = FIntPoint(X,Y)+Direction;
            if (FCityGrid::Contains(Neighbor) && Tile(Neighbor.X,Neighbor.Y).Use==uint8(ECityUse::Road))
            {
                Lot.Frontage = Direction;
                break;
            }
        }
    }
    if (!RestoreCity(City)) return false;
    bTitleCity = true;
    // Catch the city lights just after sunset while blue fill still defines the skyline.
    Clock.SetHourOfDay(19.15f);
    Clock.SetSpeed(ECitySpeed::Normal);
    UE_LOG(LogTemp,Display,TEXT("Title waterfront ready: %d occupied lots"),Grid.GetOccupiedLots());
    return true;
}

bool ACityController::FoundCity(FString InCity, FString InMayor)
{
    InCity = InCity.TrimStartAndEnd();
    InMayor = InMayor.TrimStartAndEnd();
    if (!bAtTitle || InCity.IsEmpty() || InMayor.IsEmpty() || InCity.Len()>32 || InMayor.Len()>32 || !GetBoard()) return false;
    FCitySnapshot City;
    City.Month = 1;
    City.Cash = 2600;
    City.Village.bEnabled = true;
    City.Village.bFoundedOnEmptyLand = true;
    City.Hazard.NextMonth = 8;
    City.bTransitOpen = false;
    City.Tiles.SetNum(FCityGrid::Size * FCityGrid::Size);
    if (!GetBoard()->RestoreCity(City)) return false;
    CityName = MoveTemp(InCity);
    MayorName = MoveTemp(InMayor);
    TutorialStep = 0;
    TutorialChecklist = 0;
    TutorialRevision = MAX_uint32;
    bAtTitle = false;
    Focus = FCityGrid::Center({11,33});
    Zoom = TargetZoom = 2750.f;
    Pitch = TargetPitch = 38.f;
    Yaw = TargetYaw = 45.f;
    SelectTool(ECityTool::Road);
    UpdateCamera();
    GetBoard()->GetClock().SetHourOfDay(9.f);
    GetBoard()->GetClock().SetSpeed(ECitySpeed::Normal);
    return true;
}

void ACityController::CheckTutorial()
{
    ACityBoard* Board = GetBoard();
    if (!Board || TutorialRevision == Board->GetStreetRevision()) return;
    TutorialRevision = Board->GetStreetRevision();
    const auto& Grid = Board->GetGrid();
    if (!Grid.IsVillage()) { TutorialStep = INDEX_NONE; return; }
    TMap<int32, int32> RoadsByDistrict;
    bool Built[CityStartingObjectiveCount] = {};
    for (int Y=0; Y<FCityGrid::Size; ++Y)
    for (int X=0; X<FCityGrid::Size; ++X)
    {
        const auto& Cell = *Grid.Find({X,Y});
        if (!Built[0] && Cell.Use == ECityUse::Road)
        {
            const int32 District = Grid.RoadDistrict({X, Y});
            if (District != INDEX_NONE) Built[0] = ++RoadsByDistrict.FindOrAdd(District) >= 4;
        }
        if (Cell.Use == ECityUse::VillageCottage && Cell.bOccupied)
        {
            Built[1] = true;
            Built[2] |= Cell.bWatered;
        }
        if (Cell.bOccupied && Cell.Use >= ECityUse::VillageFarm && Cell.Use <= ECityUse::VillageMarket)
            Built[3 + int(Cell.Use)-int(ECityUse::VillageFarm)] = true;
    }
    Built[7] = Grid.GetVillage().Report.Fed > 0;
    const bool bWasInProgress = TutorialStep != INDEX_NONE;
    TutorialChecklist = 0;
    TutorialStep = INDEX_NONE;
    for (int32 Index = 0; Index < CityStartingObjectiveCount; ++Index)
    {
        if (Built[Index]) TutorialChecklist |= 1 << Index;
        else if (TutorialStep == INDEX_NONE) TutorialStep = Index;
    }
    if (bWasInProgress && TutorialStep == INDEX_NONE)
    {
        ShowNotice(TEXT("Your first households have bread. Your city is now in free play."));
    }
}

void ACityHUD::OpenCharter()
{
    if (CharterWidget || !GEngine || !GEngine->GameViewport) return;
    static const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(27, 31, 24));
    static const FLinearColor Paper = FLinearColor::FromSRGBColor(FColor(242, 235, 220));
    static const FLinearColor Frame = FLinearColor::FromSRGBColor(FColor(161, 148, 124));
    static const FLinearColor Green = FLinearColor::FromSRGBColor(FColor(53, 83, 58));
    static const FLinearColor Hover = FLinearColor::FromSRGBColor(FColor(67, 98, 70));
    static const FLinearColor Field = FLinearColor::FromSRGBColor(FColor(247, 240, 225));
    static const FSlateRoundedBoxBrush Card(Paper, 9.f, Frame, 1.f);
    static const FSlateColorBrush Divider(Frame.CopyWithNewOpacity(.62f));
    static const FEditableTextBoxStyle Entry = FEditableTextBoxStyle()
        .SetBackgroundImageNormal(FSlateRoundedBoxBrush(Field, 5.f, Frame, 1.f))
        .SetBackgroundImageHovered(FSlateRoundedBoxBrush(Field, 5.f, Green, 1.f))
        .SetBackgroundImageFocused(FSlateRoundedBoxBrush(Field, 5.f, Green, 2.f))
        .SetForegroundColor(Ink).SetFocusedForegroundColor(Ink)
        .SetPadding(FMargin(11, 4))
        .SetTextStyle(FTextBlockStyle().SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 16)).SetColorAndOpacity(Ink));
    static const FButtonStyle Confirm = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Green, 5.f))
        .SetHovered(FSlateRoundedBoxBrush(Hover, 5.f))
        .SetPressed(FSlateRoundedBoxBrush(Green, 5.f, Frame, 1.f))
        .SetDisabled(FSlateRoundedBoxBrush(Frame, 5.f));
    static const FButtonStyle Secondary = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(Paper, 5.f, Frame, 1.f))
        .SetHovered(FSlateRoundedBoxBrush(Field, 5.f, Green, 1.f))
        .SetPressed(FSlateRoundedBoxBrush(Paper, 5.f, Green, 2.f));
    const auto Label = [](const TCHAR* Text, int32 Size, const TCHAR* Weight)
    {
        return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle(Weight, Size)).ColorAndOpacity(Ink);
    };
    const auto OnKey = [this](const FGeometry&, const FKeyEvent& Event)
    {
        if (Event.GetKey() != EKeys::Escape) return FReply::Unhandled();
        CloseCharter();
        return FReply::Handled();
    };
    TSharedPtr<SVerticalBox> Fields;
    auto Root = SNew(SConstraintCanvas)
        + SConstraintCanvas::Slot().Anchors(FAnchors(.5f, .5f)).Alignment(FVector2D(.5, .5)).AutoSize(true)
        [SNew(SBox).WidthOverride(460)[SNew(SBorder).BorderImage(&Card).Padding(29)[SAssignNew(Fields, SVerticalBox)]]];

    Fields->AddSlot().AutoHeight()[SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[SNew(SFoundingIcon).Subject(SFoundingIcon::ESubject::Town).Ink(Green)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(13,0,0,0)
            [Label(TEXT("A  N E W  B E G I N N I N G"), 10, TEXT("Bold"))]];
    Fields->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Label(TEXT("Found your city"), 30, TEXT("Bold"))];
    Fields->AddSlot().AutoHeight().Padding(0, 0, 0, 15)
        [Label(TEXT("Give your city a name, and introduce its first mayor."), 12, TEXT("Regular"))];
    Fields->AddSlot().AutoHeight().Padding(0,0,0,12)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(&Divider)]];

    const auto FieldRow = [&Fields, &Label](const TCHAR* Name, SFoundingIcon::ESubject Icon, const TSharedRef<SWidget>& Widget)
    {
        Fields->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 8, 15, 0)
                [SNew(SFoundingIcon).Subject(Icon).Ink(Green)]
            + SHorizontalBox::Slot().FillWidth(1)[SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Label(Name, 12, TEXT("Bold"))]
                + SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(35)[Widget]]]];
    };
    SAssignNew(CityField, SEditableTextBox).Style(&Entry).HintText(FText::FromString(TEXT("Enter city name")))
        .OnKeyDownHandler_Lambda(OnKey).OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
        {
            if (Type != ETextCommit::OnEnter || !MayorField) return;
            if (MayorField->GetText().ToString().TrimStartAndEnd().IsEmpty())
                FSlateApplication::Get().SetKeyboardFocus(MayorField, EFocusCause::SetDirectly);
            else SubmitCharter();
        });
    SAssignNew(MayorField, SEditableTextBox).Style(&Entry).HintText(FText::FromString(TEXT("Enter mayor name")))
        .OnKeyDownHandler_Lambda(OnKey).OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
        {
            if (Type == ETextCommit::OnEnter) SubmitCharter();
        });
    FieldRow(TEXT("City name"), SFoundingIcon::ESubject::House, CityField.ToSharedRef());
    FieldRow(TEXT("Mayor name"), SFoundingIcon::ESubject::Mayor, MayorField.ToSharedRef());
    Fields->AddSlot().AutoHeight().Padding(0,2,0,10)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(&Divider)]];
    Fields->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 16)[SNew(STextBlock)
        .Font(FCoreStyle::GetDefaultFontStyle("Bold",12)).ColorAndOpacity(Green).Justification(ETextJustify::Center).AutoWrapText(true)
        .Text_Lambda([this]
        {
            if (!CityField || !MayorField) return FText::GetEmpty();
            const FString City = CityField->GetText().ToString().TrimStartAndEnd();
            const FString Mayor = MayorField->GetText().ToString().TrimStartAndEnd();
            return City.IsEmpty() || Mayor.IsEmpty() ? FText::FromString(TEXT("Begin in the Medieval era"))
                : FText::FromString(FString::Printf(TEXT("%s · Mayor %s"), *City.Left(32), *Mayor.Left(32)));
        })];
    Fields->AddSlot().AutoHeight()[SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(.36f).Padding(0,0,13,0)[SNew(SButton).ButtonStyle(&Secondary)
            .HAlign(HAlign_Center).ContentPadding(FMargin(9)).OnClicked_Lambda([this](){ CloseCharter(); return FReply::Handled(); })
            [Label(TEXT("Back"), 13, TEXT("Bold"))]]
        + SHorizontalBox::Slot().FillWidth(.64f)[SNew(SButton).ButtonStyle(&Confirm)
            .HAlign(HAlign_Center).ContentPadding(FMargin(9))
            .IsEnabled_Lambda([this]
            {
                if (!CityField || !MayorField) return false;
                const FString City = CityField->GetText().ToString().TrimStartAndEnd();
                const FString Mayor = MayorField->GetText().ToString().TrimStartAndEnd();
                return !City.IsEmpty() && !Mayor.IsEmpty() && City.Len() <= 32 && Mayor.Len() <= 32;
            })
            .OnClicked_Lambda([this](){ SubmitCharter(); return FReply::Handled(); })
            [SNew(STextBlock).Text(FText::FromString(TEXT("Found city  →"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(Paper)]]];
    Fields->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 14, 0, 0)[SAssignNew(CharterHint, STextBlock)
        .Text(FText::FromString(TEXT("Enter to found your city · Esc to go back"))).Font(FCoreStyle::GetDefaultFontStyle("Italic", 10)).ColorAndOpacity(Ink)];
    CharterWidget = Root;
    GEngine->GameViewport->AddViewportWidgetContent(Root, 50);
    FSlateApplication::Get().SetKeyboardFocus(CityField, EFocusCause::SetDirectly);
}

void ACityHUD::SubmitCharter()
{
    auto* Controller=Cast<ACityController>(PlayerOwner);
    if (!Controller || !CharterWidget) return;
    if (!Controller->FoundCity(CityField->GetText().ToString(),MayorField->GetText().ToString()))
    {
        CharterHint->SetText(FText::FromString(TEXT("Enter both names, up to 32 characters each.")));
        return;
    }
    bEraPanelOpen=false;
    CloseCharter();
}

void ACityHUD::CloseCharter()
{
    if (!CharterWidget) return;
    if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(CharterWidget.ToSharedRef());
    CharterWidget.Reset();
    MayorField.Reset();
    CityField.Reset();
    CharterHint.Reset();
    if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

