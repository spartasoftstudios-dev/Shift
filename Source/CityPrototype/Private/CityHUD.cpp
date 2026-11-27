#include "CityPlayer.h"

#include "CanvasTypes.h"
#include "InputKeyEventArgs.h"
#include "CanvasItem.h"
#include "CityBoard.h"
#include "CityMobility.h"
#include "CityStreets.h"
#include "Components/AudioComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Math/ScaleMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#include <initializer_list>

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkyLight.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"
#include "Widgets/Input/SEditableTextBox.h"
#endif

namespace
{
constexpr float Margin = 8.0f;
struct FGuideIllustration
{
    ECityTool Tool;
    int32 Era;
    const TCHAR* Title;
    const TCHAR* Caption;
};
struct FGuidePage
{
    const TCHAR* Tab;
    const TCHAR* Title;
    FGuideIllustration Panels[3];
    const TCHAR* Footer;
};
constexpr FGuidePage HowToPlay[] = {
    {TEXT("Found a village"), TEXT("Start with a lane"),
        {{ECityTool::Road, 0, TEXT("Lay a dirt lane"), TEXT("Select Roads and drag across empty land. Leave space along the lane for buildings.")},
         {ECityTool::VillageCottage, 0, TEXT("Zone cottages"), TEXT("Drag cottage lots beside the lane. Homes take time to build and families move in afterward.")},
         {ECityTool::VillageWell, 0, TEXT("Supply well water"), TEXT("Place a well near the cottages. Check its coverage before you build.")}},
        TEXT("Wheel to zoom. Middle-drag or use WASD to pan. Right-drag to rotate. The left objectives panel guides your next build.")},
    {TEXT("Feed the village"), TEXT("Turn grain into bread"),
        {{ECityTool::VillageFarm, 0, TEXT("Harvest grain"), TEXT("Put a grain farm beside a lane connected to the mill. Wagons carry the grain.")},
         {ECityTool::VillageMill, 0, TEXT("Mill and bake"), TEXT("The mill turns grain into flour. Build a bakehouse on the same road network to turn flour into bread.")},
         {ECityTool::VillageMarket, 0, TEXT("Open a market"), TEXT("Connect it to the bakehouse and cottages. The monthly town report shows how many households were fed.")}},
        TEXT("Build a granary and enable stockpiling in Reserves. During a bad harvest, release grain by wagon or hold it for later.")},
    {TEXT("Manage the town"), TEXT("Read the report before you expand"),
        {{ECityTool::VillageHall, 0, TEXT("Watch the treasury"), TEXT("Construction costs are paid up front. The monthly report shows income, upkeep, and the closing balance.")},
         {ECityTool::VillageInfirmary, 0, TEXT("Keep households healthy"), TEXT("Supply well water and build an infirmary to care for sick residents. Check the Disasters tab for warnings.")},
         {ECityTool::VillageFireWatch, 0, TEXT("Protect and repair"), TEXT("Build a fire watch to reduce fire damage. Use Repair when a damaged building is safe to work on.")}},
        TEXT("Use Pause to plan and the speed buttons to watch work progress. Move-ins and hiring take time after construction.")},
    {TEXT("Shift through the ages"), TEXT("The same city, a new era"),
        {{ECityTool::FoundersMonument, 0, TEXT("Medieval"), TEXT("Build the monument and check the Industrial Charter. Two of the last three reports, including the latest, need at least 70% happiness.")},
         {ECityTool::Brickworks, 1, TEXT("Industrial Revolution"), TEXT("Open the Modern Charter to track your investment, households, services, budget and happiness reports.")},
         {ECityTool::Residential, 2, TEXT("Modern"), TEXT("Bus routes, passenger rail, and hospitals open. Keep building on the streets and lots you established in earlier eras.")}},
        TEXT("Open the charter checklist on the left. Accept the charter when ready to move into the next era.")},
};
struct FFoundingLesson { const TCHAR* Title; const TCHAR* Hint; ECityTool Tool; };
constexpr FFoundingLesson Lessons[] = {
    {TEXT("Lay a dirt lane"),TEXT("Drag across at least four tiles. Leave both sides open for homes."),ECityTool::Road},
    {TEXT("Zone cottages"),TEXT("Zone beside a lane. Give cottages time to finish and families time to move in."),ECityTool::VillageCottage},
    {TEXT("Build a well"),TEXT("Place a well close enough for its coverage to reach an occupied cottage."),ECityTool::VillageWell},
    {TEXT("Plant a grain farm"),TEXT("Place a grain farm beside the lane. Carts will need a connected road."),ECityTool::VillageFarm},
    {TEXT("Build a mill"),TEXT("Build a mill along the same lane so a cart can deliver grain."),ECityTool::VillageMill},
    {TEXT("Build a bakehouse"),TEXT("Connect a bakehouse to the mill's lane. Flour becomes bread here."),ECityTool::VillageBakery},
    {TEXT("Open a market"),TEXT("Build a market on the same road network as your cottages."),ECityTool::VillageMarket},
    {TEXT("Deliver bread to households"),TEXT("Let carts deliver bread. A town report with fed residents finishes the guide."),ECityTool::Inspect}
};
static_assert(UE_ARRAY_COUNT(Lessons) == CityStartingObjectiveCount);
constexpr const TCHAR* AudioSlot = TEXT("RiverValleyAudio");
constexpr int32 EraBuildListPanel = 7;
constexpr int32 EraBuildRowsPerPage = 7;
float EaseInPanel(double Started, float Duration)
{
    const float Amount = FMath::Clamp(float(FPlatformTime::Seconds() - Started) / Duration, 0.0f, 1.0f);
    return 1.0f - FMath::Square(1.0f - Amount) * (1.0f - Amount);
}
constexpr int32 SpeedCount = static_cast<int32>(ECitySpeed::Count);
const TCHAR* const SpeedNames[] = {TEXT("Pause"), TEXT("0.5x"), TEXT("1x"), TEXT("2x"), TEXT("4x")};
const TCHAR* const LayerNames[] = {TEXT("City"), TEXT("Power"), TEXT("Water"), TEXT("Land"), TEXT("Pollution"), TEXT("Traffic"), TEXT("Waste")};
const TCHAR* const AdvisorTabs[] = {TEXT("Needs"), TEXT("Growth"), TEXT("City Hall"), TEXT("Traffic")};
const TCHAR* const AdvisorTitles[] = {TEXT("City Needs"), TEXT("Planning Advisor"), TEXT("City Hall"), TEXT("Transport Advisor")};
const TCHAR* const CityHallTabs[] = {TEXT("Budget"), TEXT("Taxes"), TEXT("Funding"), TEXT("Laws"), TEXT("Petitions"), TEXT("Trade")};
constexpr ECityFreightMode FreightModes[] = {ECityFreightMode::Road, ECityFreightMode::Rail, ECityFreightMode::River};
const TCHAR* const FreightNames[] = {TEXT("Road"), TEXT("Rail"), TEXT("River")};
const TCHAR* const RegionalTabs[] = {TEXT("Power"), TEXT("Water"), TEXT("Goods"), TEXT("Waste")};
constexpr ECityTradeMode TradeModes[] = {ECityTradeMode::Buy, ECityTradeMode::Sell, ECityTradeMode::Off};
const TCHAR* const TradeModeNames[] = {TEXT("Buy"), TEXT("Sell"), TEXT("Off")};
const TCHAR* const GovernanceTabs[] = {TEXT("Advisors"), TEXT("Council"), TEXT("Elections"), TEXT("Inbox")};
constexpr ECityHallPage GovernancePages[] = {ECityHallPage::Budget, ECityHallPage::Council, ECityHallPage::Elections, ECityHallPage::Inbox};
constexpr int32 LawsPerPage = 4;
constexpr int32 PromisesPerPage = 3;
constexpr int32 NewsPerPage = 4;
const TCHAR* const TaxNames[] = {TEXT("Homes"), TEXT("Shops"), TEXT("Industry")};
const TCHAR* const DepartmentNames[] = {
    TEXT("Streets"), TEXT("Utilities"), TEXT("Sanitation"), TEXT("Safety"), TEXT("Health"), TEXT("Education"), TEXT("Culture")
};
const TCHAR* const DepartmentEffects[] = {
    TEXT("Streets funding affects driving speed."),
    TEXT("Utilities funding affects plant and waterworks construction speed."),
    TEXT("Sanitation funding sets collection and recycling capacity."),
    TEXT("Safety funding affects police and fire service benefits."),
    TEXT("Health funding affects clinic and hospital benefits."),
    TEXT("Education funding affects school and college benefits."),
    TEXT("Culture funding affects parks, libraries and museums.")
};
struct FPetition
{
    ECityService Service;
    const TCHAR* Title;
    const TCHAR* Request;
};
const FPetition Petitions[] = {
    {ECityService::Garbage, TEXT("Waste is piling up"), TEXT("Residents ask for regular garbage collection.")},
    {ECityService::Road, TEXT("Connect our street"), TEXT("Residents ask for road access to their lots.")},
    {ECityService::Power, TEXT("Restore our power"), TEXT("Households and businesses ask for working power.")},
    {ECityService::Water, TEXT("Connect our water"), TEXT("Households and businesses ask for running water.")}
};
static_assert(UE_ARRAY_COUNT(DepartmentNames) == CityDepartmentCount);
static_assert(UE_ARRAY_COUNT(DepartmentEffects) == CityDepartmentCount);
static_assert(UE_ARRAY_COUNT(SpeedNames) == SpeedCount);

struct FHUDRect
{
    float X, Y, W, H;

    bool Contains(FVector2D Point) const
    {
        return Point.X >= X && Point.X < X + W && Point.Y >= Y && Point.Y < Y + H;
    }

    FHUDRect Inset(float Size) const { return {X + Size, Y + Size, W - 2 * Size, H - 2 * Size}; }
};

struct FDockEntry
{
    const TCHAR* Name;
    ECityTool Icon;
    ECityBuildMenu Menu = ECityBuildMenu::None;
};

enum EDockSlot : int32
{
    ArchitectureSlot, RoadsSlot, TransportSlot, UtilitiesSlot, ZonesSlot, HousingSlot, ShopsSlot, IndustrySlot,
    CivicSlot, ParksSlot, LandmarksSlot, SurfacesSlot, TerrainSlot, BulldozeSlot, InspectSlot, AdvisorsSlot
};

const FDockEntry DockEntries[] = {
    {TEXT("Style"), ECityTool::VillageCottage, ECityBuildMenu::Architecture},
    {TEXT("Roads"), ECityTool::Road, ECityBuildMenu::Streets},
    {TEXT("Transport"), ECityTool::BusStop, ECityBuildMenu::Transport},
    {TEXT("Utilities"), ECityTool::Plant, ECityBuildMenu::Utilities},
    {TEXT("Zones"), ECityTool::Residential, ECityBuildMenu::Zoning},
    {TEXT("Housing"), ECityTool::VillageCottage, ECityBuildMenu::Housing},
    {TEXT("Shops"), ECityTool::Commercial, ECityBuildMenu::Shops},
    {TEXT("Industry"), ECityTool::Industrial, ECityBuildMenu::Industry},
    {TEXT("Civic"), ECityTool::VillageHall, ECityBuildMenu::Civic},
    {TEXT("Parks"), ECityTool::Park, ECityBuildMenu::Parks},
    {TEXT("Landmarks"), ECityTool::FoundersMonument, ECityBuildMenu::Wonders},
    {TEXT("Surfaces"), ECityTool::PaveRoad, ECityBuildMenu::Surfaces},
    {TEXT("Terrain"), ECityTool::PlantTrees, ECityBuildMenu::Landscaping},
    {TEXT("Bulldoze"), ECityTool::Bulldoze},
    {TEXT("Inspect"), ECityTool::Inspect},
    {TEXT("Advisors"), ECityTool::Inspect}
};
static_assert(UE_ARRAY_COUNT(DockEntries) == AdvisorsSlot + 1);

struct FBuildThumbnail { ECityTool Tool; int32 Era; int32 Cell; };
constexpr FBuildThumbnail BuildThumbnails[] = {
#include "MenuThumbnails.inl"
};
constexpr int32 FirstArchitectureThumbnail = 51;

int32 ThumbnailCell(ECityTool Tool, int32 Era)
{
    int32 Default = INDEX_NONE;
    for (const FBuildThumbnail& Entry : BuildThumbnails)
    {
        if (Entry.Tool != Tool) continue;
        if (Entry.Era == Era) return Entry.Cell;
        if (Entry.Era == INDEX_NONE) Default = Entry.Cell;
    }
    return Default;
}

const ECityTool StreetTools[] = {ECityTool::Road, ECityTool::Signal};
const ECityTool TransportTools[] = {ECityTool::TradeDepot, ECityTool::RailTrack, ECityTool::RailTerminal, ECityTool::Shipyard,
    ECityTool::BusStop, ECityTool::BusRoute, ECityTool::PassengerStation, ECityTool::PassengerRoute};
const ECityTool ZoneTools[] = {ECityTool::Residential, ECityTool::Commercial, ECityTool::Industrial};
const ECityTool VillageZoneGroups[] = {ECityTool::VillageCottage, ECityTool::VillageMarket, ECityTool::VillageFarm};
const ECityBuildMenu ZoneGroups[] = {ECityBuildMenu::Housing, ECityBuildMenu::Shops, ECityBuildMenu::Industry};
const ECityTool PowerTools[] = {ECityTool::Plant, ECityTool::Line, ECityTool::SolarFarm};
const ECityTool WaterTools[] = {ECityTool::Pump, ECityTool::Pipe};
const ECityTool UtilityChoices[] = {ECityTool::Plant, ECityTool::Pump, ECityTool::VillageWell};
const ECityTool LandscapingTools[] = {ECityTool::ClearTrees, ECityTool::PlantTrees};
const ECityTool HousingTools[] = {ECityTool::Residential, ECityTool::VillageCottage, ECityTool::BrickTerrace};
const ECityTool ShopTools[] = {ECityTool::Commercial, ECityTool::VillageMarket, ECityTool::Butcher, ECityTool::Clothier};
const ECityTool IndustryTools[] = {ECityTool::Industrial, ECityTool::VillageFarm, ECityTool::VillageMill, ECityTool::VillageBakery,
    ECityTool::VillageGranary, ECityTool::Tannery, ECityTool::Smithy, ECityTool::Brickworks};
const ECityTool ParkTools[] = {ECityTool::Park};
const ECityTool SurfaceTools[] = {ECityTool::PaveRoad};

struct FCivicBuilding
{
    const TCHAR* Name;
    const TCHAR* Description;
    TOptional<ECityTool> PlacementTool;
};

struct FCivicCategory
{
    ECityBuildMenu Menu;
    const TCHAR* Name;
    TConstArrayView<FCivicBuilding> Buildings;
};

const FCivicBuilding HealthBuildings[] = {
    {TEXT("Clinic"), TEXT("Nearby households benefit from basic care once the clinic is online."), ECityTool::Clinic},
    {TEXT("Hospital"), TEXT("Stronger health care across a wider area. Homes use the strongest health service they can reach."), ECityTool::Hospital},
    {TEXT("Infirmary"), TEXT("Protects homes within six tiles during a plague. Connect it to a lane."), ECityTool::VillageInfirmary}
};
const FCivicBuilding SafetyBuildings[] = {
    {TEXT("Police station"), TEXT("Police protection raises residents' sense of safety within coverage."), ECityTool::Police},
    {TEXT("Fire station"), TEXT("Fire protection gives nearby households a separate safety benefit."), ECityTool::Fire},
    {TEXT("Fire watch"), TEXT("Fire crews contain blazes and limit damage within six tiles."), ECityTool::VillageFireWatch}
};
const FCivicBuilding EducationBuildings[] = {
    {TEXT("Elementary school"), TEXT("Access to school raises happiness for families within coverage."), ECityTool::School},
    {TEXT("College"), TEXT("Provides a stronger education benefit across a wider area."), ECityTool::College},
    {TEXT("Library"), TEXT("Library access gives nearby households a smaller happiness boost."), ECityTool::Library}
};
const FCivicBuilding CultureBuildings[] = {
    {TEXT("Museum"), TEXT("Exhibitions add a cultural happiness boost that complements nearby libraries."), ECityTool::Museum},
    {TEXT("Riverfront market"), TEXT("Host a market weekend. Connect utilities and a road to the map edge."), ECityTool::MarketGrounds},
    {TEXT("Small hotel"), TEXT("Adds six rooms for overnight visitors near a market."), ECityTool::Hotel},
    {TEXT("Church"), TEXT("Nearby homes gain happiness and give donations. Coverage extends five tiles."), ECityTool::VillageChurch},
    {TEXT("Town hall"), TEXT("The council's gathering place for petitions and town reports."), ECityTool::VillageHall}
};
const FCivicBuilding SanitationBuildings[] = {
    {TEXT("Waste transfer station"), TEXT("Exports mixed waste and leftover recyclables from lots on connected roads each month."), ECityTool::WasteTransfer},
    {TEXT("Recycling centre"), TEXT("Recovers recyclable material first each month, freeing up space at transfer stations."), ECityTool::Recycling}
};
const FCivicBuilding WonderBuildings[] = {
    {TEXT("Founders' Monument"), TEXT("Finish this wonder and meet the happiness target to earn the Industrial Charter. Nearby homes gain happiness."), ECityTool::FoundersMonument}
};

const FCivicCategory CivicCategories[] = {
    {ECityBuildMenu::Health, TEXT("Health"), HealthBuildings},
    {ECityBuildMenu::Safety, TEXT("Safety"), SafetyBuildings},
    {ECityBuildMenu::Education, TEXT("Education"), EducationBuildings},
    {ECityBuildMenu::Culture, TEXT("Culture & Tourism"), CultureBuildings},
    {ECityBuildMenu::Sanitation, TEXT("Sanitation"), SanitationBuildings}
};
const FCivicCategory LandmarksCategory{ECityBuildMenu::Wonders, TEXT("Landmarks"), WonderBuildings};

const FCivicCategory* CivicCategory(ECityBuildMenu Menu)
{
    if (Menu == ECityBuildMenu::Wonders) return &LandmarksCategory;
    for (const FCivicCategory& Category : CivicCategories)
    {
        if (Category.Menu == Menu)
        {
            return &Category;
        }
    }
    return nullptr;
}

TConstArrayView<ECityTool> MenuTools(ECityBuildMenu Menu)
{
    switch (Menu)
    {
    case ECityBuildMenu::Streets: return StreetTools;
    case ECityBuildMenu::Transport: return TransportTools;
    case ECityBuildMenu::Utilities: return UtilityChoices;
    case ECityBuildMenu::Housing: return HousingTools;
    case ECityBuildMenu::Shops: return ShopTools;
    case ECityBuildMenu::Industry: return IndustryTools;
    case ECityBuildMenu::Parks: return ParkTools;
    case ECityBuildMenu::Surfaces: return SurfaceTools;
    case ECityBuildMenu::Zoning: return ZoneTools;
    case ECityBuildMenu::Power: return PowerTools;
    case ECityBuildMenu::Water: return WaterTools;
    case ECityBuildMenu::Landscaping: return LandscapingTools;
    default: return {};
    }
}

TArray<ECityTool, TInlineAllocator<8>> AvailableMenuTools(ECityBuildMenu Menu, const FCityGrid* Grid)
{
    const TConstArrayView<ECityTool> Source = Menu == ECityBuildMenu::Zoning && Grid && Grid->IsVillage()
        ? MakeArrayView(VillageZoneGroups) : MenuTools(Menu);
    TArray<ECityTool, TInlineAllocator<8>> Options;
    for (ECityTool Tool : Source)
    {
        if (Menu == ECityBuildMenu::Zoning || !Grid || Grid->IsToolAvailable(Tool)) Options.Add(Tool);
    }
    return Options;
}

TArray<const FCivicBuilding*, TInlineAllocator<8>> AvailableCivicBuildings(const FCivicCategory& Category, const FCityGrid* Grid)
{
    TArray<const FCivicBuilding*, TInlineAllocator<8>> Options;
    for (const FCivicBuilding& Building : Category.Buildings)
    {
        if (Building.PlacementTool ? (!Grid ? int32(*Building.PlacementTool) < int32(ECityTool::VillageCottage)
                : Grid->IsToolAvailable(*Building.PlacementTool)) : (!Grid || !Grid->HasEraCampaign()))
        {
            Options.Add(&Building);
        }
    }
    return Options;
}

TArray<const FCivicCategory*, TInlineAllocator<8>> AvailableCivicCategories(const FCityGrid* Grid)
{
    TArray<const FCivicCategory*, TInlineAllocator<8>> Options;
    for (const FCivicCategory& Category : CivicCategories)
    {
        if (!AvailableCivicBuildings(Category, Grid).IsEmpty()) Options.Add(&Category);
    }
    return Options;
}

ECityBuildMenu UtilityMenu(ECityTool Tool)
{
    switch (Tool)
    {
    case ECityTool::Plant: return ECityBuildMenu::Power;
    case ECityTool::Pump: return ECityBuildMenu::Water;
    default: return ECityBuildMenu::None;
    }
}

bool HasBuildMenuItems(ECityBuildMenu Menu, const FCityGrid* Grid)
{
    if (Menu == ECityBuildMenu::None || Menu == ECityBuildMenu::Architecture) return true;
    if (Menu == ECityBuildMenu::Civic) return !AvailableCivicCategories(Grid).IsEmpty();
    if (const FCivicCategory* Category = CivicCategory(Menu)) return !AvailableCivicBuildings(*Category, Grid).IsEmpty();
    return !AvailableMenuTools(Menu, Grid).IsEmpty();
}

struct FEraBuildEntry
{
    ECityTool Tool;
    const TCHAR* Section;
    const FCivicBuilding* Civic = nullptr;
};

TArray<FEraBuildEntry, TInlineAllocator<56>> EraBuildList(const FCityGrid& Grid)
{
    TArray<FEraBuildEntry, TInlineAllocator<56>> Entries;
    const auto AddTools = [&](ECityBuildMenu Menu, const TCHAR* Section)
    {
        for (ECityTool Tool : AvailableMenuTools(Menu, &Grid)) Entries.Add({Tool, Section});
    };
    const auto AddCivic = [&](const FCivicCategory& Category, const TCHAR* Section)
    {
        for (const FCivicBuilding* Building : AvailableCivicBuildings(Category, &Grid))
            if (Building->PlacementTool) Entries.Add({*Building->PlacementTool, Section, Building});
    };
    for (const FDockEntry& Dock : DockEntries)
    {
        if (Dock.Menu == ECityBuildMenu::Utilities)
        {
            for (ECityTool Tool : AvailableMenuTools(Dock.Menu, &Grid))
            {
                const ECityBuildMenu Branch = UtilityMenu(Tool);
                if (Branch == ECityBuildMenu::None) Entries.Add({Tool, Dock.Name});
                else AddTools(Branch, Dock.Name);
            }
        }
        else if (Dock.Menu == ECityBuildMenu::Civic)
        {
            for (const FCivicCategory* Category : AvailableCivicCategories(&Grid)) AddCivic(*Category, Dock.Name);
        }
        else if (const FCivicCategory* Category = CivicCategory(Dock.Menu)) AddCivic(*Category, Dock.Name);
        else if (Dock.Menu != ECityBuildMenu::Zoning) AddTools(Dock.Menu, Dock.Name);
    }
    return Entries;
}

enum class EObjectiveAction { Housing, Services, Investment, Charter, Budget };
struct FEraObjective { const TCHAR* Title; bool bComplete; EObjectiveAction Action; };

TArray<FEraObjective, TInlineAllocator<4>> EraObjectives(const FCityGrid& Grid)
{
    using EAction = EObjectiveAction;
    if (Grid.GetEra() == ECityEra::Industrial)
        return {{TEXT("Fund an industrial investment"), Grid.GetIndustry().Choice != 0, EAction::Investment},
            {TEXT("Settle eight households"), Grid.IndustrialHouseholds() >= FCityGrid::CharterHouseholds, EAction::Housing},
            {TEXT("Reach 80% service coverage"), Grid.IndustrialServiceCoverage() >= FCityGrid::CharterCoverage, EAction::Services},
            {TEXT("Balance the operating budget"), Grid.HasBalancedCharterBudget(), EAction::Budget}};
    if (Grid.GetEra() == ECityEra::Modern)
        return {{TEXT("Settle twelve urban households"), Grid.GetOccupiedHomes() >= FCityGrid::FutureCharterHomes, EAction::Housing},
            {TEXT("Reach 80% service coverage"), Grid.MunicipalServiceCoverage() >= FCityGrid::CharterCoverage, EAction::Services},
            {TEXT("Balance the operating budget"), Grid.HasBalancedCharterBudget(), EAction::Budget},
            {TEXT("Earn two qualifying reports"), Grid.GetEraGoodMonths() >= Grid.GetEraReportTarget(), EAction::Charter}};
    return {{TEXT("Reach the final era"), true, EAction::Charter},
        {TEXT("Keep service coverage at 80% or higher"), Grid.MunicipalServiceCoverage() >= FCityGrid::CharterCoverage, EAction::Services},
        {TEXT("Keep the operating budget balanced"), Grid.HasBalancedCharterBudget(), EAction::Budget}};
}

const TCHAR* DisasterName(ECityHazard Kind)
{
    const TCHAR* Names[] = {TEXT("No disaster"), TEXT("Drought and fires"), TEXT("Heavy rain and flooding"), TEXT("Plague")};
    return Names[static_cast<int32>(Kind)];
}

ECityBuildMenu RootMenu(ECityBuildMenu Menu)
{
    if (Menu == ECityBuildMenu::Power || Menu == ECityBuildMenu::Water)
    {
        return ECityBuildMenu::Utilities;
    }
    return Menu != ECityBuildMenu::Wonders && CivicCategory(Menu) ? ECityBuildMenu::Civic : Menu;
}

ECityBuildMenu ToolMenu(ECityTool Tool)
{
    if (Tool == ECityTool::StyleBrush) return ECityBuildMenu::Architecture;
    if (Tool == ECityTool::FoundersMonument) return ECityBuildMenu::Wonders;
    if (Tool == ECityTool::VillageHall || Tool == ECityTool::VillageChurch || Tool == ECityTool::VillageInfirmary
        || Tool == ECityTool::VillageFireWatch) return ECityBuildMenu::Civic;
    if (Tool == ECityTool::MarketGrounds || Tool == ECityTool::Hotel || FCityGrid::CivicSpec(Tool)) return ECityBuildMenu::Civic;
    for (ECityBuildMenu Menu : {ECityBuildMenu::Streets, ECityBuildMenu::Housing, ECityBuildMenu::Shops, ECityBuildMenu::Industry,
        ECityBuildMenu::Power, ECityBuildMenu::Water, ECityBuildMenu::Utilities, ECityBuildMenu::Parks,
        ECityBuildMenu::Surfaces, ECityBuildMenu::Landscaping, ECityBuildMenu::Transport})
    {
        if (MenuTools(Menu).Contains(Tool))
        {
            return RootMenu(Menu);
        }
    }
    return ECityBuildMenu::None;
}

FString MenuTitle(ECityBuildMenu Menu)
{
    if (Menu == ECityBuildMenu::Wonders) return TEXT("Landmarks");
    if (const FCivicCategory* Category = CivicCategory(Menu))
    {
        return FString::Printf(TEXT("Civic  /  %s"), Category->Name);
    }
    switch (Menu)
    {
    case ECityBuildMenu::Streets: return TEXT("Streets");
    case ECityBuildMenu::Transport: return TEXT("Transport");
    case ECityBuildMenu::Zoning: return TEXT("Zoning");
    case ECityBuildMenu::Housing: return TEXT("Housing");
    case ECityBuildMenu::Shops: return TEXT("Shops");
    case ECityBuildMenu::Industry: return TEXT("Industry");
    case ECityBuildMenu::Parks: return TEXT("Parks and planting");
    case ECityBuildMenu::Surfaces: return TEXT("Street surfaces");
    case ECityBuildMenu::Utilities: return TEXT("Utilities");
    case ECityBuildMenu::Power: return TEXT("Utilities  /  Power");
    case ECityBuildMenu::Water: return TEXT("Utilities  /  Water");
    case ECityBuildMenu::Civic: return TEXT("Civic buildings");
    case ECityBuildMenu::Landscaping: return TEXT("Landscaping");
    case ECityBuildMenu::Architecture: return TEXT("Architecture styles");
    default: return TEXT("");
    }
}

struct FHUDLayout
{
    static constexpr float SidebarWidth = 346;
    static constexpr float CatalogPadding = 8;
    static constexpr float CatalogRowHeight = 49;
    static constexpr float CatalogGap = 4;
    static constexpr float CatalogFooterHeight = 34;

    float Scale;
    float TrayOffset;
    float ObjectiveListHeight;
    FHUDRect Status, Layers, LayerChoices, Dock, Command, Services, Growth, Advisors, Inspector;

    FHUDLayout(float Width, float Height, bool bLayersOpen = false, float InTrayOffset = 0, float AdvisorOffset = 0,
        bool /*bGuide*/ = false, bool bObjectivesExpanded = true)
        : TrayOffset(InTrayOffset), ObjectiveListHeight(bObjectivesExpanded ? CityStartingObjectiveCount * 18.f : 0.f)
    {
        Scale = FMath::Min3(1.0f, FMath::Max(1.0f, Width) / 1050.0f, FMath::Max(1.0f, Height) / 660.0f);
        Width /= Scale;
        Height /= Scale;
        Status = {Margin, Margin, 246, 52};
        const float Right = Width - Margin;
        Command = {Margin, Margin, Right - Margin, Status.H};
        Services = {Right - 399, Quick(0).Y, 399, Quick(0).H};
        Layers = {Right - 219, Services.Y, 103, Services.H};
        Growth = Services;
        LayerChoices = {Right - SidebarWidth, Growth.Y + Growth.H + 6, SidebarWidth, bLayersOpen ? 52.f : 0.f};
        const float DockWidth = FMath::Min(1150.0f, Width - 2 * Margin);
        Dock = {(Width - DockWidth) * .5f, Height - Margin - 51, DockWidth, 51};
        const float SidebarY = LayerChoices.Y + LayerChoices.H;
        Advisors = {Right - SidebarWidth, SidebarY + AdvisorOffset, SidebarWidth, 240};
        Inspector = {Right - SidebarWidth, SidebarY, SidebarWidth, 223};
    }

    FHUDRect CityMenu() const { return {Command.X + Command.W - 82, Command.Y + 12, 71, 28}; }
    FHUDRect FileTray() const { return {Command.X + Command.W - Status.W, Services.Y + Services.H + 6, Status.W, 30}; }
    FHUDRect File(int32 Index) const { const auto R = FileTray(); return {R.X + 5 + Index * 60, R.Y + 4, 56, 21}; }
    FHUDRect Sound() const { return File(2); }
    FHUDRect TitlePanel() const
    {
        const float Height = Dock.Y + Dock.H + Margin;
        return {FMath::Clamp(Command.W * .045f, 24.f, 80.f), (Height - 548.f) * .5f, 330, 548};
    }
    FHUDRect TitleRow(int32 Index, bool bOptions = false) const
    {
        const FHUDRect P = TitlePanel();
        return {P.X + 18, P.Y + (bOptions ? 111.f + 58.f * Index : 238.f + 45.f * Index + (Index == 4 ? 11.f : 0.f)), P.W - 36, 43};
    }
    FHUDRect Handbook() const
    {
        const float Width = Layers.X + Layers.W + Margin;
        const float Height = Dock.Y + Dock.H + Margin;
        return {(Width - 850.f) * .5f, (Height - 468.f) * .5f, 850, 468};
    }
    FHUDRect HandbookTab(int32 Index) const
    {
        const auto R = Handbook();
        return {R.X + 22 + Index * 202.f, R.Y + 77, 200, 28};
    }
    FHUDRect HandbookButton(int32 Index) const
    {
        const auto R = Handbook();
        return {Index == 0 ? R.X + 22 : R.X + R.W - 260 + (Index - 1) * 120, R.Y + R.H - 53, 116, 33};
    }
    FHUDRect Guide() const { return {Status.X, Status.Y + 123, Status.W, ObjectiveListHeight > 0 ? 136 + ObjectiveListHeight : 73}; }
    FHUDRect LaterGuide() const { return {Status.X, Status.Y + 123, Status.W, 161}; }
    FHUDRect CharterShortcut(bool bVillage = true) const
    {
        const auto R = bVillage ? Guide() : LaterGuide();
        return {R.X + 9, R.Y + R.H - 35, R.W - 101, 27};
    }
    FHUDRect ModernCharterShortcut() const { return CharterShortcut(false); }
    FHUDRect BuildListShortcut(bool bVillage) const
    {
        const auto R = bVillage ? Guide() : LaterGuide();
        return {R.X + R.W - 88, R.Y + R.H - 35, 79, 27};
    }
    FHUDRect LaterObjective(int32 Index) const { const auto R = LaterGuide(); return {R.X + 9, R.Y + 34 + Index * 21.f, R.W - 18, 20}; }
    FHUDRect EraBuildRow(int32 Index) const { const auto R = EraPanel(); return {R.X + 11, R.Y + 54 + Index * 31.f, R.W - 22, 28}; }
    FHUDRect EraBuildStep(int32 Direction) const
    {
        const auto R = EraPanel();
        return {R.X + (Direction < 0 ? 11.f : R.W - 77.f), R.Y + R.H - 31, 66, 23};
    }
    FHUDRect GuideToggle() const { const auto R = Guide(); return {R.X + R.W - 30, R.Y + 4, 22, 20}; }
    FHUDRect GuideTool() const { const auto R = Guide(); return {R.X + 9, R.Y + R.H - 61, 120, 22}; }
    FHUDRect Quick(int32 Index) const { return {Status.X + Index * 61.5f, Status.Y + Status.H + 7, 61.5f, 28}; }
    FHUDRect Music() const { return File(3); }
    FHUDRect Metric(int32 Index) const
    {
        constexpr float Boundaries[] = {0.f, .25f, .44f, .65f, 1.f};
        const float Span = Clock().X - Command.X - 10;
        return {Command.X + 5 + Boundaries[Index] * Span, Command.Y + 5,
            (Boundaries[Index + 1] - Boundaries[Index]) * Span, Command.H - 10};
    }
    FHUDRect TreasuryButton() const { return Metric(1); }
    FHUDRect NewsRibbon() const
    {
        const float Start = Status.X + Status.W + 9;
        const float End = Services.X - 9;
        const float Width = FMath::Min(335.f, End - Start);
        return {(Start + End - Width) * .5f, Quick(0).Y, Width, Quick(0).H};
    }
    FHUDRect EraToast(double StartedAt) const
    {
        const float Left = Status.X + Status.W + 12;
        const float Right = Inspector.X - 12;
        const float Width = FMath::Min(410.f, Right - Left);
        const float Slide = StartedAt > 0.0 ? -13.0f * (1.0f - EaseInPanel(StartedAt, .32f)) : 0.0f;
        return {(Left + Right - Width) * .5f, NewsRibbon().Y + NewsRibbon().H + 13 + Slide, Width, 87};
    }
    FHUDRect EraToastAction(FHUDRect Toast) const { return {Toast.X + Toast.W - 123, Toast.Y + 37, 111, 34}; }
    FHUDRect HeadlineStep(int32 Index) const
    {
        const auto R = NewsRibbon();
        return {R.X + R.W - 47 + Index * 22, R.Y + 2, 20, 19};
    }
    FHUDRect EraPanel(bool bCharter = false) const { return {Inspector.X, Inspector.Y, Inspector.W, bCharter ? 397.f : 315.f}; }
    FHUDRect EraTab(int32 Index, int32 Count = 4) const
    {
        const auto Panel = EraPanel();
        const float Width = (Panel.W - 20) / Count;
        return {Panel.X + 10 + Index * Width, Panel.Y + 38, Width - 3, 24};
    }
    FHUDRect EraClose() const { return {Inspector.X + Inspector.W - 32, EraPanel().Y + 6, 24, 24}; }
    FHUDRect VillagePetition(int32 Index) const { return {Inspector.X + 11, EraPanel().Y + 144 + Index * 27, Inspector.W - 22, 24}; }
    FHUDRect HarvestAction() const { return {Inspector.X + 11, EraPanel().Y + 281, Inspector.W - 22, 25}; }
    FHUDRect HarvestReportAction(bool bPetition, bool bSplit) const
    {
        FHUDRect Rect = HarvestAction();
        if (bSplit)
        {
            Rect.W = (Rect.W - 4) * .5f;
            if (bPetition) Rect.X += Rect.W + 4;
        }
        return Rect;
    }
    FHUDRect DisasterAction(int32 Index) const { return {Inspector.X + 11,
        EraPanel().Y + (Index == 3 ? 270 : Index == 4 ? 131 : 170 + Index * 28), Inspector.W - 22, 24}; }
    FHUDRect CharterHome(bool bModern = false) const { return {Inspector.X + Inspector.W - 151,
        EraPanel().Y + (bModern ? 182.f : 190.f), 140, bModern ? 17.f : 23.f}; }
    FHUDRect NextEra(bool bCharter = true) const { return {Inspector.X + 12, EraPanel().Y + (bCharter ? 326.f : 242.f), Inspector.W - 24, 32}; }
    FHUDRect DebugNextEra(bool bCharter = true) const { return {Inspector.X + 12, EraPanel().Y + (bCharter ? 365.f : 278.f), Inspector.W - 24, 23}; }
    FHUDRect IndustryAction(int32 Index) const
    {
        return {Inspector.X + 11, EraPanel().Y + (Index == 2 ? 166.0f : 219.0f + Index * 32.0f), Inspector.W - 22, 27};
    }
    FHUDRect DowntownPanel(bool bExpanded) const
    {
        const float Height = bExpanded ? 227.0f : 33.0f;
        return {Layers.X + Layers.W - 383, Dock.Y - Height - 12, 383, Height};
    }
    FHUDRect DowntownHeader(bool bExpanded) const
    {
        const FHUDRect Panel = DowntownPanel(bExpanded);
        return {Panel.X + 8, Panel.Y + 5, Panel.W - 16, 24};
    }
    FHUDRect DowntownDecision(int32 Index) const
    {
        const FHUDRect Panel = DowntownPanel(true);
        const float Width = (Panel.W - 30) / 3;
        return {Panel.X + 10 + Index * (Width + 5), Panel.Y + Panel.H - 36, Width, 26};
    }
    FHUDRect Clock() const { return {Command.X + Command.W - 329, Command.Y + 12, 109, 28}; }
    FHUDRect ClockMenu() const { return {Clock().X - 40, Services.Y + Services.H + 5, 185, 34}; }
    FHUDRect ClockChoice(int32 Index) const { const auto R = ClockMenu(); return {R.X + 5 + Index * 59, R.Y + 5, 56, 24}; }
    FHUDRect Speed(int32 Index) const { return {Command.X + Command.W - 215 + Index * 25, Command.Y + 13, 24, 26}; }
    FHUDRect History(int32 Index) const { return DockTab(UE_ARRAY_COUNT(DockEntries) + Index); }
    FHUDRect Demand(int32 Index) const { const auto R = Metric(3); return {R.X + Index * R.W / 3, R.Y, R.W / 3, R.H}; }
    FHUDRect Needs() const { return {Services.X + Services.W - 116, Services.Y + 2, 114, Services.H - 4}; }
    FHUDRect Alert(int32 Index, bool bVillage = false) const
    {
        const float Stride = 174.f / (bVillage ? 2 : 4);
        const int32 Column = bVillage ? Index / 2 : Index;
        return {Services.X + 4 + Column * Stride, Services.Y + 2, Stride - 3, Services.H - 4};
    }
    FHUDRect ToolStrip() const
    {
        const float Width = FMath::Min(Dock.W, 570.f);
        return {Dock.X + (Dock.W - Width) * .5f, Dock.Y - 32, Width, 25};
    }
    FHUDRect LayersButton() const { return Layers.Inset(4); }
    FHUDRect Layer(int32 Index, int32 Count = UE_ARRAY_COUNT(LayerNames)) const
    {
        const float Stride = (LayerChoices.W - 16) / Count;
        return {LayerChoices.X + 8 + Index * Stride, LayerChoices.Y + 5, Stride - 3, 22};
    }
    FHUDRect DockTab(int32 Index) const
    {
        const float Stride = (Dock.W - 8) / (UE_ARRAY_COUNT(DockEntries) + 2);
        return {Dock.X + 4 + Index * Stride, Dock.Y + 4, Stride - 2, Dock.H - 8};
    }
    static int32 CatalogColumns(int32 Count)
    {
        return FMath::Max(1, Count > 4 ? (Count + 1) / 2 : Count);
    }
    FHUDRect CatalogArea(int32 Count) const
    {
        const int32 Columns = CatalogColumns(Count);
        const int32 Rows = Count > Columns ? 2 : 1;
        const float Width = FMath::Min(772.0f, FMath::Max(294.0f, Columns * 165.0f));
        const float Height = CatalogPadding * 2 + Rows * CatalogRowHeight + (Rows - 1) * CatalogGap + CatalogFooterHeight;
        return {Dock.X + 4, Dock.Y - 9 - Height - TrayOffset, Width, Height};
    }
    FHUDRect TrayItem(int32 Index, int32 Count) const
    {
        const FHUDRect Area = CatalogArea(Count);
        const int32 Columns = CatalogColumns(Count);
        const int32 Row = Index / Columns;
        const int32 InRow = FMath::Clamp(Count - Row * Columns, 0, Columns);
        const float Stride = (Area.W - 2 * CatalogPadding + CatalogGap) / Columns;
        const float Centering = (Columns - InRow) * Stride * .5f;
        return {Area.X + CatalogPadding + Centering + Index % Columns * Stride, Area.Y + CatalogPadding + Row * (CatalogRowHeight + CatalogGap),
            Stride - CatalogGap, CatalogRowHeight};
    }
    FHUDRect TrayPanel(ECityBuildMenu Menu, const FCityGrid* Grid = nullptr) const
    {
        if (Menu == ECityBuildMenu::Architecture) return CatalogArea(FCityGrid::ArchitectureStyles().Num());
        const FCivicCategory* Category = CivicCategory(Menu);
        const int32 Count = Category ? AvailableCivicBuildings(*Category, Grid).Num() : Menu == ECityBuildMenu::Civic
            ? AvailableCivicCategories(Grid).Num() : AvailableMenuTools(Menu, Grid).Num();
        return CatalogArea(Count);
    }
    static FHUDRect TrayClose(FHUDRect Area) { return {Area.X + Area.W - 30, Area.Y + Area.H - 28, 22, 22}; }
    static FHUDRect TrayBack(FHUDRect Area) { return {TrayClose(Area).X - 48, TrayClose(Area).Y, 44, 22}; }
    static FHUDRect StyleBrushButton(FHUDRect Area)
    {
        const auto Close = TrayClose(Area);
        return {Close.X - 102, Close.Y, 98, Close.H};
    }
    FHUDRect AdvisorTab(int32 Index) const { return {Advisors.X + 11 + Index * 82, Advisors.Y + 42, 79, 27}; }
    FHUDRect AdvisorClose() const { return {Advisors.X + Advisors.W - 37, Advisors.Y + 9, 25, 25}; }
    FHUDRect AdvisorPanel(ECityAdvisor Advisor) const
    {
        return {Advisors.X, Advisors.Y, Advisors.W, Advisor == ECityAdvisor::Needs ? 299.0f
            : Advisor == ECityAdvisor::Treasury ? 361.0f : Advisor == ECityAdvisor::Planning ? 284.0f : Advisors.H};
    }
    FHUDRect NeedsRow(int32 Index) const { return {Advisors.X + 11, Advisors.Y + 115 + Index * 36, Advisors.W - 22, 32}; }
    FHUDRect NeedsAction(int32 Index) const
    {
        const FHUDRect Row = NeedsRow(Index);
        return {Row.X + Row.W - 64, Row.Y + 3, 61, 26};
    }
    FHUDRect NeedsWarning(int32 Index) const
    {
        const FHUDRect Row = NeedsRow(Index);
        return {Row.X, Row.Y, Row.W - 68, Row.H};
    }
    FHUDRect TransitAction(int32 Index) const
    {
        const float Width = (Advisors.W - 34) / 3.0f;
        return {Advisors.X + 11 + Index * (Width + 6), Advisors.Y + 198, Width, 26};
    }
    FHUDRect AdvisorAction() const { return {Advisors.X + 11, Advisors.Y + 197, Advisors.W - 22, 29}; }
    FHUDRect GrowthAction() const { return {Advisors.X + 11, Advisors.Y + 242, 152, 29}; }
    FHUDRect FindHousing() const { return {Advisors.X + 170, Advisors.Y + 242, Advisors.W - 181, 29}; }
    FHUDRect WeekendBooking() const { return {Inspector.X + 11, Inspector.Y + 180, Inspector.W - 22, 28}; }
    FHUDRect CityHallTab(int32 Index) const { return {Advisors.X + 11 + Index * 54, Advisors.Y + 76, 51, 24}; }
    FHUDRect PolicyRow(int32 Index, float Stride = 28, float Height = 25) const
    {
        return {Advisors.X + 11, Advisors.Y + 120 + Index * Stride, Advisors.W - 22, Height};
    }
    FHUDRect PolicyStep(FHUDRect Row, bool bIncrease) const
    {
        return {Row.X + Row.W - (bIncrease ? 25.0f : 101.0f), Row.Y + 1, 24, Row.H - 2};
    }
    FHUDRect PolicyToggle(FHUDRect Row) const
    {
        return {Row.X + Row.W - 82, Row.Y + 6, 75, 25};
    }
    FHUDRect HallLink(int32 Index, float Y) const { return {Advisors.X + 11 + Index * 164, Advisors.Y + Y, 160, 26}; }
    FHUDRect PageArrow(bool bForward) const
    {
        return {bForward ? Advisors.X + Advisors.W - 51 : Advisors.X + 11, Advisors.Y + 326, 40, 26};
    }
    FHUDRect PageMiddle() const { return {Advisors.X + 58, Advisors.Y + 326, Advisors.W - 116, 26}; }
    FHUDRect LawRow(int32 Index) const { return PolicyRow(Index, 48, 42); }
    FHUDRect PromiseRow(int32 Index) const { return {Advisors.X + 11, Advisors.Y + 207 + Index * 38, Advisors.W - 22, 35}; }
    FHUDRect InboxMode() const { return {Advisors.X + Advisors.W - 96, Advisors.Y + 106, 84, 23}; }
    FHUDRect InboxLocate() const { return {Advisors.X + 11, Advisors.Y + 178, 143, 22}; }
    FHUDRect InboxChoice(int32 Index) const { return {Advisors.X + 11, Advisors.Y + 207 + Index * 49, Advisors.W - 22, 44}; }
    FHUDRect RegionalTab(int32 Index) const { return {Advisors.X + 11 + Index * 82, Advisors.Y + 105, 79, 25}; }
    FHUDRect FreightChoice(int32 Index) const { return {Advisors.X + 11 + Index * 82, Advisors.Y + 184, 79, 22}; }
    FHUDRect FreightShipment(int32 Index) const { return {Advisors.X + 11, Advisors.Y + 211 + Index * 42, Advisors.W - 22, 38}; }
    FHUDRect RegionalRow(int32 Index, float Height) const { return {Advisors.X + 11, Advisors.Y + 137 + Index * 49, Advisors.W - 22, Height}; }
    FHUDRect DealMode(int32 Index) const { return {Advisors.X + 11 + Index * 109, Advisors.Y + 239, 105, 28}; }
};

int32 PageLimit(int32 Count, int32 PageSize)
{
    return FMath::Max(0, (Count - 1) / PageSize);
}

struct FToolInfo
{
    const TCHAR* Name;
    const TCHAR* Key;
    const TCHAR* Hint;
    FColor Swatch;
};

constexpr const TCHAR* IndustrialShopHint = TEXT("Zone shops beside a road with a nearby well or connected water main.");

const FToolInfo Tools[] = {
    {TEXT("Roads"), TEXT("1"), TEXT("Drag to preview a road. Shift bends it. Release to build or Esc to cancel."), {189, 201, 207}},
    {TEXT("Homes"), TEXT("2"), TEXT("Drag a rectangle to zone homes. Release to confirm the quoted cost."), {91, 212, 150}},
    {TEXT("Shops"), TEXT("3"), TEXT("Drag a rectangle to zone shops. Release to confirm the quoted cost."), {111, 183, 242}},
    {TEXT("Industry"), TEXT("4"), TEXT("Drag a rectangle to zone industry. Release to confirm the quoted cost."), {240, 185, 95}},
    {TEXT("Power plant"), TEXT("5"), TEXT("Supplies power after construction. Keep it away from housing."), {251, 145, 106}},
    {TEXT("Cable"), TEXT("6"), TEXT("Drag buried cable from a plant. Cables can cross under roads."), {111, 241, 228}},
    {TEXT("Bulldoze"), TEXT("7"), TEXT("Clear a tile and any buried cables or pipes underneath it."), {249, 118, 111}},
    {TEXT("Waterworks"), TEXT("8"), TEXT("Place a water station to supply connected pipes once it opens."), {97, 171, 233}},
    {TEXT("Pipe"), TEXT("9"), TEXT("Drag buried pipes from a water station."), {125, 185, 255}},
    {TEXT("Park"), TEXT("0"), TEXT("Place a fountain square to help nearby homes grow. Upkeep $3 per month."), {159, 213, 115}},
    {TEXT("Inspect"), TEXT("I"), TEXT("Hover to inspect. Click a tile to pin it. Click it again to unpin."), {222, 218, 175}},
    {TEXT("Traffic signals"), TEXT("K"), TEXT("Click a 3- or 4-way junction to install or remove signals. Upkeep $2 per month."), {250, 188, 83}},
    {TEXT("Clinic"), TEXT(""), TEXT("Click to build. The amber outline shows potential health care coverage."), {107, 184, 166}},
    {TEXT("Police station"), TEXT(""), TEXT("Click to build. The amber outline shows potential police coverage."), {107, 147, 197}},
    {TEXT("Fire station"), TEXT(""), TEXT("Click to build. The amber outline shows potential fire coverage."), {222, 124, 104}},
    {TEXT("School"), TEXT(""), TEXT("Click to build. The amber outline shows potential school coverage."), {224, 183, 117}},
    {TEXT("Library"), TEXT(""), TEXT("Click to build. The amber outline shows potential library coverage."), {135, 187, 159}},
    {TEXT("Hospital"), TEXT(""), TEXT("Click to build. The amber outline shows potential hospital coverage."), {107, 184, 166}},
    {TEXT("College"), TEXT(""), TEXT("Click to build. The amber outline shows potential college coverage."), {174, 131, 174}},
    {TEXT("Museum"), TEXT(""), TEXT("Click to build. The amber outline shows potential cultural coverage."), {119, 175, 162}},
    {TEXT("Waste transfer"), TEXT(""), TEXT("Click to build. Garbage collection follows connected roads within the outline."), {220, 175, 112}},
    {TEXT("Recycling centre"), TEXT(""), TEXT("Click to build. Recyclables are collected monthly from connected roads within reach."), {112, 180, 155}},
    {TEXT("Clear vegetation"), TEXT(""), TEXT("Drag a rectangle across empty lots to remove trees, shrubs, and rocks."), {207, 163, 119}},
    {TEXT("Plant trees"), TEXT(""), TEXT("Drag a rectangle to plant pairs of trees on empty lots."), {129, 185, 110}},
    {TEXT("Trade depot"), TEXT(""), TEXT("Build beside a road to the map edge. The depot needs power and water."), {112, 185, 167}},
    {TEXT("Freight tracks"), TEXT(""), TEXT("Drag tracks to the map edge. Tracks can cross streets at grade."), {212, 164, 109}},
    {TEXT("Rail terminal"), TEXT(""), TEXT("Build next to tracks that reach the map edge. Connect a road, power and water."), {219, 162, 103}},
    {TEXT("Shipyard"), TEXT(""), TEXT("Build on the western riverbank. Connect a road, power and water."), {101, 178, 190}},
    {TEXT("Bus stop"), TEXT(""), TEXT("Place on a connected road or snap from an empty curbside tile."), {83, 161, 222}},
    {TEXT("Bus route"), TEXT(""), TEXT("Select a bus stop and hover another to preview the road route. Click to confirm."), {83, 161, 222}},
    {TEXT("Rail station"), TEXT(""), TEXT("Place a passenger platform on tracks next to a road."), {121, 196, 146}},
    {TEXT("Passenger line"), TEXT(""), TEXT("Click two stations to start a train. Click the same pair to remove it."), {121, 196, 146}},
    {TEXT("Riverfront market"), TEXT(""), TEXT("Build a market beside a serviced road, then inspect it to book a weekend."), {221, 169, 98}},
    {TEXT("Small hotel"), TEXT(""), TEXT("Build a hotel near a market. Connect a road, power, and water."), {142, 194, 173}},
    {TEXT("Cottage"), TEXT(""), TEXT("Build next to a lane and within four tiles of a well."), {192, 122, 74}},
    {TEXT("Well"), TEXT(""), TEXT("Supplies clean water to cottages within four tiles."), {94, 163, 166}},
    {TEXT("Grain farm"), TEXT(""), TEXT("Harvests grain and sends it to a connected mill."), {214, 163, 76}},
    {TEXT("Mill"), TEXT(""), TEXT("Grinds delivered grain into flour for a bakehouse."), {141, 146, 102}},
    {TEXT("Bakehouse"), TEXT(""), TEXT("Bakes delivered flour and sends bread to a market."), {191, 102, 66}},
    {TEXT("Market"), TEXT(""), TEXT("Stocks bread for households on connected lanes."), {94, 153, 112}},
    {TEXT("Town hall"), TEXT(""), TEXT("Gathering place for village petitions."), {109, 147, 137}},
    {TEXT("Church"), TEXT(""), TEXT("Raises nearby happiness and receives donations within five tiles."), {204, 158, 103}},
    {TEXT("Infirmary"), TEXT(""), TEXT("Treats plague cases within six tiles when connected to a lane."), {98, 155, 138}},
    {TEXT("Fire watch"), TEXT(""), TEXT("Contains fires and reduces fire damage within six tiles."), {179, 115, 78}},
    {TEXT("Repair"), TEXT(""), TEXT("Click a damaged building after its fire is out or floodwater recedes."), {201, 156, 70}},
    {TEXT("Solar park"), TEXT(""), TEXT("Futuristic power source with no local smoke and lower upkeep."), {105, 162, 154}},
    {TEXT("Pave lane"), TEXT(""), TEXT("Drag along dirt lanes to pave them. Existing connections stay in place."), {169, 158, 136}},
    {TEXT("Brickworks"), TEXT(""), TEXT("Employs five workers and produces bricks for local and rail markets."), {196, 118, 87}},
    {TEXT("Brick terraces"), TEXT(""), TEXT("Drag to build or upgrade connected residential lots. Each terrace houses three families."), {195, 135, 96}},
    {TEXT("Granary"), TEXT(""), TEXT("Stores surplus grain and supplies a connected mill when its stock runs low."), {186, 145, 80}},
    {TEXT("Founders' Monument"), TEXT(""), TEXT("Build beside a lane. This wonder is required for the Industrial Charter."), {207, 169, 105}},
    {TEXT("Butcher"), TEXT(""), TEXT("Retail: sells to local households when a farm shares the lane network. Supplies hides."), {184,91,78}},
    {TEXT("Clothier"), TEXT(""), TEXT("Retail: sells clothing to local households. A tannery increases the value of sales."), {67,145,143}},
    {TEXT("Tannery"), TEXT(""), TEXT("Industry: turns hides from working butchers into taxable leather goods."), {161,105,69}},
    {TEXT("Smithy"), TEXT(""), TEXT("Industry: earns tool orders from farms, mills and trades in its road district."), {117,121,134}},
    {TEXT("Style brush"), TEXT(""), TEXT("Drag a rectangle to preview the selected architecture. Release to apply. Esc cancels the drag."), {87,155,142}}
};
static_assert(UE_ARRAY_COUNT(Tools) == static_cast<int32>(ECityTool::Count));

const TCHAR* EraToolName(ECityTool Tool, const FCityGrid* Grid)
{
    if (Grid && Grid->GetEra() == ECityEra::Industrial)
    {
        switch (Tool)
        {
        case ECityTool::VillageCottage: return TEXT("Mill cottages");
        case ECityTool::VillageWell: return TEXT("Steam well");
        case ECityTool::VillageFarm: return TEXT("Steam farm");
        case ECityTool::VillageMill: return TEXT("Roller mill");
        case ECityTool::VillageBakery: return TEXT("Brick bakehouse");
        case ECityTool::VillageMarket: return TEXT("Covered market");
        case ECityTool::VillageGranary: return TEXT("Grain elevator");
        case ECityTool::VillageHall: return TEXT("Borough hall");
        case ECityTool::VillageInfirmary: return TEXT("Borough infirmary");
        case ECityTool::VillageFireWatch: return TEXT("Borough fire brigade");
        case ECityTool::RailTerminal: return TEXT("Steam freight station");
        case ECityTool::Pump: return TEXT("Piped water station");
        default: break;
        }
    }
    if (Grid && Grid->GetEra() == ECityEra::Futuristic)
    {
        switch (Tool)
        {
        case ECityTool::Residential: return TEXT("Future housing zone");
        case ECityTool::Commercial: return TEXT("Future shops zone");
        case ECityTool::Industrial: return TEXT("Future industry zone");
        default: break;
        }
    }
    return Tools[int32(Tool)].Name;
}

TOptional<FIntPoint> FreightFocus(const FCityGrid& Grid)
{
    const int32 Selection = static_cast<int32>(Grid.GetFreightSelection());
    if (Selection > 0) return Grid.GetFreightSite(FreightModes[Selection - 1]);
    for (const ECityFreightMode Mode : {ECityFreightMode::Rail, ECityFreightMode::River, ECityFreightMode::Road})
    {
        if (const TOptional<FIntPoint> Site = Grid.GetFreightSite(Mode)) return Site;
    }
    return {};
}

FString TileStatus(const ACityBoard& Board, FIntPoint Position, const FCityCell& Cell)
{
    if (Cell.bRepairing) return FString::Printf(TEXT("Repairs %d%%"), FMath::RoundToInt(100.0f * Cell.ConstructionProgress()));
    if (Cell.FireTime > 0.0f) return TEXT("Fire | Crews needed");
    if (Cell.bFlooded) return TEXT("Flooded | Wait for water to recede");
    if (Cell.Damage > 0) return FString::Printf(TEXT("%d%% damaged | Repair %d"), Cell.Damage, Board.GetGrid().CostAt(Position, ECityTool::Repair));
    if (Cell.Exposure > 0.0f || Cell.Deaths > 0)
    {
        return Cell.Exposure > 0.0f ? FString::Printf(TEXT("Plague exposure | %d lost"), Cell.Deaths)
            : FString::Printf(TEXT("%d vacant after plague | Restore water, road and food access to attract families"), Cell.Deaths);
    }
    if (Board.GetGrid().PacesGrowth() && Cell.BuildingStage() == EBuildingStage::Complete)
    {
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        if ((Cell.Use == ECityUse::VillageCottage || Cell.Use == ECityUse::Residential) && Cell.bRoadAccess
            && Cell.SettlingSeconds < FCityGrid::MoveInDelay(Position))
            return FString::Printf(TEXT("%s | Awaiting move-in"), Name);
        if (Cell.bOccupied && Cell.Use >= ECityUse::Butcher && Cell.Use <= ECityUse::Smithy && Cell.SettlingSeconds < FCityGrid::VillageTradeDelay)
            return FString::Printf(TEXT("%s | Hiring for opening"), Name);
        if (Cell.bOccupied && Cell.Workers < Cell.JobCapacity())
            return FString::Printf(TEXT("%s | Hiring (%d/%d filled)"), Name, Cell.Workers, Cell.JobCapacity());
    }
    if (Cell.Development == ECityDevelopment::Brickworks || Cell.Development == ECityDevelopment::BrickTerrace)
    {
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        if (Cell.BuildingStage() != EBuildingStage::Complete)
        {
            return FString::Printf(TEXT("%s | Building %d%%"), Name, FMath::RoundToInt(100.0f * Cell.ConstructionProgress()));
        }
        return Name;
    }
    if (FCityGrid::IsVillageSite(Cell.Use))
    {
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        if (Cell.BuildingStage() != EBuildingStage::Complete)
        {
            return FString::Printf(TEXT("%s | Building %d%%"), Name, FMath::RoundToInt(100.0f * Cell.ConstructionProgress()));
        }
        if (Cell.RetrofitSeconds > 0.0f) return FString::Printf(TEXT("%s | Retrofit %d%%"), Name,
            FMath::FloorToInt(100.0f * Cell.RetrofitSeconds / FCityGrid::RetrofitDuration));
        if (Cell.Use == ECityUse::VillageGranary) return FString::Printf(TEXT("%s | %d/%d grain stored"),
            Name, Cell.VillageStock.X, 20 + 14 * Cell.IndustryLevel);
        if (Cell.Use == ECityUse::FoundersMonument) return TEXT("Founders' Monument | Chartered wonder");
        if (Cell.IndustryLevel > 0) return FString::Printf(TEXT("%s | Industrial level %d"), Name, Cell.IndustryLevel);
        if (Cell.Use == ECityUse::VillageCottage)
        {
            return FString::Printf(TEXT("%s | %s"), Name, Cell.bWatered ? TEXT("Well water supplied") : TEXT("Needs a nearby well"));
        }
        if (Cell.Use == ECityUse::VillageChurch) return TEXT("Church | Happiness and donations");
        if (Cell.Use == ECityUse::VillageInfirmary) return TEXT("Infirmary | Treats homes within six tiles");
        if (Cell.Use == ECityUse::VillageFireWatch) return TEXT("Fire watch | Protects lots within six tiles");
        return Name;
    }
    if (FCityGrid::IsTourismSite(Cell.Use))
    {
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        if (Cell.BuildingStage() != EBuildingStage::Complete)
        {
            return FString::Printf(TEXT("%s | Building %d%%"), Name, FMath::FloorToInt(Cell.ConstructionProgress() * 100.0f));
        }
        if (!Cell.HasServices()) return FString::Printf(TEXT("%s | Connect road, power, and water"), Name);
        return FString::Printf(TEXT("%s | %s"), Name,
            Cell.Use == ECityUse::Hotel ? TEXT("Open to overnight guests") : TEXT("Available for market weekends"));
    }
    if (const TOptional<ECityFreightMode> Mode = FCityGrid::FreightModeFor(Cell.Use))
    {
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        if (Cell.BuildingStage() != EBuildingStage::Complete)
        {
            return FString::Printf(TEXT("%s | Building %d%%"), Name, FMath::FloorToInt(Cell.ConstructionProgress() * 100.0f));
        }
        const TCHAR* State = Board.GetGrid().IsDepotConnected(Position) ? TEXT("Regional route ready")
            : !Cell.HasServices() ? TEXT("Needs road access, power and water")
            : *Mode == ECityFreightMode::Rail ? TEXT("Connect adjacent tracks to the map edge")
            : *Mode == ECityFreightMode::River ? TEXT("Waiting for a river berth")
            : TEXT("Extend its road network to the map edge");
        return FString::Printf(TEXT("%s | %s"), Name, State);
    }
    if (Cell.bBusStop)
    {
        return Board.GetGrid().HasConnectedBusRoad(Position) ? TEXT("Bus stop | Connect to another stop with the Bus route tool")
            : TEXT("Bus stop | Reconnect this road to resume service");
    }
    if (Cell.bPassengerStation) return TEXT("Rail station | Connect to another station with the Passenger line tool");
    if (Cell.bRail)
    {
        return Cell.Use == ECityUse::Road ? TEXT("Rail crossing | Road traffic yields to trains") : TEXT("Freight tracks");
    }
    if (Cell.bTrafficSignal)
    {
        const FCitySignalTiming Timing = FCityStreets::SignalTiming(Position, Board.GetSimulationElapsed());
        const TCHAR* Phase = TEXT("All red");
        switch (Timing.Phase)
        {
        case ECitySignalPhase::EastWest: Phase = TEXT("East-west green"); break;
        case ECitySignalPhase::EastWestAmber: Phase = TEXT("East-west amber"); break;
        case ECitySignalPhase::NorthSouth: Phase = TEXT("North-south green"); break;
        case ECitySignalPhase::NorthSouthAmber: Phase = TEXT("North-south amber"); break;
        case ECitySignalPhase::Walk: Phase = TEXT("Walk phase"); break;
        case ECitySignalPhase::AllRed: break;
        }
        return FString::Printf(TEXT("Traffic signals | %s (%ds)"), Phase, FMath::CeilToInt(Timing.SecondsLeft));
    }
    if (Cell.Use == ECityUse::Park)
    {
        return TEXT("Fountain square | Improves nearby land value");
    }
    if (const FCityCivicSpec* Spec = FCityGrid::CivicSpec(Cell.Use))
    {
        FString State;
        if (Cell.BuildingStage() != EBuildingStage::Complete)
        {
            State = FString::Printf(TEXT("Building %d%%"), FMath::FloorToInt(Cell.ConstructionProgress() * 100.0f));
        }
        else if (!Cell.HasServices())
        {
            TArray<FString, TInlineAllocator<3>> Missing;
            if (!Cell.bRoadAccess) Missing.Add(TEXT("road"));
            if (Cell.NeedsPower()) Missing.Add(TEXT("power"));
            if (!Cell.bWatered) Missing.Add(TEXT("water"));
            State = FString::Printf(TEXT("Offline | Needs %s"), *FString::Join(Missing, TEXT(", ")));
        }
        else
        {
            State = FString::Printf(TEXT("Online | %d-tile coverage"), Spec->Radius);
        }
        return FString::Printf(TEXT("%s | %s"), Spec->Name, *State);
    }
    const bool bUtility = FCityGrid::IsUtilityBuilding(Cell.Use);
    if (bUtility || FCityGrid::IsZone(Cell.Use))
    {
        const EBuildingStage Stage = Cell.BuildingStage();
        const TCHAR* Name = Board.GetBuildingName(Position, Cell.Use);
        TArray<FString, TInlineAllocator<3>> Missing;
        if (!bUtility)
        {
            if (!Cell.bRoadAccess) Missing.Add(TEXT("road"));
            if (Cell.NeedsPower()) Missing.Add(TEXT("power"));
            if (!Cell.bWatered) Missing.Add(Cell.bHistoricShop ? TEXT("a well or water main") : TEXT("water"));
        }
        if (Stage == EBuildingStage::Complete)
        {
            if (bUtility) return FString::Printf(TEXT("%s online"), Name);
            if (Cell.IsInformalHome())
            {
                if (!Missing.IsEmpty()) return FString::Printf(TEXT("%s | Needs %s"), Name, *FString::Join(Missing, TEXT(", ")));
                return FString::Printf(TEXT("%s | Connected to city services"), Name);
            }
            if (!Missing.IsEmpty()) return FString::Printf(TEXT("%s | Vacant: needs %s"), Name, *FString::Join(Missing, TEXT(", ")));
            const TCHAR* State = !Cell.bOccupied ? TEXT("Vacant: low demand") : TEXT("Occupied");
            if (Cell.bOccupied && Cell.JobCapacity() > 0 && Cell.Workers == 0)
            {
                State = TEXT("Hiring  /  Needs workers");
            }
            else if (Cell.bOccupied && Cell.Use == ECityUse::Industrial)
            {
                State = Cell.GoodsStock == Cell.GoodsCapacity() ? TEXT("Storage full") : TEXT("Operating");
            }
            else if (Cell.bOccupied && Cell.Use == ECityUse::Commercial)
            {
                State = Cell.GoodsStock == 0 ? TEXT("Awaiting delivery") : TEXT("Open for business");
            }
            return FString::Printf(TEXT("%s | %s"), Name, State);
        }
        if (!Missing.IsEmpty())
        {
            return FString::Printf(TEXT("%s | Needs %s"), Name, *FString::Join(Missing, TEXT(", ")));
        }
        if (!bUtility && !Cell.bCanDevelop) return FString::Printf(TEXT("%s | Waiting for demand"), Name);
        if (Stage == EBuildingStage::Unstarted) return TEXT("Ready for construction");
        return FString::Printf(TEXT("%s | %s %d%%"), Name,
            Stage == EBuildingStage::Foundation ? TEXT("Foundation") : Stage == EBuildingStage::Finishing ? TEXT("Finishing") : TEXT("Framing"),
            FMath::FloorToInt32(Cell.ConstructionProgress() * 100.0f));
    }
    if (Cell.bLine && Cell.bPipe)
    {
        return FString::Printf(TEXT("Power %s | Water %s"),
            Cell.bPowered ? TEXT("live") : TEXT("disconnected"),
            Cell.bWatered ? TEXT("flowing") : TEXT("disconnected"));
    }
    if (Cell.bPipe)
    {
        return Cell.bWatered ? TEXT("Buried water pipe | Flowing") : TEXT("Buried water pipe | Disconnected");
    }
    if (Cell.bLine)
    {
        return Cell.bPowered ? TEXT("Buried cable | Live") : TEXT("Buried cable | Disconnected");
    }
    if (Cell.Use == ECityUse::Road) return TEXT("Road");
    if (Cell.Landscaping == ECityLandscaping::Planted) return TEXT("Planted trees");
    if (Cell.Landscaping == ECityLandscaping::Cleared) return TEXT("Cleared land");
    return TEXT("Empty land");
}
}

ACityHUD::ACityHUD()
{
    if (ACityBoard::IsEraDebugEnabled()) EraPanelPage = 2;
    if (FParse::Param(FCommandLine::Get(), TEXT("CityReserveHarvest"))) EraPanelPage = 3;
    static ConstructorHelpers::FObjectFinder<USoundBase> Open(TEXT("/Game/City/UI/Audio/SW_RiverMenuOpen.SW_RiverMenuOpen"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Back(TEXT("/Game/City/UI/Audio/SW_RiverMenuBack.SW_RiverMenuBack"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Select(TEXT("/Game/City/UI/Audio/SW_RiverSelect.SW_RiverSelect"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Score(TEXT("/Game/City/UI/Audio/SW_RiverValleyMorning.SW_RiverValleyMorning"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Catalog(TEXT("/Game/City/UI/T_BuildCatalog.T_BuildCatalog"));
    OpenSound = Open.Object;
    BackSound = Back.Object;
    SelectSound = Select.Object;
    BackgroundMusic = Score.Object;
    BuildCatalogArt = Catalog.Object;
}

void ACityHUD::PlayInterfaceSound(USoundBase* Sound) const
{
    if (bInterfaceSound && Sound && PlayerOwner && PlayerOwner->IsLocalController())
    {
        UGameplayStatics::PlaySound2D(this, Sound, 0.75f);
    }
}

void ACityHUD::BeginPlay()
{
    Super::BeginPlay();
    if (UGameplayStatics::DoesSaveGameExist(AudioSlot, 0))
    {
        if (const auto* Preferences = Cast<UCityAudioPreferences>(UGameplayStatics::LoadGameFromSlot(AudioSlot, 0)))
        {
            bMusic = Preferences->bMusic;
            bInterfaceSound = Preferences->bInterfaceSound;
        }
    }
}

void ACityHUD::ToggleAudioOption(bool bMusicOption)
{
    bool& Value = bMusicOption ? bMusic : bInterfaceSound;
    Value = !Value;
    if (bMusicOption && MusicPlayer) MusicPlayer->SetPaused(!bMusic);
    auto* Preferences = CastChecked<UCityAudioPreferences>(UGameplayStatics::CreateSaveGameObject(UCityAudioPreferences::StaticClass()));
    Preferences->bMusic = bMusic;
    Preferences->bInterfaceSound = bInterfaceSound;
    UGameplayStatics::SaveGameToSlot(Preferences, AudioSlot, 0);
}

void ACityHUD::ActivateTitleRow(int32 Row)
{
    auto* Controller = Cast<ACityController>(PlayerOwner);
    if (!Controller || !Controller->IsAtTitle()) return;
    if (CharterWidget) return;
    TitleSelection = Row;
    TitleMessage.Reset();
    if (bTitleOptions)
    {
        if (Row < 2) ToggleAudioOption(Row == 0);
        else { bTitleOptions = false; TitleSelection = 2; }
    }
    else if (Row == 0) OpenCharter();
    else if (Row == 2)
    {
        bTitleOptions = true;
        TitleSelection = 0;
    }
    else if (Row == 3)
    {
        HowToPlayPage = 0;
    }
    else if (Row == 4)
    {
        UKismetSystemLibrary::QuitGame(this, Controller, EQuitPreference::Quit, false);
    }
    else
    {
        ACityBoard* Board = Controller->GetBoard();
        if (!Board) return;
        if (Row == 1 && (!Controller->bTitleSaveAvailable || !Controller->RestoreSavedCity()))
        {
            Controller->bTitleSaveAvailable = Controller->HasSavedCity();
            TitleMessage = Controller->bTitleSaveAvailable ? TEXT("Could not read this save") : TEXT("No saved city yet");
            return;
        }
        Controller->bAtTitle = false;
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
    }
    PlayInterfaceSound(SelectSound);
}

void ACityHUD::HandleTitleKey(FKey Key)
{
    const auto* Controller = Cast<ACityController>(PlayerOwner);
    if (!Controller || !Controller->IsAtTitle()) return;
    if (CharterWidget)
    {
        if (Key == EKeys::Escape) CloseCharter();
        return;
    }
    if (HowToPlayPage != INDEX_NONE)
    {
        if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) HowToPlayPage = INDEX_NONE;
        else if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) HowToPlayPage = FMath::Max(0, HowToPlayPage - 1);
        else if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
            HowToPlayPage = FMath::Min(int32(UE_ARRAY_COUNT(HowToPlay)) - 1, HowToPlayPage + 1);
        return;
    }
    const int32 Count = bTitleOptions ? 3 : 5;
    const auto Move = [&](int32 Direction)
    {
        do { TitleSelection = (TitleSelection + Count + Direction) % Count; }
        while (!bTitleOptions && TitleSelection == 1 && !Controller->bTitleSaveAvailable);
    };
    if (Key == EKeys::Down || Key == EKeys::Tab || Key == EKeys::Gamepad_DPad_Down) Move(1);
    else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) Move(-1);
    else if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) ActivateTitleRow(TitleSelection);
    else if (bTitleOptions && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)) ActivateTitleRow(2);
}

void ACityHUD::SetBuildMenu(ECityBuildMenu Menu)
{
    if (BuildMenu != Menu)
    {
        BuildMenu = Menu;
        TrayOpenedAt = FPlatformTime::Seconds();
    }
}

void ACityHUD::SetAdvisor(ECityAdvisor Page)
{
    if (Page != ECityAdvisor::None)
    {
        bEraPanelOpen = false;
    }
    if (Advisor != Page)
    {
        Advisor = Page;
        AdvisorOpenedAt = FPlatformTime::Seconds();
    }
}

void ACityHUD::CloseMenus()
{
    bClockOpen = false;
    SetBuildMenu(ECityBuildMenu::None);
    SetAdvisor(ECityAdvisor::None);
}

void ACityHUD::BackMenu()
{
    if (bClockOpen)
    {
        bClockOpen = false;
        PlayInterfaceSound(BackSound);
    }
    else if (BuildMenu != ECityBuildMenu::None)
    {
        const ECityBuildMenu Root = RootMenu(BuildMenu);
        SetBuildMenu(Root == BuildMenu ? ECityBuildMenu::None : Root);
        PlayInterfaceSound(BackSound);
    }
    else if (Advisor != ECityAdvisor::None)
    {
        SetAdvisor(ECityAdvisor::None);
        PlayInterfaceSound(BackSound);
    }
}

void ACityHUD::ToggleAdvisors()
{
    SetBuildMenu(ECityBuildMenu::None);
    const ACityController* Controller = Cast<ACityController>(PlayerOwner);
    const ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (Board && Board->GetGrid().HasEraCampaign())
    {
        bEraPanelOpen = !(bEraPanelOpen && EraPanelPage == 1);
        EraPanelPage = 1;
        SetAdvisor(ECityAdvisor::None);
        PlayInterfaceSound(bEraPanelOpen ? OpenSound : BackSound);
        return;
    }
    SetAdvisor(Advisor == ECityAdvisor::Needs ? ECityAdvisor::None : ECityAdvisor::Needs);
    PlayInterfaceSound(Advisor == ECityAdvisor::Needs ? OpenSound : BackSound);
}

bool ACityHUD::IsOverPanel(FVector2D Mouse) const
{
    const ACityController* Controller = Cast<ACityController>(PlayerOwner);
    if (Controller && Controller->IsAtTitle()) return true;
    int32 Width = 0, Height = 0;
    PlayerOwner->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height, bLayersOpen, -8.0f * (1.0f - EaseInPanel(TrayOpenedAt, .18f)),
        -8.0f * (1.0f - EaseInPanel(AdvisorOpenedAt, .18f)), Controller && Controller->TutorialStep >= 0, bObjectivesExpanded);
    Mouse /= Layout.Scale;
    const ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    const double Now = FPlatformTime::Seconds();
    const bool bEraOffer = Board && EraFeedbackMap == Board->GetMapGeneration() && EraOfferStartedAt > 0.0
        && Now - EraOfferStartedAt < 9.0 && Board->GetGrid().CanAdvanceEra();
    const bool bEraCelebration = Board && EraFeedbackMap == Board->GetMapGeneration() && EraCelebrationStartedAt > 0.0
        && Now - EraCelebrationStartedAt < 5.5;
    const bool bInspector = Advisor == ECityAdvisor::None && BuildMenu == ECityBuildMenu::None && Controller
        && Controller->GetTool() == ECityTool::Inspect && Controller->HasPinnedCell()
        && !(Board && Board->GetGrid().HasEraCampaign() && bEraPanelOpen);
    return (Board && Board->GetEraShiftRemaining() > 0.f && Layout.EraToast(0).Contains(Mouse))
        || (bEraCelebration && Layout.EraToast(EraCelebrationStartedAt).Contains(Mouse))
        || (bEraOffer && Layout.EraToast(EraOfferStartedAt).Contains(Mouse))
        || (Controller && Controller->GetBoard() && Controller->GetBoard()->GetGrid().IsVillage()
        && (Layout.Guide().Contains(Mouse) || Layout.CharterShortcut().Contains(Mouse)))
        || (Board && Board->GetGrid().HasEraCampaign() && !Board->GetGrid().IsVillage() && Layout.LaterGuide().Contains(Mouse))
        || (bCityMenuOpen && Layout.FileTray().Contains(Mouse))
        || Layout.Dock.Contains(Mouse) || Layout.Command.Contains(Mouse) || Layout.Status.Contains(Mouse) || Layout.Layers.Contains(Mouse)
        || Layout.NewsRibbon().Contains(Mouse) || Layout.Services.Contains(Mouse) || Layout.Growth.Contains(Mouse)
        || Layout.LayerChoices.Contains(Mouse) || (bClockOpen && Layout.ClockMenu().Contains(Mouse))
        || Layout.Quick(0).Contains(Mouse) || Layout.Quick(1).Contains(Mouse)
        || Layout.Quick(2).Contains(Mouse) || Layout.Quick(3).Contains(Mouse)
        || (Controller && Controller->GetTool() != ECityTool::Inspect && BuildMenu == ECityBuildMenu::None && Layout.ToolStrip().Contains(Mouse))
        || (Board && Board->GetGrid().HasEraCampaign() && bEraPanelOpen && BuildMenu == ECityBuildMenu::None
            && Layout.EraPanel(EraPanelPage == 2 && Board->GetGrid().GetEra() < ECityEra::Futuristic).Contains(Mouse))
        || (Board && Board->HasDowntownTrial() && Layout.DowntownPanel(bDowntownPanelOpen).Contains(Mouse))
        || (BuildMenu != ECityBuildMenu::None && Layout.TrayPanel(BuildMenu, Board ? &Board->GetGrid() : nullptr).Contains(Mouse))
        || (Advisor != ECityAdvisor::None && Layout.AdvisorPanel(Advisor).Contains(Mouse))
        || (bInspector && Layout.Inspector.Contains(Mouse));
}

const ACityHUD::FWarningHit* ACityHUD::FindWarning(FVector2D Point, FIntPoint Viewport) const
{
    const auto* Controller = Cast<ACityController>(PlayerOwner);
    if (Controller && Controller->GetTool() == ECityTool::StyleBrush) return nullptr;
    if (WarningViewport != Viewport)
    {
        return nullptr;
    }
    const int32 Index = WarningHits.FindLastByPredicate([Point](const FWarningHit& Hit) { return Hit.Bounds.IsInside(Point); });
    return Index == INDEX_NONE ? nullptr : &WarningHits[Index];
}

bool ACityHUD::IsOverWarning(FVector2D Mouse) const
{
    int32 Width = 0, Height = 0;
    PlayerOwner->GetViewportSize(Width, Height);
    return FindWarning(Mouse / FHUDLayout(Width, Height).Scale, FIntPoint(Width, Height)) != nullptr;
}

bool ACityHUD::HandleClick(FVector2D Mouse)
{
    ACityController* Controller = Cast<ACityController>(PlayerOwner);
    if (!Controller)
    {
        return false;
    }
    const bool bOverPanel = IsOverPanel(Mouse);
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height, bLayersOpen, -8.0f * (1.0f - EaseInPanel(TrayOpenedAt, .18f)),
        -8.0f * (1.0f - EaseInPanel(AdvisorOpenedAt, .18f)), Controller->TutorialStep >= 0, bObjectivesExpanded);
    Mouse /= Layout.Scale;
    ACityBoard* Board = Controller->GetBoard();
    if (Board && !Controller->IsAtTitle() && Board->GetEraShiftRemaining() <= 0.f
        && EraFeedbackMap == Board->GetMapGeneration() && EraOfferStartedAt > 0.0
        && FPlatformTime::Seconds() - EraOfferStartedAt < 9.0
        && Layout.EraToastAction(Layout.EraToast(EraOfferStartedAt)).Contains(Mouse) && Board->RequestEraShift())
    {
        PlayInterfaceSound(SelectSound);
        return true;
    }
    if (!Controller->IsAtTitle() && Layout.CityMenu().Contains(Mouse))
    {
        bCityMenuOpen = !bCityMenuOpen;
        return true;
    }
    if (!Layout.FileTray().Contains(Mouse)) bCityMenuOpen = false;
    if (bCityMenuOpen && Layout.FileTray().Contains(Mouse))
    {
        if (Layout.Sound().Contains(Mouse)) ToggleAudioOption(false);
        else if (Layout.Music().Contains(Mouse)) ToggleAudioOption(true);
        else if (Layout.File(0).Contains(Mouse))
        {
            Controller->SaveCity();
            bCityMenuOpen = false;
        }
        else if (Layout.File(1).Contains(Mouse))
        {
            Controller->LoadCity();
            bCityMenuOpen = false;
        }
        PlayInterfaceSound(SelectSound);
        return true;
    }
    if (Board && Board->GetGrid().HasEraCampaign() && Layout.BuildListShortcut(Board->GetGrid().IsVillage()).Contains(Mouse))
    {
        CloseMenus();
        bEraPanelOpen = true;
        EraPanelPage = EraBuildListPanel;
        EraBuildPage = 0;
        PlayInterfaceSound(OpenSound);
        return true;
    }
    if (Board && Board->GetGrid().HasEraCampaign() && Layout.CharterShortcut(Board->GetGrid().IsVillage()).Contains(Mouse))
    {
        CloseMenus();
        bEraPanelOpen = !Board->GetGrid().IsVillage() || !(bEraPanelOpen && EraPanelPage == 2);
        EraPanelPage = 2;
        return true;
    }
    if (Board && Board->GetGrid().IsVillage() && Layout.Guide().Contains(Mouse))
    {
        if (Layout.GuideToggle().Contains(Mouse))
        {
            bObjectivesExpanded = !bObjectivesExpanded;
        }
        else if (bObjectivesExpanded && Controller->TutorialStep >= 0 && Layout.GuideTool().Contains(Mouse))
        {
            CloseMenus();
            Controller->SelectTool(Lessons[Controller->TutorialStep].Tool);
        }
        return true;
    }
    if (Board && Board->GetGrid().HasEraCampaign() && !Board->GetGrid().IsVillage() && Layout.LaterGuide().Contains(Mouse))
    {
        const auto Objectives = EraObjectives(Board->GetGrid());
        for (int32 Index = 0; Index < Objectives.Num(); ++Index)
        {
            if (!Layout.LaterObjective(Index).Contains(Mouse)) continue;
            CloseMenus();
            bEraPanelOpen = false;
            switch (Objectives[Index].Action)
            {
            case EObjectiveAction::Housing: SetBuildMenu(ECityBuildMenu::Housing); break;
            case EObjectiveAction::Services: SetAdvisor(ECityAdvisor::Needs); break;
            case EObjectiveAction::Budget:
                CityHallPage = ECityHallPage::Budget;
                SetAdvisor(ECityAdvisor::Treasury);
                break;
            case EObjectiveAction::Investment:
            case EObjectiveAction::Charter:
                bEraPanelOpen = true;
                EraPanelPage = Objectives[Index].Action == EObjectiveAction::Investment ? 3 : 2;
                break;
            }
            PlayInterfaceSound(OpenSound);
            break;
        }
        return true;
    }
    if (Controller->IsAtTitle())
    {
        if (HowToPlayPage != INDEX_NONE)
        {
            if (Layout.HandbookButton(0).Contains(Mouse)) HowToPlayPage = INDEX_NONE;
            else if (Layout.HandbookButton(1).Contains(Mouse)) HowToPlayPage = FMath::Max(0, HowToPlayPage - 1);
            else if (Layout.HandbookButton(2).Contains(Mouse)) HowToPlayPage = FMath::Min(int32(UE_ARRAY_COUNT(HowToPlay)) - 1, HowToPlayPage + 1);
            else for (int32 Page = 0; Page < UE_ARRAY_COUNT(HowToPlay); ++Page)
                if (Layout.HandbookTab(Page).Contains(Mouse)) HowToPlayPage = Page;
            return true;
        }
        for (int32 Row = 0; Row < (bTitleOptions ? 3 : 5); ++Row)
        {
            if (!Layout.TitleRow(Row, bTitleOptions).Contains(Mouse)) continue;
            if (Row != 1 || bTitleOptions || Controller->bTitleSaveAvailable) ActivateTitleRow(Row);
            break;
        }
        return true;
    }
    const FCityGrid* BuildGrid = Board ? &Board->GetGrid() : nullptr;
    if (Board && Layout.Clock().Contains(Mouse))
    {
        const bool bWasOpen = bClockOpen;
        CloseMenus();
        bClockOpen = !bWasOpen;
        PlayInterfaceSound(bClockOpen ? OpenSound : BackSound);
        return true;
    }
    if (bClockOpen)
    {
        bClockOpen = false;
        if (Board && Layout.ClockMenu().Contains(Mouse))
        {
            const float Hours[] = {FCityClock::AfternoonHour, 18.1f, FCityClock::NightHour};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Hours); ++Index)
            {
                if (!Layout.ClockChoice(Index).Contains(Mouse)) continue;
                Board->GetClock().SetHourOfDay(Hours[Index]);
                PlayInterfaceSound(SelectSound);
            }
            return true;
        }
        if (!bOverPanel) return true;
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (!Layout.History(Index).Contains(Mouse)) continue;
        if (Controller->ChangePlacementHistory(Index == 1)) PlayInterfaceSound(SelectSound);
        return true;
    }
    if (Layout.Quick(1).Contains(Mouse))
    {
        ToggleAdvisors();
        return true;
    }
    if (Layout.Quick(2).Contains(Mouse))
    {
        CloseMenus();
        bEraPanelOpen = false;
        Controller->SelectTool(ECityTool::Inspect);
        return true;
    }
    if (BuildGrid && BuildGrid->HasEraCampaign())
    {
        const bool bVillageAdvisor = BuildGrid->IsVillage() && Layout.DockTab(AdvisorsSlot).Contains(Mouse);
        const bool bShiftPending = Board->GetEraShiftRemaining() > 0.0f;
        const bool bEraRibbon = bShiftPending || BuildGrid->GetEra() < ECityEra::Modern || BuildGrid->GetHazard().Kind != 0 || BuildGrid->CanAdvanceEra();
        const bool bVillageTreasury = BuildGrid->IsVillage()
            && (Layout.TreasuryButton().Contains(Mouse) || Layout.Quick(0).Contains(Mouse));
        const bool bEraNews = bEraRibbon && (Layout.NewsRibbon().Contains(Mouse) || Layout.Quick(3).Contains(Mouse));
        const bool bIncident = Layout.Needs().Contains(Mouse)
            && (BuildGrid->GetHazard().Kind != 0 || BuildGrid->CountUnrepaired() > 0);
        if (bVillageAdvisor || bVillageTreasury || bEraNews || bIncident)
        {
            bEraPanelOpen = !bEraPanelOpen || !bVillageAdvisor;
            if (bIncident) EraPanelPage = 1;
            if (bVillageTreasury) EraPanelPage = 0;
            if (bEraNews && BuildGrid->GetHazard().Kind == 0)
            {
                if (bShiftPending || BuildGrid->CanAdvanceEra()) EraPanelPage = 2;
                else if (BuildGrid->IsVillage()) EraPanelPage = 0;
                else if (BuildGrid->GetIndustry().Petition != 0) EraPanelPage = 4;
                else if (!BuildGrid->IsVillage() && (BuildGrid->GetIndustry().Choice == 0 || BuildGrid->GetIndustry().bSmokePetition)) EraPanelPage = 3;
            }
            SetAdvisor(ECityAdvisor::None);
            SetBuildMenu(ECityBuildMenu::None);
            PlayInterfaceSound(bEraPanelOpen ? OpenSound : BackSound);
            return true;
        }
        const bool bCharterLayout = EraPanelPage == 2 && BuildGrid->GetEra() < ECityEra::Futuristic;
        if (bEraPanelOpen && BuildMenu == ECityBuildMenu::None && Layout.EraPanel(bCharterLayout).Contains(Mouse))
        {
            if (Layout.EraClose().Contains(Mouse))
            {
                bEraPanelOpen = false;
                return true;
            }
            if (EraPanelPage == EraBuildListPanel)
            {
                const auto Entries = EraBuildList(*BuildGrid);
                const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(Entries.Num(), EraBuildRowsPerPage));
                EraBuildPage = FMath::Clamp(EraBuildPage, 0, Pages - 1);
                if (Layout.EraBuildStep(-1).Contains(Mouse)) EraBuildPage = FMath::Max(0, EraBuildPage - 1);
                else if (Layout.EraBuildStep(1).Contains(Mouse)) EraBuildPage = FMath::Min(Pages - 1, EraBuildPage + 1);
                else for (int32 Row = 0; Row < EraBuildRowsPerPage; ++Row)
                {
                    const int32 Index = EraBuildPage * EraBuildRowsPerPage + Row;
                    if (!Entries.IsValidIndex(Index) || !Layout.EraBuildRow(Row).Contains(Mouse)) continue;
                    const ECityTool Choice = Entries[Index].Tool;
                    if (const auto* Spec = FCityGrid::CivicSpec(Choice); Spec && !BuildGrid->IsCivicUnlocked(Choice))
                    {
                        const FCityCivicSpec* Prerequisite = FCityGrid::CivicSpec(Spec->RequiredFacility);
                        Controller->ShowNotice(*FString::Printf(TEXT("Requires %d occupied homes%s%s."), Spec->RequiredHomes,
                            Prerequisite ? TEXT(" and an online ") : TEXT(""), Prerequisite ? Prerequisite->Name : TEXT("")));
                    }
                    else
                    {
                        bEraPanelOpen = false;
                        Controller->SelectTool(Choice);
                        PlayInterfaceSound(SelectSound);
                    }
                    break;
                }
                return true;
            }
            const int32 TabCount = BuildGrid->IsVillage() ? 4 : 5;
            for (int32 Page = 0; Page < TabCount; ++Page)
            {
                if (Layout.EraTab(Page, TabCount).Contains(Mouse))
                {
                    EraPanelPage = Page;
                    PlayInterfaceSound(SelectSound);
                    return true;
                }
            }
            const auto& Ledger = BuildGrid->GetVillage();
            const bool bCompare = Ledger.PreviousReport.Month > 0 && (EraPanelPage == 6 ||
                (EraPanelPage == 0 && Ledger.Report.FirstCropDelivered >= 0));
            const bool bPetition = BuildGrid->HasGrainPetition();
            if (BuildGrid->IsVillage() && EraPanelPage == 3)
            {
                if (Layout.VillagePetition(0).Contains(Mouse) && Board->SetGranaryReservePolicy(!Ledger.bReservePolicy))
                    PlayInterfaceSound(SelectSound);
                for (int32 Index = 1; Index <= 2; ++Index)
                {
                    if (!Layout.VillagePetition(Index).Contains(Mouse)) continue;
                    const auto Response = Index == 1 ? ECityVillageDecision::ReleaseReserve : ECityVillageDecision::HoldReserve;
                    if (Ledger.bReservePolicy && Board->ResolveGrainPetition(Response))
                    {
                        Board->GetClock().SetSpeed(ECitySpeed::Normal);
                        EraPanelPage = 0;
                        PlayInterfaceSound(SelectSound);
                    }
                }
                if (Layout.VillagePetition(4).Contains(Mouse) && Ledger.Report.ReserveAlternative.Households > 0) EraPanelPage = 0;
            }
            else if (BuildGrid->IsVillage() && EraPanelPage == 0 && Ledger.Report.ReserveAlternative.Households > 0
                && Layout.HarvestAction().Contains(Mouse))
            {
                EraPanelPage = 5;
            }
            else if (bCompare && Layout.HarvestAction().Contains(Mouse))
            {
                EraPanelPage = bPetition && Layout.HarvestReportAction(true, true).Contains(Mouse) ? 7 : 5;
                PlayInterfaceSound(SelectSound);
            }
            else if ((EraPanelPage == 5 || (EraPanelPage == 0 && !BuildGrid->HasGrainPetition())) && Layout.HarvestAction().Contains(Mouse))
            {
                if (Ledger.Report.bFieldStanding && Board->GetClock().GetSpeed() == ECitySpeed::Paused)
                {
                    if (FCityGrid::Contains(Ledger.FirstCropField)) Controller->FocusOnLot(Ledger.FirstCropField);
                    Board->GetClock().SetSpeed(ECitySpeed::Normal);
                    EraPanelPage = 0;
                }
                else if (Ledger.Report.ReserveAlternative.Households > 0) EraPanelPage = 0;
                else if (Ledger.PreviousReport.Month > 0) EraPanelPage = 6;
                PlayInterfaceSound(SelectSound);
            }
            else if ((EraPanelPage == 0 || EraPanelPage == 7) && bPetition)
            {
                if (Layout.VillagePetition(4).Contains(Mouse))
                {
                    if (const TOptional<FIntPoint> Site = BuildGrid->GetHarvestFocus()) Controller->FocusOnLot(*Site);
                }
                if (Layout.VillagePetition(5).Contains(Mouse) && BuildGrid->GetVillage().Report.Month > 0)
                    EraPanelPage = Ledger.Report.FirstCropDelivered >= 0 && Ledger.PreviousReport.Month > 0 ? 6 : 5;
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    if (!Layout.VillagePetition(Index).Contains(Mouse)) continue;
                    if (Board->ResolveGrainPetition(ECityVillageDecision(Index + 1)))
                    {
                        if (ECityVillageDecision(Index + 1) == ECityVillageDecision::SowField)
                            Controller->FocusOnLot(BuildGrid->GetVillage().SownField);
                        Board->GetClock().SetSpeed(ECitySpeed::Normal);
                        PlayInterfaceSound(SelectSound);
                    }
                }
            }
            else if (EraPanelPage == 1)
            {
                if (Layout.DisasterAction(3).Contains(Mouse)) Controller->SelectTool(ECityTool::Repair);
                if (Layout.DisasterAction(4).Contains(Mouse) && FCityGrid::Contains(BuildGrid->GetHazard().Focus))
                {
                    Controller->FocusOnLot(BuildGrid->GetHazard().Focus);
                }
                if (FParse::Param(FCommandLine::Get(), TEXT("CityVillageShowcase")))
                {
                    for (int32 Index = 0; Index < 3; ++Index)
                    {
                        if (Layout.DisasterAction(Index).Contains(Mouse) && Board->StartDisaster(ECityHazard(Index + 1)))
                        {
                            PlayInterfaceSound(OpenSound);
                            if (FCityGrid::Contains(BuildGrid->GetHazard().Focus)) Controller->FocusOnLot(BuildGrid->GetHazard().Focus);
                            break;
                        }
                    }
                }
            }
            else if (EraPanelPage == 2)
            {
                if (Board->GetEraShiftRemaining() > 0.0f
                    && (Layout.NextEra(bCharterLayout).Contains(Mouse) || Layout.DebugNextEra(bCharterLayout).Contains(Mouse)))
                    return true;
                const bool bIndustrial = BuildGrid->GetEra() == ECityEra::Industrial;
                if (!BuildGrid->IsVillage() && BuildGrid->GetEra() < ECityEra::Futuristic
                    && Layout.CharterHome(BuildGrid->GetEra() == ECityEra::Modern).Contains(Mouse))
                {
                    if (const auto Lot = BuildGrid->FindCharterServiceGap(Controller->InspectedCell))
                    {
                        Controller->SelectTool(ECityTool::Inspect);
                        Controller->InspectedCell = Lot;
                        Controller->FocusOnLot(*Lot);
                        const FCityCell& Cell = *BuildGrid->Find(*Lot);
                        TArray<FString, TInlineAllocator<4>> Missing;
                        if (!Cell.bRoadAccess) Missing.Add(TEXT("road access"));
                        if (Cell.Use != ECityUse::VillageCottage && Cell.NeedsPower()) Missing.Add(TEXT("power"));
                        if (!Cell.bWatered) Missing.Add(Cell.Use == ECityUse::VillageCottage ? TEXT("a nearby well")
                            : Cell.bHistoricShop ? TEXT("a nearby well or water main") : TEXT("water"));
                        if (Cell.Exposure > 0.0f) Missing.Add(TEXT("medical care"));
                        if (Cell.IsDisabled()) Missing.Add(TEXT("repairs"));
                        Controller->ShowNotice(*FString::Printf(TEXT("This lot needs %s."), *FString::Join(Missing, TEXT(", "))));
                        PlayInterfaceSound(OpenSound);
                        return true;
                    }
                }
                if (BuildGrid->IsVillage() && Layout.CharterHome().Contains(Mouse))
                {
                    if (const TOptional<FIntPoint> Home = BuildGrid->FindAffectedVillageHome(Controller->InspectedCell))
                    {
                        const FCityCell& Lot = *BuildGrid->Find(*Home);
                        Controller->SelectTool(ECityTool::Inspect);
                        Controller->InspectedCell = Home;
                        Controller->FocusOnLot(*Home);
                        Controller->ShowNotice(!Lot.bWatered && Lot.Exposure > 0.0f ? TEXT("This home has no well water and the household is ill.")
                            : !Lot.bWatered ? TEXT("This home needs a nearby well.") : TEXT("This household is ill. Check infirmary coverage."));
                        PlayInterfaceSound(OpenSound);
                        return true;
                    }
                }
                const bool bDebugAdvance = Layout.DebugNextEra(bCharterLayout).Contains(Mouse) && ACityBoard::IsEraDebugEnabled();
                if (!bDebugAdvance && bIndustrial && Layout.NextEra().Contains(Mouse) && BuildGrid->GetIndustry().Choice == 0)
                {
                    EraPanelPage = 3;
                    PlayInterfaceSound(OpenSound);
                    return true;
                }
                if (!bDebugAdvance && Layout.NextEra().Contains(Mouse) && BuildGrid->IsVillage() && !BuildGrid->HasCharterMonument())
                {
                    Controller->SelectTool(ECityTool::FoundersMonument);
                    return true;
                }
                const bool bShift = bDebugAdvance ? Board->AdvanceCampaignEra(true)
                    : Layout.NextEra(bCharterLayout).Contains(Mouse) && Board->RequestEraShift();
                if (bShift)
                {
                    PlayInterfaceSound(OpenSound);
                }
            }
            else if (EraPanelPage == 4)
            {
                const FCityIndustrySave& Industry = BuildGrid->GetIndustry();
                if (Industry.Petition != 0)
                {
                    if (Layout.IndustryAction(2).Contains(Mouse) && FCityGrid::Contains(Industry.PetitionFocus))
                    {
                        Controller->FocusOnLot(Industry.PetitionFocus);
                    }
                    if ((Layout.IndustryAction(0).Contains(Mouse) || Layout.IndustryAction(1).Contains(Mouse))
                        && Board->ResolveIndustrialPetition(Layout.IndustryAction(0).Contains(Mouse))) PlayInterfaceSound(SelectSound);
                }
            }
            else if (EraPanelPage == 3 && !BuildGrid->IsVillage())
            {
                const FCityIndustrySave& Industry = BuildGrid->GetIndustry();
                if (Layout.IndustryAction(2).Contains(Mouse) && FCityGrid::Contains(Industry.Site))
                {
                    Controller->FocusOnLot(Industry.bSmokePetition ? Industry.SmokeFocus : Industry.Site);
                }
                for (int32 Index = 0; Index < 2; ++Index)
                {
                    if (!Layout.IndustryAction(Index).Contains(Mouse)) continue;
                    if (Industry.Choice == 0 && Board->ChooseIndustry(ECityIndustryChoice(Index + 1)))
                    {
                        Controller->FocusOnLot(BuildGrid->GetIndustry().Site);
                        Board->GetClock().SetSpeed(ECitySpeed::Normal);
                        PlayInterfaceSound(OpenSound);
                    }
                    else if (Industry.bSmokePetition && Board->RespondToIndustrialSmoke(ECitySmokeResponse(Index + 1)))
                    {
                        PlayInterfaceSound(SelectSound);
                    }
                    break;
                }
            }
            return true;
        }
    }
    const ECityBuildMenu PreviousMenu = BuildMenu;
    const ECityAdvisor PreviousAdvisor = Advisor;
    const ECityOverlay PreviousOverlay = Board ? Board->GetOverlay() : ECityOverlay::None;
    const ECitySpeed PreviousSpeed = Board ? Board->GetClock().GetSpeed() : ECitySpeed::Normal;
    const TOptional<FIntPoint> PreviousFocus = Controller->GetServiceTarget();
    const TOptional<float> PreviousHappiness = Board ? Board->GetGrid().GetResidentHappinessAverage() : TOptional<float>();
    const int32 PreviousCivicItem = CivicItem;
    bool bConfirmed = false;
    bool bChangedLayers = false;
    bool bGovernanceChanged = false;
    ON_SCOPE_EXIT
    {
        if (bGovernanceChanged && PreviousHappiness)
        {
            const TOptional<float> Now = Board->GetGrid().GetResidentHappinessAverage();
            if (Now)
            {
                RecentHappinessChange = *Now - *PreviousHappiness;
                HappinessChangedAt = FPlatformTime::Seconds();
                HappinessChangeMonth = Board->GetGrid().GetMonth();
                HappinessChangeMap = Board->GetMapGeneration();
            }
        }
        if (bConfirmed)
        {
            PlayInterfaceSound(SelectSound);
        }
        else if (PreviousMenu != BuildMenu || PreviousAdvisor != Advisor || bChangedLayers)
        {
            const bool bReturning = bChangedLayers ? !bLayersOpen
                : (BuildMenu == ECityBuildMenu::None && Advisor == ECityAdvisor::None)
                    || (BuildMenu != PreviousMenu && RootMenu(PreviousMenu) == BuildMenu);
            PlayInterfaceSound(bReturning ? BackSound : OpenSound);
        }
        else if ((Board && (PreviousOverlay != Board->GetOverlay() || PreviousSpeed != Board->GetClock().GetSpeed()))
            || PreviousFocus != Controller->GetServiceTarget() || PreviousCivicItem != CivicItem)
        {
            PlayInterfaceSound(SelectSound);
        }
    };
    if (Board && Board->HasDowntownTrial() && Layout.DowntownPanel(bDowntownPanelOpen).Contains(Mouse))
    {
        if (Layout.DowntownHeader(bDowntownPanelOpen).Contains(Mouse))
        {
            bDowntownPanelOpen = !bDowntownPanelOpen;
            PlayInterfaceSound(bDowntownPanelOpen ? OpenSound : BackSound);
        }
        else if (bDowntownPanelOpen && !Board->GetDowntownChoice())
        {
            for (int32 Index = 0; Index < static_cast<int32>(ECityDowntownChoice::Count); ++Index)
            {
                if (Layout.DowntownDecision(Index).Contains(Mouse))
                {
                    bConfirmed = Board->StartDowntownTrial(static_cast<ECityDowntownChoice>(Index));
                    break;
                }
            }
        }
        return true;
    }
    const auto Select = [&](ECityTool Tool)
    {
        Controller->SelectTool(Tool);
        bConfirmed = true;
    };
    const auto Locate = [&](ECityService Service, TOptional<FIntPoint> Lot = {})
    {
        SetBuildMenu(ECityBuildMenu::None);
        SetAdvisor(ECityAdvisor::Needs);
        Controller->JumpToServiceGap(Service, Lot);
    };
    const auto OpenCityHall = [&](ECityHallPage Page)
    {
        if (BuildGrid && BuildGrid->HasEraCampaign()) bEraPanelOpen = false;
        SetBuildMenu(ECityBuildMenu::None);
        SetAdvisor(ECityAdvisor::Treasury);
        CityHallPage = Page;
    };
    if (Board && (Layout.NewsRibbon().Contains(Mouse) || Layout.Quick(3).Contains(Mouse)))
    {
        const FCityPoliticsState& Politics = Board->GetGrid().GetPolitics();
        for (int32 Index = 0; Index < 2; ++Index)
        {
            if (!Layout.HeadlineStep(Index).Contains(Mouse)) continue;
            HeadlineOffset = FMath::Clamp(FMath::Max(0, HeadlineOffset) + (Index == 0 ? 1 : -1),
                0, FMath::Max(0, Politics.News.Num() - 1));
            return true;
        }
        OpenCityHall(ECityHallPage::Inbox);
        InboxIndex = FMath::Max(0, Politics.Agenda.Num() - 1);
        NewsPage = 0;
        bShowNewsHistory = Politics.Agenda.IsEmpty()
            || (!Politics.News.IsEmpty() && Politics.News.Last().Kind != uint8(ECityNewsKind::Agenda)
                && Politics.NewsSequence > LastReadNews);
        LastReadNews = Politics.NewsSequence;
        bConfirmed = true;
        return true;
    }
    if (Layout.TreasuryButton().Contains(Mouse) || Layout.Quick(0).Contains(Mouse))
    {
        if (Advisor == ECityAdvisor::Treasury && CityHallPage == ECityHallPage::Budget)
        {
            SetAdvisor(ECityAdvisor::None);
        }
        else
        {
            OpenCityHall(ECityHallPage::Budget);
        }
        return true;
    }
    if (Layout.Dock.Contains(Mouse))
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(DockEntries); ++Index)
        {
            if (!Layout.DockTab(Index).Contains(Mouse))
            {
                continue;
            }
            const FDockEntry& Entry = DockEntries[Index];
            if (Index == AdvisorsSlot)
            {
                SetBuildMenu(ECityBuildMenu::None);
                SetAdvisor(Advisor == ECityAdvisor::None ? ECityAdvisor::Needs : ECityAdvisor::None);
            }
            else if (Entry.Menu != ECityBuildMenu::None)
            {
                if (!HasBuildMenuItems(Entry.Menu, BuildGrid)) return true;
                SetAdvisor(ECityAdvisor::None);
                const bool bClosing = BuildMenu == Entry.Menu || RootMenu(BuildMenu) == Entry.Menu;
                SetBuildMenu(bClosing ? ECityBuildMenu::None : Entry.Menu);
            }
            else
            {
                Select(Entry.Icon);
            }
            break;
        }
        return true;
    }
    const FHUDRect TrayPanel = BuildMenu == ECityBuildMenu::None ? FHUDRect{} : Layout.TrayPanel(BuildMenu, BuildGrid);
    if (TrayPanel.Contains(Mouse))
    {
        if (Layout.TrayClose(TrayPanel).Contains(Mouse))
        {
            SetBuildMenu(ECityBuildMenu::None);
        }
        else if (BuildMenu != RootMenu(BuildMenu) && Layout.TrayBack(TrayPanel).Contains(Mouse))
        {
            SetBuildMenu(RootMenu(BuildMenu));
        }
        else if (BuildMenu == ECityBuildMenu::Architecture && Board)
        {
            if (Layout.StyleBrushButton(TrayPanel).Contains(Mouse))
            {
                bEraPanelOpen = false;
                Select(ECityTool::StyleBrush);
                return true;
            }
            const auto Styles = FCityGrid::ArchitectureStyles();
            for (int32 Index = 0; Index < Styles.Num(); ++Index)
            {
                if (!Layout.TrayItem(Index, Styles.Num()).Contains(Mouse)) continue;
                bConfirmed = Board->SelectArchitecture(ECityArchitecture(Index));
                if (!bConfirmed)
                {
                    Controller->ShowNotice(*FString::Printf(TEXT("Unlocks in the %s era."), FCityGrid::EraName(Styles[Index].UnlockEra)));
                }
                break;
            }
        }
        else if (BuildMenu == ECityBuildMenu::Utilities)
        {
            const auto Options = AvailableMenuTools(BuildMenu, BuildGrid);
            for (int32 Index = 0; Index < Options.Num(); ++Index)
            {
                if (!Layout.TrayItem(Index, Options.Num()).Contains(Mouse)) continue;
                const ECityBuildMenu Branch = UtilityMenu(Options[Index]);
                if (Branch == ECityBuildMenu::None) Select(Options[Index]);
                else SetBuildMenu(Branch);
                break;
            }
        }
        else if (BuildMenu == ECityBuildMenu::Zoning)
        {
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(ZoneGroups); ++Index)
                if (Layout.TrayItem(Index, UE_ARRAY_COUNT(ZoneGroups)).Contains(Mouse))
                {
                    SetBuildMenu(ZoneGroups[Index]);
                    break;
                }
        }
        else if (BuildMenu == ECityBuildMenu::Civic)
        {
            const auto Categories = AvailableCivicCategories(BuildGrid);
            for (int32 Index = 0; Index < Categories.Num(); ++Index)
            {
                if (Layout.TrayItem(Index, Categories.Num()).Contains(Mouse))
                {
                    CivicItem = 0;
                    SetBuildMenu(Categories[Index]->Menu);
                    break;
                }
            }
        }
        else if (const FCivicCategory* Category = CivicCategory(BuildMenu))
        {
            const auto Buildings = AvailableCivicBuildings(*Category, BuildGrid);
            for (int32 Index = 0; Index < Buildings.Num(); ++Index)
            {
                if (Layout.TrayItem(Index, Buildings.Num()).Contains(Mouse))
                {
                    CivicItem = Index;
                    const TOptional<ECityTool> Placement = Buildings[Index]->PlacementTool;
                    if (Placement.IsSet() && (!FCityGrid::CivicSpec(*Placement) || (Board && Board->GetGrid().IsCivicUnlocked(*Placement))))
                    {
                        Select(*Placement);
                    }
                    break;
                }
            }
        }
        else
        {
            const auto Options = AvailableMenuTools(BuildMenu, BuildGrid);
            for (int32 Index = 0; Index < Options.Num(); ++Index)
            {
                if (Layout.TrayItem(Index, Options.Num()).Contains(Mouse))
                {
                    Select(Options[Index]);
                    break;
                }
            }
        }
        return true;
    }
    if (Layout.Needs().Contains(Mouse))
    {
        SetBuildMenu(ECityBuildMenu::None);
        SetAdvisor(Advisor == ECityAdvisor::Needs ? ECityAdvisor::None : ECityAdvisor::Needs);
        return true;
    }
    if (Layout.LayersButton().Contains(Mouse))
    {
        bLayersOpen = !bLayersOpen;
        bChangedLayers = true;
        return true;
    }
    const bool bVillage = BuildGrid && BuildGrid->IsVillage();
    for (int32 Index = 0; Index < static_cast<int32>(ECityService::Count); ++Index)
    {
        if (bVillage && (Index == 1 || Index == 3)) continue;
        if (Layout.Alert(Index, bVillage).Contains(Mouse))
        {
            Locate(static_cast<ECityService>(Index));
            return true;
        }
    }
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (Layout.Demand(Index).Contains(Mouse))
        {
            SetBuildMenu(ECityBuildMenu::None);
            SetAdvisor(Advisor == ECityAdvisor::Planning ? ECityAdvisor::None : ECityAdvisor::Planning);
            return true;
        }
    }
    if (Advisor != ECityAdvisor::None && Layout.AdvisorPanel(Advisor).Contains(Mouse))
    {
        if (Layout.AdvisorClose().Contains(Mouse))
        {
            SetAdvisor(ECityAdvisor::None);
        }
        else
        {
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(AdvisorTabs); ++Index)
            {
                if (Layout.AdvisorTab(Index).Contains(Mouse))
                {
                    if (Advisor == ECityAdvisor::Treasury)
                    {
                        if (Index == 0)
                        {
                            SetAdvisor(ECityAdvisor::Needs);
                        }
                        else
                        {
                            OpenCityHall(GovernancePages[Index]);
                            if (Index == 3)
                            {
                                NewsPage = 0;
                                bShowNewsHistory = Board && Board->GetGrid().GetPolitics().Agenda.IsEmpty();
                                if (Board) LastReadNews = Board->GetGrid().GetPolitics().NewsSequence;
                            }
                            bConfirmed = true;
                        }
                    }
                    else
                    {
                        SetAdvisor(static_cast<ECityAdvisor>(Index + 1));
                    }
                    return true;
                }
            }
            if (Advisor == ECityAdvisor::Needs)
            {
                if (Layout.HallLink(0, 265).Contains(Mouse))
                {
                    OpenCityHall(ECityHallPage::Petitions);
                    return true;
                }
                if (Layout.HallLink(1, 265).Contains(Mouse))
                {
                    OpenCityHall(ECityHallPage::Trade);
                    RegionalPage = ECityRegionalPage::Waste;
                    return true;
                }
                for (int32 Index = 0; Index < static_cast<int32>(ECityService::Count); ++Index)
                {
                    if (Layout.NeedsWarning(Index).Contains(Mouse))
                    {
                        Controller->JumpToServiceGap(static_cast<ECityService>(Index));
                        break;
                    }
                    if (Layout.NeedsAction(Index).Contains(Mouse))
                    {
                        if (Index == 0) Select(ECityTool::Road);
                        else if (Board)
                        {
                            constexpr ECityOverlay Maps[] = {ECityOverlay::None, ECityOverlay::Power, ECityOverlay::Water, ECityOverlay::Waste};
                            Board->SetOverlay(Maps[Index]);
                        }
                        break;
                    }
                }
            }
            else if (Advisor == ECityAdvisor::Treasury && Board)
            {
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(CityHallTabs); ++Index)
                {
                    if (Layout.CityHallTab(Index).Contains(Mouse))
                    {
                        bConfirmed = CityHallPage != ECityHallPage(Index);
                        CityHallPage = ECityHallPage(Index);
                        return true;
                    }
                }
                const FCityGrid& Grid = Board->GetGrid();
                const FCityPoliticsState& Politics = Grid.GetPolitics();
                const bool bNext = Layout.PageArrow(true).Contains(Mouse);
                const bool bPrevious = Layout.PageArrow(false).Contains(Mouse);
                const int32 PageStep = bNext ? 1 : bPrevious ? -1 : 0;
                switch (CityHallPage)
                {
                case ECityHallPage::Budget:
                    if (Layout.HallLink(0, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Taxes);
                        bConfirmed = true;
                    }
                    else if (Layout.HallLink(1, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Funding);
                        bConfirmed = true;
                    }
                    else if (Layout.HallLink(0, 297).Contains(Mouse) && Politics.bBudgetDraft)
                    {
                        OpenCityHall(ECityHallPage::Council);
                        bConfirmed = true;
                    }
                    break;
                case ECityHallPage::Taxes:
                case ECityHallPage::Funding:
                {
                    const bool bTax = CityHallPage == ECityHallPage::Taxes;
                    const FCityPolicies& Draft = Grid.GetBudgetDraft();
                    if (Layout.HallLink(1, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Council);
                        bConfirmed = true;
                        break;
                    }
                    const int32 Count = bTax ? UE_ARRAY_COUNT(TaxNames) : CityDepartmentCount;
                    for (int32 Index = 0; Index < Count; ++Index)
                    {
                        const FHUDRect Row = Layout.PolicyRow(Index, bTax ? 43.0f : 28.0f, bTax ? 36.0f : 25.0f);
                        const bool bMore = Layout.PolicyStep(Row, true).Contains(Mouse);
                        if (bMore || Layout.PolicyStep(Row, false).Contains(Mouse))
                        {
                            const ECityDepartment Department = ECityDepartment(Index);
                            bConfirmed = bTax ? Board->EditDraftTax(Index, Draft.TaxRates[Index] + (bMore ? 1 : -1))
                                : Board->EditDraftFunding(Department, Draft.Funding[Index] + (bMore ? 10 : -10));
                            break;
                        }
                    }
                    break;
                }
                case ECityHallPage::Laws:
                    if (PageStep != 0)
                    {
                        LawPage = FMath::Clamp(LawPage + PageStep, 0, PageLimit(CityOrdinanceCount, LawsPerPage));
                        bConfirmed = true;
                        break;
                    }
                    for (int32 Index = 0; Index < LawsPerPage; ++Index)
                    {
                        const int32 Law = LawPage * LawsPerPage + Index;
                        if (Law < CityOrdinanceCount && Layout.PolicyToggle(Layout.LawRow(Index)).Contains(Mouse))
                        {
                            bConfirmed = Board->VoteLaw(ECityOrdinance(Law));
                            bGovernanceChanged = bConfirmed;
                            bCouncilLaw = true;
                            OpenCityHall(ECityHallPage::Council);
                            break;
                        }
                    }
                    break;
                case ECityHallPage::Petitions:
                    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Petitions); ++Index)
                    {
                        if (Layout.PolicyRow(Index, 47, 42).Contains(Mouse))
                        {
                            bConfirmed = Controller->JumpToServiceGap(Petitions[Index].Service);
                            break;
                        }
                    }
                    if (Layout.HallLink(1, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Trade);
                        RegionalPage = ECityRegionalPage::Waste;
                        bConfirmed = true;
                    }
                    else if (Layout.HallLink(0, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Inbox);
                        bShowNewsHistory = false;
                        LastReadNews = Politics.NewsSequence;
                        bConfirmed = true;
                    }
                    break;
                case ECityHallPage::Trade:
                    for (int32 Index = 0; Index < UE_ARRAY_COUNT(RegionalTabs); ++Index)
                    {
                        if (Layout.RegionalTab(Index).Contains(Mouse))
                        {
                            RegionalPage = ECityRegionalPage(Index);
                            bConfirmed = true;
                            return true;
                        }
                    }
                    if (RegionalPage == ECityRegionalPage::Power || RegionalPage == ECityRegionalPage::Water)
                    {
                        const bool bPower = RegionalPage == ECityRegionalPage::Power;
                        const ECityTradeUtility Utility = bPower ? ECityTradeUtility::Power : ECityTradeUtility::Water;
                        for (int32 Index = 0; Index < UE_ARRAY_COUNT(TradeModes); ++Index)
                        {
                            if (Layout.DealMode(Index).Contains(Mouse))
                            {
                                bConfirmed = Board->SetTradeMode(Utility, TradeModes[Index]);
                                bGovernanceChanged = bConfirmed;
                                return true;
                            }
                        }
                        if (Layout.HallLink(0, 326).Contains(Mouse))
                        {
                            if (const TOptional<FIntPoint> Border = Grid.GetUtilityTrade(Utility).Border; Border)
                            {
                                Board->SetOverlay(bPower ? ECityOverlay::Power : ECityOverlay::Water);
                                Controller->FocusOnLot(*Border);
                                bConfirmed = true;
                            }
                            else
                            {
                                Select(bPower ? ECityTool::Line : ECityTool::Pipe);
                            }
                        }
                        else if (Layout.HallLink(1, 326).Contains(Mouse))
                        {
                            Board->SetOverlay(bPower ? ECityOverlay::Power : ECityOverlay::Water);
                        }
                        break;
                    }
                    if (RegionalPage == ECityRegionalPage::Goods)
                    {
                        for (int32 Index = 0; Index <= UE_ARRAY_COUNT(FreightModes); ++Index)
                        {
                            if (Layout.FreightChoice(Index).Contains(Mouse))
                            {
                                Board->SetFreightSelection(static_cast<ECityFreightSelection>(Index));
                                bConfirmed = true;
                                return true;
                            }
                        }
                        for (int32 Index = 0; Index < 2; ++Index)
                        {
                            if (Layout.PolicyToggle(Layout.FreightShipment(Index)).Contains(Mouse))
                            {
                                const bool bInbound = Index == 0;
                                const FCityTradeState& Trade = Grid.GetTradeState();
                                Board->SetFreightEnabled(bInbound, !(bInbound ? Trade.bImportMaterials : Trade.bExportGoods));
                                bConfirmed = true;
                                return true;
                            }
                        }
                        if (Layout.HallLink(0, 326).Contains(Mouse))
                        {
                            const TOptional<FIntPoint> Depot = FreightFocus(Grid);
                            if (Depot)
                            {
                                Controller->FocusOnLot(*Depot);
                                bConfirmed = true;
                            }
                        }
                        else if (Layout.HallLink(1, 326).Contains(Mouse))
                        {
                            SetAdvisor(ECityAdvisor::None);
                            SetBuildMenu(ECityBuildMenu::Transport);
                        }
                        break;
                    }
                    if (Layout.PolicyToggle(Layout.RegionalRow(2, 61)).Contains(Mouse))
                    {
                        Board->SetNeighborWasteContract(!Grid.HasNeighborWasteContract());
                        bConfirmed = true;
                        bGovernanceChanged = true;
                    }
                    else if (Layout.HallLink(0, 326).Contains(Mouse))
                    {
                        OpenCityHall(ECityHallPage::Funding);
                        bConfirmed = true;
                    }
                    else if (Layout.HallLink(1, 326).Contains(Mouse))
                    {
                        SetAdvisor(ECityAdvisor::None);
                        CivicItem = 0;
                        SetBuildMenu(ECityBuildMenu::Sanitation);
                    }
                    break;
                case ECityHallPage::Council:
                    if (Layout.HallLink(0, 188).Contains(Mouse) || Layout.HallLink(1, 188).Contains(Mouse))
                    {
                        bCouncilLaw = Layout.HallLink(1, 188).Contains(Mouse);
                        bConfirmed = true;
                    }
                    else if (Layout.HallLink(0, 326).Contains(Mouse))
                    {
                        if (Politics.bBudgetDraft)
                        {
                            bConfirmed = Board->VoteBudget();
                            bGovernanceChanged = bConfirmed;
                            bCouncilLaw = false;
                        }
                        else
                        {
                            OpenCityHall(ECityHallPage::Taxes);
                            bConfirmed = true;
                        }
                    }
                    else if (Layout.HallLink(1, 326).Contains(Mouse))
                    {
                        if (Politics.bBudgetDraft)
                        {
                            bConfirmed = Board->DiscardBudgetDraft();
                        }
                        else
                        {
                            OpenCityHall(ECityHallPage::Funding);
                            bConfirmed = true;
                        }
                    }
                    break;
                case ECityHallPage::Elections:
                    if (PageStep != 0)
                    {
                        PromisePage = FMath::Clamp(PromisePage + PageStep, 0, PageLimit(CityPromiseCount, PromisesPerPage));
                        bConfirmed = true;
                        break;
                    }
                    for (int32 Index = 0; Index < PromisesPerPage; ++Index)
                    {
                        const int32 Promise = PromisePage * PromisesPerPage + Index;
                        if (Promise < CityPromiseCount && Layout.PromiseRow(Index).Contains(Mouse))
                        {
                            bConfirmed = Board->TogglePledge(ECityPromise(Promise));
                            break;
                        }
                    }
                    break;
                case ECityHallPage::Inbox:
                    if (Layout.InboxMode().Contains(Mouse))
                    {
                        bShowNewsHistory = !bShowNewsHistory;
                        LastReadNews = Politics.NewsSequence;
                        bConfirmed = true;
                    }
                    else if (PageStep != 0)
                    {
                        if (bShowNewsHistory)
                        {
                            NewsPage = FMath::Clamp(NewsPage + PageStep, 0, PageLimit(Politics.News.Num(), NewsPerPage));
                        }
                        else
                        {
                            InboxIndex = FMath::Clamp(InboxIndex + PageStep, 0, FMath::Max(0, Politics.Agenda.Num() - 1));
                        }
                        bConfirmed = true;
                    }
                    else if (!bShowNewsHistory && !Politics.Agenda.IsEmpty())
                    {
                        const FCityAgendaItem Item = Politics.Agenda[FMath::Clamp(InboxIndex, 0, Politics.Agenda.Num() - 1)];
                        if (Layout.InboxLocate().Contains(Mouse) && FCityGrid::Contains(Item.Lot))
                        {
                            const ECityAgendaTrigger Trigger = CityAgendaCatalog()[Item.Card].Trigger;
                            if (Trigger >= ECityAgendaTrigger::Waste && Trigger <= ECityAgendaTrigger::Water)
                            {
                                constexpr ECityService Services[] = {ECityService::Garbage, ECityService::Road, ECityService::Power, ECityService::Water};
                                bConfirmed = Controller->JumpToServiceGap(Services[static_cast<int32>(Trigger) - 1], Item.Lot);
                            }
                            if (!bConfirmed)
                            {
                                Controller->FocusOnLot(Item.Lot);
                                bConfirmed = true;
                            }
                        }
                        const int32 Choice = Layout.InboxChoice(0).Contains(Mouse) ? 0 : Layout.InboxChoice(1).Contains(Mouse) ? 1
                            : Layout.PageMiddle().Contains(Mouse) ? 2 : INDEX_NONE;
                        if (Choice != INDEX_NONE && Board->DecideAgenda(Item.Card, Choice))
                        {
                            bGovernanceChanged = true;
                            bConfirmed = true;
                            if (Politics.Agenda.IsEmpty())
                            {
                                bShowNewsHistory = true;
                                NewsPage = 0;
                            }
                        }
                    }
                    break;
                }
            }
            else if (Advisor == ECityAdvisor::Planning)
            {
                if (Layout.GrowthAction().Contains(Mouse))
                {
                    CloseMenus();
                    SetBuildMenu(ECityBuildMenu::Zoning);
                }
                else if (Board && Layout.FindHousing().Contains(Mouse))
                {
                    if (const TOptional<FIntPoint> Lot = Board->GetGrid().GetHousing().Focus)
                    {
                        Controller->SelectTool(ECityTool::Inspect);
                        Controller->InspectedCell = *Lot;
                        Controller->FocusOnLot(*Lot);
                        bConfirmed = true;
                    }
                }
            }
            else if (Advisor == ECityAdvisor::Transport && Board)
            {
                if (Layout.TransitAction(0).Contains(Mouse))
                {
                    Board->SetTransitOpen(!Board->GetGrid().IsTransitOpen());
                    bConfirmed = true;
                }
                else if (Layout.TransitAction(1).Contains(Mouse))
                {
                    Board->SetOverlay(Board->GetOverlay() == ECityOverlay::Traffic ? ECityOverlay::None : ECityOverlay::Traffic);
                }
                else if (Layout.TransitAction(2).Contains(Mouse))
                {
                    SetAdvisor(ECityAdvisor::None);
                    SetBuildMenu(ECityBuildMenu::Transport);
                }
            }
        }
        return true;
    }
    if (Advisor == ECityAdvisor::None && Board && BuildMenu == ECityBuildMenu::None && Controller->GetTool() == ECityTool::Inspect
        && Controller->HasPinnedCell() && !(Board->GetGrid().HasEraCampaign() && bEraPanelOpen) && Layout.WeekendBooking().Contains(Mouse))
    {
        if (const TOptional<FIntPoint> Lot = Controller->GetInspectedCell())
        {
            if (const FCityCell* Site = Board->GetGrid().Find(*Lot); Site && Site->Use == ECityUse::MarketGrounds)
            {
                bConfirmed = Board->ScheduleMarketWeekend(*Lot);
                return true;
            }
        }
    }
    if (Board)
    {
        for (int32 Index = 0; Index < SpeedCount; ++Index)
        {
            if (Layout.Speed(Index).Contains(Mouse))
            {
                Board->GetClock().SetSpeed(static_cast<ECitySpeed>(Index));
                return true;
            }
        }
        const bool bLimitedLayers = BuildGrid && BuildGrid->IsVillage();
        constexpr ECityOverlay VillageLayers[] = {ECityOverlay::None, ECityOverlay::Water, ECityOverlay::LandValue};
        const int32 LayersCount = bLimitedLayers ? UE_ARRAY_COUNT(VillageLayers) : UE_ARRAY_COUNT(LayerNames);
        for (int32 Index = 0; bLayersOpen && Index < LayersCount; ++Index)
        {
            if (Layout.Layer(Index, LayersCount).Contains(Mouse))
            {
                Board->SetOverlay(bLimitedLayers ? VillageLayers[Index] : static_cast<ECityOverlay>(Index));
                return true;
            }
        }
    }
    if (!bOverPanel)
    {
        if (const FWarningHit* Hit = FindWarning(Mouse, FIntPoint(Width, Height)))
        {
            Locate(Hit->Service, Hit->Lot);
            return true;
        }
        // A click outside the flyout dismisses it without applying a tool.
        if (BuildMenu != ECityBuildMenu::None)
        {
            SetBuildMenu(ECityBuildMenu::None);
            return true;
        }
    }
    return bOverPanel;
}

void ACityHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (MusicPlayer)
    {
        MusicPlayer->Stop();
    }
    CloseCharter();
    Super::EndPlay(EndPlayReason);
}

void ACityHUD::DrawHUD()
{
    Super::DrawHUD();
    const ACityController* Controller = Cast<ACityController>(PlayerOwner);
    if (!Canvas || !Canvas->Canvas || !GEngine || !Controller || Canvas->SizeX < 1 || Canvas->SizeY < 1)
    {
        return;
    }

    if (!bMusicStarted && Controller->IsLocalController())
    {
        bMusicStarted = true;
        if (FParse::Param(FCommandLine::Get(), TEXT("CityTransitShowcase")))
        {
            SetAdvisor(ECityAdvisor::Transport);
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("CityTradeShowcase")))
        {
            SetAdvisor(ECityAdvisor::Treasury);
            CityHallPage = ECityHallPage::Trade;
            RegionalPage = ECityRegionalPage::Goods;
        }
        if (BackgroundMusic)
        {
            MusicPlayer = UGameplayStatics::CreateSound2D(this, BackgroundMusic, 0.47f, 1.0f, 0.0f, nullptr, false, false);
            if (MusicPlayer)
            {
                MusicPlayer->bIsUISound = true;
                MusicPlayer->Play();
                MusicPlayer->SetPaused(!bMusic);
            }
        }
    }
    const FHUDLayout Layout(Canvas->SizeX, Canvas->SizeY, bLayersOpen, -8.0f * (1.0f - EaseInPanel(TrayOpenedAt, .18f)),
        -8.0f * (1.0f - EaseInPanel(AdvisorOpenedAt, .18f)), Controller->TutorialStep >= 0, bObjectivesExpanded);
    Canvas->Canvas->PushRelativeTransform(FScaleMatrix(FVector(Layout.Scale, Layout.Scale, 1.0)));
    FVector2D Mouse(-1.0, -1.0);
    Controller->GetMousePosition(Mouse.X, Mouse.Y);
    Mouse /= Layout.Scale;
    const ACityBoard* Board = Controller->GetBoard();
    const ACityMobility* Mobility = Controller->GetMobility();
    const ECityTool Tool = Controller->GetTool();
    UFont* Font = GEngine->GetSmallFont();
    const auto Color = [](FColor Swatch) { return FLinearColor::FromSRGBColor(Swatch); };
    const FLinearColor Text = Color({27, 31, 24});
    const FLinearColor Quiet = Color({88, 87, 76});
    const FLinearColor Panel = Color({242, 235, 220});
    const FLinearColor Surface = Color({233, 225, 208});
    const FLinearColor Hover = Color({228, 227, 207});
    const FLinearColor Accent = Color({53, 83, 58});
    const FLinearColor AccentSoft = Color({216, 224, 201});
    const FLinearColor Spruce = Color({38, 51, 39});
    const FLinearColor Raised = Color({64, 88, 61});
    const FLinearColor Warm = Color({151, 73, 34});
    const FLinearColor WarmSoft = Color({241, 221, 194});
    const FLinearColor Gold = Color({239, 188, 111});
    const FLinearColor Divider = Color({185, 174, 153});
    const FLinearColor Edge = Color({131, 120, 101});
    const auto Box = [&](FHUDRect Rect, FLinearColor Tint)
    {
        DrawRect(Tint, Rect.X, Rect.Y, Rect.W, Rect.H);
    };
    const auto Rounded = [&](FHUDRect Rect, FLinearColor Tint)
    {
        const float Radius = FMath::Min3(7.f, Rect.W * .5f, Rect.H * .5f);
        if (Radius <= 0) return;
        const float Step = Radius / 4.f;
        constexpr float Insets[] = {.56f, .25f, .10f, .02f};
        for (int32 Band = 0; Band < 4; ++Band)
        {
            const float Offset = Band * Step;
            const float Cut = Radius * Insets[Band];
            Box({Rect.X + Cut, Rect.Y + Offset, Rect.W - 2 * Cut, Step}, Tint);
            Box({Rect.X + Cut, Rect.Y + Rect.H - Step - Offset, Rect.W - 2 * Cut, Step}, Tint);
        }
        Box({Rect.X, Rect.Y + Radius, Rect.W, Rect.H - 2 * Radius}, Tint);
    };
    const auto Card = [&](FHUDRect Rect)
    {
        Rounded({Rect.X + 1, Rect.Y + 5, Rect.W, Rect.H}, FLinearColor(0.021f, 0.026f, 0.017f, 0.12f));
        Rounded({Rect.X, Rect.Y + 2, Rect.W, Rect.H}, FLinearColor(0.021f, 0.026f, 0.017f, 0.20f));
        Rounded(Rect, Edge);
        Rounded(Rect.Inset(1), Color({252, 245, 231}));
        Rounded(Rect.Inset(2), Panel);
    };
    const auto Header = [&](FHUDRect Rect, float Height)
    {
        Rounded({Rect.X + 1, Rect.Y + 1, Rect.W - 2, Height}, Spruce);
        Box({Rect.X + 1, Rect.Y + Height - 4, Rect.W - 2, 4}, Raised);
        Box({Rect.X + 12, Rect.Y + Height, Rect.W - 24, 1}, AccentSoft.CopyWithNewOpacity(.72f));
    };
    const auto Rule = [&](FHUDRect Rect, float Offset)
    {
        Box({Rect.X + 11, Rect.Y + Offset, Rect.W - 22, 1}, Divider);
    };
    const auto RightLabel = [&](const FString& Label, FLinearColor Ink, float Right, float Y, float Size = 1.0f)
    {
        float W = 0, H = 0;
        GetTextSize(Label, W, H, Font, Size);
        DrawText(Label, Ink, Right - W, Y, Font, Size);
    };
    const auto FitLabel = [&](const FString& Label, FLinearColor Ink, float X, float Y, float Available, float Size)
    {
        float W = 0, H = 0;
        GetTextSize(Label, W, H, Font, Size);
        DrawText(Label, Ink, X, Y, Font, Size * FMath::Min(1.0f, Available / FMath::Max(W, 1.0f)));
    };
    const auto TwoLines = [&](const FString& Label, FLinearColor Ink, float X, float Y, float Available, float Size)
    {
        float W = 0, H = 0;
        GetTextSize(Label, W, H, Font, Size);
        int32 Break = INDEX_NONE;
        if (W > Available)
        {
            for (int32 Index = 0; Index < Label.Len(); ++Index)
            {
                if (Label[Index] != TCHAR(' ')) continue;
                GetTextSize(Label.Left(Index), W, H, Font, Size);
                if (W > Available) break;
                Break = Index;
            }
        }
        FitLabel(Break == INDEX_NONE ? Label : Label.Left(Break), Ink, X, Y, Available, Size);
        if (Break != INDEX_NONE)
        {
            FitLabel(Label.Mid(Break + 1), Ink, X, Y + 14, Available, Size);
        }
    };
    bool bPointerOverControl = false;
    const auto HoverAmount = [&](FHUDRect Rect)
    {
        if (!Rect.Contains(Mouse))
        {
            return 0.0f;
        }
        bPointerOverControl = true;
        const FIntPoint Key(FMath::RoundToInt(Rect.X), FMath::RoundToInt(Rect.Y));
        if (HoveredButton != Key)
        {
            HoveredButton = Key;
            HoverStartedAt = FPlatformTime::Seconds();
        }
        return 0.2f + 0.8f * EaseInPanel(HoverStartedAt, .13f);
    };
    const auto Button = [&](FHUDRect Rect, const FString& Label, bool bSelected = false, float Size = 0.94f)
    {
        const float Hovered = HoverAmount(Rect);
        const bool bPressed = Hovered > 0.0f && Controller->IsInputKeyDown(EKeys::LeftMouseButton);
        const FLinearColor Face = bSelected ? Accent : Surface;
        Rounded(Rect, FMath::Lerp(bSelected ? Spruce : Divider, Gold, Hovered));
        Rounded(Rect.Inset(1), bPressed ? (bSelected ? Spruce : AccentSoft)
            : FMath::Lerp(Face, bSelected ? Raised : Hover, Hovered));
        if (bSelected)
        {
            Box({Rect.X + 6, Rect.Y + Rect.H - 3, Rect.W - 12, 1}, Gold.CopyWithNewOpacity(.87f));
        }
        if (!Label.IsEmpty())
        {
            float W = 0, H = 0;
            GetTextSize(Label, W, H, Font, Size);
            DrawText(Label, bSelected ? Panel : Text, Rect.X + (Rect.W - W) * 0.5f,
                Rect.Y + (Rect.H - H) * 0.5f - 1.0f, Font, Size);
        }
    };
    const auto SetType = [&](const FString& Label, FLinearColor Ink, FHUDRect R, int32 Size, float Align = 0.f, FName Weight = TEXT("Regular"))
    {
        UFont* Face = Size >= 24 ? GEngine->GetLargeFont() : Font;
        float Width = 0.f;
        float Height = 0.f;
        GetTextSize(Label, Width, Height, Face);
        const float Scale = FMath::Min(Size * 1.30f / FMath::Max(1.f, Height), R.W / FMath::Max(1.f, Width));
        const float X = R.X + (R.W - Width * Scale) * Align;
        const float Y = R.Y + (R.H - Height * Scale) * .5f;
        DrawText(Label, Ink, X, Y, Face, Scale);
        if (Weight == TEXT("Bold")) DrawText(Label, Ink, X + .55f, Y, Face, Scale);
    };
    enum class EInkIcon
    {
        Town, House, Road, Cart, Drop, Layers, Shop, Factory, Civic, Park, Monument, Surface, Terrain,
        Bulldoze, Inspect, People, Undo, Redo, Coins, Grain, Flour, Bread, Sun, Moon, Menu,
        File, Options, Book, Exit, Time, Happy, Check
    };
    const auto InkIcon = [&](EInkIcon Shape, float X, float Y, float Size, FLinearColor Ink)
    {
        const float S = Size / 24.f;
        const auto Segment = [&](FVector2D A, FVector2D B)
        {
            DrawLine(X + A.X * S, Y + A.Y * S, X + B.X * S, Y + B.Y * S, Ink, FMath::Clamp(1.38f * S, 1.0f, 2.7f));
        };
        const auto Path = [&](std::initializer_list<FVector2D> Points)
        {
            for (auto Point = Points.begin(); Point + 1 < Points.end(); ++Point) Segment(*Point, *(Point + 1));
        };
        const auto Arc = [&](float CX, float CY, float RX, float RY, float From, float To)
        {
            FVector2D Previous = FVector2D::ZeroVector;
            for (int32 Index = 0; Index <= 16; ++Index)
            {
                const float Angle = FMath::Lerp(From, To, Index / 16.f) * UE_PI / 180.f;
                const FVector2D Point(CX + RX * FMath::Cos(Angle), CY + RY * FMath::Sin(Angle));
                if (Index > 0) Segment(Previous, Point);
                Previous = Point;
            }
        };
        switch (Shape)
        {
        case EInkIcon::Town:
            Path({{0,20},{24,20}});
            Path({{2,20},{2,16},{5,13},{8,16},{8,20},{8,14},{11,11},{14,14},{14,20}});
            Path({{5,13},{5,11},{8,8},{11,11},{11,14},{14,14},{14,20},{14,9},{16.5,5},{19,9},{19,17},{21,17},{23,19},{23,20}});
            Path({{13,9},{20,9}}); Path({{16.5,6},{16.5,3}}); Path({{10,20},{10,17},{12,17},{12,20}});
            Path({{16.5,12},{16.5,14}});
            break;
        case EInkIcon::House:
            Path({{2,11},{12,3},{22,11}}); Path({{5,9},{5,21},{19,21},{19,9}}); Path({{10,21},{10,14},{14,14},{14,21}});
            break;
        case EInkIcon::Road:
            Path({{8,3},{2,21}}); Path({{16,3},{22,21}}); Path({{12,3},{12,9}}); Path({{12,13},{12,21}});
            break;
        case EInkIcon::Cart:
            Path({{2,4},{21,4},{18,15},{5,15},{2,4}}); Path({{5,15},{17,15}}); Arc(6,18,3,3,0,360); Arc(17,18,3,3,0,360);
            break;
        case EInkIcon::Drop:
            Path({{12,2},{6,11},{5,15}}); Arc(12,15,7,7,0,180); Path({{19,15},{18,11},{12,2}});
            break;
        case EInkIcon::Layers:
            Path({{2,9},{12,3},{22,9},{12,15},{2,9}}); Path({{2,14},{12,20},{22,14}});
            break;
        case EInkIcon::Shop:
            Path({{3,10},{5,4},{19,4},{21,10},{19,12},{16,10},{12,12},{8,10},{5,12},{3,10}});
            Path({{6,12},{6,21},{18,21},{18,12}}); Path({{10,21},{10,15},{14,15},{14,21}});
            break;
        case EInkIcon::Factory:
            Path({{2,21},{2,12},{9,8},{9,12},{16,8},{16,12},{17,3},{21,3},{22,21},{2,21}});
            Path({{6,17},{8,17}}); Path({{12,17},{14,17}});
            break;
        case EInkIcon::Civic:
            Path({{2,8},{12,3},{22,8},{2,8}}); Path({{3,20},{21,20}});
            for (float Pillar : {6.f, 10.f, 14.f, 18.f}) Path({{Pillar,11},{Pillar,18}});
            break;
        case EInkIcon::Park:
            for (float Tree : {7.f,17.f}) { Arc(Tree, 10, 4.3f, 6, 0, 360); Path({{Tree,16},{Tree,21}}); }
            Path({{2,21},{22,21}});
            break;
        case EInkIcon::Monument:
            Path({{4,21},{4,18},{20,18},{20,21},{4,21}});
            Path({{8,18},{8,15},{16,15},{16,18}}); Path({{10,15},{10,6},{12,2},{14,6},{14,15}});
            break;
        case EInkIcon::Surface:
            Path({{2,20},{8,5},{22,5},{16,20},{2,20}}); Path({{9,20},{15,5}});
            Path({{4,15},{18,15}}); Path({{6,10},{20,10}});
            break;
        case EInkIcon::Terrain:
            Path({{1,20},{9,6},{14,13},{17,8},{23,20}}); Path({{6,11},{9,9},{12,11}}); break;
        case EInkIcon::Bulldoze:
            Path({{2,17},{2,21},{19,21},{19,17},{2,17}}); Path({{7,17},{8,7},{15,7},{17,17},{21,14},{23,21},{19,21}});
            Path({{10,9},{13,9},{14,14},{10,14},{10,9}}); break;
        case EInkIcon::Inspect:
            Arc(9,9,6,6,0,360); Path({{13.5,13.5},{21,21}}); break;
        case EInkIcon::People:
            Arc(12,6,2.8f,2.8f,0,360); Arc(4,8,2.4f,2.4f,0,360); Arc(20,8,2.4f,2.4f,0,360);
            Arc(12,16,4.5f,5,180,360); Arc(4,17,3.5f,4,180,360); Arc(20,17,3.5f,4,180,360);
            Path({{7.5,16},{7.5,21}}); Path({{16.5,16},{16.5,21}}); Path({{.5,17},{.5,21}}); Path({{23.5,17},{23.5,21}});
            break;
        case EInkIcon::Undo:
            Path({{8,4},{3,9},{8,14}}); Path({{3,9},{15,9},{20,12},{21,15},{19,19},{12,20}}); break;
        case EInkIcon::Redo:
            Path({{16,4},{21,9},{16,14}}); Path({{21,9},{9,9},{4,12},{3,15},{5,19},{12,20}}); break;
        case EInkIcon::Coins:
            Arc(8,11,6,2.7f,0,360); Arc(8,17,6,2.7f,0,180);
            Path({{2,11},{2,17}}); Path({{14,11},{14,17}}); Arc(8,14,6,2.7f,0,180);
            Arc(16,6,6,2.5f,0,360); Arc(16,10,6,2.5f,0,82); Arc(16,14,6,2.5f,0,94); Path({{22,6},{22,14}}); break;
        case EInkIcon::Grain:
            Path({{3,22},{19,4},{21,2}});
            for (float Step : {0.f, 4.f, 8.f}) { Path({{7+Step,18-Step},{5+Step,12-Step},{8+Step,14-Step},{7+Step,18-Step}});
                Path({{9+Step,16-Step},{15+Step,13-Step},{15+Step,16-Step},{9+Step,16-Step}}); }
            break;
        case EInkIcon::Flour:
            Arc(12,5,6,2.4f,0,360); Path({{7,7},{5,12},{4,20},{7,21},{17,21},{20,20},{19,12},{17,7}}); break;
        case EInkIcon::Bread:
            Arc(12,14,10,6,0,360); for (float Tick : {7.f,12.f,17.f}) Path({{Tick,9},{Tick-2,13}}); break;
        case EInkIcon::Sun:
            Arc(12,12,4.5f,4.5f,0,360);
            for (int32 Ray = 0; Ray < 8; ++Ray) { const float A = Ray * UE_PI / 4.f;
                const FVector2D V(FMath::Cos(A), FMath::Sin(A)); Segment(FVector2D(12) + V * 7, FVector2D(12) + V * 10); }
            break;
        case EInkIcon::Moon:
            Path({{14,3},{8,4},{4,8},{3,13},{6,18},{11,21},{16,20},{20,16},{14,16},{10,12},{10,7},{14,3}}); break;
        case EInkIcon::Menu:
            for (float YLine : {6.f,12.f,18.f}) Path({{3,YLine},{21,YLine}}); break;
        case EInkIcon::File:
            Path({{3,5},{10,5},{12,8},{21,8},{21,20},{3,20},{3,5}}); Path({{3,10},{21,10}}); break;
        case EInkIcon::Options:
            Arc(12,12,4,4,0,360);
            for (int32 Tooth = 0; Tooth < 8; ++Tooth) Arc(12,12,9.5f,9.5f,Tooth * 45.f, Tooth * 45.f + 25.f);
            Arc(12,12,7.4f,7.4f,0,360); break;
        case EInkIcon::Book:
            Path({{2,5},{7,4},{12,6},{17,4},{22,5},{22,19},{17,18},{12,20},{7,18},{2,19},{2,5}});
            Path({{12,6},{12,20}}); break;
        case EInkIcon::Exit:
            Arc(12,12,8,8,-54,234); Path({{12,3},{12,12}}); break;
        case EInkIcon::Time:
            Path({{4,3},{20,3}}); Path({{4,21},{20,21}});
            Path({{6,3},{8,8},{12,12},{8,16},{6,21}}); Path({{18,3},{16,8},{12,12},{16,16},{18,21}}); break;
        case EInkIcon::Happy:
            Arc(12,12,9,9,0,360); Path({{8,10},{9,10}}); Path({{15,10},{16,10}}); Arc(12,12,4,4,15,165); break;
        case EInkIcon::Check: Path({{4,12},{9,17},{20,6}}); break;
        }
    };
    if (Controller->IsAtTitle())
    {
        const FHUDRect P = Layout.TitlePanel();
        Box({0,0,Canvas->SizeX / Layout.Scale,Canvas->SizeY / Layout.Scale}, Spruce.CopyWithNewOpacity(.07f));
        if (CharterWidget) { Canvas->Canvas->PopTransform(); return; }
        if (HowToPlayPage != INDEX_NONE)
        {
            const FHUDRect Book = Layout.Handbook();
            const FGuidePage& Page = HowToPlay[HowToPlayPage];
            Card(Book);
            Header(Book, 62);
            DrawText(TEXT("How to Play"), Panel, Book.X + 23, Book.Y + 14, GEngine->GetLargeFont(), 1.95f);
            RightLabel(TEXT("THE LONG SHIFT"), AccentSoft, Book.X + Book.W - 23, Book.Y + 25, 1.12f);
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(HowToPlay); ++Index)
                Button(Layout.HandbookTab(Index), HowToPlay[Index].Tab, Index == HowToPlayPage);
            FitLabel(Page.Title, Accent, Book.X + 23, Book.Y + 121, Book.W - 46, 1.5f);
            const auto Paragraph = [&](const FString& Copy, float X, float Y, float Width)
            {
                TArray<FString> Words;
                Copy.ParseIntoArrayWS(Words);
                FString Line;
                for (const FString& Word : Words)
                {
                    const FString NextLine = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
                    float W, H;
                    GetTextSize(NextLine, W, H, Font, .96f);
                    if (!Line.IsEmpty() && W > Width)
                    {
                        DrawText(Line, Text, X, Y, Font, .96f);
                        Y += 16;
                        Line = Word;
                    }
                    else Line = NextLine;
                }
                if (!Line.IsEmpty()) DrawText(Line, Text, X, Y, Font, .96f);
            };
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Page.Panels); ++Index)
            {
                const FGuideIllustration& Illustration = Page.Panels[Index];
                const FHUDRect Frame{Book.X + 22 + Index * 272.f, Book.Y + 152, 262, 217};
                Rounded(Frame, Divider);
                Rounded(Frame.Inset(1), Surface);
                Rounded({Frame.X + 7, Frame.Y + 7, Frame.W - 14, 112}, Index == 0 ? AccentSoft : Index == 1 ? WarmSoft : Hover);
                const int32 Cell = ThumbnailCell(Illustration.Tool, Illustration.Era);
                if (Cell != INDEX_NONE && BuildCatalogArt && BuildCatalogArt->GetResource())
                {
                    const FVector2D UV(float(Cell % 8) / 8.f, float(Cell / 8) / 8.f);
                    FCanvasTileItem Art({Frame.X + (Frame.W - 112) * .5f, Frame.Y + 7}, BuildCatalogArt->GetResource(),
                        {112, 112}, UV, UV + FVector2D(.125, .125), FLinearColor::White);
                    Art.BlendMode = SE_BLEND_Translucent;
                    Canvas->DrawItem(Art);
                }
                FitLabel(Illustration.Title, Accent, Frame.X + 13, Frame.Y + 127, Frame.W - 26, 1.20f);
                Paragraph(Illustration.Caption, Frame.X + 13, Frame.Y + 150, Frame.W - 26);
            }
            Paragraph(Page.Footer, Book.X + 23, Book.Y + 381, Book.W - 46);
            Button(Layout.HandbookButton(0), TEXT("Main menu"));
            if (HowToPlayPage > 0) Button(Layout.HandbookButton(1), TEXT("Previous"));
            if (HowToPlayPage + 1 < UE_ARRAY_COUNT(HowToPlay)) Button(Layout.HandbookButton(2), TEXT("Next"), true);
            Canvas->Canvas->PopTransform();
            return;
        }
        Card(P);
        const FHUDRect Centered{P.X + 18, P.Y, P.W - 36, 45};
        if (bTitleOptions)
        {
            SetType(TEXT("Options"), Text, {Centered.X, P.Y + 36, Centered.W, 48}, 27, .5f, TEXT("Bold"));
            Rule(P, 96);
        }
        else
        {
            InkIcon(EInkIcon::Town, P.X + (P.W - 77) * .5f, P.Y + 8, 77, Spruce);
            SetType(TEXT("THE LONG"), Text, {Centered.X, P.Y + 69, Centered.W, 48}, 39, .5f, TEXT("Bold"));
            SetType(TEXT("SHIFT"), Text, {Centered.X, P.Y + 111, Centered.W, 46}, 39, .5f, TEXT("Bold"));
            SetType(TEXT("A  C I T Y  T H R O U G H  T H E  A G E S"), Spruce,
                {Centered.X, P.Y + 164, Centered.W, 18}, 10, .5f, TEXT("Bold"));
            SetType(TEXT("Build a city across the ages"), Quiet, {Centered.X, P.Y + 185, Centered.W, 27}, 13, .5f, TEXT("Italic"));
            Rule(P, 220);
        }
        const TCHAR* Labels[] = {TEXT("New city"), TEXT("Load Game"), TEXT("Options"), TEXT("How to Play"), TEXT("Quit game")};
        const TCHAR* AudioLabels[] = {TEXT("Music"), TEXT("Interface sounds"), TEXT("Back")};
        constexpr EInkIcon MenuIcons[] = {EInkIcon::Town, EInkIcon::File, EInkIcon::Options, EInkIcon::Book, EInkIcon::Exit};
        for (int32 Row = 0; Row < (bTitleOptions ? UE_ARRAY_COUNT(AudioLabels) : UE_ARRAY_COUNT(Labels)); ++Row)
        {
            const FHUDRect R = Layout.TitleRow(Row, bTitleOptions);
            const bool bEnabled = bTitleOptions || Row != 1 || Controller->bTitleSaveAvailable;
            const bool bFocus = bEnabled && TitleSelection == Row;
            const bool bHot = bEnabled && R.Contains(Mouse);
            if (Row == 4 && !bTitleOptions) Rule(P, R.Y - P.Y - 8);
            if (bFocus || bHot) Rounded(R, bFocus ? Accent : Hover);
            else if (Row != 4) Box({R.X, R.Y + R.H, R.W, 1}, Divider);
            const FLinearColor Ink = bFocus ? Panel : bEnabled ? Text : Quiet;
            if (!bTitleOptions)
            {
                InkIcon(MenuIcons[Row], R.X + 17, R.Y + 8, 27, Ink);
                SetType(Labels[Row], Ink, {R.X + 64, R.Y, R.W - 98, R.H}, Row == 4 ? 14 : 17, 0, TEXT("Bold"));
                if (bFocus) SetType(TEXT("→"), Ink, {R.X + R.W - 40, R.Y, 25, R.H}, 17, .5f);
            }
            else
                SetType(AudioLabels[Row], Ink, {R.X + 12, R.Y, R.W - 66, R.H}, 16, 0, TEXT("Bold"));
            if (bTitleOptions && Row < 2)
                RightLabel((Row == 0 ? bMusic : bInterfaceSound) ? TEXT("On") : TEXT("Off"), Ink, R.X + R.W - 17, R.Y + 22, 1.13f);
        }
        if (!TitleMessage.IsEmpty()) SetType(TitleMessage, Warm, {Centered.X, P.Y + 474, Centered.W, 21}, 11, .5f);
        SetType(bTitleOptions ? TEXT("Enter  Select     Esc  Back") : TEXT("↑ ↓  Move      Enter  Select"),
            Quiet, {Centered.X, P.Y + P.H - 34, Centered.W, 21}, 10, .5f);
        Canvas->Canvas->PopTransform();
        return;
    }
    const auto Disc = [&](FVector2D Center, float Radius, FLinearColor Ink)
    {
        FCanvasNGonItem Circle(Center, FVector2D(Radius), 20, Ink);
        Circle.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Circle);
    };
    // Tool glyphs use the same outline and fill colors as the painted map assets.
    auto DrawGlyph = [&](ECityTool Tool, float X, float Y, FLinearColor Paint)
    {
        auto Pen = [&](float X1, float Y1, float X2, float Y2)
        {
            DrawLine(X + X1, Y + Y1, X + X2, Y + Y2, Text, 1.3f);
        };
        auto Path = [&](std::initializer_list<FVector2D> Points)
        {
            for (auto A = Points.begin(), B = A + 1; B != Points.end(); ++A, ++B)
            {
                Pen(A->X, A->Y, B->X, B->Y);
            }
        };
        auto Block = [&](float X1, float Y1, float W, float H)
        {
            DrawRect(Text, X + X1, Y + Y1, W, H);
            DrawRect(Paint, X + X1 + 1, Y + Y1 + 1, W - 2, H - 2);
        };
        switch (Tool)
        {
        case ECityTool::PaveRoad:
        case ECityTool::Road:
            Path({{2,14},{5,1},{11,1},{14,14},{2,14}});
            Pen(8,3,8,6);
            Pen(8,9,8,12);
            break;
        case ECityTool::BrickTerrace:
        case ECityTool::VillageCottage:
        case ECityTool::Residential:
            Block(3,6,11,8);
            Path({{1,7},{8,1},{15,7}});
            Pen(8,10,8,14);
            break;
        case ECityTool::Butcher: case ECityTool::Clothier:
        case ECityTool::VillageMarket:
        case ECityTool::Commercial:
            Block(3,5,11,9);
            Path({{2,8},{3,4},{13,4},{15,8},{2,8}});
            Pen(9,8,9,14);
            break;
        case ECityTool::Tannery: case ECityTool::Smithy:
        case ECityTool::Brickworks:
        case ECityTool::Industrial:
            Block(2,8,13,6);
            Path({{2,8},{6,4},{6,8},{10,4},{10,8},{12,8},{12,1},{14,1},{14,8}});
            break;
        case ECityTool::VillageFarm:
            Pen(8,2,8,15);
            Path({{3,3},{8,7},{12,2}});
            Path({{3,8},{8,12},{13,7}});
            break;
        case ECityTool::VillageChurch:
            Block(5,7,7,8);
            Path({{3,8},{8,3},{14,8}});
            Pen(8,0,8,4);
            Pen(6,2,10,2);
            break;
        case ECityTool::VillageMill:
        case ECityTool::VillageBakery:
        case ECityTool::VillageHall:
            Block(2,7,13,8);
            Path({{1,7},{5,2},{12,2},{15,7}});
            Pen(10,9,10,14);
            break;
        case ECityTool::Plant:
            Path({{9,0},{2,8},{7,8},{5,15},{14,5},{9,5},{9,0}});
            break;
        case ECityTool::Line:
            Path({{2,11},{5,11},{5,4},{11,4},{11,10},{15,10}});
            Block(0,9,4,4);
            Block(12,8,4,4);
            break;
        case ECityTool::Bulldoze:
            Block(2,9,10,5);
            Block(4,4,5,6);
            Path({{11,10},{15,8},{15,14},{12,14}});
            break;
        case ECityTool::VillageWell:
        case ECityTool::Pump:
            Path({{8,0},{3,8},{3,11},{6,14},{11,14},{14,11},{14,8},{8,0}});
            break;
        case ECityTool::Pipe:
            Path({{3,2},{3,9},{6,12},{11,12},{14,9},{14,2}});
            Path({{6,2},{6,8},{8,9},{10,9},{11,8},{11,2}});
            break;
        case ECityTool::Park:
            Path({{8,1},{3,4},{2,8},{5,10},{11,10},{14,8},{13,4},{8,1}});
            Pen(8,9,8,15);
            Pen(3,15,13,15);
            break;
        case ECityTool::FoundersMonument:
            Path({{6,11},{6,5},{8,1},{10,5},{10,11}});
            Block(4,11,9,2);
            Block(2,14,13,2);
            break;
        case ECityTool::Inspect:
            Path({{4,2},{9,2},{12,5},{12,9},{9,12},{4,12},{1,9},{1,5},{4,2}});
            Pen(11,11,15,15);
            break;
        case ECityTool::Signal:
            DrawRect(Text, X + 5, Y, 7, 13);
            DrawRect(FLinearColor::FromSRGBColor(FColor(245, 97, 82)), X + 7, Y + 1, 3, 3);
            DrawRect(Paint, X + 7, Y + 5, 3, 3);
            DrawRect(FLinearColor::FromSRGBColor(FColor(92, 211, 143)), X + 7, Y + 9, 3, 3);
            Pen(8,12,8,15);
            break;
        case ECityTool::PlantTrees:
            Path({{8,1},{2,8},{5,8},{1,12},{15,12},{11,8},{14,8},{8,1}});
            Pen(8,12,8,15);
            break;
        case ECityTool::ClearTrees:
            Path({{7,13},{7,10},{2,10},{7,2},{12,10},{7,10}});
            Pen(4,15,14,3);
            break;
        case ECityTool::TradeDepot:
            Block(2,6,13,8);
            Path({{0,6},{8,1},{16,6}});
            Pen(6,9,6,14);
            Pen(11,9,11,14);
            break;
        case ECityTool::RailTrack:
            Pen(5,1,5,15);
            Pen(11,1,11,15);
            for (const int32 Tie : {3, 7, 11, 15}) Pen(2,Tie,14,Tie);
            break;
        case ECityTool::BusStop:
        case ECityTool::BusRoute:
            Path({{2,12},{2,4},{14,4},{14,12},{2,12}});
            Pen(5,13,5,15);
            Pen(11,13,11,15);
            Pen(6,5,6,10);
            Pen(10,5,10,10);
            break;
        case ECityTool::PassengerStation:
        case ECityTool::PassengerRoute:
            Path({{4,13},{4,2},{12,2},{12,13},{4,13}});
            Pen(6,6,10,6);
            Pen(3,16,13,16);
            Pen(5,13,2,16);
            Pen(11,13,14,16);
            break;
        case ECityTool::RailTerminal:
            Path({{1,7},{8,2},{15,7},{15,14},{1,14},{1,7}});
            Pen(5,9,11,9);
            Pen(5,12,11,12);
            break;
        case ECityTool::Shipyard:
            Path({{1,9},{15,9},{12,14},{5,14},{1,9}});
            Path({{4,8},{4,4},{11,4},{11,8}});
            break;
        default:
            break;
        }
    };

    const bool bPlanningTransit = Tool == ECityTool::BusRoute || Tool == ECityTool::PassengerRoute;
    const bool bShowingDowntownShuttle = Board && Board->GetDowntownChoice() == ECityDowntownChoice::Shuttle;
    if (Mobility && (bPlanningTransit || Advisor == ECityAdvisor::Transport || bShowingDowntownShuttle))
    {
        TArray<const FCityTransitPlan*> Plans;
        Mobility->GetTransitPlans(Plans);
        for (const FCityTransitPlan* Plan : Plans)
        {
            const FLinearColor RouteColor = Plan->Line.bRail ? Color({58, 181, 147}) : Color({62, 143, 222});
            const FCityFreightPath& Path = Plan->Paths[0];
            for (double Along = 20.0; Along < Path.Length(); Along += 59.0)
            {
                FVector2D Dot;
                if (Controller->ProjectWorldLocationToScreen(Path.Pose(Along).GetLocation() + FVector(0, 0, 9.0), Dot))
                {
                    Dot /= Layout.Scale;
                    Box({float(Dot.X) - 2, float(Dot.Y) - 2, 4, 4}, RouteColor.CopyWithNewOpacity(0.7f));
                }
            }
        }
        if (const TOptional<FIntPoint> Origin = Controller->GetTransitOrigin(); bPlanningTransit && Origin)
        {
            FVector2D Marker;
            if (Controller->ProjectWorldLocationToScreen(FCityGrid::Center(*Origin) + FVector(0, 0, 45.0), Marker))
            {
                Marker /= Layout.Scale;
                Rounded({float(Marker.X) - 7, float(Marker.Y) - 7, 14, 14}, Spruce);
                Rounded({float(Marker.X) - 5, float(Marker.Y) - 5, 10, 10}, AccentSoft);
            }
        }
    }

    const FLinearColor ServiceInks[] = {Edge, Color({154, 83, 24}), Color({39, 99, 145}), Color({140, 60, 49})};
    const TCHAR* const WarningNames[] = {TEXT("Missing road access"), TEXT("Missing power"), TEXT("Missing water"), TEXT("Garbage buildup")};
    WarningHits.Reset();
    WarningViewport = FIntPoint(Canvas->SizeX, Canvas->SizeY);
    TOptional<FWarningHit> HoveredWarning;
    const bool bPointerOnMap = !IsOverPanel(Mouse * Layout.Scale);
    if (Board)
    {
        const bool bOverview = Controller->Zoom > 6100.0f;
        TSet<FIntPoint> OverviewSlots;
        const FLinearColor Shadow(0.023f, 0.033f, 0.028f, 0.58f);
        const FLinearColor Glyph = Color({255, 251, 234});
        for (const FCityLotWarning& Warning : Board->GetLotWarnings())
        {
            FVector2D Screen;
            if (!Controller->ProjectWorldLocationToScreen(Warning.Location, Screen))
            {
                continue;
            }
            Screen /= Layout.Scale;
            if (Screen.X < 0 || Screen.X >= Canvas->SizeX / Layout.Scale
                || Screen.Y < 0 || Screen.Y >= Canvas->SizeY / Layout.Scale)
            {
                continue;
            }
            const FIntPoint Lot = FCityGrid::CellAt(Warning.Location);
            const bool bFocused = Controller->GetServiceTarget() == Lot;
            const bool bCompact = bOverview && !bFocused;
            if (bCompact)
            {
                const FIntPoint Slot(FMath::FloorToInt(Screen.X / 25), FMath::FloorToInt(Screen.Y / 25));
                if (OverviewSlots.Contains(Slot))
                {
                    continue;
                }
                OverviewSlots.Add(Slot);
            }
            TArray<ECityService, TInlineAllocator<3>> Services;
            if (Warning.bGarbage) Services.Add(ECityService::Garbage);
            if (Warning.bNeedsPower && (!bCompact || Services.IsEmpty())) Services.Add(ECityService::Power);
            if (Warning.bNeedsWater && (!bCompact || Services.IsEmpty())) Services.Add(ECityService::Water);

            const FVector2D Row = Screen - FVector2D(0, 14);
            DrawLine(Row.X, Row.Y + 6, Screen.X, Screen.Y + 1, Glyph.CopyWithNewOpacity(.72f), 1.5f);
            for (int32 Index = 0; Index < Services.Num(); ++Index)
            {
                const ECityService Service = Services[Index];
                const FVector2D Center = Row + FVector2D((Index - (Services.Num() - 1) * 0.5f) * 25, 0);
                const FWarningHit Hit{FBox2D(Center - FVector2D(12), Center + FVector2D(12)), Lot, Service};
                WarningHits.Add(Hit);
                const bool bHovered = bPointerOnMap && Hit.Bounds.IsInside(Mouse);
                const bool bSelected = bFocused && Controller->SelectedService == Service;
                if (bHovered) HoveredWarning = Hit;
                const float Radius = bCompact ? 8.0f : bHovered || bSelected ? 11.0f : 9.4f;
                Disc(Center + FVector2D(1, 2), Radius + 1.0f, Shadow);
                Disc(Center, Radius + ((bHovered || bSelected) ? 1.5f : 0.0f), bHovered || bSelected ? Gold : Glyph);
                Disc(Center, Radius - 1.5f, ServiceInks[static_cast<int32>(Service)]);
                const auto Path = [&](std::initializer_list<FVector2D> Points)
                {
                    for (auto A = Points.begin(), B = A + 1; B != Points.end(); ++A, ++B)
                    {
                        DrawLine(Center.X + A->X, Center.Y + A->Y, Center.X + B->X, Center.Y + B->Y, Glyph, 1.55f);
                    }
                };
                switch (Service)
                {
                case ECityService::Power:
                    Path({{2,-6}, {-4,1}, {0,1}, {-2,6}, {4,-1}, {0,-1}, {2,-6}});
                    break;
                case ECityService::Water:
                    Path({{0,-6}, {-4,0}, {-4,3}, {-2,5}, {2,5}, {4,3}, {4,0}, {0,-6}});
                    break;
                case ECityService::Garbage:
                    Path({{-5,-3}, {5,-3}});
                    Path({{-4,-2}, {-3,5}, {3,5}, {4,-2}});
                    Path({{-2,-4}, {-1,-6}, {1,-6}, {2,-4}});
                    Path({{0,-1}, {0,3}});
                    break;
                default:
                    break;
                }
            }
        }
    }

    const FCityGrid* Grid = Board ? &Board->GetGrid() : nullptr;
    const bool bCampaign = Grid && Grid->HasEraCampaign();
    const bool bVillageEra = Grid && Grid->IsVillage();
    const TCHAR* QuickLabels[] = {TEXT("Budget"), TEXT("Advisors"), TEXT("Inspect"), TEXT("News")};
    Card({Layout.Quick(0).X, Layout.Quick(0).Y, Layout.Status.W, Layout.Quick(0).H});
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(QuickLabels); ++Index)
    {
        const FHUDRect Quick = Layout.Quick(Index).Inset(2);
        const bool bSelected = Index == 2 && Tool == ECityTool::Inspect;
        const float Hot = HoverAmount(Quick);
        if (bSelected || Hot > 0) Rounded(Quick, AccentSoft);
        SetType(QuickLabels[Index], bSelected ? Accent : Text, Quick, 10, .5f, TEXT("Bold"));
    }
    const FCityPoliticsState* CityPolitics = Grid ? &Grid->GetPolitics() : nullptr;
    if (CityPolitics)
    {
        const FCityPoliticsState& Politics = *CityPolitics;
        if (NewsGame != Board->GetMapGeneration() || Politics.NewsSequence < LastHeardNews)
        {
            NewsGame = Board->GetMapGeneration();
            LastReadNews = FMath::Max(0, Politics.NewsSequence - 1);
            LastHeardNews = LastReadNews;
            InboxIndex = 0;
            NewsPage = 0;
            HeadlineOffset = INDEX_NONE;
        }
        if (Politics.NewsSequence > LastHeardNews)
        {
            LastHeardNews = Politics.NewsSequence;
            HeadlineOffset = INDEX_NONE;
            PlayInterfaceSound(OpenSound);
        }
        const int32 Unread = Politics.NewsSequence - LastReadNews;
        const FHUDRect Ribbon = Layout.NewsRibbon();
        Card(Ribbon);
        if (const float Hot = HoverAmount(Ribbon); Hot > 0) Rounded(Ribbon.Inset(2), Hover.CopyWithNewOpacity(Hot));
        const bool bShiftPending = Board->GetEraShiftRemaining() > 0.0f;
        const bool bEraRibbon = bCampaign && (bShiftPending || Grid->GetEra() < ECityEra::Modern || Grid->GetHazard().Kind != 0 || Grid->CanAdvanceEra());
        const FString Brief = bEraRibbon ? (bShiftPending ? FString(TEXT("Charter accepted"))
            : Grid->GetHazard().Kind != 0 ? FString(TEXT("Disaster in progress"))
            : Grid->CanAdvanceEra() ? FString(TEXT("Era charter ready"))
            : Grid->IsVillage() && Grid->GetVillage().Report.ReserveAlternative.Households > 0 ? FString(TEXT("Reserve harvest report ready"))
            : Grid->IsVillage() && Grid->GetVillage().Report.FirstCropDelivered >= 0 ? FString(TEXT("Compare town harvests"))
            : Grid->HasGrainPetition() ? (Grid->GetVillage().Decision ? FString(TEXT("Harvest response underway")) : FString(TEXT("Lean harvest petition")))
            : Grid->IsVillage() && Grid->GetVillage().Report.Decision ? FString(TEXT("Harvest report ready"))
            : Grid->GetIndustry().Petition == uint8(ECityIndustrialPetition::Water) ? FString(TEXT("Waterworks petition"))
            : Grid->GetIndustry().Petition == uint8(ECityIndustrialPetition::Safety) ? FString(TEXT("Workers' safety petition"))
            : Grid->GetIndustry().bSmokePetition ? FString(TEXT("Brickworks smoke petition"))
            : !Grid->IsVillage() && Grid->GetIndustry().Choice == 0 ? FString(TEXT("Choose an Industrial investment"))
            : FString(FCityGrid::EraName(Grid->GetEra())))
            : (!Politics.News.IsEmpty() && (Unread > 0 || HeadlineOffset != INDEX_NONE))
                ? Politics.News.Last(FMath::Clamp(HeadlineOffset, 0, Politics.News.Num() - 1)).Title
            : Politics.Agenda.IsEmpty() ? FString(TEXT("Mayor's desk")) : FString::Printf(TEXT("Mayor's desk  ·  %d open"), Politics.Agenda.Num());
        const bool bPetition = bEraRibbon && (Grid->HasGrainPetition() || Grid->GetIndustry().Petition != 0
            || Grid->GetHazard().Kind != 0 || Grid->GetIndustry().bSmokePetition);
        Disc({Ribbon.X + 13, Ribbon.Y + Ribbon.H * .5f}, 3.8f, Unread > 0 || bPetition ? Warm : Accent);
        const float ActionWidth = bEraRibbon ? 83.f : 95.f;
        Box({Ribbon.X + Ribbon.W - ActionWidth, Ribbon.Y + 6, 1, Ribbon.H - 12}, Divider);
        SetType(Brief, Text, {Ribbon.X + 24, Ribbon.Y, Ribbon.W - ActionWidth - 30, Ribbon.H}, 11, 0, TEXT("Bold"));
        SetType(bEraRibbon ? FString(TEXT("Review  →")) : Unread > 0 ? FString::Printf(TEXT("%d new"), Unread) : FString(TEXT("Inbox")),
            Accent, {Ribbon.X + Ribbon.W - ActionWidth + 5, Ribbon.Y, ActionWidth - (bEraRibbon ? 10 : 54), Ribbon.H}, 11, .5f, TEXT("Bold"));
        if (!bEraRibbon)
        {
            Button(Layout.HeadlineStep(0), TEXT("‹"), false, 1.0f);
            Button(Layout.HeadlineStep(1), TEXT("›"), false, 1.0f);
        }
    }
    const FCityServiceNeeds Service = Grid ? Grid->GetServiceNeeds() : FCityServiceNeeds{};
    const int32 Missing[] = {Service.MissingRoad, Service.MissingPower, Service.MissingWater, Service.GarbageLots};
    const bool bEmergency = bCampaign && (Grid->GetHazard().Kind != 0 || Grid->CountUnrepaired() > 0);
    const bool bHasWarning = bEmergency || Service.MissingServices > 0 || Service.GarbageLots > 0;
    const FHUDRect Command = Layout.Command;
    const FToolInfo& Selected = Tools[static_cast<int32>(Tool)];
    const FString ToolLabel(EraToolName(Tool, Grid));
    Card(Command);
    Card(Layout.Services);
    if (Board)
    {
        const auto Separator = [&](float X) { Box({X, Command.Y + 10, 1, Command.H - 20}, Divider); };
        for (int32 Index = 1; Index < 4; ++Index) Separator(Layout.Metric(Index).X);
        Separator(Layout.Clock().X - 7);
        Separator(Layout.CityMenu().X - 8);

        const FHUDRect City = Layout.Metric(0);
        InkIcon(EInkIcon::Town, City.X + 8, City.Y + 1, 44, Text);
        SetType(Controller->CityName, Text, {City.X + 60, City.Y + 1, City.W - 70, 22}, 18, 0, TEXT("Bold"));
        const FString Era = bCampaign ? FString(FCityGrid::EraName(Grid->GetEra())).ToUpper() : FString(TEXT("CITY HALL"));
        SetType(Era, Quiet, {City.X + 60, City.Y + 23, City.W - 70, 16}, 10, 0, TEXT("Medium"));

        const FHUDRect Treasury = Layout.TreasuryButton();
        if (const float Hot = HoverAmount(Treasury); Hot > 0)
            Rounded(Treasury.Inset(3), Hover.CopyWithNewOpacity(Hot));
        InkIcon(EInkIcon::Coins, Treasury.X + 13, Treasury.Y + 5, 31, Text);
        const int32 Balance = bVillageEra ? Grid->GetVillage().Report.Balance : Grid->GetBudgetForecast().OperatingBalance();
        const FString Cash = TEXT("$") + FText::AsNumber(Grid->GetCash()).ToString();
        SetType(Cash, Grid->GetCash() < 0 ? Warm : Text, {Treasury.X + 53, Treasury.Y + 1, Treasury.W - 62, 23}, 18, 0, TEXT("Bold"));
        SetType(FString::Printf(TEXT("%+d / month"), Balance), Balance < 0 ? Warm : Accent,
            {Treasury.X + 53, Treasury.Y + 23, Treasury.W - 62, 17}, 11, 0, TEXT("Medium"));

        const FHUDRect Homes = Layout.Metric(2);
        const int32 VillageHouseholds = bCampaign ? Grid->GetVillageHouseholds() : 0;
        const int32 Population = VillageHouseholds + Grid->GetOccupiedHomes();
        const auto Happiness = Grid->GetResidentHappinessAverage();
        const bool bHasApproval = Happiness || (bCampaign && Grid->GetVillage().Report.Month > 0 && Population > 0);
        const int32 Approval = bVillageEra ? Grid->GetVillage().Report.Happiness
            : bCampaign ? Grid->IndustrialHappiness() : FMath::RoundToInt(Happiness.Get(0.f));
        InkIcon(EInkIcon::People, Homes.X + 10, Homes.Y + 5, 30, Text);
        SetType(FString::Printf(TEXT("%d households"), Population), Text,
            {Homes.X + 50, Homes.Y + (bHasApproval ? 1.f : 8.f), Homes.W - 59, 23}, 17, 0, TEXT("Bold"));
        if (bHasApproval)
            SetType(FString::Printf(TEXT("%d%% approval"), Approval), Accent, {Homes.X + 50, Homes.Y + 23, Homes.W - 59, 17}, 11, 0, TEXT("Medium"));

        const FIntVector Demand = bVillageEra ? Grid->GetVillageFood() : Grid->GetDemand();
        const int32 Values[] = {Demand.X, Demand.Y, Demand.Z};
        const TCHAR* Labels[] = {bVillageEra ? TEXT("GRAIN") : TEXT("HOMES"), bVillageEra ? TEXT("FLOUR") : TEXT("SHOPS"),
            bVillageEra ? TEXT("BREAD") : TEXT("WORKS")};
        constexpr EInkIcon Food[] = {EInkIcon::Grain, EInkIcon::Flour, EInkIcon::Bread};
        constexpr EInkIcon Zones[] = {EInkIcon::House, EInkIcon::Shop, EInkIcon::Factory};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
        {
            const FHUDRect Chip = Layout.Demand(Index);
            if (const float Hot = HoverAmount(Chip); Hot > 0)
                Rounded(Chip.Inset(3), Hover.CopyWithNewOpacity(Hot));
            InkIcon(bVillageEra ? Food[Index] : Zones[Index], Chip.X + 5, Chip.Y + 8, 25, Index == 0 && bVillageEra ? Warm : Text);
            SetType(Labels[Index], Text, {Chip.X + 34, Chip.Y + 2, Chip.W - 36, 17}, 9, 0, TEXT("Medium"));
            SetType(FText::AsNumber(Values[Index]).ToString(), Text, {Chip.X + 34, Chip.Y + 18, Chip.W - 36, 22}, 15, 0, TEXT("Bold"));
        }

        const FCityClock& Clock = Board->GetClock();
        const int32 Minutes = FMath::FloorToInt(Clock.GetHourOfDay() * 60.0f);
        const float Night = Clock.NightBlend();
        const TCHAR* Phase = Night > .8f ? TEXT("Night") : Night < .2f ? TEXT("Day") : TEXT("Dusk");
        const FHUDRect ClockButton = Layout.Clock();
        if (bClockOpen || HoverAmount(ClockButton) > 0) Rounded(ClockButton, Hover);
        InkIcon(Night > .5f ? EInkIcon::Moon : EInkIcon::Sun, ClockButton.X + 3, ClockButton.Y + 4, 20, Text);
        SetType(FString::Printf(TEXT("%02d:%02d · %s"), Minutes / 60, Minutes % 60, Phase), Text,
            {ClockButton.X + 27, ClockButton.Y, ClockButton.W - 29, ClockButton.H}, 11, 0, TEXT("Medium"));
        const TCHAR* Speeds[] = {TEXT("Ⅱ"), TEXT("0.5×"), TEXT("1×"), TEXT("2×"), TEXT("4×")};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Speeds); ++Index)
            Button(Layout.Speed(Index), Speeds[Index], static_cast<int32>(Clock.GetSpeed()) == Index, .84f);
        if (bClockOpen)
        {
            Card(Layout.ClockMenu());
            Button(Layout.ClockChoice(0), TEXT("Day"), Night < .2f);
            Button(Layout.ClockChoice(1), TEXT("Dusk"), Night >= .2f && Night <= .8f);
            Button(Layout.ClockChoice(2), TEXT("Night"), Night > .8f);
        }
        const FHUDRect Menu = Layout.CityMenu();
        Button(Menu, TEXT(""), bCityMenuOpen);
        const FLinearColor MenuInk = bCityMenuOpen ? Panel : Text;
        InkIcon(EInkIcon::Menu, Menu.X + 7, Menu.Y + 7, 14, MenuInk);
        SetType(TEXT("Menu"), MenuInk, {Menu.X + 26, Menu.Y, Menu.W - 28, Menu.H}, 11, .2f, TEXT("Bold"));
    }

    const FHUDRect NeedsButton = Layout.Needs();
    if (const float Hot = HoverAmount(NeedsButton); Hot > 0) Rounded(NeedsButton, Hover.CopyWithNewOpacity(Hot));
    Box({NeedsButton.X - 2, NeedsButton.Y + 3, 1, NeedsButton.H - 6}, Divider);
    const int32 Alerts = Service.MissingServices + Service.GarbageLots;
    const FString ServicesLabel = bEmergency ? FString(TEXT("Active incident"))
        : Alerts > 0 ? FString::Printf(TEXT("%d service %s"), Alerts, Alerts == 1 ? TEXT("alert") : TEXT("alerts"))
        : FString(TEXT("City services"));
    Disc({NeedsButton.X + 13, NeedsButton.Y + NeedsButton.H * .5f}, 7.2f, bHasWarning ? Warm : Accent);
    SetType(bHasWarning ? TEXT("!") : TEXT("✓"), Panel, {NeedsButton.X + 6, NeedsButton.Y, 14, NeedsButton.H}, 9, .5f, TEXT("Bold"));
    SetType(ServicesLabel, bHasWarning ? Warm : Accent, {NeedsButton.X + 25, NeedsButton.Y, NeedsButton.W - 28, NeedsButton.H}, 10, 0, TEXT("Bold"));
    const TCHAR* const AlertNames[] = {TEXT("Road"), TEXT("Power"), TEXT("Water"), TEXT("Waste")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(AlertNames); ++Index)
    {
        if (bVillageEra && (Index == 1 || Index == 3)) continue;
        const FHUDRect Alert = Layout.Alert(Index, bVillageEra);
        const bool bSelected = Advisor == ECityAdvisor::Needs && Controller->SelectedService == static_cast<ECityService>(Index);
        if (bSelected || HoverAmount(Alert) > 0) Rounded(Alert, AccentSoft);
        SetType(FString::Printf(TEXT("%s %d"), AlertNames[Index], Missing[Index]), Missing[Index] > 0 ? Warm : Text,
            Alert.Inset(2), bVillageEra ? 11 : 9, .5f, TEXT("Medium"));
        if (Index < 3 && (!bVillageEra || Index == 0))
            Disc({Alert.X + Alert.W + 1, Alert.Y + Alert.H * .5f}, 1.4f, Quiet);
    }

    if (BuildMenu == ECityBuildMenu::None && Tool != ECityTool::Inspect)
    {
        FString ToolHint = Tool == ECityTool::Road && Controller->IsDraggingArea()
            ? FString::Printf(TEXT("%d tiles  /  $%d  /  %s"), Controller->GetAreaLotCount(), Controller->RoadQuote,
                !Controller->bRoadClear ? TEXT("Blocked. Hold Shift to change the bend.") : !Controller->IsAreaAffordable()
                    ? TEXT("Insufficient funds") : TEXT("Release to lay. Shift changes the bend."))
            : Controller->IsDraggingArea()
            ? FString::Printf(TEXT("%d lots  /  $%d  /  %s"), Controller->GetAreaLotCount(),
                FCityGrid::Cost(Tool) * Controller->GetAreaLotCount(),
                Controller->IsAreaAffordable() ? TEXT("Release to apply") : TEXT("Insufficient funds"))
            : !Controller->GetTransitHint().IsEmpty() ? Controller->GetTransitHint()
            : FString(Grid && Grid->GetEra() == ECityEra::Industrial && Tool == ECityTool::Commercial ? IndustrialShopHint : Selected.Hint);
        if (Tool == ECityTool::Road && bVillageEra && !Controller->IsDraggingArea())
            ToolHint = TEXT("Drag to lay a dirt lane  ·  Esc to cancel");
        if (Tool == ECityTool::StyleBrush && Grid)
        {
            const int32 LotCount = Controller->GetAreaLotCount();
            const FString Action = !Controller->IsDraggingArea() ? FString(TEXT("Drag across a neighborhood to preview."))
                : LotCount == 0 ? FString(TEXT("No compatible lots need this style."))
                : FString::Printf(TEXT("%d lots  /  Release to apply  /  Esc to cancel"), LotCount);
            ToolHint = FString::Printf(TEXT("%s  /  %s"), FCityGrid::ArchitectureStyles()[int32(Grid->GetArchitecture())].Name, *Action);
        }
        const FHUDRect Strip = Layout.ToolStrip();
        Rounded(Strip, Divider);
        Rounded(Strip.Inset(1), Accent);
        SetType(ToolLabel, Panel, {Strip.X + 10, Strip.Y, 103, Strip.H}, 11, .9f, TEXT("Bold"));
        SetType(TEXT("·  ") + ToolHint, Controller->IsDraggingArea() && !Controller->IsAreaAffordable() ? Gold : Panel,
            {Strip.X + 117, Strip.Y, Strip.W - 128, Strip.H}, 11);
    }

    const FHUDRect Dock = Layout.Dock;
    Card(Dock);
    constexpr EInkIcon DockIcons[] = {EInkIcon::Town, EInkIcon::Road, EInkIcon::Cart, EInkIcon::Drop,
        EInkIcon::Layers, EInkIcon::House, EInkIcon::Shop, EInkIcon::Factory, EInkIcon::Civic, EInkIcon::Park,
        EInkIcon::Monument, EInkIcon::Surface, EInkIcon::Terrain, EInkIcon::Bulldoze, EInkIcon::Inspect,
        EInkIcon::People, EInkIcon::Undo, EInkIcon::Redo};
    static_assert(UE_ARRAY_COUNT(DockIcons) == UE_ARRAY_COUNT(DockEntries) + 2);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(DockIcons); ++Index)
    {
        const FHUDRect Tab = Layout.DockTab(Index);
        const bool bHistory = Index >= UE_ARRAY_COUNT(DockEntries);
        const bool bRedo = Index == UE_ARRAY_COUNT(DockEntries) + 1;
        const FDockEntry* Entry = bHistory ? nullptr : &DockEntries[Index];
        const bool bEnabled = bHistory ? Board && Board->CanReplayPlacement(bRedo)
            : HasBuildMenuItems(Entry->Menu, Grid);
        bool bSelected = false;
        if (Entry)
        {
            bSelected = Index == AdvisorsSlot
                ? (bVillageEra ? bEraPanelOpen && BuildMenu == ECityBuildMenu::None : Advisor != ECityAdvisor::None)
                : Entry->Menu != ECityBuildMenu::None
                    ? RootMenu(BuildMenu) == Entry->Menu || (BuildMenu == ECityBuildMenu::None && ToolMenu(Tool) == Entry->Menu)
                    : Tool == Entry->Icon;
        }
        const float Hot = bEnabled ? HoverAmount(Tab) : 0.f;
        if (Index > 0) Box({Tab.X - 1, Tab.Y + 3, 1, Tab.H - 6}, Divider);
        if (bSelected || Hot > 0)
            Rounded(Tab.Inset(2), bSelected ? FMath::Lerp(Accent, Raised, Hot) : Hover);
        const FLinearColor Ink = !bEnabled ? Quiet.CopyWithNewOpacity(.54f) : bSelected ? Panel : Text;
        InkIcon(DockIcons[Index], Tab.X + (Tab.W - 24) * .5f, Tab.Y + 3, 24, Ink);
        SetType(Entry ? Entry->Name : bRedo ? TEXT("Redo") : TEXT("Undo"), Ink,
            {Tab.X + 3, Tab.Y + 26, Tab.W - 6, 16}, 10, .5f, TEXT("Medium"));
    }

    if (BuildMenu != ECityBuildMenu::None)
    {
        const FHUDRect Tray = Layout.TrayPanel(BuildMenu, Grid);
        const float FooterY = Tray.Y + Tray.H - FHUDLayout::CatalogFooterHeight;
        Card(Tray);
        Box({Tray.X + 1, FooterY, Tray.W - 2, 1}, Divider);
        const int32 Era = Grid ? int32(Grid->GetEra()) : 2;
        FString Hint;
        int32 HintPriority = 0;
        const auto DrawCatalogTile = [&](FHUDRect Item, ECityTool Icon, const FString& Name,
            const FString& Caption, bool bSelected, bool bLocked, int32 PreviewCell = INDEX_NONE)
        {
            const float Hot = HoverAmount(Item);
            Rounded(Item, FMath::Lerp(bSelected ? Accent : Divider, Gold, Hot));
            Rounded(Item.Inset(bSelected ? 2 : 1), FMath::Lerp(bSelected ? AccentSoft : Surface, Hover, Hot * .64f));
            const FLinearColor Swatch = Color(Tools[int32(Icon)].Swatch);
            const int32 Cell = PreviewCell == INDEX_NONE ? ThumbnailCell(Icon, Era) : PreviewCell;
            const float IconCenterX = Item.X + 24, IconCenterY = Item.Y + Item.H * .5f;
            if (Cell != INDEX_NONE && BuildCatalogArt && BuildCatalogArt->GetResource())
            {
                const FVector2D UV(float(Cell % 8) / 8.f, float(Cell / 8) / 8.f);
                FCanvasTileItem Tile({IconCenterX - 22, IconCenterY - 22}, BuildCatalogArt->GetResource(), {44, 44},
                    UV, UV + FVector2D(.125, .125), FLinearColor(1, 1, 1, bLocked ? .51f : 1.f));
                Tile.BlendMode = SE_BLEND_Translucent;
                Canvas->DrawItem(Tile);
            }
            else
            {
                Disc({IconCenterX, IconCenterY}, 14.0f, FMath::Lerp(Panel, Swatch, .37f));
                DrawGlyph(Icon, IconCenterX - 8, IconCenterY - 8, Swatch);
            }
            FitLabel(Name, bSelected ? Accent : Text, Item.X + 49, Item.Y + 8, Item.W - 55, 1.01f);
            FitLabel(Caption, bLocked ? Warm : Quiet, Item.X + 49, Item.Y + 26, Item.W - 55, .83f);
        };
        if (BuildMenu == ECityBuildMenu::Architecture && Grid)
        {
            const auto Styles = FCityGrid::ArchitectureStyles();
            Hint = TEXT("Applies to new lots. Use Paint style for an existing neighborhood.");
            for (int32 Index = 0; Index < Styles.Num(); ++Index)
            {
                const auto& Style = Styles[Index];
                const FHUDRect Item = Layout.TrayItem(Index, Styles.Num());
                const auto Choice = ECityArchitecture(Index);
                const bool bSelected = Grid->GetArchitecture() == Choice;
                const bool bLocked = !Grid->IsArchitectureUnlocked(Choice);
                const TCHAR* UnlockEra = FCityGrid::EraName(Style.UnlockEra);
                const FString Caption = bSelected ? FString(TEXT("Selected"))
                    : bLocked ? FString::Printf(TEXT("Locked · %s"), UnlockEra)
                    : Index == 0 ? FString(TEXT("Current era")) : FString(UnlockEra);
                const int32 Preview = Index == 0 ? ThumbnailCell(ECityTool::Residential, Era) : FirstArchitectureThumbnail + Index - 1;
                DrawCatalogTile(Item, ECityTool::VillageCottage, Style.Name, Caption, bSelected, bLocked, Preview);
                if (Item.Contains(Mouse)) Hint = Style.Description;
            }
        }
        else if (BuildMenu == ECityBuildMenu::Civic)
        {
            const auto Categories = AvailableCivicCategories(Grid);
            for (int32 Index = 0; Index < Categories.Num(); ++Index)
            {
                const FCivicCategory& Category = *Categories[Index];
                const auto Buildings = AvailableCivicBuildings(Category, Grid);
                const FHUDRect Item = Layout.TrayItem(Index, Categories.Num());
                const ECityTool Art = Buildings.IsEmpty() ? ECityTool::Park : Buildings[0]->PlacementTool.Get(ECityTool::Park);
                DrawCatalogTile(Item, Art, Category.Name,
                    FString::Printf(TEXT("%d %s  ›"), Buildings.Num(), Buildings.Num() == 1 ? TEXT("option") : TEXT("options")), false, false);
                if (Item.Contains(Mouse) && !Buildings.IsEmpty()) Hint = Buildings[0]->Description;
            }
        }
        else if (const FCivicCategory* Category = CivicCategory(BuildMenu); Category && !AvailableCivicBuildings(*Category, Grid).IsEmpty())
        {
            const auto Buildings = AvailableCivicBuildings(*Category, Grid);
            CivicItem = FMath::Clamp(CivicItem, 0, Buildings.Num() - 1);
            for (int32 Index = 0; Index < Buildings.Num(); ++Index)
            {
                const FCivicBuilding& Building = *Buildings[Index];
                const FHUDRect Item = Layout.TrayItem(Index, Buildings.Num());
                const ECityTool Placement = Building.PlacementTool.Get(ECityTool::Park);
                const FCityCivicSpec* Spec = Building.PlacementTool ? FCityGrid::CivicSpec(Placement) : nullptr;
                const bool bLocked = Spec && Grid && !Grid->IsCivicUnlocked(Placement);
                const FString Caption = !Building.PlacementTool ? FString(TEXT("Planned"))
                    : bLocked ? FString::Printf(TEXT("Locked  ·  $%d"), Spec->Cost)
                    : Spec ? FString::Printf(TEXT("$%d  ·  $%d/mo"), Spec->Cost, Spec->Upkeep)
                    : FString::Printf(TEXT("$%d"), FCityGrid::Cost(Placement));
                const TCHAR* ListedName = Placement >= ECityTool::VillageCottage && Placement <= ECityTool::VillageFireWatch
                    ? EraToolName(Placement, Grid) : Building.Name;
                DrawCatalogTile(Item, Placement, ListedName, Caption, Index == CivicItem, bLocked);
                const int32 Priority = Item.Contains(Mouse) ? 3 : Index == CivicItem ? 2 : 1;
                if (Priority > HintPriority)
                {
                    HintPriority = Priority;
                    Hint = Building.Description;
                    if (bLocked)
                    {
                        const FCityCivicSpec* Required = FCityGrid::CivicSpec(Spec->RequiredFacility);
                        if (Required)
                            Hint = FString::Printf(TEXT("Requires %d occupied homes and an online %s."), Spec->RequiredHomes, Required->Name);
                    }
                }
            }
        }
        else
        {
            const auto Options = AvailableMenuTools(BuildMenu, Grid);
            const bool bUtilities = BuildMenu == ECityBuildMenu::Utilities;
            const bool bZoneGroup = BuildMenu == ECityBuildMenu::Zoning;
            const TCHAR* GroupNames[] = {TEXT("Housing"), TEXT("Shops"), TEXT("Industry")};
            for (int32 Index = 0; Index < Options.Num(); ++Index)
            {
                const FHUDRect Item = Layout.TrayItem(Index, Options.Num());
                const ECityTool ItemTool = Options[Index];
                const FToolInfo& Info = Tools[int32(ItemTool)];
                const bool bBranch = bZoneGroup || (bUtilities && UtilityMenu(ItemTool) != ECityBuildMenu::None);
                const TCHAR* Name = bZoneGroup ? GroupNames[Index] : bBranch
                    ? ItemTool == ECityTool::Plant ? TEXT("Power") : TEXT("Water")
                    : bVillageEra && ItemTool == ECityTool::Road ? TEXT("Dirt lanes") : EraToolName(ItemTool, Grid);
                const int32 Price = FCityGrid::Cost(ItemTool);
                const FString Caption = bBranch ? FString(TEXT("Open catalog  ›"))
                    : Price > 0 ? FString::Printf(TEXT("$%d%s%s"), Price, *Info.Key ? TEXT("  /  ") : TEXT(""), Info.Key)
                    : *Info.Key ? FString::Printf(TEXT("Free  /  %s"), Info.Key) : FString(TEXT("Free"));
                DrawCatalogTile(Item, ItemTool, Name, Caption, ItemTool == Tool, !bBranch && Grid && Price > Grid->GetCash());
                const int32 Priority = Item.Contains(Mouse) ? 3 : ItemTool == Tool ? 2 : 1;
                if (Priority > HintPriority)
                {
                    HintPriority = Priority;
                    Hint = bBranch ? TEXT("Open this collection to see its build tools.")
                        : Grid && Grid->GetEra() == ECityEra::Industrial && ItemTool == ECityTool::Commercial ? IndustrialShopHint : Info.Hint;
                }
            }
        }
        const bool bSubmenu = BuildMenu != RootMenu(BuildMenu);
        const FHUDRect Close = Layout.TrayClose(Tray);
        const FHUDRect Back = Layout.TrayBack(Tray);
        const bool bArchitecture = BuildMenu == ECityBuildMenu::Architecture;
        const FHUDRect Brush = Layout.StyleBrushButton(Tray);
        const float TextWidth = (bArchitecture ? Brush.X : bSubmenu ? Back.X : Close.X) - Tray.X - 22.0f;
        FitLabel(MenuTitle(BuildMenu), Accent, Tray.X + 10, FooterY + 2, TextWidth, 1.02f);
        Button(Close, TEXT("×"), false, 1.12f);
        if (bSubmenu) Button(Back, TEXT("Back"));
        if (bArchitecture) Button(Brush, TEXT("Paint style"), true);
        FitLabel(Hint, Quiet, Tray.X + 10, FooterY + 17, TextWidth, .87f);
    }

    const ECityOverlay Overlay = Board ? Board->GetOverlay() : ECityOverlay::None;
    const FHUDRect LayersButton = Layout.LayersButton();
    if (bLayersOpen || HoverAmount(LayersButton) > 0) Rounded(LayersButton, Hover);
    SetType(TEXT("Map layers"), Text, {LayersButton.X + 3, LayersButton.Y, LayersButton.W - 18, LayersButton.H}, 10, .5f);
    const float ArrowX = LayersButton.X + LayersButton.W - 10;
    const float ArrowY = LayersButton.Y + LayersButton.H * .5f;
    const float ArrowSlope = bLayersOpen ? -2.5f : 2.5f;
    DrawLine(ArrowX - 3, ArrowY - ArrowSlope * .5f, ArrowX, ArrowY + ArrowSlope, Text, 1.2f);
    DrawLine(ArrowX, ArrowY + ArrowSlope, ArrowX + 3, ArrowY - ArrowSlope * .5f, Text, 1.2f);
    if (bLayersOpen)
    {
        const FHUDRect LayerChoices = Layout.LayerChoices;
        Card(LayerChoices);
        constexpr ECityOverlay VillageLayers[] = {ECityOverlay::None, ECityOverlay::Water, ECityOverlay::LandValue};
        const int32 LayersCount = bVillageEra ? UE_ARRAY_COUNT(VillageLayers) : UE_ARRAY_COUNT(LayerNames);
        for (int32 Index = 0; Index < LayersCount; ++Index)
        {
            const ECityOverlay Item = bVillageEra ? VillageLayers[Index] : ECityOverlay(Index);
            Button(Layout.Layer(Index, LayersCount), LayerNames[static_cast<int32>(Item)], Item == Overlay, .82f);
        }
        if (Overlay == ECityOverlay::LandValue || Overlay == ECityOverlay::Pollution || Overlay == ECityOverlay::Traffic || Overlay == ECityOverlay::Waste)
        {
            const bool bTraffic = Overlay == ECityOverlay::Traffic;
            DrawText(bTraffic ? TEXT("Clear") : TEXT("Low"), Quiet, LayerChoices.X + 11, LayerChoices.Y + 31, Font, 0.89f);
            for (int32 Band = 0; Band < 5; ++Band)
            {
                Box({LayerChoices.X + 60 + Band * 44.0f, LayerChoices.Y + 37, 41, 6}, ACityBoard::AnalysisColor(Overlay, Band));
            }
            RightLabel(bTraffic ? TEXT("Stopped") : Overlay == ECityOverlay::Waste ? TEXT("Piled up") : TEXT("High"),
                Quiet, LayerChoices.X + LayerChoices.W - 11, LayerChoices.Y + 31, 0.89f);
        }
        else
        {
            const TCHAR* Legend = Overlay == ECityOverlay::Water ? TEXT("Blue flowing   /   Purple disconnected")
                : Overlay == ECityOverlay::Power ? TEXT("Cyan live   /   Amber disconnected")
                : bVillageEra ? TEXT("V water   /   L land value") : TEXT("P power   V water   L land   J pollution   T traffic   G waste");
            FitLabel(Legend, Quiet, LayerChoices.X + 11, LayerChoices.Y + 31, LayerChoices.W - 22, 0.91f);
        }
    }

    if (Advisor != ECityAdvisor::None && Grid)
    {
        const FHUDRect Sheet = Layout.AdvisorPanel(Advisor);
        const int32 ActiveTab = static_cast<int32>(Advisor) - 1;
        Card(Sheet);
        Header(Sheet, 37);
        DrawText(AdvisorTitles[ActiveTab], Panel, Sheet.X + 12, Sheet.Y + 9, Font, 1.28f);
        if (Advisor == ECityAdvisor::Treasury)
        {
            const float MeterX = Sheet.X + 98;
            const float MeterWidth = Layout.AdvisorClose().X - MeterX - 9;
            if (const TOptional<float> Happiness = Grid->GetResidentHappinessAverage(); Happiness)
            {
                const bool bRecent = RecentHappinessChange && FPlatformTime::Seconds() - HappinessChangedAt < 5.0
                    && HappinessChangeMonth == Grid->GetMonth() && HappinessChangeMap == Board->GetMapGeneration();
                const float Delta = bRecent ? *RecentHappinessChange : 0.0f;
                const FString Change = !bRecent ? FString()
                    : FMath::Abs(Delta) < 0.05f ? FString(TEXT("  steady")) : FString::Printf(TEXT("  %+.1f"), Delta);
                FitLabel(FString::Printf(TEXT("Resident happiness  %.1f/100%s"), *Happiness, *Change),
                    Delta < -0.05f ? Gold : AccentSoft, MeterX, Sheet.Y + 7, MeterWidth, 0.94f);
                Box({MeterX, Sheet.Y + 27, MeterWidth, 4}, Accent);
                Box({MeterX, Sheet.Y + 27, MeterWidth * (*Happiness / 100.0f), 4}, *Happiness >= 65.0f ? AccentSoft : Gold);
            }
            else
            {
                FitLabel(TEXT("Resident happiness  /  Awaiting occupied homes"), AccentSoft,
                    MeterX, Sheet.Y + 10, MeterWidth, 0.90f);
            }
        }
        Button(Layout.AdvisorClose(), TEXT("×"), false, 1.20f);
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(AdvisorTabs); ++Index)
        {
            if (Advisor == ECityAdvisor::Treasury)
            {
                const int32 Unread = CityPolitics->NewsSequence - LastReadNews;
                Button(Layout.AdvisorTab(Index), Index == 3 && Unread > 0 ? FString::Printf(TEXT("Inbox (%d)"), Unread)
                    : FString(GovernanceTabs[Index]), Index > 0 && CityHallPage == GovernancePages[Index]);
            }
            else
            {
                Button(Layout.AdvisorTab(Index), AdvisorTabs[Index], ActiveTab == Index);
            }
        }
        Rule(Sheet, Advisor == ECityAdvisor::Treasury ? 73 : 78);
        switch (Advisor)
        {
        case ECityAdvisor::Needs:
        {
            const FString Summary = Service.TrackedLots == 0 ? TEXT("Zone or build a lot to track its services.")
                : !bHasWarning ? TEXT("No service or garbage warnings.")
                : Controller->ServiceTarget.IsSet() ? FString::Printf(TEXT("Focused lot %02d, %02d   /   Click again for next"),
                    Controller->ServiceTarget->X + 1, Controller->ServiceTarget->Y + 1)
                : TEXT("Click a warning to find affected lots.");
            DrawText(Summary, bHasWarning ? Warm : Accent, Sheet.X + 12, Sheet.Y + 91, Font, 0.97f);
            const TCHAR* Labels[] = {TEXT("Road access"), TEXT("Power"), TEXT("Water"), TEXT("Garbage")};
            const TCHAR* Actions[] = {TEXT("Road tool"), TEXT("Power map"), TEXT("Water map"), TEXT("Waste map")};
            static_assert(UE_ARRAY_COUNT(Labels) == static_cast<int32>(ECityService::Count));
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
            {
                const FHUDRect Row = Layout.NeedsRow(Index);
                const int32 Connected = Service.TrackedLots - Missing[Index];
                Rounded(Row, Missing[Index] > 0 ? WarmSoft : Surface);
                const bool bSelected = Controller->SelectedService == static_cast<ECityService>(Index);
                if (Missing[Index] > 0 && (bSelected || Layout.NeedsWarning(Index).Contains(Mouse)))
                {
                    Rounded(Layout.NeedsWarning(Index).Inset(1), bSelected ? AccentSoft : Hover);
                }
                Box({Row.X + 5, Row.Y + 5, 3, 22}, ServiceInks[Index]);
                DrawText(Labels[Index], Text, Row.X + 13, Row.Y + 6, Font);
                const bool bGarbage = Index == static_cast<int32>(ECityService::Garbage);
                const FString Coverage = bGarbage
                    ? (Missing[Index] > 0 ? FString::Printf(TEXT("%d lots  /  %d units  ›"), Missing[Index], Service.GarbageUnits)
                        : FString::Printf(TEXT("%d units"), Service.GarbageUnits))
                    : (Missing[Index] > 0 ? FString::Printf(TEXT("%d missing  ›"), Missing[Index])
                        : FString::Printf(TEXT("%d / %d lots"), Connected, Service.TrackedLots));
                RightLabel(Coverage, Missing[Index] > 0 ? Warm : Quiet,
                    Row.X + Row.W - 71, Row.Y + 7, 0.90f);
                Button(Layout.NeedsAction(Index), Actions[Index], false, 0.77f);
            }
            Button(Layout.HallLink(0, 265), TEXT("Petitions"));
            Button(Layout.HallLink(1, 265), TEXT("Compare waste plans"));
            break;
        }
        case ECityAdvisor::Planning:
        {
            const FIntVector Demand = Grid->GetDemand();
            const int32 Values[] = {Demand.X, Demand.Y, Demand.Z};
            const TCHAR* Names[] = {TEXT("Homes"), TEXT("Shops"), TEXT("Industry")};
            const FLinearColor ZoneInks[] = {Accent, Color({50, 98, 135}), Warm};
            DrawText(TEXT("Demand by zone"), Quiet, Sheet.X + 12, Sheet.Y + 87, Font, 0.92f);
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
            {
                const FHUDRect Stat{Sheet.X + 11 + Index * 109.0f, Sheet.Y + 107, 106, 45};
                Rounded(Stat, Surface);
                DrawText(Names[Index], Quiet, Stat.X + 8, Stat.Y + 5, Font, 0.88f);
                DrawText(FString::FromInt(Values[Index]), ZoneInks[Index], Stat.X + 8, Stat.Y + 20, Font, 1.23f);
            }
            const TCHAR* Tip = Service.MissingServices > 0 ? TEXT("Connect existing lots so they can develop.")
                : Demand.X > 0 || Demand.Y > 0 || Demand.Z > 0 ? TEXT("Zone more land where services are available.")
                : TEXT("Development is keeping up with demand.");
            if (const TOptional<int32> Happiness = Grid->GetResidentHappiness(); Happiness.IsSet())
            {
                DrawText(FString::Printf(TEXT("Resident happiness  %d / 100"), *Happiness), Accent,
                    Sheet.X + 12, Sheet.Y + 155, Font, 0.96f);
            }
            const FCityEmployment& Jobs = Grid->GetEmployment();
            if (Jobs.Jobs > 0 || Jobs.Workforce > 0)
            {
                RightLabel(FString::Printf(TEXT("$%d monthly wages"), Jobs.MonthlyWages), Quiet,
                    Sheet.X + Sheet.W - 12, Sheet.Y + 155, 0.89f);
                FitLabel(FString::Printf(TEXT("%d/%d jobs filled  /  %d seeking  /  %d via transit"),
                    Jobs.Filled, Jobs.Jobs, Jobs.Workforce - Jobs.Filled, Jobs.ReachedByTransit),
                    Text, Sheet.X + 12, Sheet.Y + 178, Sheet.W - 24, 0.88f);
            }
            else DrawText(Tip, Text, Sheet.X + 12, Sheet.Y + 178, Font, 0.88f);
            const FCityHousing& Housing = Grid->GetHousing();
            FitLabel(FString::Printf(TEXT("Vacant  %d (%d affordable)    /    Seeking  %d"), Housing.Vacancies,
                Housing.AffordableVacancies, Housing.Waiting), Housing.Waiting > 0 ? Warm : Accent,
                Sheet.X + 12, Sheet.Y + 202, Sheet.W - 24, 0.9f);
            FitLabel(FString::Printf(TEXT("Avg rent $%d   /   Income $%d   /   Self-built %d"), Housing.AverageRent,
                Housing.AverageIncome, Housing.InformalHouseholds), Quiet, Sheet.X + 12, Sheet.Y + 221, Sheet.W - 24, 0.87f);
            Button(Layout.GrowthAction(), TEXT("Open zoning tools"));
            if (Housing.Focus) Button(Layout.FindHousing(), TEXT("Find housing pressure"), false, 0.88f);
            break;
        }
        case ECityAdvisor::Treasury:
        {
            const FCityPoliticsState& Politics = *CityPolitics;
            const FCityMonthlyReport& Forecast = Grid->GetBudgetForecast();
            const FCityMonthlyReport DraftForecast = Grid->GetDraftForecast();
            const FCityMonthlyReport& Closed = Grid->GetLastBudget();
            const float X = Sheet.X + 12;
            const float Right = Sheet.X + Sheet.W - 13;
            const auto Money = [](int32 Amount)
            {
                return FString::Printf(TEXT("%s$%d"), Amount < 0 ? TEXT("-") : TEXT(""), FMath::Abs(Amount));
            };
            const auto Subtitle = [&](const FString& Label)
            {
                FitLabel(Label, Quiet, X, Sheet.Y + 104, Sheet.W - 24, 0.87f);
            };
            const auto Pages = [&](int32 Page, int32 LastPage, const FString& Middle)
            {
                Button(Layout.PageArrow(false), Page > 0 ? TEXT("‹") : TEXT("·"));
                if (!Middle.IsEmpty()) Button(Layout.PageMiddle(), Middle, false, 0.88f);
                Button(Layout.PageArrow(true), Page < LastPage ? TEXT("›") : TEXT("·"));
            };
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(CityHallTabs); ++Index)
            {
                Button(Layout.CityHallTab(Index), CityHallTabs[Index], CityHallPage == ECityHallPage(Index), 0.80f);
            }

            switch (CityHallPage)
            {
            case ECityHallPage::Budget:
            {
                const float ForecastRight = Sheet.X + 218;
                const bool bClosed = Closed.Month > 0;
                DrawText(TEXT("Monthly operating budget"), Quiet, X, Sheet.Y + 104, Font, 0.84f);
                RightLabel(FString::Printf(TEXT("M%d forecast"), Forecast.Month), Accent, ForecastRight, Sheet.Y + 104, 0.82f);
                RightLabel(bClosed ? FString::Printf(TEXT("M%d actual"), Closed.Month) : FString(TEXT("Awaiting close")),
                    Quiet, Right, Sheet.Y + 104, 0.82f);
                const TCHAR* const Labels[] = {
                    TEXT("Tax revenue"), TEXT("Departments"), TEXT("Ordinances"), TEXT("Neighbor waste"), TEXT("Utility trade"),
                    TEXT("Market weekend cost"), TEXT("Visitor revenue"), TEXT("Operating balance"),
                    TEXT("Construction paid"), TEXT("Event cash posted"), TEXT("Freight cash posted")
                };
                const int32 Planned[] = {Forecast.TaxIncome(), -Forecast.DepartmentCosts, -Forecast.OrdinanceCosts,
                    -Forecast.NeighborCost, -Forecast.UtilityTradeCost, -Forecast.MarketCost, Forecast.VisitorIncome(),
                    Forecast.OperatingBalance(), -Forecast.Construction, Forecast.EventCash, Forecast.FreightCash};
                const int32 Actual[] = {Closed.TaxIncome(), -Closed.DepartmentCosts, -Closed.OrdinanceCosts,
                    -Closed.NeighborCost, -Closed.UtilityTradeCost, -Closed.MarketCost, Closed.VisitorIncome(),
                    Closed.OperatingBalance(), -Closed.Construction, Closed.EventCash, Closed.FreightCash};
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
                {
                    const FHUDRect Row = Layout.PolicyRow(Index, 14.5f, 14);
                    Rounded(Row, Index == 7 ? (Planned[Index] < 0 ? WarmSoft : AccentSoft) : Surface);
                    DrawText(Labels[Index], Text, Row.X + 7, Row.Y, Font, 0.80f);
                    RightLabel(Index == 3 && Forecast.NeighborCost > 0 ? FString::Printf(TEXT("up to %s"), *Money(Planned[Index]))
                        : Money(Planned[Index]), Planned[Index] < 0 ? Warm : Accent, ForecastRight, Row.Y + 1, 0.84f);
                    RightLabel(bClosed ? Money(Actual[Index]) : FString(TEXT("—")), Actual[Index] < 0 ? Warm : Quiet,
                        Right, Row.Y + 1, 0.84f);
                }
                const FString WasteSummary = bClosed
                    ? FString::Printf(TEXT("Waste at close  %d to %d   /   %d local   /   %d neighbor"),
                        Closed.WasteBefore, Closed.WasteAfter, Closed.LocalCollected, Closed.NeighborCollected)
                    : TEXT("The first month close will show collection and remaining waste.");
                FitLabel(WasteSummary, bClosed && Closed.WasteAfter > 0 ? Warm : Quiet, X, Sheet.Y + 284, Sheet.W - 24, 0.87f);
                const FCityMonthlyReport& WeekendReport = Closed.MarketCost > 0 ? Closed : Forecast;
                if (WeekendReport.MarketCost > 0 && !Politics.bBudgetDraft)
                {
                    FitLabel(FString::Printf(TEXT("Market  %d visitors  /  %d shop purchases  /  %d hotel stays"),
                        WeekendReport.MarketVisitors, WeekendReport.VisitorPurchases, WeekendReport.HotelStays),
                        Accent, X, Sheet.Y + 299, Sheet.W - 24, 0.86f);
                }
                const FString CashSummary = bClosed ? FString::Printf(TEXT("Closed with %s"), *Money(Closed.ClosingCash))
                    : FString(TEXT("Next month close"));
                if (Politics.bBudgetDraft) Button(Layout.HallLink(0, 297), TEXT("Review draft"));
                DrawText(CashSummary, Quiet, Politics.bBudgetDraft ? Sheet.X + 178 : X, Sheet.Y + 312, Font, 0.84f);
                const FHUDRect Progress{Sheet.X + 178, Sheet.Y + 316, Sheet.W - 192, 5};
                Box(Progress, Surface);
                Box({Progress.X, Progress.Y, Progress.W * Grid->GetMonthProgress(), Progress.H}, Accent);
                Button(Layout.HallLink(0, 326), TEXT("Adjust taxes"));
                Button(Layout.HallLink(1, 326), TEXT("Fund departments"));
                break;
            }
            case ECityHallPage::Taxes:
            case ECityHallPage::Funding:
            {
                const bool bTax = CityHallPage == ECityHallPage::Taxes;
                const FCityPolicies& Draft = Grid->GetBudgetDraft();
                Subtitle(bTax ? TEXT("Draft tax rates. Rates change after a majority council vote.")
                    : TEXT("Draft departmental funding. Council votes on the whole budget."));
                const int32 Count = bTax ? UE_ARRAY_COUNT(TaxNames) : CityDepartmentCount;
                int32 HoveredDepartment = INDEX_NONE;
                for (int32 Index = 0; Index < Count; ++Index)
                {
                    const FHUDRect Row = Layout.PolicyRow(Index, bTax ? 43.0f : 28.0f, bTax ? 36.0f : 25.0f);
                    const ECityDepartment Department = ECityDepartment(Index);
                    const int32 Value = bTax ? Draft.TaxRates[Index] : Draft.Funding[Index];
                    const int32 Enacted = bTax ? Grid->GetTaxRates()[Index] : Grid->GetFunding(Department);
                    const int32 Minimum = bTax ? FCityGrid::MinTaxRate : FCityGrid::MinFunding;
                    const int32 Maximum = bTax ? FCityGrid::MaxTaxRate : FCityGrid::MaxFunding;
                    if (!bTax && Row.Contains(Mouse)) HoveredDepartment = Index;
                    Rounded(Row, Row.Contains(Mouse) ? Hover : Value != Enacted ? AccentSoft : Surface);
                    DrawText(bTax ? TaxNames[Index] : DepartmentNames[Index], Text, Row.X + 8, Row.Y + (bTax ? 10 : 4),
                        Font, bTax ? 1.03f : 0.94f);
                    RightLabel(Money(bTax ? DraftForecast.Taxes[Index] : Grid->GetDraftDepartmentCost(Department)) + TEXT("/mo"),
                        Quiet, Row.X + Row.W - 113, Row.Y + (bTax ? 11 : 5), 0.85f);
                    Button(Layout.PolicyStep(Row, false), Value > Minimum ? TEXT("−") : TEXT("·"), false, 1.10f);
                    Button(Layout.PolicyStep(Row, true), Value < Maximum ? TEXT("+") : TEXT("·"), false, 1.10f);
                    RightLabel(FString::Printf(TEXT("%d%%"), Value), Accent,
                        Row.X + Row.W - 35, Row.Y + (bTax ? 10 : 4), 0.94f);
                }
                if (bTax)
                {
                    DrawText(FString::Printf(TEXT("Draft tax revenue  %s / month"), *Money(DraftForecast.TaxIncome())),
                        Accent, X, Sheet.Y + 260, Font, 1.02f);
                    DrawText(FString::Printf(TEXT("Typical service-supported rate  %.1f%%"), Grid->GetSupportedTaxRate()),
                        Text, X, Sheet.Y + 283, Font, 0.92f);
                    FitLabel(TEXT("Services and parks help residents tolerate higher taxes."), Quiet, X, Sheet.Y + 303, Sheet.W - 24, 0.89f);
                }
                else
                {
                    FitLabel(HoveredDepartment == INDEX_NONE ? TEXT("Hover over a department to see its effect.")
                        : DepartmentEffects[HoveredDepartment], Quiet, X, Sheet.Y + 315, Sheet.W - 24, 0.90f);
                }
                DrawText(Politics.bBudgetDraft ? TEXT("Changes awaiting a vote") : TEXT("Current policy"), Politics.bBudgetDraft ? Warm : Quiet,
                    X, Sheet.Y + 333, Font, 0.86f);
                Button(Layout.HallLink(1, 326), TEXT("Review in council"), Politics.bBudgetDraft);
                break;
            }
            case ECityHallPage::Laws:
            {
                Subtitle(TEXT("Choose an ordinance for a council vote."));
                for (int32 Index = 0; Index < LawsPerPage; ++Index)
                {
                    const int32 Law = LawPage * LawsPerPage + Index;
                    if (Law >= CityOrdinanceCount) break;
                    const ECityOrdinance Ordinance = ECityOrdinance(Law);
                    const FCityOrdinanceSpec& Spec = FCityGrid::OrdinanceSpec(Ordinance);
                    const bool bActive = Grid->IsOrdinanceActive(Ordinance);
                    const FHUDRect Row = Layout.LawRow(Index);
                    Rounded(Row, bActive ? AccentSoft : Surface);
                    FitLabel(FString::Printf(TEXT("%s  ·  %s$%d/mo"), Spec.Name, Spec.MonthlyCost < 0 ? TEXT("+") : TEXT("−"),
                        FMath::Abs(Spec.MonthlyCost)), Text, Row.X + 8, Row.Y + 4, Row.W - 99, 0.94f);
                    TwoLines(Spec.Effect, Quiet, Row.X + 8, Row.Y + 18, Row.W - 99, 0.80f);
                    Button(Layout.PolicyToggle(Row), bActive ? TEXT("Vote repeal") : TEXT("Vote enact"), bActive, 0.85f);
                }
                Pages(LawPage, PageLimit(CityOrdinanceCount, LawsPerPage),
                    FString::Printf(TEXT("Ordinances  %d / %d"), LawPage + 1, 1 + PageLimit(CityOrdinanceCount, LawsPerPage)));
                break;
            }
            case ECityHallPage::Petitions:
            {
                Subtitle(TEXT("Select a petition to locate an affected lot. Click again for the next."));
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(Petitions); ++Index)
                {
                    const FPetition& Petition = Petitions[Index];
                    const int32 Count = Grid->GetServiceGaps(Petition.Service).Num();
                    const FHUDRect Row = Layout.PolicyRow(Index, 47, 42);
                    const bool bSelected = Controller->SelectedService == Petition.Service && Count > 0;
                    Rounded(Row, FMath::Lerp(bSelected ? AccentSoft : Count > 0 ? WarmSoft : Surface, Hover,
                        Count > 0 ? HoverAmount(Row) : 0.0f));
                    Box({Row.X + 4, Row.Y + 5, 3, Row.H - 10}, Count > 0 ? ServiceInks[static_cast<int32>(Petition.Service)] : Divider);
                    DrawText(Petition.Title, Text, Row.X + 11, Row.Y + 4, Font, 0.98f);
                    FitLabel(Count > 0 ? Petition.Request : TEXT("No active request."), Quiet,
                        Row.X + 11, Row.Y + 23, Row.W - 21, 0.89f);
                    RightLabel(Count > 0 ? FString::Printf(TEXT("%d lots  ›"), Count) : FString(TEXT("Clear")),
                        Count > 0 ? Warm : Accent, Row.X + Row.W - 8, Row.Y + 5, 0.88f);
                }
                if (const TOptional<FIntPoint> Target = Controller->GetServiceTarget(); Target.IsSet())
                {
                    DrawText(FString::Printf(TEXT("Focused lot  %02d, %02d"), Target->X + 1, Target->Y + 1),
                        Accent, X, Sheet.Y + 307, Font, 0.85f);
                }
                Button(Layout.HallLink(0, 326), TEXT("Open mayor's inbox"));
                Button(Layout.HallLink(1, 326), TEXT("Compare waste plans"));
                break;
            }
            case ECityHallPage::Trade:
            {
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(RegionalTabs); ++Index)
                {
                    Button(Layout.RegionalTab(Index), RegionalTabs[Index], RegionalPage == ECityRegionalPage(Index), 0.88f);
                }
                if (RegionalPage == ECityRegionalPage::Power || RegionalPage == ECityRegionalPage::Water)
                {
                    const bool bPower = RegionalPage == ECityRegionalPage::Power;
                    const ECityTradeUtility Utility = bPower ? ECityTradeUtility::Power : ECityTradeUtility::Water;
                    const FCityUtilityTrade& Summary = Grid->GetUtilityTrade(Utility);
                    const ECityTradeMode Mode = Grid->GetTradeMode(Utility);
                    const FHUDRect Link = Layout.RegionalRow(0, 44);
                    Rounded(Link, Summary.Border ? AccentSoft : WarmSoft);
                    DrawText(bPower ? TEXT("Regional power contract") : TEXT("Regional water contract"), Text,
                        Link.X + 8, Link.Y + 4, Font, 1.03f);
                    RightLabel(Summary.Border ? FString(TEXT("Connected")) : FString(TEXT("Needs a border link")),
                        Summary.Border ? Accent : Warm, Link.X + Link.W - 8, Link.Y + 5, 0.84f);
                    FitLabel(bPower ? TEXT("A cable on the map edge links to the regional grid.")
                        : TEXT("A pipe on the map edge links to the regional network."),
                        Quiet, Link.X + 8, Link.Y + 24, Link.W - 16, 0.88f);
                    const FHUDRect Stats = Layout.RegionalRow(1, 46);
                    Rounded(Stats, Surface);
                    DrawText(FString::Printf(TEXT("%d/%d lots served   /   %d local capacity"), Summary.Served, Summary.Demand, Summary.Capacity),
                        Text, Stats.X + 8, Stats.Y + 5, Font, 0.94f);
                    DrawText(FString::Printf(TEXT("Border surplus %d   /   Contract limit %d units"), Summary.BorderSurplus, FCityGrid::UtilityQuota),
                        Quiet, Stats.X + 8, Stats.Y + 24, Font, 0.88f);
                    for (int32 Index = 0; Index < UE_ARRAY_COUNT(TradeModes); ++Index)
                    {
                        const ECityTradeMode Choice = TradeModes[Index];
                        const FString Label = Choice == ECityTradeMode::Off ? FString(TradeModeNames[Index])
                            : FString::Printf(TEXT("%s  $%d/unit"), TradeModeNames[Index], FCityGrid::ContractPrice(Utility, Choice));
                        Button(Layout.DealMode(Index), Label, Mode == Choice, 0.87f);
                    }
                    DrawText(FString::Printf(TEXT("This month  %d bought  /  %d sold"), Summary.Imports, Summary.Exports),
                        Accent, X, Sheet.Y + 274, Font, 0.91f);
                    const int32 Bought = bPower ? Closed.UtilitiesBought.X : Closed.UtilitiesBought.Y;
                    const int32 Sold = bPower ? Closed.UtilitiesSold.X : Closed.UtilitiesSold.Y;
                    FitLabel(Closed.Month > 0 ? FString::Printf(TEXT("Last close  %d bought  /  %d sold"), Bought, Sold)
                        : FString(TEXT("Charges and credits settle with the monthly budget.")), Quiet, X, Sheet.Y + 298, Sheet.W - 24, 0.87f);
                    Button(Layout.HallLink(0, 326), Summary.Border ? TEXT("Locate border link") : bPower ? TEXT("Lay cable") : TEXT("Lay pipe"));
                    Button(Layout.HallLink(1, 326), bPower ? TEXT("Power map") : TEXT("Water map"), Overlay == (bPower ? ECityOverlay::Power : ECityOverlay::Water));
                    break;
                }
                if (RegionalPage == ECityRegionalPage::Goods)
                {
                    const FCityTradeState& Trade = Grid->GetTradeState();
                    const int32 Selection = static_cast<int32>(Grid->GetFreightSelection());
                    const bool bRouteReady = Selection == 0 ? !Grid->GetFreightTerminals().IsEmpty()
                        : Grid->HasFreightRoute(FreightModes[Selection - 1]);
                    const FHUDRect Terminal = Layout.RegionalRow(0, 44);
                    Rounded(Terminal, bRouteReady ? AccentSoft : WarmSoft);
                    DrawText(TEXT("Freight connections"), Text, Terminal.X + 8, Terminal.Y + 4, Font, 1.02f);
                    FString Connections;
                    for (int32 Index = 0; Index < UE_ARRAY_COUNT(FreightModes); ++Index)
                    {
                        if (Index > 0) Connections += TEXT("   /   ");
                        Connections += FString::Printf(TEXT("%s %s"), FreightNames[Index],
                            Grid->HasFreightRoute(FreightModes[Index]) ? TEXT("ready") : TEXT("offline"));
                        const ECityFreightMode Mode = FreightModes[Index];
                        Button(Layout.FreightChoice(Index + 1),
                            FString::Printf(TEXT("%s %d"), FreightNames[Index], FCityGrid::FreightCapacity(Mode)), Selection == Index + 1, 0.88f);
                    }
                    FitLabel(Connections, Quiet, Terminal.X + 8, Terminal.Y + 24, Terminal.W - 16, 0.86f);
                    Button(Layout.FreightChoice(0), TEXT("Automatic"), Selection == 0, 0.88f);
                    for (int32 Index = 0; Index < 2; ++Index)
                    {
                        const bool bInbound = Index == 0;
                        const bool bEnabled = bInbound ? Trade.bImportMaterials : Trade.bExportGoods;
                        const int32 Stock = bInbound ? Trade.Materials : Trade.Goods;
                        const int32 Storage = Grid->GetFreightStorage(bInbound);
                        const FHUDRect Shipment = Layout.FreightShipment(Index);
                        Rounded(Shipment, bEnabled ? AccentSoft : Surface);
                        DrawText(bInbound ? TEXT("Import materials") : TEXT("Export finished goods"), Text,
                            Shipment.X + 8, Shipment.Y + 2, Font, 0.96f);
                        const TCHAR* State = Grid->HasFreightInTransit(bInbound) ? TEXT("In transit")
                            : !bEnabled ? TEXT("Paused") : !bRouteReady ? TEXT("Waiting for link")
                            : bInbound && Stock >= Storage ? TEXT("Stock full")
                            : bInbound && Grid->GetCash() < FCityGrid::MaterialPrice ? TEXT("Waiting for funds")
                            : !bInbound && Stock == 0 ? TEXT("Waiting for goods") : TEXT("Scheduled");
                        const FString Cargo = FString::Printf(TEXT("%d/%d stored  ·  $%d/u  ·  %s"), Stock,
                            Storage, bInbound ? FCityGrid::MaterialPrice : FCityGrid::GoodsPrice, State);
                        FitLabel(Cargo, Quiet, Shipment.X + 8, Shipment.Y + 20, Shipment.W - 94, 0.85f);
                        Button(Layout.PolicyToggle(Shipment), bEnabled ? TEXT("Pause") : TEXT("Enable"), bEnabled, 0.88f);
                    }
                    const FString CargoTotals = FString::Printf(TEXT("This month  %d in  /  %d out  /  %s"),
                        Trade.MaterialsImported, Trade.GoodsExported, *Money(Trade.FreightCash));
                    FitLabel(CargoTotals, Accent, X, Sheet.Y + 293, Sheet.W - 24, 0.88f);
                    FitLabel(FString::Printf(TEXT("Units moved   %d road  /  %d rail  /  %d river"),
                        Trade.FreightByMode.X, Trade.FreightByMode.Y, Trade.FreightByMode.Z),
                        Quiet, X, Sheet.Y + 310, Sheet.W - 24, 0.85f);
                    Button(Layout.HallLink(0, 326), FreightFocus(*Grid) ? TEXT("Locate terminal") : TEXT("Awaiting terminal"), false);
                    Button(Layout.HallLink(1, 326), TEXT("Build rail & river"));
                    break;
                }
                const FHUDRect Backlog = Layout.RegionalRow(0, 44);
                Rounded(Backlog, Service.GarbageUnits > 0 ? WarmSoft : AccentSoft);
                DrawText(TEXT("Current waste backlog"), Text, Backlog.X + 8, Backlog.Y + 4, Font, 1.00f);
                DrawText(FString::Printf(TEXT("%d units stored   /   %d lots with warnings"), Service.GarbageUnits, Service.GarbageLots),
                    Service.GarbageUnits ? Warm : Accent, Backlog.X + 8, Backlog.Y + 23, Font, 0.91f);
                const FHUDRect Local = Layout.RegionalRow(1, 46);
                Rounded(Local, Surface);
                DrawText(TEXT("Local sanitation"), Text, Local.X + 8, Local.Y + 3, Font, 0.96f);
                DrawText(FString::Printf(TEXT("%d units/mo online   /   %s/mo funded upkeep"), Grid->GetLocalWasteCapacity(),
                    *Money(Grid->GetDepartmentCost(ECityDepartment::Sanitation))), Quiet, Local.X + 8, Local.Y + 17, Font, 0.86f);
                const FCityCivicSpec& Transfer = *FCityGrid::CivicSpec(ECityUse::WasteTransfer);
                FitLabel(FString::Printf(TEXT("New station  $%d to build   /   +%d units/mo   /   $%d base upkeep"),
                    Transfer.Cost, Grid->GetWasteFacilityCapacity(ECityUse::WasteTransfer), Transfer.Upkeep),
                    Quiet, Local.X + 8, Local.Y + 31, Local.W - 16, 0.82f);
                const FHUDRect Neighbor = Layout.RegionalRow(2, 61);
                const bool bContract = Grid->HasNeighborWasteContract();
                Rounded(Neighbor, bContract ? AccentSoft : Surface);
                DrawText(TEXT("Neighbor waste collection"), Text, Neighbor.X + 8, Neighbor.Y + 5, Font, 0.96f);
                DrawText(FString::Printf(TEXT("%d units/mo   /   $%d base + $1 per unit"), FCityGrid::NeighborWasteCapacity,
                    FCityGrid::NeighborWasteRetainer), Quiet, Neighbor.X + 8, Neighbor.Y + 26, Font, 0.86f);
                FitLabel(TEXT("Collects remaining waste from road-access lots after local pickup."), Quiet,
                    Neighbor.X + 8, Neighbor.Y + 43, Neighbor.W - 16, 0.82f);
                Button(Layout.PolicyToggle(Neighbor), bContract ? TEXT("Cancel") : TEXT("Sign"), bContract, 0.92f);
                const FString Outcome = Closed.Month > 0 ? FString::Printf(TEXT("Last close  %d local   /   %d neighbor ($%d)   /   %d left"),
                    Closed.LocalCollected, Closed.NeighborCollected, Closed.NeighborCost, Closed.WasteAfter)
                    : TEXT("Charges and remaining waste appear after month close.");
                FitLabel(Outcome, Text, X, Sheet.Y + 301, Sheet.W - 24, 0.87f);
                Button(Layout.HallLink(0, 326), TEXT("Sanitation funding"));
                Button(Layout.HallLink(1, 326), TEXT("Build sanitation"));
                break;
            }
            case ECityHallPage::Council:
            {
                Subtitle(TEXT("Five council seats. Three votes pass a budget or ordinance."));
                const FHUDRect Review = Layout.PolicyRow(0, 28, 60);
                Rounded(Review, Politics.bBudgetDraft ? WarmSoft : Surface);
                DrawText(Politics.bBudgetDraft ? TEXT("Budget draft awaiting vote") : TEXT("Current budget"), Text,
                    Review.X + 8, Review.Y + 5, Font, 1.08f);
                const FString Comparison = Politics.bBudgetDraft
                    ? FString::Printf(TEXT("Monthly balance  %s enacted  /  %s proposed"), *Money(Forecast.OperatingBalance()), *Money(DraftForecast.OperatingBalance()))
                    : FString::Printf(TEXT("Projected monthly balance  %s"), *Money(Forecast.OperatingBalance()));
                FitLabel(Comparison, Accent, Review.X + 8, Review.Y + 26, Review.W - 16, 0.91f);
                const FIntVector Rates = Grid->GetBudgetDraft().TaxRates;
                FitLabel(FString::Printf(TEXT("Tax rates  %d%% homes  ·  %d%% shops  ·  %d%% industry"), Rates.X, Rates.Y, Rates.Z),
                    Quiet, Review.X + 8, Review.Y + 43, Review.W - 16, 0.87f);
                Button(Layout.HallLink(0, 188), TEXT("Budget minutes"), !bCouncilLaw);
                Button(Layout.HallLink(1, 188), TEXT("Ordinance minutes"), bCouncilLaw);
                const FCityVoteRecord& Vote = bCouncilLaw ? Politics.LastLawVote : Politics.LastBudgetVote;
                if (Vote.Kind != uint8(ECityVoteKind::None))
                {
                    const int32 Yes = FCityGrid::CouncilYesCount(Vote.YesMask);
                    const bool bPassed = Yes > CityCouncilSeats / 2;
                    const TCHAR* Subject = bCouncilLaw ? FCityGrid::OrdinanceSpec(ECityOrdinance(Vote.Law)).Name : TEXT("Budget");
                    FitLabel(FString::Printf(TEXT("%s  ·  %s %d–%d  ·  M%d"), Subject, bPassed ? TEXT("Passed") : TEXT("Declined"),
                        Yes, CityCouncilSeats - Yes, Vote.Month), bPassed ? Accent : Warm, X, Sheet.Y + 219, Sheet.W - 24, 0.98f);
                    for (int32 Seat = 0; Seat < CityCouncilSeats; ++Seat)
                    {
                        const FHUDRect Ballot{X, Sheet.Y + 240 + Seat * 16.0f, Sheet.W - 24, 15};
                        const bool bYes = (Vote.YesMask & (1u << Seat)) != 0;
                        Box(Ballot, Surface);
                        DrawText(CityCouncilSeatName(Seat), Text, Ballot.X + 5, Ballot.Y, Font, 0.83f);
                        RightLabel(bYes ? FString(TEXT("Yes")) : FString(TEXT("No")), bYes ? Accent : Warm,
                            Ballot.X + Ballot.W - 5, Ballot.Y, 0.83f);
                    }
                }
                else
                {
                    TwoLines(bCouncilLaw ? TEXT("Choose a law from the catalog. Each council seat weighs its effects.")
                        : TEXT("Edit the Taxes and Funding pages to draft a budget. The council votes on those changes together."),
                        Quiet, X, Sheet.Y + 233, Sheet.W - 24, 0.96f);
                }
                Button(Layout.HallLink(0, 326), Politics.bBudgetDraft ? TEXT("Hold budget vote") : TEXT("Edit taxes"), Politics.bBudgetDraft);
                Button(Layout.HallLink(1, 326), Politics.bBudgetDraft ? TEXT("Discard draft") : TEXT("Edit funding"));
                break;
            }
            case ECityHallPage::Elections:
            {
                const FCityElectionPoll Poll = Grid->GetElectionPoll();
                const FCityElectionResult& Outcome = Politics.LastElection;
                const TCHAR* OutcomeLabel = Outcome.Won() ? TEXT("Re-elected") : TEXT("Opposition majority");
                Subtitle(Outcome.Voters > 0 ? FString::Printf(TEXT("M%d  %s  %d/%d votes  ·  Promises %d kept, %d broken"),
                    Outcome.Month, OutcomeLabel, Outcome.ForMayor, Outcome.Voters, Outcome.Kept, Outcome.Broken)
                    : FString(TEXT("Residents vote after the month closes.")));
                const FHUDRect PollCard = Layout.PolicyRow(0, 28, 64);
                Rounded(PollCard, Poll.Support >= 50.0f ? AccentSoft : Surface);
                DrawText(FString::Printf(TEXT("Election in M%d"), Politics.NextElection), Text, PollCard.X + 7, PollCard.Y + 5, Font, 1.05f);
                RightLabel(Poll.Electorate > 0 ? FString::Printf(TEXT("%.0f%% support"), Poll.Support) : FString(TEXT("Awaiting residents")),
                    Poll.Support >= 50.0f ? Accent : Warm, PollCard.X + PollCard.W - 7, PollCard.Y + 6, 0.98f);
                FitLabel(FString::Printf(TEXT("Happiness %+.1f   /   Taxes %+.1f   /   Services %+.1f"),
                    Poll.Happiness, Poll.Tax, Poll.Services), Text, PollCard.X + 7, PollCard.Y + 27, PollCard.W - 14, 0.86f);
                FitLabel(FString::Printf(TEXT("Promises %+.1f   /   Trust %+.1f   /   %d eligible voters"),
                    Poll.Promises, Poll.Trust, Poll.Electorate), Text, PollCard.X + 7, PollCard.Y + 44, PollCard.W - 14, 0.86f);
                DrawText(FString::Printf(TEXT("Campaign promises  %d / 2"), Politics.Pledges.Num()), Quiet, X, Sheet.Y + 188, Font, 0.9f);
                RightLabel(int64(Grid->GetMonth()) + 1 >= Politics.NextElection ? FString(TEXT("Pledges closed"))
                    : FString(TEXT("Reviewed at each month close")), Quiet, Right, Sheet.Y + 188, 0.78f);
                for (int32 Index = 0; Index < PromisesPerPage; ++Index)
                {
                    const int32 Promise = PromisePage * PromisesPerPage + Index;
                    if (Promise >= CityPromiseCount) break;
                    const FCityPromiseSpec& Spec = CityPromiseSpec(ECityPromise(Promise));
                    const FCityPledge* Pledge = Politics.Pledges.FindByPredicate([Promise](const FCityPledge& Choice) { return Choice.Promise == Promise; });
                    const FHUDRect Row = Layout.PromiseRow(Index);
                    Rounded(Row, FMath::Lerp(Pledge ? AccentSoft : Surface, Hover, HoverAmount(Row)));
                    FitLabel(Spec.Name, Text, Row.X + 7, Row.Y + 2, Row.W - 102, 0.96f);
                    FitLabel(Spec.Requirement, Quiet, Row.X + 7, Row.Y + 18, Row.W - 14, 0.82f);
                    const FString PledgeStatus = Pledge ? (Pledge->ClosesReviewed > 0
                        ? FString::Printf(TEXT("%d / %d closes"), Pledge->ClosesKept, Pledge->ClosesReviewed)
                        : FString(TEXT("Pledged"))) : FString(TEXT("Pledge ›"));
                    RightLabel(PledgeStatus, Pledge && !Grid->IsPromiseMet(ECityPromise(Promise)) ? Warm : Accent,
                        Row.X + Row.W - 7, Row.Y + 4, 0.86f);
                }
                Pages(PromisePage, PageLimit(CityPromiseCount, PromisesPerPage),
                    FString::Printf(TEXT("Promises  %d / %d"), PromisePage + 1, PageLimit(CityPromiseCount, PromisesPerPage) + 1));
                break;
            }
            case ECityHallPage::Inbox:
            {
                Button(Layout.InboxMode(), bShowNewsHistory ? TEXT("Open requests") : TEXT("Activity"), false, 0.85f);
                if (bShowNewsHistory)
                {
                    DrawText(TEXT("City news and decisions"), Quiet, X, Sheet.Y + 110, Font, 0.96f);
                    const int32 Page = FMath::Clamp(NewsPage, 0, PageLimit(Politics.News.Num(), NewsPerPage));
                    for (int32 Index = 0; Index < NewsPerPage; ++Index)
                    {
                        const int32 Entry = Politics.News.Num() - 1 - (Page * NewsPerPage + Index);
                        if (Entry < 0) break;
                        const FCityNewsItem& News = Politics.News[Entry];
                        const FHUDRect Row{X, Sheet.Y + 136 + Index * 46.0f, Sheet.W - 24, 43};
                        Rounded(Row, Surface);
                        FitLabel(News.Title, Text, Row.X + 7, Row.Y + 2, Row.W - 58, 0.94f);
                        RightLabel(FString::Printf(TEXT("M%d"), News.Month), Quiet, Row.X + Row.W - 6, Row.Y + 2, 0.80f);
                        TwoLines(News.Detail, Quiet, Row.X + 7, Row.Y + 16, Row.W - 14, 0.80f);
                    }
                    Pages(Page, PageLimit(Politics.News.Num(), NewsPerPage), FString::Printf(TEXT("Activity  %d"), Page + 1));
                }
                else if (!Politics.Agenda.IsEmpty())
                {
                    const int32 Entry = FMath::Clamp(InboxIndex, 0, Politics.Agenda.Num() - 1);
                    const FCityAgendaItem& Item = Politics.Agenda[Entry];
                    const FCityAgendaSpec& Spec = CityAgendaCatalog()[Item.Card];
                    DrawText(FString::Printf(TEXT("%s %d/%d  ·  Reply by end of M%d"), Spec.bPetition ? TEXT("Petition") : TEXT("Event"),
                        Entry + 1, Politics.Agenda.Num(), Item.Deadline), Warm, X, Sheet.Y + 110, Font, 0.89f);
                    FitLabel(Spec.Title, Text, X, Sheet.Y + 133, Sheet.W - 24, 1.20f);
                    TwoLines(Spec.Detail, Quiet, X, Sheet.Y + 152, Sheet.W - 24, 0.87f);
                    if (FCityGrid::Contains(Item.Lot))
                    {
                        Button(Layout.InboxLocate(), FString::Printf(TEXT("Locate lot %02d, %02d"), Item.Lot.X + 1, Item.Lot.Y + 1), false, 0.84f);
                    }
                    for (int32 Index = 0; Index < 2; ++Index)
                    {
                        const FCityAgendaChoice& Choice = Spec.Choices[Index];
                        const FHUDRect Option = Layout.InboxChoice(Index);
                        const bool bAvailable = Grid->CanChooseAgenda(Item.Card, Index);
                        Rounded(Option, bAvailable ? FMath::Lerp(AccentSoft, Hover, HoverAmount(Option)) : Surface);
                        FitLabel(Choice.Label, bAvailable ? Accent : Quiet, Option.X + 7, Option.Y + 4, Option.W - 15, 1.01f);
                        const FString Detail = bAvailable ? FString(Choice.Summary)
                            : Choice.Cost > Grid->GetCash() && Choice.Cost > 0 ? FString(TEXT("Treasury funds required"))
                            : Choice.Law != ECityOrdinance::Count ? FString(TEXT("The ordinance is already active"))
                            : FString(TEXT("Wait for an existing program to finish"));
                        TwoLines(Detail, Quiet, Option.X + 7, Option.Y + 21, Option.W - 15, 0.85f);
                    }
                    Pages(Entry, Politics.Agenda.Num() - 1, Spec.bPetition ? TEXT("Decline petition") : TEXT("Decline offer"));
                }
                else
                {
                    DrawText(TEXT("Open requests"), Quiet, X, Sheet.Y + 110, Font, 0.96f);
                    DrawText(TEXT("The desk is clear."), Text, X, Sheet.Y + 153, Font, 1.18f);
                    DrawText(TEXT("New petitions and offers arrive as months close."), Quiet, X, Sheet.Y + 177, Font, 0.92f);
                }
                break;
            }
            }
            break;
        }
        case ECityAdvisor::Transport:
        {
            const FCityTransitStats Transit = Mobility ? Mobility->GetTransitStats() : FCityTransitStats();
            const int32 Avoided = Transit.BusTrips + Transit.RailTrips;
            const FHUDRect VehicleCount{Sheet.X + 11, Sheet.Y + 91, Sheet.W - 22, 30};
            const FHUDRect FootCount{VehicleCount.X, VehicleCount.Y + 35, VehicleCount.W, VehicleCount.H};
            Rounded(VehicleCount, Surface);
            Rounded(FootCount, Surface);
            DrawText(FString::Printf(TEXT("Cars on the road  %d"), Mobility ? Mobility->NumCars() : 0),
                Text, VehicleCount.X + 9, VehicleCount.Y + 5, Font);
            RightLabel(FString::Printf(TEXT("%d trips  /  %d vans"), Transit.CarsStarted, Mobility ? Mobility->NumDeliveryVans() : 0),
                Quiet, VehicleCount.X + VehicleCount.W - 9, VehicleCount.Y + 7);
            DrawText(FString::Printf(TEXT("%d car trips avoided"), Avoided), Accent, FootCount.X + 9, FootCount.Y + 5, Font);
            RightLabel(FString::Printf(TEXT("%d bus  /  %d train"), Transit.BusTrips, Transit.RailTrips), Quiet,
                FootCount.X + FootCount.W - 9, FootCount.Y + 7);
            FitLabel(FString::Printf(TEXT("%d waiting  /  %d aboard  /  %d bus lines  /  %d rail lines"),
                Transit.Waiting, Transit.Onboard, Transit.BusLines, Transit.RailLines), Quiet, Sheet.X + 12, Sheet.Y + 166, Sheet.W - 24, 0.88f);
            Button(Layout.TransitAction(0), Grid && Grid->IsTransitOpen() ? TEXT("Suspend trips") : TEXT("Resume trips"), false, 0.82f);
            Button(Layout.TransitAction(1), TEXT("Traffic map"), Overlay == ECityOverlay::Traffic, 0.82f);
            Button(Layout.TransitAction(2), TEXT("Transit tools"), false, 0.82f);
            break;
        }
        case ECityAdvisor::None:
            break;
        }
    }
    if (Board && Advisor == ECityAdvisor::None && BuildMenu == ECityBuildMenu::None
        && Tool == ECityTool::Inspect && Controller->HasPinnedCell() && (!bCampaign || !bEraPanelOpen))
    {
        const FHUDRect Sheet = Layout.Inspector;
        const float AX = Sheet.X, AW = Sheet.W, Y = Sheet.Y;
        Card(Sheet);
        DrawText(Controller->HasPinnedCell() ? TEXT("Pinned lot") : TEXT("Lot inspector"), Accent, AX + 11, Y + 7, Font, 1.15f);
        const TOptional<FIntPoint> Position = Controller->GetInspectedCell();
        if (!Position.IsSet())
        {
            DrawText(TEXT("Move the pointer over a tile to read its conditions."), Quiet, AX + 11, Y + 37, Font);
        }
        else if (const FCityCell* Cell = Board->GetGrid().Find(*Position))
        {
            const FString LotStatus = TileStatus(*Board, *Position, *Cell);
            FString Heading = LotStatus;
            FString Details;
            LotStatus.Split(TEXT(" | "), &Heading, &Details);
            DrawText(FString::Printf(TEXT("%02d, %02d"), Position->X + 1, Position->Y + 1), Quiet, AX + AW - 57, Y + 8, Font);
            if (Cell->Architecture != ECityArchitecture::RegionalMix && Cell->Development == ECityDevelopment::Local)
            {
                RightLabel(FCityGrid::ArchitectureStyles()[int32(Cell->Architecture)].Name,
                    Accent, AX + AW - 67, Y + 8, .88f);
            }
            DrawText(Heading, Text, AX + 11, Y + 27, Font, 1.1f);
            FitLabel(Details, Quiet, AX + 11, Y + 45, AW - 22, 1.0f);
            if (FCityGrid::IsTourismSite(Cell->Use))
            {
                Rule(Sheet, 67);
                const FCityMarketWeekend& Weekend = Grid->GetMarketWeekend();
                if (Cell->Use == ECityUse::Hotel)
                {
                    const int32 Stays = Weekend.Hotel == *Position ? Weekend.Stays : 0;
                    DrawText(FString::Printf(TEXT("Rooms booked  %d / %d"), Stays, FCityGrid::HotelRooms),
                        Accent, AX + 11, Y + 76, Font);
                    FitLabel(TEXT("Guests check in after visiting the market and shops."),
                        Quiet, AX + 11, Y + 106, AW - 22, 0.9f);
                    FitLabel(FString::Printf(TEXT("$%d city tax per overnight stay"), FCityGrid::HotelTaxPerGuest),
                        Text, AX + 11, Y + 134, AW - 22, 0.9f);
                }
                else
                {
                    const bool bThisVenue = Weekend.Venue == *Position && Weekend.Month > 0;
                    const bool bActive = bThisVenue && Weekend.Month == Grid->GetMonth();
                    const FCityMonthlyReport& Previous = Grid->GetLastBudget();
                    const FString Phase = bActive ? FString(TEXT("Market weekend underway"))
                        : bThisVenue ? FString::Printf(TEXT("Booked for month %d"), Weekend.Month)
                        : Previous.MarketCost > 0 ? FString(TEXT("Weekend closed. See City Hall budget.")) : FString(TEXT("Schedule a market weekend"));
                    DrawText(Phase, Accent, AX + 11, Y + 75, Font, 0.97f);
                    FitLabel(FString::Printf(TEXT("$%d hosting cost   /   Up to %d visitors"), FCityGrid::WeekendCost, FCityGrid::WeekendLimit),
                        Text, AX + 11, Y + 99, AW - 22, 0.90f);
                    if (bThisVenue)
                    {
                        FitLabel(FString::Printf(TEXT("%d arrived   /   %d purchases   /   %d stays"), Weekend.Visitors, Weekend.Purchases, Weekend.Stays),
                            Accent, AX + 11, Y + 125, AW - 22, 0.91f);
                        FitLabel(FString::Printf(TEXT("%d visitor cars   /   %d visitors walking"),
                            Mobility ? Mobility->NumVisitorCars() : 0, Mobility ? Mobility->NumVisitorWalkers() : 0),
                            Quiet, AX + 11, Y + 151, AW - 22, 0.90f);
                    }
                    else
                    {
                        FIntPoint Gate;
                        const bool bGateway = Grid->FindVisitorGateway(*Position, Gate);
                        FitLabel(bGateway ? TEXT("Visitors take the road from the map edge.") : TEXT("Needs a serviced road link to the map edge."),
                            bGateway ? Quiet : Warm, AX + 11, Y + 126, AW - 22, 0.91f);
                        if (Grid->CanScheduleWeekend(*Position)) Button(Layout.WeekendBooking(), TEXT("Book next month's weekend"));
                    }
                }
            }
            else if (const FCityCivicSpec* Spec = FCityGrid::CivicSpec(Cell->Use))
            {
                Rule(Sheet, 67);
                const bool bOnline = Cell->IsCivicOnline();
                DrawText(Spec->Effect, Accent, AX + 11, Y + 75, Font);
                DrawText(FString::Printf(TEXT("%d-tile range   /   $%d monthly upkeep"), Spec->Radius, Spec->Upkeep),
                    Text, AX + 11, Y + 96, Font);
                DrawText(bOnline ? TEXT("Teal outline shows active service.")
                    : TEXT("Amber outline shows potential service."), bOnline ? Accent : Warm, AX + 11, Y + 121, Font, 0.94f);
                if (Spec->WasteCapacity > 0)
                {
                    DrawText(FString::Printf(TEXT("Last month %d handled   /   %d units/mo funded"), Cell->WasteHandled,
                        Grid->GetWasteFacilityCapacity(Cell->Use)),
                        Text, AX + 11, Y + 146, Font, 0.93f);
                    DrawText(bOnline ? TEXT("Collects monthly on connected roads within range.")
                        : TEXT("Needs completed construction, roads, power, and water."), Quiet, AX + 11, Y + 168, Font, 0.86f);
                }
                else
                {
                    DrawText(bOnline ? TEXT("Nearby homes receive a happiness boost.")
                        : TEXT("Needs completed construction, roads, power, and water."), Quiet, AX + 11, Y + 146, Font, 0.86f);
                }
            }
            else if (FCityGrid::FreightModeFor(Cell->Use))
            {
                Rule(Sheet, 67);
                const FCityTradeState& Trade = Grid->GetTradeState();
                DrawText(FString::Printf(TEXT("Materials stored  %d / %d"), Trade.Materials, Grid->GetFreightStorage(true)),
                    Accent, AX + 11, Y + 76, Font, 0.95f);
                DrawText(FString::Printf(TEXT("Finished goods stored  %d / %d"), Trade.Goods, Grid->GetFreightStorage(false)),
                    Accent, AX + 11, Y + 100, Font, 0.95f);
                DrawText(FString::Printf(TEXT("Base upkeep  $%d/month"), FCityGrid::TerminalUpkeep(Cell->Use)),
                    Quiet, AX + 11, Y + 128, Font, 0.90f);
            }
            else if (Cell->IsOffice())
            {
                Rule(Sheet, 67);
                DrawText(TEXT("Office workplace"), Quiet, AX + 11, Y + 75, Font, 0.94f);
                DrawText(FString::Printf(TEXT("Jobs filled  %d / %d"), Cell->Workers, Cell->JobCapacity()),
                    Accent, AX + 11, Y + 99, Font);
                DrawText(FString::Printf(TEXT("Monthly payroll  $%d"), Cell->Wages), Text, AX + 11, Y + 123, Font, 0.95f);
                FitLabel(TEXT("Staff shop nearby during the workday."), Quiet, AX + 11, Y + 151, AW - 22, 0.90f);
            }
            else if (Cell->GoodsCapacity() > 0)
            {
                Rule(Sheet, 67);
                const bool bFactory = Cell->Use == ECityUse::Industrial;
                const bool bBranded = Cell->Development != ECityDevelopment::Local;
                const TCHAR* Business = bFactory ? (bBranded ? TEXT("Branded food manufacturer") : TEXT("Independent manufacturer"))
                    : (bBranded ? TEXT("Grocery chain") : TEXT("Independent retailer"));
                DrawText(Business, Quiet, AX + 11, Y + 75, Font, 0.94f);
                DrawText(FString::Printf(TEXT("%s  %d / %d"), bFactory ? TEXT("Goods in storage") : TEXT("Shelf stock"),
                    Cell->GoodsStock, Cell->GoodsCapacity()), Accent, AX + 11, Y + 99, Font);
                DrawText(FString::Printf(TEXT("%s last month  %d"), bFactory ? TEXT("Produced") : TEXT("Sold"),
                    Cell->LastGoodsMoved), Text, AX + 11, Y + 123, Font, 0.95f);
                if (!bFactory && Cell->VisitorSales > 0)
                {
                    RightLabel(FString::Printf(TEXT("%d visitor purchases"), Cell->VisitorSales), Accent, AX + AW - 11, Y + 123, 0.87f);
                }
                FitLabel(FString::Printf(TEXT("Staff  %d / %d   /   $%d monthly payroll"),
                    Cell->Workers, Cell->JobCapacity(), Cell->Wages),
                    Cell->Workers < Cell->JobCapacity() ? Warm : Accent, AX + 11, Y + 151, AW - 22, 0.92f);
                if (Cell->WasteTotal() > 0)
                {
                    DrawText(FString::Printf(TEXT("Waste  %d garbage  /  %d recyclable"), Cell->Trash, Cell->Recyclables),
                        Cell->WasteTotal() >= FCityGrid::WasteWarningThreshold ? Warm : Quiet, AX + 11, Y + 177, Font, 0.91f);
                }
            }
            else
            {
                const float Scores[] = {Cell->LandValue, Cell->Pollution, Cell->ParkBenefit};
                const float Maxima[] = {100.0f, 100.0f, 45.0f};
                const TCHAR* Names[] = {TEXT("Land value"), TEXT("Pollution"), TEXT("Park benefit")};
                const FLinearColor BarColors[] = {Accent, Warm, FLinearColor::FromSRGBColor({100, 116, 49})};
                for (int32 Row = 0; Row < 3; ++Row)
                {
                    const float Line = Y + 67 + Row * 21;
                    DrawText(Names[Row], Quiet, AX + 11, Line, Font);
                    DrawRect(Surface, AX + 102, Line + 5, AW - 150, 6);
                    DrawRect(BarColors[Row], AX + 102, Line + 5, (AW - 150) * Scores[Row] / Maxima[Row], 6);
                    DrawText(FString::FromInt(FMath::RoundToInt(Scores[Row])), BarColors[Row], AX + AW - 40, Line, Font);
                }
                if (Cell->Use == ECityUse::Residential)
                {
                    DrawText(FString::Printf(TEXT("Happiness  %d / 100   /   Civic benefit +%d"),
                        FMath::RoundToInt(Cell->Happiness), FMath::RoundToInt(Cell->CivicBenefit)), Accent,
                        AX + 11, Y + 135, Font, 0.94f);
                    const FString Housing = Cell->BuildingStage() == EBuildingStage::Complete
                        ? FString::Printf(TEXT("%d/%d working   /   $%d monthly wages"), Cell->Workers, Cell->HouseholdCount(), Cell->Wages)
                        : FString::Printf(TEXT("Housing construction  %d%% of normal"), FMath::RoundToInt(100.0f * Cell->DevelopmentRate()));
                    DrawText(Housing, Text, AX + 11, Y + 155, Font, 0.91f);
                    const FString Cost = Cell->IsInformalHome()
                        ? FString(Cell->HasServices() ? TEXT("Zone residential to formalize this lot.") : TEXT("Connect power and water to formalize this lot."))
                        : Cell->bOccupied ? FString::Printf(TEXT("Rent $%d   /   Income $%d per household"), Cell->Rent, Cell->HouseholdIncome)
                        : FString::Printf(TEXT("Asking rent $%d   /   %d household capacity"), Cell->Rent, Cell->HouseholdCount());
                    FitLabel(Cost, Cell->IsRentBurdened() ? Warm : Quiet, AX + 11, Y + 176, AW - 22, 0.89f);
                    const int32 Waiting = Grid->HousingShortageAt(*Position);
                    if (Waiting > 0 && Cell->WasteTotal() == 0)
                    {
                        DrawText(FString::Printf(TEXT("Seeking affordable housing nearby  %d"), Waiting),
                            Warm, AX + 11, Y + 198, Font, 0.88f);
                    }
                }
                else if (Cell->Use == ECityUse::Park)
                {
                    DrawText(TEXT("$3 monthly upkeep    /    4-tile benefit radius"), Text, AX + 11, Y + 135, Font);
                }
                else if (Cell->Use == ECityUse::Road && Mobility)
                {
                    DrawText(FString::Printf(TEXT("Traffic stopped %d%% of recent time"),
                        FMath::RoundToInt(100.0f * Mobility->GetRoadStopFraction(*Position))), Text, AX + 11, Y + 135, Font);
                }
                if (FCityGrid::IsZone(Cell->Use) && Cell->WasteTotal() > 0)
                {
                    DrawText(FString::Printf(TEXT("Waste  %d garbage  /  %d recyclable"), Cell->Trash, Cell->Recyclables),
                        Cell->WasteTotal() >= FCityGrid::WasteWarningThreshold ? Warm : Quiet,
                        AX + 11, Y + (Cell->Use == ECityUse::Residential ? 198 : 177), Font, 0.91f);
                }
            }
        }
    }

    const auto InfoCard = [&](const FString& Label, FLinearColor Ink, TOptional<FLinearColor> Stripe = {})
    {
        if (bCityMenuOpen) return;
        float Width = 0, Height = 0;
        GetTextSize(Label, Width, Height, Font, 0.94f);
        const float Left = Stripe ? 17.0f : 10.0f;
        const auto Quick = Layout.Quick(0);
        const FHUDRect Info = {Layout.Status.X, Quick.Y + Quick.H + 6, FMath::Clamp(Width + Left + 11.0f, 125.0f, Layout.Status.W), 26};
        Card(Info);
        if (Stripe)
        {
            Box({Info.X + 7, Info.Y + 5, 3, Info.H - 10}, *Stripe);
        }
        FitLabel(Label, Ink, Info.X + Left, Info.Y + 4, Info.W - Left - 10, 0.94f);
    };
    if (HoveredWarning)
    {
        const FWarningHit& Warning = *HoveredWarning;
        InfoCard(FString::Printf(TEXT("%s  /  Lot %02d, %02d  /  Click to locate"),
            WarningNames[static_cast<int32>(Warning.Service)], Warning.Lot.X + 1, Warning.Lot.Y + 1),
            Text, ServiceInks[static_cast<int32>(Warning.Service)]);
    }
    else if (!Controller->GetNotice().IsEmpty())
    {
        InfoCard(Controller->GetNotice(), Text);
    }
    else if (Board && bPointerOnMap && Tool != ECityTool::Inspect && BuildMenu == ECityBuildMenu::None && !Controller->IsDraggingArea())
    {
        const TOptional<FIntPoint> Position = Controller->GetHoveredCell();
        if (Position.IsSet())
        {
            if (const FCityCell* Cell = Grid->Find(*Position))
            {
                InfoCard(FString::Printf(TEXT("%02d, %02d   %s"), Position->X + 1, Position->Y + 1,
                    *TileStatus(*Board, *Position, *Cell)), Grid->CanApply(*Position, Tool) ? Text : Warm);
            }
        }
    }
    if (Board && Board->HasDowntownTrial())
    {
        const FHUDRect Sheet = Layout.DowntownPanel(bDowntownPanelOpen);
        Card(Sheet);
        Button(Layout.DowntownHeader(bDowntownPanelOpen), bDowntownPanelOpen
            ? TEXT("Downtown investment  [-]") : TEXT("Downtown investment  [+]"), false, 0.93f);
        if (bDowntownPanelOpen)
        {
            const TOptional<ECityDowntownChoice> Running = Board->GetDowntownChoice();
            const TCHAR* ColumnNames[] = {TEXT("No change"), TEXT("Apartments"), TEXT("Bus shuttle")};
            const FString TrialStatus = Running
                ? FString::Printf(TEXT("%s  /  %d%% of the month"), ColumnNames[static_cast<int32>(*Running)],
                    FMath::FloorToInt(100.0f * Board->GetGrid().GetMonthProgress()))
                : TEXT("Choose a run. Each starts from the same city.");
            FitLabel(TrialStatus, Quiet, Sheet.X + 12, Sheet.Y + 35, Sheet.W - 24, 0.88f);
            const TCHAR* MetricNames[] = {TEXT("Office jobs filled"), TEXT("City car departures"),
                TEXT("Downtown shop sales"), TEXT("Avg. apartment rent"), TEXT("Transit boardings")};
            const float HeaderY = Sheet.Y + 59;
            for (int32 Row = 0; Row < UE_ARRAY_COUNT(MetricNames); ++Row)
            {
                const float Y = HeaderY + 22 + 20.0f * Row;
                if (Row % 2 == 0) Box({Sheet.X + 9, Y - 1, Sheet.W - 18, 20}, Surface);
                DrawText(MetricNames[Row], Text, Sheet.X + 13, Y, Font, 0.90f);
            }
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(ColumnNames); ++Index)
            {
                const ECityDowntownChoice Choice = static_cast<ECityDowntownChoice>(Index);
                const float Right = Sheet.X + 219 + Index * 73;
                RightLabel(ColumnNames[Index], Running == Choice ? Accent : Quiet, Right, HeaderY, 0.85f);
                const TOptional<FCityDowntownResult>& Result = Board->GetDowntownResult(Choice);
                if (Result)
                {
                    const FString Metrics[] = {
                        FString::Printf(TEXT("%d / %d"), Result->OfficeJobs, Result->OfficeCapacity),
                        FString::FromInt(Result->CarDepartures), FString::FromInt(Result->ShopSales),
                        FString::Printf(TEXT("$%.1f"), Result->AverageRent), FString::FromInt(Result->TransitBoardings)};
                    for (int32 Row = 0; Row < UE_ARRAY_COUNT(Metrics); ++Row)
                    {
                        RightLabel(Metrics[Row], Accent, Right, HeaderY + 22 + 20.0f * Row, 0.91f);
                    }
                }
                else
                {
                    for (int32 Row = 0; Row < UE_ARRAY_COUNT(MetricNames); ++Row)
                    {
                        RightLabel(TEXT("-"), Quiet, Right, HeaderY + 22 + 20.0f * Row, 0.91f);
                    }
                }
                const int32 Cost = ACityBoard::DowntownCost(Choice);
                const FString Action = Running ? (Running == Choice ? TEXT("In progress") : TEXT("Waiting"))
                    : Cost == 0 ? FString(TEXT("Run baseline")) : FString::Printf(TEXT("%s  $%d"), ColumnNames[Index], Cost);
                Button(Layout.DowntownDecision(Index), Action, Running == Choice, 0.88f);
            }
        }
    }
    if (bCampaign)
    {
        const double Now = FPlatformTime::Seconds();
        if (EraFeedbackMap != Board->GetMapGeneration())
        {
            EraFeedbackMap = Board->GetMapGeneration();
            LastCompletedEraShift = Board->GetCompletedEraShifts();
            LastObservedEra = int32(Grid->GetEra());
            bCharterReadyNotice = false;
            EraOfferStartedAt = 0.0;
            EraCelebrationStartedAt = 0.0;
        }
        const bool bJustShifted = LastCompletedEraShift != Board->GetCompletedEraShifts();
        if (bJustShifted)
        {
            LastCompletedEraShift = Board->GetCompletedEraShifts();
            EraCelebrationStartedAt = Now;
            EraOfferStartedAt = 0.0;
            PlayInterfaceSound(OpenSound);
        }
        const FCityHazardSave& Disaster = Grid->GetHazard();
        if (Disaster.Kind != 0 && (Disaster.Kind != LastDisasterKind || Disaster.Event != LastDisasterEvent))
        {
            bEraPanelOpen = true;
            EraPanelPage = 1;
            SetAdvisor(ECityAdvisor::None);
            PlayInterfaceSound(OpenSound);
        }
        LastDisasterKind = Disaster.Kind;
        LastDisasterEvent = Disaster.Event;
        const float ShiftRemaining = Board->GetEraShiftRemaining();
        const bool bShifting = ShiftRemaining > 0.0f;
        const bool bCharterReady = !bShifting && Grid->CanAdvanceEra();
        if (bCharterReady && !bCharterReadyNotice) EraOfferStartedAt = Now;
        const uint8 Petition = Grid->GetEra() == ECityEra::Industrial ? Grid->GetIndustry().Petition : 0;
        if (Disaster.Kind == 0 && !(bEraPanelOpen && EraPanelPage == EraBuildListPanel)
            && ((bCharterReady && !bCharterReadyNotice) || (Petition != 0 && Petition != LastIndustrialPetition)))
        {
            bEraPanelOpen = true;
            EraPanelPage = bCharterReady ? 2 : 4;
            SetAdvisor(ECityAdvisor::None);
            PlayInterfaceSound(OpenSound);
        }
        bCharterReadyNotice = bCharterReady;
        LastIndustrialPetition = Petition;
        const int32 Stage = static_cast<int32>(Grid->GetEra());
        if (LastObservedEra == int32(ECityEra::Industrial) && Grid->GetEra() == ECityEra::Modern)
        {
            bEraPanelOpen = true;
            EraPanelPage = 2;
            SetAdvisor(ECityAdvisor::None);
            if (!bJustShifted) PlayInterfaceSound(OpenSound);
        }
        LastObservedEra = Stage;
        if (bEraPanelOpen && BuildMenu == ECityBuildMenu::None)
        {
            const bool bCharterLayout = EraPanelPage == 2 && Grid->GetEra() < ECityEra::Futuristic;
            const bool bBuildList = EraPanelPage == EraBuildListPanel;
            const FHUDRect Sheet = Layout.EraPanel(bCharterLayout);
            Card(Sheet);
            Header(Sheet, 34);
            const FHUDRect Close = Layout.EraClose();
            if (HoverAmount(Close) > 0) Rounded(Close, Raised);
            SetType(TEXT("×"), Panel, Close, 16, .5f);
            SetType(bBuildList ? TEXT("Build list") : bCharterLayout ? TEXT("Town charter") : FCityGrid::EraName(Grid->GetEra()), Panel,
                {Sheet.X + 12, Sheet.Y + 3, bCharterLayout ? 135.f : Sheet.W - 49, 28}, 13, 0, TEXT("Bold"));
            if (bCharterLayout)
                SetType(bVillageEra ? TEXT("MEDIEVAL → INDUSTRIAL") : Grid->GetEra() == ECityEra::Industrial ? TEXT("INDUSTRIAL → MODERN") : TEXT("MODERN → FUTURISTIC"), Panel,
                    {Sheet.X + 148, Sheet.Y + 5, Sheet.W - 191, 25}, 9, 1, TEXT("Medium"));
            const TCHAR* Tabs[] = {TEXT("Report"), TEXT("Disasters"), TEXT("Eras"), TEXT("Industry"), TEXT("Petitions")};
            const int32 TabCount = bVillageEra ? 4 : UE_ARRAY_COUNT(Tabs);
            for (int32 Page = 0; !bBuildList && Page < TabCount; ++Page)
            {
                const FHUDRect Tab = Layout.EraTab(Page, TabCount);
                const bool bHere = EraPanelPage == Page || (EraPanelPage >= 5 && Page == 0);
                if (HoverAmount(Tab) > 0) Rounded(Tab, Hover);
                SetType(bVillageEra && Page == 3 ? TEXT("Reserves") : Tabs[Page], bHere ? Accent : Text, Tab, 10, .5f, bHere ? TEXT("Bold") : TEXT("Regular"));
                if (bHere) Box({Tab.X + 10, Tab.Y + Tab.H - 1, Tab.W - 20, 2}, Accent);
            }
            if (!bBuildList) Rule(Sheet, 64);
            const auto Line = [&](int32 Y, const FString& Label, FLinearColor Ink)
            {
                FitLabel(Label, Ink, Sheet.X + 13, Sheet.Y + Y, Sheet.W - 26, .91f);
            };
            const auto& Ledger = Grid->GetVillage();
            const auto& Prior = Ledger.PreviousReport;
            const auto& LatestHarvest = Ledger.Report;
            if (bBuildList)
            {
                const auto Entries = EraBuildList(*Grid);
                const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(Entries.Num(), EraBuildRowsPerPage));
                EraBuildPage = FMath::Clamp(EraBuildPage, 0, Pages - 1);
                SetType(FString::Printf(TEXT("%s  ·  Select a tool to build"), FCityGrid::EraName(Grid->GetEra())),
                    Quiet, {Sheet.X + 12, Sheet.Y + 34, Sheet.W - 24, 19}, 9);
                for (int32 Row = 0; Row < EraBuildRowsPerPage; ++Row)
                {
                    const int32 Index = EraBuildPage * EraBuildRowsPerPage + Row;
                    if (!Entries.IsValidIndex(Index)) break;
                    const FEraBuildEntry& Entry = Entries[Index];
                    const FHUDRect R = Layout.EraBuildRow(Row);
                    const bool bLocked = FCityGrid::CivicSpec(Entry.Tool) && !Grid->IsCivicUnlocked(Entry.Tool);
                    if (HoverAmount(R) > 0) Rounded(R, Hover);
                    const TCHAR* Name = Entry.Civic && Entry.Tool < ECityTool::VillageCottage
                        ? Entry.Civic->Name : EraToolName(Entry.Tool, Grid);
                    SetType(Name, bLocked ? Quiet : Text, {R.X + 6, R.Y, R.W - 108, R.H}, 10, 0, TEXT("Bold"));
                    SetType(bLocked ? FString(TEXT("Locked")) : FString(Entry.Section), bLocked ? Warm : Quiet,
                        {R.X + R.W - 94, R.Y, 88, R.H}, 9, 1);
                    Box({R.X, R.Y + R.H + 1, R.W, 1}, Divider);
                }
                if (EraBuildPage > 0) Button(Layout.EraBuildStep(-1), TEXT("Previous"));
                if (EraBuildPage + 1 < Pages) Button(Layout.EraBuildStep(1), TEXT("Next"));
                SetType(FString::Printf(TEXT("Page %d of %d"), EraBuildPage + 1, Pages), Quiet,
                    {Sheet.X + 82, Sheet.Y + Sheet.H - 31, Sheet.W - 164, 23}, 9, .5f);
            }
            else if (bVillageEra && EraPanelPage == 3)
            {
                const FIntPoint Stock = Grid->GetGranaryReserve();
                Line(76, TEXT("Granary reserve policy"), Accent);
                Line(98, FString::Printf(TEXT("%d / %d grain stored in working granaries"), Stock.X, Stock.Y), Text);
                Line(119, Grid->GetMonth() % 12 == 7 ? TEXT("A hard frost wiped out this month's new crop.") : Stock.Y > 0 ? TEXT("Bank surplus on connected lanes for a lean month.")
                    : TEXT("Build a granary beside a road to start storing grain."), Quiet);
                Button(Layout.VillagePetition(0), Ledger.bReservePolicy ? TEXT("Stockpiling on") : TEXT("Stockpiling off"),
                    Ledger.bReservePolicy, .90f);
                const int32 Ready = Grid->GetLocalReliefGrain();
                if (Ledger.bReservePolicy && Grid->CanRespondToGrainPetition(ECityVillageDecision::ReleaseReserve))
                    Button(Layout.VillagePetition(1), FString::Printf(TEXT("Release %d grain  /  %d coin"), Ready, Grid->GetReserveCartage()), false, .90f);
                if (Grid->CanRespondToGrainPetition(ECityVillageDecision::HoldReserve))
                    Button(Layout.VillagePetition(2), TEXT("Hold reserve  /  0 coin"), false, .90f);
                Line(235, TEXT("Cartage costs 4 coin per 8 grain dispatched, rounded up."), Quiet);
                if (!Grid->HasGrainPetition()) Line(261, TEXT("Release becomes available when a grain petition opens."), Quiet);
                if (LatestHarvest.ReserveAlternative.Households > 0)
                    Button(Layout.VillagePetition(4), TEXT("Compare last reserve choices"), false, .88f);
            }
            else if (bVillageEra && EraPanelPage == 0 && LatestHarvest.ReserveAlternative.Households > 0)
            {
                const auto& Other = LatestHarvest.ReserveAlternative;
                const bool bReleased = LatestHarvest.Decision == uint8(ECityVillageDecision::ReleaseReserve);
                Line(76, FString::Printf(TEXT("Reserve harvest  /  Month %d"), LatestHarvest.Month), Accent);
                const float HeldX = Sheet.X + Sheet.W * .50f;
                const float ReleasedX = Sheet.X + Sheet.W * .74f;
                const auto ReserveRow = [&](int32 Y, const TCHAR* Name, const FString& Actual, const FString& Alternative)
                {
                    FitLabel(Name, Quiet, Sheet.X + 13, Sheet.Y + Y, HeldX - Sheet.X - 18, .9f);
                    FitLabel(bReleased ? Alternative : Actual, bReleased ? Text : Accent, HeldX, Sheet.Y + Y, Sheet.W * .24f, .9f);
                    FitLabel(bReleased ? Actual : Alternative, bReleased ? Accent : Text, ReleasedX, Sheet.Y + Y, Sheet.W * .23f, .9f);
                };
                Line(100, bReleased ? TEXT("You released the reserve. Hold is a forecast.") : TEXT("You held the reserve. Release is a forecast."), Text);
                ReserveRow(126, TEXT("Response"), bReleased ? TEXT("Release") : TEXT("Hold"), bReleased ? TEXT("Hold") : TEXT("Release"));
                ReserveRow(149, TEXT("Homes fully fed"), FString::Printf(TEXT("%d/%d"), LatestHarvest.Fed, LatestHarvest.Households),
                    FString::Printf(TEXT("%d/%d"), Other.Fed, Other.Households));
                ReserveRow(171, TEXT("Loaves eaten"), FString::FromInt(LatestHarvest.BreadServed), FString::FromInt(Other.BreadServed));
                ReserveRow(193, TEXT("Grain left in reserve"), FString::FromInt(LatestHarvest.ReserveGrain), FString::FromInt(Other.ClosingGrain));
                ReserveRow(215, TEXT("Cartage cost"), FString::FromInt(LatestHarvest.ReserveCartage), FString::FromInt(Other.Cartage));
                ReserveRow(237, TEXT("Net coin"), FString::Printf(TEXT("%+d"), LatestHarvest.Balance), FString::Printf(TEXT("%+d"), Other.NetCoin));
                Line(259, TEXT("Forecast uses the same village and assumes no further changes."), Quiet);
                Button(Layout.HarvestAction(), TEXT("Read latest report"), false, .86f);
            }
            else if (Prior.Month > 0 && (EraPanelPage == 6 || (EraPanelPage == 0 && LatestHarvest.FirstCropDelivered >= 0)))
            {
                const bool bFieldComparison = LatestHarvest.FirstCropDelivered >= 0 && Prior.WithoutFieldFed >= 0;
                const float First = Sheet.X + Sheet.W * (bFieldComparison ? .38f : .56f);
                const float Column = (Sheet.X + Sheet.W - 8 - First) / (bFieldComparison ? 3 : 2);
                Line(73, bFieldComparison ? FString::Printf(TEXT("Harvest ledger  /  Month %d"), LatestHarvest.Month) : FString(TEXT("Harvest ledger")), Accent);
                const auto Row = [&](int32 Y, const TCHAR* Name, const FString& Before, const FString& After, const FString& Without = FString())
                {
                    FitLabel(Name, Quiet, Sheet.X + 13, Sheet.Y + Y, First - Sheet.X - 18, .88f);
                    FitLabel(Before, Text, First, Sheet.Y + Y, Column - 5, .88f);
                    if (bFieldComparison) FitLabel(Without, Text, First + Column, Sheet.Y + Y, Column - 5, .88f);
                    FitLabel(After, Accent, First + Column * (bFieldComparison ? 2 : 1), Sheet.Y + Y, Column - 5, .88f);
                };
                const auto Count = [](int32 Value) { return Value < 0 ? FString(TEXT("—")) : FString::FromInt(Value); };
                Row(97, bFieldComparison ? TEXT("Extra field") : TEXT("Town reports"),
                    FString::Printf(TEXT("Month %d"), Prior.Month),
                    bFieldComparison ? FString(TEXT("With")) : FString::Printf(TEXT("Month %d"), LatestHarvest.Month), TEXT("Without"));
                Row(120, TEXT("Homes fully fed"), FString::Printf(TEXT("%d/%d"), Prior.Fed, Prior.Households),
                    FString::Printf(TEXT("%d/%d"), LatestHarvest.Fed, LatestHarvest.Households),
                    FString::Printf(TEXT("%d/%d"), Prior.WithoutFieldFed, Prior.WithoutFieldHouseholds));
                Row(141, TEXT("Loaves eaten"), Count(Prior.BreadServed), Count(LatestHarvest.BreadServed), Count(Prior.WithoutFieldBread));
                Row(162, TEXT("Grain to mills"), Count(Prior.Deliveries.X), Count(LatestHarvest.Deliveries.X), Count(Prior.WithoutFieldGrain));
                Row(183, TEXT("Grain in reserve"), Count(Prior.ReserveGrain), Count(LatestHarvest.ReserveGrain), Count(Prior.WithoutFieldReserve));
                Row(204, TEXT("Happiness"), FString::Printf(TEXT("%d%%"), Prior.Happiness), FString::Printf(TEXT("%d%%"), LatestHarvest.Happiness),
                    Prior.WithoutFieldHappiness < 0 ? FString(TEXT("—")) : FString::Printf(TEXT("%d%%"), Prior.WithoutFieldHappiness));
                Row(225, TEXT("Net coin"), FString::Printf(TEXT("%+d"), Prior.Balance), FString::Printf(TEXT("%+d"), LatestHarvest.Balance),
                    Prior.WithoutFieldBread < 0 ? FString(TEXT("—")) : FString::Printf(TEXT("%+d"), Prior.WithoutFieldBalance));
                if (bFieldComparison)
                {
                    Line(246, FString::Printf(TEXT("New field delivered %d grain to the mill."), LatestHarvest.FirstCropDelivered), Text);
                    Line(264, TEXT("Forecast without the extra field assumes no other changes."), Quiet);
                }
                const bool bPetition = Grid->HasGrainPetition();
                Button(Layout.HarvestReportAction(false, bPetition), TEXT("Read latest report"), false, .86f);
                if (bPetition) Button(Layout.HarvestReportAction(true, true), TEXT("View grain petition"), false, .86f);
            }
            else if ((EraPanelPage == 0 || EraPanelPage == 7) && Grid->HasGrainPetition())
            {
                const ECityVillageDecision Choice = ECityVillageDecision(Grid->GetVillage().Decision);
                Line(76, TEXT("Lean harvest  /  Millers' petition"), Accent);
                Line(99, Grid->GetMonth() % 12 == 7 ? TEXT("A hard frost wiped out this month's new crop.")
                    : Grid->GetMonth() == 1 ? TEXT("Late frost has cut this month's grain yield.")
                    : TEXT("Some households went short of bread last month."), Text);
                Line(122, Choice == ECityVillageDecision::None ? TEXT("Choose one response. Carts use connected lanes.")
                    : TEXT("Response approved. Results in the next town report."), Quiet);
                const int32 Reserve = Grid->GetLocalReliefGrain();
                const FString Actions[] = {
                    TEXT("Import 18 grain  /  54 coin"), TEXT("Half rations  /  lower happiness"),
                    Choice == ECityVillageDecision::ReleaseReserve ? FString(TEXT("Granary opened"))
                        : FString::Printf(TEXT("Open granary  /  %d grain  /  %d coin"), Reserve, Grid->GetReserveCartage()),
                    FString::Printf(TEXT("Sow a field  /  %d coin  /  next month"), FCityGrid::Cost(ECityTool::VillageFarm)) };
                const TCHAR* Blocked[] = {TEXT("Need 54 coin and a linked farm with room for 18 grain"),
                    TEXT(""), Reserve > 0 ? TEXT("Need coin to pay for the reserve wagons") : TEXT("Need stored grain and a connected mill"),
                    TEXT("Need 95 coin, a mill and nearby vacant roadside land")};
                for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actions); ++Index)
                {
                    const auto Action = ECityVillageDecision(Index + 1);
                    const FHUDRect Rect = Layout.VillagePetition(Index);
                    if (Choice == Action || Grid->CanRespondToGrainPetition(Action))
                        Button(Rect, Actions[Index], Choice == Action, .86f);
                    else
                    {
                        Rounded(Rect, Surface);
                        FitLabel(Choice == ECityVillageDecision::None ? FString(Blocked[Index]) : Actions[Index], Quiet,
                            Rect.X + 7, Rect.Y + 4, Rect.W - 14, .83f);
                    }
                }
                if (const TOptional<FIntPoint> Focus = Grid->GetHarvestFocus())
                    Button(Layout.VillagePetition(4), Grid->Find(*Focus)->Use == ECityUse::VillageMarket ? TEXT("Find affected market") : TEXT("Find affected neighborhood"), false, .86f);
                if (Grid->GetVillage().Report.Month > 0) Button(Layout.VillagePetition(5), TEXT("Read last town report"), false, .86f);
            }
            else if (EraPanelPage == 0 || EraPanelPage == 5)
            {
                const FCityVillageReport& Report = Grid->GetVillage().Report;
                const ECityVillageDecision Relief = ECityVillageDecision(Report.Decision);
                Line(78, FString::Printf(TEXT("Town report  /  Month %d"), Report.Month), Accent);
                Line(106, Relief == ECityVillageDecision::ImportGrain ? FString::Printf(TEXT("Imported %d grain for %d coin"), Report.ImportedGrain, Report.ImportCost)
                    : Relief == ECityVillageDecision::RationBread ? FString(TEXT("Half rations  /  0 coin"))
                    : Relief == ECityVillageDecision::ReleaseReserve ? FString::Printf(TEXT("Granary opened  /  %d coin"), Report.ReserveCartage)
                    : Relief == ECityVillageDecision::HoldReserve ? FString(TEXT("Reserve held  /  0 coin"))
                    : Relief == ECityVillageDecision::SowField ? FString::Printf(TEXT("Field %s  /  %d coin"),
                        Report.bFieldStanding ? TEXT("sown for next harvest") : TEXT("removed after sowing"), FCityGrid::Cost(ECityTool::VillageFarm))
                    : FString(TEXT("Regular supply")), Text);
                Line(132, FString::Printf(TEXT("Bread reached %d/%d households  /  Well water %d/%d"),
                    Report.Fed, Report.Households, Report.Watered, Report.Households), Report.Fed < Report.Households ? Warm : Accent);
                Line(160, FString::Printf(TEXT("Carts delivered %d grain, %d flour, %d bread"),
                    Report.Deliveries.X, Report.Deliveries.Y, Report.Deliveries.Z), Text);
                Line(188, FString::Printf(TEXT("Church donations +%d   /   New arrivals %d"), Report.ChurchIncome, Report.ArrivingHouseholds), Accent);
                Line(216, FString::Printf(TEXT("Happiness %d%%   /   Budget balance %+d coin"), Report.Happiness, Report.Balance), Accent);
                Line(238, FString::Printf(TEXT("%d loaves served  /  %d on stalls  /  %d grain in reserve"), Report.BreadServed, Report.MarketBread, Report.ReserveGrain), Quiet);
                Line(258, FString::Printf(TEXT("Retail %d  /  Workshop %d  /  Grain released %d"), Report.RetailDues, Report.WorkshopDues, Report.GrainReleased), Quiet);
                if (Report.bFieldStanding && Board->GetClock().GetSpeed() == ECitySpeed::Paused)
                    Button(Layout.HarvestAction(), TEXT("Watch next harvest"), false, .86f);
                else if (LatestHarvest.ReserveAlternative.Households > 0)
                    Button(Layout.HarvestAction(), TEXT("Compare reserve choices"), false, .86f);
                else if (Prior.Month > 0) Button(Layout.HarvestAction(), TEXT("Compare town reports"), false, .86f);
            }
            else if (EraPanelPage == 1)
            {
                const ECityHazard Current = ECityHazard(Disaster.Kind);
                const ECityHazard Latest = Current == ECityHazard::None ? ECityHazard(Disaster.LastKind) : Current;
                Line(77, FString::Printf(TEXT("%s   /   %s"), DisasterName(Latest),
                    Current != ECityHazard::None ? TEXT("Active") : Latest != ECityHazard::None ? TEXT("Recovery") : TEXT("Ready")), Warm);
                Line(104, FString::Printf(TEXT("%d newly damaged   /   %d lives lost   /   %d need repairs"),
                    Disaster.DamagedLots, Disaster.Deaths, Grid->CountUnrepaired()), Text);
                if (FCityGrid::Contains(Disaster.Focus)) Button(Layout.DisasterAction(4), TEXT("Find affected area"), false, .90f);
                if (FParse::Param(FCommandLine::Get(), TEXT("CityVillageShowcase")))
                {
                    const TCHAR* Debug[] = {TEXT("Test drought and fire"), TEXT("Test heavy rain and flooding"), TEXT("Test plague")};
                    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Debug); ++Index)
                    {
                        Button(Layout.DisasterAction(Index), Debug[Index], Disaster.Kind == Index + 1, .90f);
                    }
                }
                Button(Layout.DisasterAction(3), TEXT("Repair tool"), Tool == ECityTool::Repair, .90f);
            }
            else if (bCharterLayout && Grid->GetEra() == ECityEra::Modern)
            {
                SetType(TEXT("Futuristic Charter"), Text, {Sheet.X + 14, Sheet.Y + 71, Sheet.W - 28, 32}, 19, 0, TEXT("Bold"));
                Rule(Sheet, 108);
                const int32 Coverage = Grid->MunicipalServiceCoverage();
                const FCityMonthlyReport& Budget = Grid->GetLastBudget();
                const FString Values[] = {
                    FString::Printf(TEXT("%d / %d"), Grid->GetOccupiedHomes(), FCityGrid::FutureCharterHomes),
                    FString::Printf(TEXT("%d%% / %d%%"), Coverage, FCityGrid::CharterCoverage),
                    Budget.Month > 0 ? FString::Printf(TEXT("%+d coin"), Budget.OperatingBalance()) : FString(TEXT("Pending report")),
                    FString::Printf(TEXT("%d / %d"), Grid->GetEraGoodMonths(), Grid->GetEraReportTarget())
                };
                const bool Checks[] = {Grid->GetOccupiedHomes() >= FCityGrid::FutureCharterHomes, Coverage >= FCityGrid::CharterCoverage,
                    Grid->HasBalancedCharterBudget(), Grid->GetEraGoodMonths() >= Grid->GetEraReportTarget()};
                const TCHAR* Labels[] = {TEXT("Urban households"), TEXT("Municipal services"), TEXT("Operating budget"), TEXT("Qualifying reports")};
                for (int32 Row = 0; Row < UE_ARRAY_COUNT(Checks); ++Row)
                {
                    const float Y = Sheet.Y + 115 + Row * 44.f;
                    Rounded({Sheet.X + 16, Y + 4, 16, 16}, Checks[Row] ? Accent : Divider);
                    if (Checks[Row]) InkIcon(EInkIcon::Check, Sheet.X + 17, Y + 5, 14, Panel);
                    SetType(Labels[Row], Text, {Sheet.X + 42, Y, 172, 25}, 11, 0, TEXT("Bold"));
                    SetType(Values[Row], Checks[Row] ? Accent : Warm, {Sheet.X + 216, Y, Sheet.W - 228, 25}, 11, 1);
                }
                if (Coverage < 100 && Grid->GetServiceNeeds().TrackedLots > 0)
                {
                    const auto Jump = Layout.CharterHome(true);
                    if (HoverAmount(Jump) > 0) Rounded(Jump, Hover);
                    SetType(TEXT("Find affected lot  →"), Accent, Jump.Inset(3), 9, 1);
                }
                const int32 Approval = Grid->IndustrialHappiness();
                SetType(FString::Printf(TEXT("Two months in a row at %d%% approval. Current %d%%."),
                    Grid->GetEraHappinessTarget(), Approval),
                    Quiet, {Sheet.X + 15, Sheet.Y + 274, Sheet.W - 30, 18}, 9);
                if (Disaster.Kind != 0) Line(301, TEXT("Wait until the active disaster ends."), Warm);
                else if (Approval < Grid->GetEraHappinessTarget())
                    Line(301, TEXT("Parks, civic services and waste collection raise approval."), Accent);
                Rule(Sheet, 320);
                Button(Layout.NextEra(), bShifting ? TEXT("Shift underway") : bCharterReady ? TEXT("Accept Futuristic Charter  →")
                    : TEXT("Requirements pending"), bCharterReady);
                if (ACityBoard::IsEraDebugEnabled()) Button(Layout.DebugNextEra(), TEXT("Debug: Advance to Futuristic"), false, .87f);
            }
            else if (bCharterLayout)
            {
                const bool bIndustrial = !bVillageEra;
                const FCityIndustrySave& Industry = Grid->GetIndustry();
                const float Seconds = bVillageEra ? Ledger.MedievalPlaySeconds : Industry.CharterPlaySeconds;
                const int32 Goal = FMath::RoundToInt(bVillageEra ? FCityGrid::MedievalTimeRequired : FCityGrid::IndustrialTimeRequired);
                const int32 Elapsed = FMath::Clamp(FMath::FloorToInt(Seconds), 0, Goal);
                const int32 Remaining = Goal - Elapsed;
                const FCityVillageHealth Health = bVillageEra ? Grid->GetVillageHealthStatus() : FCityVillageHealth{};
                const int32 Coverage = bVillageEra ? Health.Percent() : Grid->IndustrialServiceCoverage();
                const int32 CoverageTarget = bVillageEra ? FCityGrid::MedievalHealthTarget : FCityGrid::CharterCoverage;
                const int32 Qualified = Grid->GetEraGoodMonths();
                const bool bLatestQualifies = bVillageEra ? Grid->LatestVillageReportQualifies() : (Industry.CharterReportHistory & 1) != 0;
                const int32 LatestHappiness = bVillageEra
                    ? LatestHarvest.Month > 0 ? LatestHarvest.Happiness : INDEX_NONE : Industry.CharterHappiness;
                const int32 Target = Grid->GetEraHappinessTarget();
                const auto TitleRow = [&](float Y, EInkIcon Shape, const FString& Title, const FString& Value, FLinearColor Ink)
                {
                    InkIcon(Shape, Sheet.X + 18, Sheet.Y + Y + 2, 22, Text);
                    SetType(Title, Text, {Sheet.X + 52, Sheet.Y + Y, 145, 23}, 12, 0, TEXT("Bold"));
                    SetType(Value, Ink, {Sheet.X + 184, Sheet.Y + Y, Sheet.W - 196, 23}, 12, 1, TEXT("Bold"));
                };
                SetType(bVillageEra ? TEXT("Industrial Charter") : TEXT("Modern Charter"), Text,
                    {Sheet.X + 14, Sheet.Y + 71, Sheet.W - 28, 32}, 19, 0, TEXT("Bold"));
                Rule(Sheet, 108);
                TitleRow(113, EInkIcon::Time, TEXT("Play time"),
                    FString::Printf(TEXT("%d:%02d / %d:%02d"), Elapsed / 60, Elapsed % 60, Goal / 60, Goal % 60),
                    Remaining > 0 ? Text : Accent);
                const FHUDRect Track{Sheet.X + 52, Sheet.Y + 139, Sheet.W - 67, 7};
                Rounded(Track, Divider);
                Rounded({Track.X, Track.Y, Track.W * Elapsed / Goal, Track.H}, Remaining > 0 ? Warm : Accent);
                SetType(Remaining > 0 ? FString::Printf(TEXT("%d:%02d remaining"), Remaining / 60, Remaining % 60) : FString(TEXT("Time requirement met")),
                    Remaining > 0 ? Warm : Accent, {Track.X, Sheet.Y + 149, Track.W, 17}, 10, 0, TEXT("Medium"));
                Rule(Sheet, 169);
                TitleRow(172, EInkIcon::House, bVillageEra ? TEXT("Household health") : TEXT("Service coverage"),
                    FString::Printf(TEXT("%d%%"), Coverage), Coverage >= CoverageTarget ? Accent : Warm);
                const FHUDRect Jump = Layout.CharterHome();
                SetType(FString::Printf(TEXT("%d%% required"), CoverageTarget), Quiet, {Track.X, Sheet.Y + 194, 130, 16}, 10);
                const bool bCanJump = bVillageEra ? Health.Households > Health.Healthy
                    : Coverage < 100 && (Grid->IndustrialHouseholds() > 0 || Grid->GetServiceNeeds().TrackedLots > 0);
                if (bCanJump)
                {
                    if (HoverAmount(Jump) > 0) Rounded(Jump, AccentSoft);
                    SetType(bVillageEra ? TEXT("Find affected home  →") : TEXT("Find affected lot  →"), Accent, Jump.Inset(2), 10, 1, TEXT("Medium"));
                }
                Rule(Sheet, 215);
                TitleRow(220, EInkIcon::Happy, TEXT("Happiness"),
                    FString::Printf(TEXT("%d of %d reports"), Qualified, FCityGrid::CharterReportWindow),
                    bLatestQualifies && Qualified >= Grid->GetEraReportTarget() ? Accent : Warm);
                const FString ReportHint = LatestHappiness >= 0
                    ? FString::Printf(TEXT("%d needed at %d%%  ·  Latest %d%%"), Grid->GetEraReportTarget(), Target, LatestHappiness)
                    : FString::Printf(TEXT("%d needed at %d%%, including the latest"), Grid->GetEraReportTarget(), Target);
                SetType(ReportHint, bLatestQualifies ? Quiet : Warm, {Track.X, Sheet.Y + 242, Track.W, 18}, 10);
                Rule(Sheet, 264);
                const bool bMilestone = bVillageEra ? Grid->HasCharterMonument() : Industry.Choice != 0;
                const FHUDRect Mark{Sheet.X + 18, Sheet.Y + 273, 20, 20};
                Rounded(Mark, bMilestone ? Accent : Divider);
                if (bMilestone) InkIcon(EInkIcon::Check, Mark.X + 2, Mark.Y + 2, 16, Panel);
                SetType(bVillageEra ? bMilestone ? TEXT("Founders’ Monument connected") : TEXT("Connect the Founders’ Monument")
                    : bMilestone ? TEXT("Industrial investment funded") : TEXT("Fund the market or brickworks"),
                    bMilestone ? Text : Warm, {Track.X, Sheet.Y + 271, Track.W, 24}, 11, 0, TEXT("Bold"));
                if (bIndustrial)
                {
                    const int32 Households = Grid->IndustrialHouseholds();
                    const FCityMonthlyReport& Budget = Grid->GetLastBudget();
                    const bool bHasReport = Budget.Month > 0 && Budget.Month == Grid->GetMonth() - 1;
                    SetType(FString::Printf(TEXT("Households  %d / %d"), Households, FCityGrid::CharterHouseholds),
                        Households >= FCityGrid::CharterHouseholds ? Accent : Warm, {Track.X, Sheet.Y + 298, 105, 18}, 9);
                    SetType(bHasReport ? FString::Printf(TEXT("Operating balance  %+d"), Budget.OperatingBalance()) : FString(TEXT("Budget report pending")),
                        bHasReport && Budget.OperatingBalance() >= 0 ? Accent : Warm,
                        {Track.X + 107, Sheet.Y + 298, Track.W - 107, 18}, 9, 1);
                }
                else if (Health.Households > 0 && Coverage < CoverageTarget)
                {
                    const int32 HomesToHelp = FMath::DivideAndRoundUp(Health.Households * CoverageTarget, 100) - Health.Healthy;
                    SetType(FString::Printf(TEXT("Help %d more %s with water or care."), HomesToHelp, HomesToHelp == 1 ? TEXT("home") : TEXT("homes")),
                        Warm, {Track.X, Sheet.Y + 298, Track.W, 18}, 10);
                }
                Rule(Sheet, 319);
                const FHUDRect Action = Layout.NextEra();
                const bool bCanAct = !bShifting && (!bMilestone || bCharterReady);
                Rounded(Action, bCanAct ? FMath::Lerp(Accent, Raised, HoverAmount(Action)) : Divider);
                SetType(bShifting ? TEXT("Shift underway")
                    : !bMilestone ? bVillageEra ? TEXT("Select Monument tool") : TEXT("Choose an investment")
                    : bCharterReady ? bVillageEra ? TEXT("Accept Industrial Charter  →") : TEXT("Accept Modern Charter  →")
                    : Disaster.Kind != 0 ? TEXT("Wait for the active disaster to end") : TEXT("Requirements pending"),
                    bCanAct ? Panel : Quiet, Action.Inset(4), 12, .5f, TEXT("Bold"));
                if (ACityBoard::IsEraDebugEnabled())
                    Button(Layout.DebugNextEra(), bVillageEra ? TEXT("Debug: Advance to Industrial Revolution") : TEXT("Debug: Advance to Modern"), false, .87f);
                else
                    SetType(bShifting ? TEXT("The countdown continues while paused.") : TEXT("Paused time does not count."),
                        Quiet, {Sheet.X + 12, Sheet.Y + 364, Sheet.W - 24, 23}, 10, .5f);
            }
            else if (EraPanelPage == 2)
            {
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    Line(77 + 26 * Index, FString::Printf(TEXT("%s  %s"), FCityGrid::EraName(ECityEra(Index)),
                        Index == Stage ? TEXT("·  Current") : Index > Stage ? TEXT("·  Locked") : TEXT("·  Completed")),
                        Index == Stage ? Accent : Quiet);
                }
                if (Grid->GetEra() != ECityEra::Futuristic)
                {
                    Line(188, FString::Printf(TEXT("%d/%d qualifying reports  /  %d%% happiness required"),
                        Grid->GetEraGoodMonths(), Grid->GetEraReportTarget(), Grid->GetEraHappinessTarget()), Accent);
                    Line(207, TEXT("Grow housing, cover services and balance the budget."), Quiet);
                    const TCHAR* Action = bShifting ? TEXT("Shift underway") : bCharterReady ? TEXT("Advance to the next era")
                        : Disaster.Kind != 0 ? TEXT("Wait for the active disaster to end") : TEXT("Charter requirements pending");
                    Button(Layout.NextEra(false), Action, bCharterReady, .90f);
                    if (ACityBoard::IsEraDebugEnabled())
                    {
                        Button(Layout.DebugNextEra(false), FString::Printf(TEXT("Debug: Advance to %s"), FCityGrid::EraName(ECityEra(Stage + 1))), false, .87f);
                    }
                }
                else Line(197, TEXT("Final era reached. Explore the Build list."), Accent);
            }
            else if (EraPanelPage == 4)
            {
                const FCityIndustrySave& Industry = Grid->GetIndustry();
                if (Industry.Petition != 0)
                {
                    const bool bWater = Industry.Petition == uint8(ECityIndustrialPetition::Water);
                    Line(78, bWater ? TEXT("Petition for better waterworks") : TEXT("Petition from mill and factory workers"), Warm);
                    Line(105, bWater ? TEXT("Fund twin pumps to extend village water coverage.") : TEXT("Fund safety training and equip fire crews."), Text);
                    Line(130, bWater ? TEXT("Wells upgrade in place and gain two more tiles.") : TEXT("Adds 3 happiness and extends fire-watch range."), Quiet);
                    Button(Layout.IndustryAction(2), TEXT("Find the affected lot"), false, .88f);
                    Button(Layout.IndustryAction(0), bWater ? TEXT("Fund twin pumps  /  72 coin") : TEXT("Fund worker safety  /  60 coin"), false, .88f);
                    Button(Layout.IndustryAction(1), TEXT("Keep current service"), false, .88f);
                }
                else
                {
                    Line(78, TEXT("Industrial petitions"), Accent);
                    if (Industry.LastDecision == 0) Line(106, TEXT("No petitions are waiting for a decision."), Text);
                    else
                    {
                        const TCHAR* Decisions[] = {TEXT(""), TEXT("Twin pumps approved"), TEXT("Current water service retained"),
                            TEXT("Worker safety funded"), TEXT("Current safety standards retained")};
                        Line(106, Decisions[Industry.LastDecision], Text);
                        Line(133, Industry.PendingCivicCost > 0 ? FString::Printf(TEXT("Pending budget charge  %d coin"), Industry.PendingCivicCost)
                            : FString::Printf(TEXT("Last report  %d coin in petition costs"), Industry.MonthlyCivicCost), Quiet);
                    }
                }
            }
            else
            {
                const FCityIndustrySave& Industry = Grid->GetIndustry();
                if (Industry.Choice == 0)
                {
                    Line(78, TEXT("The first Industrial investment"), Accent);
                    Line(105, TEXT("Expand the village market to sell more bread."), Text);
                    Line(130, TEXT("Or finance a brickworks, terraces and freight spur."), Text);
                    Line(154, TEXT("A regional grant helps cover the new rail and utilities."), Quiet);
                    if (!Grid->CanChooseIndustry(ECityIndustryChoice::Brickworks))
                    {
                        Line(181, TEXT("The works need 140 coin and clear land east of town."), Warm);
                    }
                    Button(Layout.IndustryAction(0), TEXT("Improve the market  /  95 coin"), false, .89f);
                    Button(Layout.IndustryAction(1), TEXT("Build the works  /  140 coin + 780 loan"), false, .89f);
                }
                else if (Industry.Choice == uint8(ECityIndustryChoice::Market))
                {
                    Line(78, TEXT("Market improvement funded"), Accent);
                    Line(106, TEXT("The upgraded market takes larger bread deliveries."), Text);
                    Line(133, FString::Printf(TEXT("Extra stall revenue  +%d coin"), Industry.LastMarketIncome), Accent);
                    Button(Layout.IndustryAction(2), TEXT("Find the market"), false, .89f);
                }
                else if (Industry.bSmokePetition)
                {
                    Line(78, TEXT("Petition from the terrace houses"), Warm);
                    Line(105, TEXT("Residents ask for relief from the brickworks smoke."), Text);
                    Line(131, FString::Printf(TEXT("Nearby air pollution %d   /   %d jobs filled"), Industry.LastAirPollution, Industry.LastJobs), Quiet);
                    Button(Layout.IndustryAction(2), TEXT("Find affected houses"), false, .89f);
                    Line(200, TEXT("Your decision is shown in the next Industrial report."), Quiet);
                    Button(Layout.IndustryAction(0), TEXT("Fit smoke filters  /  95 coin"), false, .89f);
                    Button(Layout.IndustryAction(1), TEXT("Keep current production  /  0 coin"), false, .89f);
                }
                else
                {
                    Line(78, Industry.ReportMonth > 0 ? FString::Printf(TEXT("Industrial report  /  Month %d"), Industry.ReportMonth)
                        : FString(TEXT("Brickworks and freight spur funded")), Accent);
                    Line(104, FString::Printf(TEXT("%d jobs filled   /   %d bricks made"), Industry.LastJobs, Industry.LastBricks), Text);
                    Line(130, FString::Printf(TEXT("%d rail goods shipped   /   %+d coin"), Industry.LastGoodsShipped, Industry.LastRailIncome), Text);
                    Button(Layout.IndustryAction(2), TEXT("Find the brickworks"), false, .89f);
                    Line(201, FString::Printf(TEXT("Loan payment %d   /   %d coin remaining"), Industry.LastPayment, Industry.Debt), Quiet);
                    Line(228, FString::Printf(TEXT("Nearby air pollution %d   /   Policy cost %d coin"), Industry.LastAirPollution, Industry.LastPolicyCost), Quiet);
                    if (Industry.SmokeResponse == uint8(ECitySmokeResponse::Filters)) Line(260, TEXT("Smoke filters fitted"), Accent);
                }
            }
        }
        for (int32 Y = 0; Y < FCityGrid::Size; ++Y)
        {
            for (int32 X = 0; X < FCityGrid::Size; ++X)
            {
                const FIntPoint Site(X, Y);
                const FCityCell& Lot = *Grid->Find(Site);
                if (Lot.FireTime <= 0.0f && Lot.Exposure <= 0.0f && Lot.Deaths == 0 && Lot.Damage == 0) continue;
                FVector2D Marker;
                if (!Controller->ProjectWorldLocationToScreen(FCityGrid::Center(Site) + FVector(0, 0, 153), Marker)) continue;
                Marker /= Layout.Scale;
                if (Layout.Dock.Contains(Marker) || Layout.Command.Contains(Marker) || (bEraPanelOpen && Layout.EraPanel().Contains(Marker))) continue;
                const FString Tag = Lot.FireTime > 0.0f ? TEXT("FIRE") : Lot.Exposure > 0.0f ? TEXT("ILL")
                    : Lot.bFlooded ? TEXT("FLOOD") : Lot.bRepairing ? TEXT("REPAIR")
                    : Lot.Damage > 0 ? FString::Printf(TEXT("-%d%%"), Lot.Damage) : FString::Printf(TEXT("%d lost"), Lot.Deaths);
                const FHUDRect Flag{float(Marker.X) - 24, float(Marker.Y) - 9, 48, 18};
                Rounded(Flag, Lot.Exposure > 0.0f ? Color({100, 60, 105}) : Warm);
                FitLabel(Tag, Panel, Flag.X + 5, Flag.Y + 1, Flag.W - 10, .76f);
            }
        }
    }
    if (bVillageEra)
    {
        const int32 Step = Controller->TutorialStep;
        const FHUDRect R = Layout.Guide();
        const FHUDRect Fold = Layout.GuideToggle();
        Card(R);
        SetType(TEXT("Village objectives"), Text, {R.X + 10, R.Y + 3, R.W - 81, 25}, 13, 0, TEXT("Bold"));
        const FVector2D Chevron(Fold.X + Fold.W * .5f, Fold.Y + Fold.H * .5f);
        if (bObjectivesExpanded)
        {
            DrawLine(Chevron.X - 4, Chevron.Y - 2, Chevron.X, Chevron.Y + 2, Text, 1.5f);
            DrawLine(Chevron.X, Chevron.Y + 2, Chevron.X + 4, Chevron.Y - 2, Text, 1.5f);
        }
        else
        {
            DrawLine(Chevron.X - 2, Chevron.Y - 4, Chevron.X + 2, Chevron.Y, Text, 1.5f);
            DrawLine(Chevron.X + 2, Chevron.Y, Chevron.X - 2, Chevron.Y + 4, Text, 1.5f);
        }
        HoverAmount(Fold);
        int32 Completed = 0;
        for (int32 Index = 0; Index < CityStartingObjectiveCount; ++Index)
            Completed += (Controller->TutorialChecklist & (1 << Index)) != 0;
        SetType(FString::Printf(TEXT("%d / %d"), Completed, CityStartingObjectiveCount), Accent,
            {Fold.X - 45, R.Y + 4, 40, 23}, 11, 1, TEXT("Bold"));
        const FHUDRect Track {R.X + 10, R.Y + 30, R.W - 20, 5};
        Rounded(Track, Divider);
        Rounded({Track.X, Track.Y, Track.W * Completed / CityStartingObjectiveCount, Track.H}, Accent);
        if (bObjectivesExpanded)
        {
            for (int32 Index = 0; Index < CityStartingObjectiveCount; ++Index)
            {
                const bool bDone = (Controller->TutorialChecklist & (1 << Index)) != 0;
                const float Y = R.Y + 43 + Index * 18.f;
                if (Index == Step) Rounded({R.X + 8, Y, R.W - 16, 17}, AccentSoft);
                const FHUDRect Mark{R.X + 11, Y + 3, 12, 12};
                Rounded(Mark, bDone ? Accent : Divider);
                if (bDone) InkIcon(EInkIcon::Check, Mark.X, Mark.Y, Mark.W, Panel);
                SetType(Lessons[Index].Title, Index == Step ? Accent : Text, {R.X + 30, Y, R.W - 39, 17}, 10);
                Box({R.X + 9, Y + 17, R.W - 18, 1}, Divider);
            }
            if (Step >= 0)
            {
                TwoLines(Lessons[Step].Hint, Text, R.X + 9, R.Y + 51 + Layout.ObjectiveListHeight, R.W - 18, .90f);
                Button(Layout.GuideTool(), Step == CityStartingObjectiveCount - 1 ? TEXT("Inspect deliveries") : TEXT("Select build tool"), false, .90f);
            }
            else
                SetType(TEXT("Village foundations complete."), Accent,
                    {R.X + 10, R.Y + 48 + Layout.ObjectiveListHeight, R.W - 20, 24}, 11, 0, TEXT("Bold"));
        }
        const FHUDRect Charter = Layout.CharterShortcut();
        Rounded(Charter, FMath::Lerp(Accent, Raised, HoverAmount(Charter)));
        SetType(Board->GetEraShiftRemaining() > 0.0f ? TEXT("Shift underway")
            : Grid->CanAdvanceEra() ? TEXT("Industrial Charter ready  →") : TEXT("View Industrial Charter  →"),
            Panel, Charter.Inset(4), 11, .5f, TEXT("Bold"));
        Button(Layout.BuildListShortcut(true), TEXT("Build list"), bEraPanelOpen && EraPanelPage == EraBuildListPanel);
    }
    else if (bCampaign)
    {
        const FHUDRect Guide = Layout.LaterGuide();
        Card(Guide);
        const ECityEra Stage = Grid->GetEra();
        const TCHAR* Title = Stage == ECityEra::Industrial ? TEXT("Industrial objectives")
            : Stage == ECityEra::Modern ? TEXT("Modern objectives") : TEXT("Futuristic objectives");
        SetType(Title, Text, {Guide.X + 10, Guide.Y + 3, Guide.W - 20, 25}, 13, 0, TEXT("Bold"));
        Rule(Guide, 31);
        const auto Objectives = EraObjectives(*Grid);
        for (int32 Index = 0; Index < Objectives.Num(); ++Index)
        {
            const FHUDRect R = Layout.LaterObjective(Index);
            const auto& Objective = Objectives[Index];
            if (HoverAmount(R) > 0) Rounded(R, Hover);
            const FHUDRect Mark{R.X + 2, R.Y + 4, 13, 13};
            Rounded(Mark, Objective.bComplete ? Accent : Divider);
            if (Objective.bComplete) InkIcon(EInkIcon::Check, Mark.X, Mark.Y, Mark.W, Panel);
            SetType(Objective.Title, Text, {R.X + 21, R.Y, R.W - 32, R.H}, 10);
            Box({R.X, R.Y + R.H, R.W, 1}, Divider);
        }
        const TCHAR* Action = Stage == ECityEra::Industrial ? TEXT("View Modern Charter")
            : Stage == ECityEra::Modern ? TEXT("View Futuristic Charter") : TEXT("Era completed");
        if (Board->GetEraShiftRemaining() > 0.f) Action = TEXT("Shift underway");
        else if (Grid->CanAdvanceEra()) Action = TEXT("Charter ready  →");
        Button(Layout.CharterShortcut(false), Action, bEraPanelOpen && EraPanelPage == 2, .91f);
        Button(Layout.BuildListShortcut(false), TEXT("Build list"), bEraPanelOpen && EraPanelPage == EraBuildListPanel);
    }
    if (bCityMenuOpen)
    {
        Card(Layout.FileTray());
        Button(Layout.File(0), TEXT("Save"));
        Button(Layout.File(1), TEXT("Load"));
        Button(Layout.Sound(), TEXT("SFX"), bInterfaceSound);
        Button(Layout.Music(), TEXT("Music"), bMusic);
    }
    if (bCampaign)
    {
        const double Now = FPlatformTime::Seconds();
        const float Remaining = Board->GetEraShiftRemaining();
        const bool bShifting = Remaining > 0.0f;
        const float CelebrationAge = float(Now - EraCelebrationStartedAt);
        const bool bCelebrating = !bShifting && EraCelebrationStartedAt > 0.0 && CelebrationAge < 5.5f;
        const bool bOffering = !bShifting && !bCelebrating && bCharterReadyNotice
            && EraOfferStartedAt > 0.0 && Now - EraOfferStartedAt < 9.0;
        if (bShifting || bCelebrating || bOffering)
        {
            const FHUDRect Toast = Layout.EraToast(bShifting ? 0.0 : bCelebrating ? EraCelebrationStartedAt : EraOfferStartedAt);
            if (bCelebrating && CelebrationAge < 3.15f)
            {
                const FLinearColor Confetti[] = {Gold, Color({227, 101, 68}), Color({78, 158, 139}),
                    Color({118, 92, 161}), Color({247, 218, 141}), Color({119, 179, 84})};
                FRandomStream Random(51347);
                const float Alpha = 1.0f - FMath::SmoothStep(2.05f, 3.15f, CelebrationAge);
                for (int32 Piece = 0; Piece < 52; ++Piece)
                {
                    const float Side = Piece % 2 == 0 ? -1.0f : 1.0f;
                    const float StartX = Side < 0.0f ? Toast.X : Toast.X + Toast.W;
                    const float SpeedX = Random.FRandRange(43.0f, 178.0f);
                    const float SpeedY = Random.FRandRange(-151.0f, -29.0f);
                    const float StartY = Toast.Y + Random.FRandRange(21.0f, 92.0f);
                    const float Turn = Random.FRandRange(1.2f, 6.8f) * CelebrationAge + Random.FRandRange(0.0f, UE_TWO_PI);
                    const float Size = Random.FRandRange(2.6f, 6.0f);
                    const float X = StartX + Side * (22.0f + SpeedX * CelebrationAge) + 13.0f * FMath::Sin(Turn);
                    const float Y = StartY + (SpeedY + 56.0f * CelebrationAge) * CelebrationAge;
                    const float DX = Size * FMath::Cos(Turn);
                    const float DY = Size * FMath::Sin(Turn);
                    DrawLine(X - DX, Y - DY, X + DX, Y + DY,
                        Confetti[Piece % UE_ARRAY_COUNT(Confetti)].CopyWithNewOpacity(Alpha), 3.1f);
                }
            }

            Card(Toast);
            const float TextX = Toast.X + 63;
            InkIcon(bCelebrating ? EInkIcon::Town : EInkIcon::Time, Toast.X + 15, Toast.Y + 14, 37, Accent);
            const ECityEra Era = bCelebrating ? Grid->GetEra() : ECityEra(int32(Grid->GetEra()) + 1);
            const TCHAR* EraName = FCityGrid::EraName(Era);
            const TCHAR* Heading = bCelebrating ? TEXT("A NEW ERA BEGINS") : bShifting ? TEXT("SHIFT UNDERWAY") : TEXT("READY TO SHIFT");
            SetType(Heading, Accent, {TextX, Toast.Y + 8, Toast.W - 78, 21}, 10, 0, TEXT("Bold"));
            SetType(EraName, Text, {TextX, Toast.Y + 30, Toast.W - (bOffering ? 196.f : 138.f), 24}, 17, 0, TEXT("Bold"));
            if (bShifting)
            {
                SetType(FString::Printf(TEXT("%ds"), FMath::CeilToInt(Remaining)), Accent,
                    {Toast.X + Toast.W - 59, Toast.Y + 28, 45, 28}, 17, 1, TEXT("Bold"));
                const FHUDRect Track{Toast.X + 14, Toast.Y + 67, Toast.W - 28, 7};
                Rounded(Track, Divider);
                Rounded({Track.X, Track.Y, Track.W * (1.0f - Remaining / ACityBoard::EraShiftDelay), Track.H}, Accent);
            }
            else if (bOffering)
            {
                SetType(TEXT("Your charter is ready."), Quiet, {TextX, Toast.Y + 56, Toast.W - 196, 19}, 10);
                const FHUDRect Action = Layout.EraToastAction(Toast);
                Rounded(Action, FMath::Lerp(Accent, Raised, HoverAmount(Action)));
                SetType(TEXT("Shift era  →"), Panel, Action.Inset(3), 11, .5f, TEXT("Bold"));
            }
            else
            {
                SetType(TEXT("New buildings and city policies are available."), Quiet, {TextX, Toast.Y + 55, Toast.W - 79, 20}, 10);
            }
        }
    }
    if (!bPointerOverControl)
    {
        HoveredButton.Reset();
    }
    Canvas->Canvas->PopTransform();
}

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
void TickEraShift(ACityBoard& Board, float Seconds)
{
    const ECitySpeed Speed = Board.GetClock().GetSpeed();
    Board.GetClock().SetSpeed(ECitySpeed::Paused);
    static_cast<AActor&>(Board).Tick(Seconds);
    Board.GetClock().SetSpeed(Speed);
}

bool FinishEraShift(ACityBoard& Board)
{
    if (Board.GetEraShiftRemaining() <= 0.0f) return false;
    const uint32 Before = Board.GetCompletedEraShifts();
    TickEraShift(Board, Board.GetEraShiftRemaining());
    return Board.GetCompletedEraShifts() == Before + 1;
}

class FCaptureCityHUD : public IAutomationLatentCommand
{
public:
    FCaptureCityHUD(TFunction<void()> InOpenPanel, FString InFile, FAutomationTestBase* InTest)
        : OpenPanel(MoveTemp(InOpenPanel)), File(MoveTemp(InFile)), Test(InTest)
    {
    }

    bool Update() override
    {
        if (FramesUntilCapture > 0)
        {
            if (FramesUntilCapture == 3)
            {
                OpenPanel();
            }
            --FramesUntilCapture;
            return false;
        }
        if (RequestedAt == 0.0)
        {
            RequestedAt = FPlatformTime::Seconds();
            FScreenshotRequest::RequestScreenshot(File, File.EndsWith(TEXT("Charter.png")), false);
            return false;
        }
        if (FScreenshotRequest::IsScreenshotRequested() && FPlatformTime::Seconds() - RequestedAt < 15.0)
        {
            return false;
        }
        Test->TestTrue(TEXT("The viewport wrote the HUD preview"), FPaths::FileExists(File));
        return true;
    }

private:
    TFunction<void()> OpenPanel;
    FString File;
    FAutomationTestBase* Test;
    double RequestedAt = 0.0;
    int32 FramesUntilCapture = 3;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTitleMenuTest, "CityPrototype.UI.TitleMenu",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityTitleMenuTest::RunTest(const FString& Parameters)
{
    FString Folder;
    if (!FParse::Param(FCommandLine::Get(), TEXT("CityMenuQA")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder)) return false;
    auto* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    auto* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestTrue(TEXT("The title shows a lit, populated Modern waterfront"), Board && HUD && Controller->IsAtTitle()
        && Board->GetGrid().GetEra() == ECityEra::Modern && Board->GetGrid().GetOccupiedHomes() >= 60
        && Board->GetClock().NightBlend() > .9f)) return false;
    const auto Key = [Controller](FKey Input)
    {
        FInputKeyEventArgs Event;
        Event.Key = Input;
        Event.Event = IE_Pressed;
        Controller->InputKey(Event);
        Event.Event = IE_Released;
        Controller->InputKey(Event);
    };
    int32 Width, Height;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](int32 Row)
    {
        const auto R = Layout.TitleRow(Row, HUD->bTitleOptions);
        return HUD->HandleClick(FVector2D(R.X+.5f*R.W, R.Y+.5f*R.H) * Layout.Scale);
    };
    if (FParse::Param(FCommandLine::Get(), TEXT("CityMenuLoadTest")))
    {
        TestTrue(TEXT("Audio preferences survived a restart"), !HUD->bMusic && !HUD->bInterfaceSound);
        TestTrue(TEXT("Existing slot enables Load Game"), Controller->bTitleSaveAvailable);
        Key(EKeys::Gamepad_DPad_Down);
        Key(EKeys::Gamepad_FaceButton_Bottom);
        TestTrue(TEXT("Load restores the founded city, mayor, camera and tutorial"), !Controller->IsAtTitle()
            && Controller->CityName == TEXT("Linden Quay") && Controller->MayorName == TEXT("Amara Chen")
            && Controller->TutorialStep == 1 && Board->GetGrid().IsVillage() && FMath::IsNearlyEqual(Controller->Zoom, 1880.f));
        return true;
    }
    if (!TestFalse(TEXT("The isolated first run has no saved city"), Controller->bTitleSaveAvailable)) return false;
    Key(EKeys::F5);
    Click(1);
    TestTrue(TEXT("Unavailable Load and the in-game save key leave the title and disk intact"),
        Controller->IsAtTitle() && !Controller->HasSavedCity());
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([]{}, FPaths::Combine(Folder, TEXT("Title.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Click, Key, Layout]
    {
        Click(3);
        TestEqual(TEXT("How to Play opens on the first illustrated page"), HUD->HowToPlayPage, 0);
        Key(EKeys::Right);
        TestEqual(TEXT("Keyboard navigation advances one page"), HUD->HowToPlayPage, 1);
        const FHUDRect Ages = Layout.HandbookTab(3);
        HUD->HandleClick(FVector2D(Ages.X + Ages.W * .5f, Ages.Y + Ages.H * .5f) * Layout.Scale);
        TestEqual(TEXT("The era transition guide opens from its tab"), HUD->HowToPlayPage, 3);
    }, FPaths::Combine(Folder, TEXT("HowToPlay.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Click, Key]()
    {
        Key(EKeys::Escape);
        TestTrue(TEXT("Leaving the guide restores focus to How to Play"), HUD->HowToPlayPage == INDEX_NONE && HUD->TitleSelection == 3);
        Click(2);
        TestTrue(TEXT("Options opens and default audio is on"), HUD->bTitleOptions && HUD->bMusic && HUD->bInterfaceSound);
        Key(EKeys::Enter);
        Click(1);
        TestTrue(TEXT("Both audio preferences toggle independently"), !HUD->bMusic && !HUD->bInterfaceSound);
    }, FPaths::Combine(Folder, TEXT("Options.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Board, Controller, Click, Key]()
    {
        Key(EKeys::Escape);
        TestTrue(TEXT("Back restores focus to Options"), !HUD->bTitleOptions && HUD->TitleSelection == 2);
        Click(0);
        if (!TestTrue(TEXT("Start opens the founding form"),HUD->CharterWidget.IsValid())) return;
        HUD->CloseCharter();
        TestTrue(TEXT("Back returns to the populated city without a save"),Controller->IsAtTitle() && !Controller->HasSavedCity());
        Click(0);
        HUD->CityField->SetText(FText::FromString(TEXT("Linden Quay")));
        HUD->MayorField->SetText(FText::FromString(TEXT("Amara Chen")));
    }, FPaths::Combine(Folder, TEXT("Charter.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Board, Controller]()
    {
        HUD->CityField->SetText(FText::GetEmpty());
        HUD->MayorField->SetText(FText::GetEmpty());
        HUD->SubmitCharter();
        TestTrue(TEXT("Blank names keep the charter open"),Controller->IsAtTitle());
        HUD->CityField->SetText(FText::FromString(TEXT(" Linden Quay ")));
        HUD->MayorField->SetText(FText::FromString(TEXT(" Amara Chen ")));
        HUD->SubmitCharter();
        TestTrue(TEXT("The new map has only natural land and starts in month one"),
            !Controller->IsAtTitle() && Controller->CityName == TEXT("Linden Quay") && Controller->MayorName == TEXT("Amara Chen")
            && Board->GetGrid().IsVillage() && Board->GetGrid().GetMonth()==1 && Controller->TutorialStep==0
            && !Board->GetGrid().HasGrainPetition() && !Controller->HasSavedCity());
        for (const auto& Tile : Board->GetGrid().Snapshot().Tiles)
            if (Tile.Use || Tile.Landscaping || Tile.bLine || Tile.bPipe || Tile.bRail)
            { AddError(TEXT("A showcase improvement leaked into the new city")); break; }
    }, FPaths::Combine(Folder, TEXT("Start.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Layout]
    {
        const FHUDRect Shortcut = Layout.CharterShortcut();
        TestTrue(TEXT("The left charter shortcut opens the requirements alongside the objectives"),
            HUD->HandleClick(FVector2D(Shortcut.X + Shortcut.W * .5f, Shortcut.Y + Shortcut.H * .5f) * Layout.Scale)
            && HUD->bEraPanelOpen && HUD->EraPanelPage == 2 && HUD->bObjectivesExpanded);
    }, FPaths::Combine(Folder, TEXT("IndustrialCharter.png")), this));
    ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, Controller, Board, HUD, Layout]()
    {
        const auto ClickAt = [HUD, Layout](FHUDRect R)
        {
            return HUD->HandleClick(FVector2D(R.X + R.W * .5f, R.Y + R.H * .5f) * Layout.Scale);
        };
        const FCityGrid& Grid = Board->GetGrid();
        const FIntPoint RoadLot(9, 33), Cottage(9, 34), Well(12, 34);
        const ECityLandscaping OriginalGround = Grid.Find(RoadLot)->Landscaping;
        const int32 StartCash = Grid.GetCash();
        TestTrue(TEXT("The objectives list can be collapsed and reopened"),
            HUD->bObjectivesExpanded && ClickAt(Layout.GuideToggle()) && !HUD->bObjectivesExpanded
            && ClickAt(Layout.GuideToggle()) && HUD->bObjectivesExpanded);
        TestTrue(TEXT("A road drag creates one history entry"), Board->BuildRoad({8, 33}, {14, 33}, false)
            && Board->CanReplayPlacement(false) && !Board->CanReplayPlacement(true));
        const int32 RoadCash = Grid.GetCash();
        Controller->CheckTutorial();
        TestEqual(TEXT("The lane advances the guide"), Controller->TutorialStep, 1);
        TestTrue(TEXT("Undo removes the entire lane, restores ground and cash, and reopens the road objective"),
            ClickAt(Layout.History(0)) && Grid.GetCash() == StartCash && Grid.Find({14, 33})->Use == ECityUse::Empty
            && Grid.Find(RoadLot)->Landscaping == OriginalGround && Controller->TutorialStep == 0 && Controller->TutorialChecklist == 0);
        TestTrue(TEXT("Redo restores the entire lane and its cost"), ClickAt(Layout.History(1)) && Grid.GetCash() == RoadCash
            && Grid.Find({14, 33})->Use == ECityUse::Road && Controller->TutorialStep == 1);

        const auto Zone = FCityGrid::AreaRectangle(Cottage, {10, 34});
        TestTrue(TEXT("The starter zoning drag spans two lots"), Board->PlaceAreaRectangle(Zone, ECityTool::VillageCottage));
        const int32 ZoneCash = Grid.GetCash();
        Board->Paint(Well, Well, ECityTool::VillageWell);
        const int32 WellCash = Grid.GetCash();
        TestTrue(TEXT("Undo removes a placed building and leaves the cottage zone"), Grid.Find(Well)->Use == ECityUse::VillageWell
            && ClickAt(Layout.History(0)) && Grid.Find(Well)->Use == ECityUse::Empty && Grid.GetCash() == ZoneCash
            && Grid.Find(Cottage)->Use == ECityUse::VillageCottage);
        Board->Paint(RoadLot, RoadLot, ECityTool::VillageWell);
        TestTrue(TEXT("A failed placement leaves Redo available"), Board->CanReplayPlacement(true));
        TestTrue(TEXT("Undo and Redo treat a zoning rectangle as one edit"),
            ClickAt(Layout.History(0)) && Grid.GetCash() == RoadCash && Grid.Find({10, 34})->Use == ECityUse::Empty
            && ClickAt(Layout.History(1)) && Grid.GetCash() == ZoneCash && Grid.Find({10, 34})->Use == ECityUse::VillageCottage);
        TestTrue(TEXT("Redo restores the well and its cost"), ClickAt(Layout.History(1))
            && Grid.Find(Well)->Use == ECityUse::VillageWell && Grid.GetCash() == WellCash);
        TestTrue(TEXT("The town closes a report before the next Undo"),
            const_cast<FCityGrid&>(Grid).AdvanceBudget(FCityGrid::MonthDuration));
        const int32 CurrentMonth = Grid.GetMonth();
        const int32 CashAfterReport = Grid.GetCash();
        const float CurrentHour = Board->GetClock().GetHourOfDay();
        TestTrue(TEXT("Undo still refunds the well after month close without rewinding the city"),
            ClickAt(Layout.History(0)) && Grid.GetCash() == CashAfterReport + FCityGrid::Cost(ECityTool::VillageWell)
            && Grid.GetMonth() == CurrentMonth && Grid.GetVillage().Report.Month == CurrentMonth - 1
            && Board->GetClock().GetHourOfDay() == CurrentHour);
        TestTrue(TEXT("A new edit clears the redo branch"),
            Board->PlaceAreaRectangle(FCityGrid::AreaRectangle({12, 32}, {12, 32}), ECityTool::VillageCottage)
            && !Board->CanReplayPlacement(true));
        ClickAt(Layout.History(0));
        ClickAt(Layout.History(0));
        Controller->Zoom = Controller->TargetZoom = 1880.f;
        Controller->SaveCity();
        TestTrue(TEXT("Gameplay saved the city for next launch"), Controller->HasSavedCity());
    }, FPaths::Combine(Folder, TEXT("Saved.png")), this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityHUDNavigationTest, "CityPrototype.UI.MenuNavigation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityHUDNavigationTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestNotNull(TEXT("The game has a HUD"), HUD) || !TestNotNull(TEXT("The game has a city"), Board))
    {
        return false;
    }

    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    if (!TestTrue(TEXT("The game has an active viewport"), Width > 0 && Height > 0))
    {
        return false;
    }
    const FHUDLayout Layout(Width, Height, true);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * 0.5f, Rect.Y + Rect.H * 0.5f) * Layout.Scale);
    };
    const auto OpenPower = [Layout, Click]()
    {
        Click(Layout.DockTab(UtilitiesSlot));
        Click(Layout.TrayItem(0, 2));
    };

    HUD->CloseMenus();
    TestTrue(TEXT("All three interface sounds are loaded"), HUD->OpenSound && HUD->BackSound && HUD->SelectSound);
    const USoundWave* Score = Cast<USoundWave>(HUD->BackgroundMusic);
    TestTrue(TEXT("The original score is loaded and loops"), Score && Score->bLooping && Score->Duration > 90.0f);
    TestTrue(TEXT("Music can be muted without muting menu feedback"), Click(Layout.CityMenu()) && Click(Layout.Music()) && !HUD->bMusic && HUD->bInterfaceSound);
    TestTrue(TEXT("Menu feedback can be muted independently"), Click(Layout.Music()) && Click(Layout.Sound()) && HUD->bMusic && !HUD->bInterfaceSound);
    Click(Layout.Sound());
    Click(Layout.CityMenu());
    TestFalse(TEXT("Map layers start collapsed to make room for the map"), HUD->bLayersOpen);
    TestTrue(TEXT("The map layer panel opens"), Click(Layout.LayersButton()) && HUD->bLayersOpen);
    TestTrue(TEXT("The map layer panel collapses"), Click(Layout.LayersButton()) && !HUD->bLayersOpen);
    TestFalse(TEXT("A collapsed layer control releases its space to the map"),
        HUD->IsOverPanel(FVector2D(Layout.Layer(0).X + 5, Layout.Layer(0).Y + 8) * Layout.Scale));
    TestTrue(TEXT("The map layer panel reopens"), Click(Layout.LayersButton()) && HUD->bLayersOpen);
    TestTrue(TEXT("Demand controls open the Growth advisor"), Click(Layout.Demand(0)) && HUD->Advisor == ECityAdvisor::Planning);
    HUD->CloseMenus();
    OpenPower();
    TestTrue(TEXT("The Power submenu accepts Back"), Click(Layout.TrayBack(Layout.TrayPanel(ECityBuildMenu::Power, &Board->GetGrid()))));
    TestTrue(TEXT("Utilities opens the Water submenu"), Click(Layout.TrayItem(1, 2)));
    TestTrue(TEXT("The Water submenu selects Pipe"), Click(Layout.TrayItem(1, 2)) && Controller->GetTool() == ECityTool::Pipe);
    TestTrue(TEXT("Selecting Pipe opens the water layer"), Board->GetOverlay() == ECityOverlay::Water);

    OpenPower();
    const FVector2D MapPoint(Layout.Dock.X * Layout.Scale - 1, Layout.Dock.Y * Layout.Scale);
    TestTrue(TEXT("The first click outside a build menu dismisses it"), HUD->HandleClick(MapPoint));
    TestFalse(TEXT("The next click at the same point is available to the map"), HUD->HandleClick(MapPoint));

    TestTrue(TEXT("The City Needs shortcut opens the advisor"), Click(Layout.Needs()));
    if (Board->GetGrid().GetServiceGaps(ECityService::Power).Num() < 2)
    {
        Board->PlaceAreaRectangle(FCityGrid::AreaRectangle({54, 53}, {55, 53}), ECityTool::Residential);
    }
    const TConstArrayView<FIntPoint> PowerGaps = Board->GetGrid().GetServiceGaps(ECityService::Power);
    if (TestTrue(TEXT("The warning has multiple lots to navigate"), PowerGaps.Num() >= 2))
    {
        TestTrue(TEXT("Clicking a warning focuses its first affected lot"), Click(Layout.NeedsWarning(1))
            && Controller->GetServiceTarget() == PowerGaps[0]);
        TestTrue(TEXT("Clicking the same warning advances to the next lot"), Click(Layout.NeedsWarning(1))
            && Controller->GetServiceTarget() == PowerGaps[1]);
        int32 WarningBars = 0;
        int32 FocusBars = 0;
        for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (Mesh->GetFName() == TEXT("ServiceGap")) WarningBars = Mesh->GetInstanceCount();
            if (Mesh->GetFName() == TEXT("ServiceFocus")) FocusBars = Mesh->GetInstanceCount();
        }
        TestEqual(TEXT("The current warning outlines every other affected lot"), WarningBars, (PowerGaps.Num() - 1) * 4);
        TestEqual(TEXT("The camera target has its own outline"), FocusBars, 4);
    }
    TestTrue(TEXT("The Power action opens its map layer"), Click(Layout.NeedsAction(1)) && Board->GetOverlay() == ECityOverlay::Power);
    if (const TConstArrayView<FIntPoint> GarbageLots = Board->GetGrid().GetServiceGaps(ECityService::Garbage); !GarbageLots.IsEmpty())
    {
        const int32 GarbageRow = static_cast<int32>(ECityService::Garbage);
        TestTrue(TEXT("Garbage warnings focus an affected lot and open the waste layer"), Click(Layout.NeedsWarning(GarbageRow))
            && Controller->GetServiceTarget() == GarbageLots[0] && Board->GetOverlay() == ECityOverlay::Waste);
        TestTrue(TEXT("A built lot with a backlog displays a trash badge"), Board->GetLotWarnings().ContainsByPredicate(
            [](const FCityLotWarning& Warning) { return Warning.bGarbage; }));
        TestTrue(TEXT("The Waste map button uses the waste layer"), Click(Layout.NeedsAction(GarbageRow))
            && Board->GetOverlay() == ECityOverlay::Waste);
        HUD->CloseMenus();
        TestTrue(TEXT("The service alert strip opens City Needs and locates a garbage warning"), Click(Layout.Alert(GarbageRow))
            && HUD->IsShowingNeeds() && Controller->GetServiceTarget().IsSet() && Board->GetOverlay() == ECityOverlay::Waste);
    }
    TestTrue(TEXT("The Transport page can open the traffic map"), Click(Layout.AdvisorTab(3))
        && Click(Layout.AdvisorAction()) && Board->GetOverlay() == ECityOverlay::Traffic);
    TestTrue(TEXT("The Growth page links to zoning"), Click(Layout.AdvisorTab(1)) && Click(Layout.GrowthAction())
        && Click(Layout.TrayItem(2, 3)) && Click(Layout.TrayItem(0, 1)) && Controller->GetTool() == ECityTool::Industrial);
    TestTrue(TEXT("The Streets submenu still selects traffic signals"), Click(Layout.DockTab(RoadsSlot))
        && Click(Layout.TrayItem(1, UE_ARRAY_COUNT(StreetTools))) && Controller->GetTool() == ECityTool::Signal);
    const bool bHospitalUnlocked = Board->GetGrid().IsCivicUnlocked(ECityTool::Hospital);
    TestTrue(TEXT("Hospital placement follows its unlock status"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(0, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(1, 2))
        && Controller->GetTool() == (bHospitalUnlocked ? ECityTool::Hospital : ECityTool::Signal));
    if (bHospitalUnlocked)
    {
        Click(Layout.DockTab(CivicSlot));
        Click(Layout.TrayItem(0, UE_ARRAY_COUNT(CivicCategories)));
    }
    TestTrue(TEXT("The Clinic is now a placement tool"), Click(Layout.TrayItem(0, 2)) && Controller->GetTool() == ECityTool::Clinic);
    TestTrue(TEXT("Police and fire are available under Civic Safety"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(1, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(0, 2))
        && Controller->GetTool() == ECityTool::Police && Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(1, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(1, 2))
        && Controller->GetTool() == ECityTool::Fire);
    TestTrue(TEXT("The school and library are available under Education"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(2, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(0, 3))
        && Controller->GetTool() == ECityTool::School && Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(2, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(2, 3))
        && Controller->GetTool() == ECityTool::Library);
    const int32 CultureCount = AvailableCivicBuildings(*CivicCategory(ECityBuildMenu::Culture), &Board->GetGrid()).Num();
    TestTrue(TEXT("The fountain is available under Parks"), Click(Layout.DockTab(ParksSlot)) && Click(Layout.TrayItem(0, 1))
        && Controller->GetTool() == ECityTool::Park);
    const bool bCollegeUnlocked = Board->GetGrid().IsCivicUnlocked(ECityTool::College);
    TestTrue(TEXT("College placement follows its unlock status"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(2, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(1, 3))
        && Controller->GetTool() == (bCollegeUnlocked ? ECityTool::College : ECityTool::Park));
    HUD->CloseMenus();
    const ECityTool BeforeMuseum = Controller->GetTool();
    const bool bMuseumUnlocked = Board->GetGrid().IsCivicUnlocked(ECityTool::Museum);
    TestTrue(TEXT("Museum placement follows its unlock status"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(3, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(0, CultureCount))
        && Controller->GetTool() == (bMuseumUnlocked ? ECityTool::Museum : BeforeMuseum));
    HUD->CloseMenus();
    TestTrue(TEXT("Culture and Tourism exposes the market and hotel placement tools"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(3, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(1, CultureCount))
        && Controller->GetTool() == ECityTool::MarketGrounds && Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(3, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(2, CultureCount))
        && Controller->GetTool() == ECityTool::Hotel);
    TestTrue(TEXT("Both landscaping choices can be selected through the dock"), Click(Layout.DockTab(TerrainSlot))
        && Click(Layout.TrayItem(0, 2)) && Controller->GetTool() == ECityTool::ClearTrees
        && Click(Layout.DockTab(TerrainSlot)) && Click(Layout.TrayItem(1, 2)) && Controller->GetTool() == ECityTool::PlantTrees);
    TestTrue(TEXT("Both sanitation buildings can be selected through Civic"), Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(4, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(0, 2))
        && Controller->GetTool() == ECityTool::WasteTransfer && Click(Layout.DockTab(CivicSlot))
        && Click(Layout.TrayItem(4, UE_ARRAY_COUNT(CivicCategories))) && Click(Layout.TrayItem(1, 2))
        && Controller->GetTool() == ECityTool::Recycling);
    const FIntPoint TransferLot(11, 32), RecyclingLot(12, 32);
    const int32 StartingWaste = Board->GetGrid().GetServiceNeeds().GarbageUnits;
    TOptional<FCitySnapshot> SettledGovernance;
    if (StartingWaste == 108 && Board->GetGrid().CanApply(TransferLot, ECityTool::WasteTransfer)
        && Board->GetGrid().CanApply(RecyclingLot, ECityTool::Recycling))
    {
        const FCitySnapshot OriginalWaste = Board->GetGrid().Snapshot();
        FCityClock& Clock = Board->GetClock();
        const ECitySpeed OriginalSpeed = Clock.GetSpeed();
        const float OriginalHour = Clock.GetHourOfDay();
        Board->Paint(TransferLot, TransferLot, ECityTool::WasteTransfer);
        Board->Paint(RecyclingLot, RecyclingLot, ECityTool::Recycling);
        Clock.SetSpeed(ECitySpeed::Quadruple);
        AActor& BoardActor = *Board;
        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            BoardActor.Tick(0.125f);
        }
        TestTrue(TEXT("Both suggested River Valley sites process waste"), Board->GetGrid().Find(TransferLot)->WasteHandled > 0
            && Board->GetGrid().Find(RecyclingLot)->WasteHandled > 0);
        TestTrue(TEXT("Two monthly collections clear the demonstration backlog"),
            Board->GetGrid().GetServiceNeeds().GarbageUnits == 0);
        TestTrue(TEXT("Restore the demonstration backlog for the captures"), Board->RestoreCity(OriginalWaste));
        Clock.SetSpeed(OriginalSpeed);
        Clock.SetHourOfDay(OriginalHour);
    }
    if (StartingWaste == 108)
    {
        const FCitySnapshot Original = Board->GetGrid().Snapshot();
        FCityClock& Clock = Board->GetClock();
        const ECitySpeed OriginalSpeed = Clock.GetSpeed();
        const float OriginalHour = Clock.GetHourOfDay();
        const auto HallTab = [Layout, Click](ECityHallPage Page) { return Click(Layout.CityHallTab(static_cast<int32>(Page))); };
        HUD->CloseMenus();
        TestTrue(TEXT("The city treasury opens City Hall"), Click(Layout.TreasuryButton())
            && HUD->Advisor == ECityAdvisor::Treasury && HUD->CityHallPage == ECityHallPage::Budget);
        TestTrue(TEXT("The tax page stages a rate without changing city policy"), HallTab(ECityHallPage::Taxes)
            && Click(Layout.PolicyStep(Layout.PolicyRow(0, 43, 36), true))
            && Board->GetGrid().GetTaxRates().X == 8 && Board->GetGrid().GetBudgetDraft().TaxRates.X == 9);
        TestTrue(TEXT("The funding page stages sanitation through the viewport"), HallTab(ECityHallPage::Funding)
            && Click(Layout.PolicyStep(Layout.PolicyRow(static_cast<int32>(ECityDepartment::Sanitation)), true))
            && Board->GetGrid().GetFunding(ECityDepartment::Sanitation) == 100);
        TestTrue(TEXT("The council vote commits the whole budget and updates happiness"), Click(Layout.AdvisorTab(1))
            && Click(Layout.HallLink(0, 326)) && Board->GetGrid().GetTaxRates().X == 9
            && !Board->GetGrid().GetPolitics().bBudgetDraft && HUD->RecentHappinessChange.IsSet()
            && Board->GetGrid().GetFunding(ECityDepartment::Sanitation) == 110);
        TestTrue(TEXT("The catalog pages through its ordinances"), HallTab(ECityHallPage::Laws)
            && Click(Layout.PageArrow(true)) && HUD->LawPage == 1 && Click(Layout.PageArrow(false)) && HUD->LawPage == 0);
        TestTrue(TEXT("The council approves recycling pickup and records an ordinance vote"),
            Click(Layout.PolicyToggle(Layout.LawRow(0))) && HUD->CityHallPage == ECityHallPage::Council
            && Board->GetGrid().IsOrdinanceActive(ECityOrdinance::RecyclingPickup)
            && Board->GetGrid().GetPolitics().LastLawVote.Kind == uint8(ECityVoteKind::Enact));
        TestTrue(TEXT("Residents can choose a campaign commitment from City Hall"), Click(Layout.AdvisorTab(2))
            && HUD->CityHallPage == ECityHallPage::Elections && Click(Layout.PromiseRow(0))
            && Board->GetGrid().GetPolitics().Pledges.Num() == 1);
        TestTrue(TEXT("A petition locates a real lot with a garbage warning"), HallTab(ECityHallPage::Petitions)
            && Click(Layout.PolicyRow(0, 47, 42)) && HUD->IsShowingServiceAlerts()
            && Controller->GetServiceTarget().IsSet()
            && Board->GetGrid().GetServiceGaps(ECityService::Garbage).Contains(*Controller->GetServiceTarget())
            && Board->GetOverlay() == ECityOverlay::Waste);
        TestTrue(TEXT("Petitions link to the neighbor offer and can sign it"), Click(Layout.HallLink(1, 326))
            && HUD->CityHallPage == ECityHallPage::Trade && HUD->RegionalPage == ECityRegionalPage::Waste
            && Click(Layout.PolicyToggle(Layout.RegionalRow(2, 61)))
            && Board->GetGrid().HasNeighborWasteContract());

        Clock.SetSpeed(ECitySpeed::Quadruple);
        AActor& BoardActor = *Board;
        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            BoardActor.Tick(0.125f);
        }
        const FCityMonthlyReport& Report = Board->GetGrid().GetLastBudget();
        TestTrue(TEXT("The funded contract clears the showcase backlog and appears on the closed budget"),
            Report.NeighborCollected > 0 && Report.NeighborCost == Report.NeighborCollected + FCityGrid::NeighborWasteRetainer
            && Report.WasteAfter == 0 && Board->GetGrid().GetServiceGaps(ECityService::Garbage).IsEmpty());
        TestTrue(TEXT("The contract can be canceled for future closes"), Click(Layout.PolicyToggle(Layout.RegionalRow(2, 61)))
            && !Board->GetGrid().HasNeighborWasteContract() && Board->GetGrid().GetBudgetForecast().NeighborCost == 0);
        SettledGovernance = Board->GetGrid().Snapshot();
        for (int32 Frame = 0; Frame < 40; ++Frame)
        {
            BoardActor.Tick(0.125f);
        }
        const FCityElectionResult& Election = Board->GetGrid().GetPolitics().LastElection;
        TestTrue(TEXT("The scheduled showcase election counts residents and judges the campaign pledge"),
            Election.Voters > 0 && Election.Kept == 1 && Election.Broken == 0);
        TestTrue(TEXT("Restore the playtest setup after exercising the policy pages"), Board->RestoreCity(Original));
        Clock.SetSpeed(OriginalSpeed);
        Clock.SetHourOfDay(OriginalHour);
        HUD->CloseMenus();
        TestTrue(TEXT("The map notification opens the mayor's inbox"), Click(Layout.NewsRibbon())
            && HUD->CityHallPage == ECityHallPage::Inbox && !Board->GetGrid().GetPolitics().Agenda.IsEmpty());
        if (HUD->bShowNewsHistory) Click(Layout.InboxMode());
        const int32 Requests = Board->GetGrid().GetPolitics().Agenda.Num();
        TestTrue(TEXT("A decision removes the addressed request and leaves a news entry"), Click(Layout.PageMiddle())
            && Board->GetGrid().GetPolitics().Agenda.Num() == Requests - 1
            && Board->GetGrid().GetPolitics().News.Last().Kind == uint8(ECityNewsKind::Resolution));
        TestTrue(TEXT("Reset the original inbox after the decision test"), Board->RestoreCity(Original));
        HUD->CloseMenus();
    }
    int32 CivicMeshes = 0;
    for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
    {
        const UStaticMesh* Asset = Mesh->GetStaticMesh();
        CivicMeshes += Asset && Mesh->GetFName() == Asset->GetFName()
            && Asset->GetPathName().StartsWith(TEXT("/Game/City/Diorama/Civic/"));
    }
    TestEqual(TEXT("All ten Blender civic meshes load in the running showcase"), CivicMeshes, CivicServiceCount);
    const FCityCivicSpec* ClinicSpec = FCityGrid::CivicSpec(ECityTool::Clinic);
    const FIntPoint CoverageTile(16, 20);
    Board->ShowCivicCoverage(CoverageTile, ClinicSpec, true);
    const auto HasCoverageOutline = [Board](FName Name)
    {
        for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (Mesh->GetFName() == Name)
            {
                return Mesh->GetInstanceCount() > 0;
            }
        }
        return false;
    };
    TestTrue(TEXT("An online civic site draws its coverage outline"), HasCoverageOutline(TEXT("CivicLive")));
    Board->ShowCivicCoverage(CoverageTile, ClinicSpec, false);
    TestTrue(TEXT("Potential coverage has a separate outline"), HasCoverageOutline(TEXT("CivicProjected"))
        && !HasCoverageOutline(TEXT("CivicLive")));
    Board->ShowCivicCoverage({}, nullptr, false);
    const FIntPoint LibraryTile(15, 32);
    if (Board->GetGrid().Find(LibraryTile)->Use == ECityUse::Library)
    {
        const bool bHasWarning = Board->GetLotWarnings().ContainsByPredicate([LibraryTile](const FCityLotWarning& Warning)
        {
            return Warning.bNeedsPower && Warning.bNeedsWater && FCityGrid::CellAt(Warning.Location) == LibraryTile;
        });
        TestTrue(TEXT("The demonstration library publishes both utility badges"), bHasWarning);
    }
    const auto MeadowTiles = [Board]()
    {
        TSet<FIntPoint> Result;
        for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (!Mesh->GetName().StartsWith(TEXT("Meadow")))
            {
                continue;
            }
            for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
            {
                FTransform Instance;
                if (Mesh->GetInstanceTransform(Index, Instance, true))
                {
                    Result.Add(FCityGrid::CellAt(Instance.GetLocation()));
                }
            }
        }
        return Result;
    };
    Board->SetOverlay(ECityOverlay::None);
    const TSet<FIntPoint> Undeveloped = MeadowTiles();
    if (TestTrue(TEXT("The playable meadow contains decorative lots"), Undeveloped.Num() >= 2))
    {
        const FCitySnapshot BeforeBuilding = Board->GetGrid().Snapshot();
        auto Site = Undeveloped.CreateConstIterator();
        const FIntPoint RoadLot = *Site;
        ++Site;
        const FIntPoint BuildingLot = *Site;
        Board->Paint(RoadLot, RoadLot, ECityTool::Road);
        Board->Paint(BuildingLot, BuildingLot, ECityTool::Clinic);
        const TSet<FIntPoint> Developed = MeadowTiles();
        TestTrue(TEXT("A new road clears its meadow decorations"), Board->GetGrid().Find(RoadLot)->Use == ECityUse::Road
            && !Developed.Contains(RoadLot));
        TestTrue(TEXT("Civic construction clears its whole plot"), Board->GetGrid().Find(BuildingLot)->Use == ECityUse::Clinic
            && !Developed.Contains(BuildingLot));
        TestEqual(TEXT("Decorations in surrounding lots are preserved"), Developed.Num(), Undeveloped.Num() - 2);
        TestTrue(TEXT("Restore the original demo after the placement check"), Board->RestoreCity(BeforeBuilding));
        const FIntRect OnePlot = FCityGrid::AreaRectangle(RoadLot, RoadLot);
        TestTrue(TEXT("The Clear vegetation brush removes an existing grove"), Board->PlaceAreaRectangle(OnePlot, ECityTool::ClearTrees)
            && !MeadowTiles().Contains(RoadLot));
        TestTrue(TEXT("The Plant trees brush draws trees on cleared land"), Board->PlaceAreaRectangle(OnePlot, ECityTool::PlantTrees)
            && MeadowTiles().Contains(RoadLot));
        TestTrue(TEXT("Restore the original meadow after the landscaping check"), Board->RestoreCity(BeforeBuilding));
    }

    FString CaptureFolder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), CaptureFolder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
        {
            HUD->CloseMenus();
            Click(Layout.Layer(0));
        }, FPaths::Combine(CaptureFolder, TEXT("CityDesk.png")), this));
        if (StartingWaste == 108)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Board, Controller, Layout]()
            {
                const auto VisibleWaste = HUD->WarningHits.FindLastByPredicate([HUD, Layout](const ACityHUD::FWarningHit& Hit)
                {
                    return Hit.Service == ECityService::Garbage && !HUD->IsOverPanel(Hit.Bounds.GetCenter() * Layout.Scale);
                });
                if (TestTrue(TEXT("The seeded backlog puts a clickable roof badge on the map"), VisibleWaste != INDEX_NONE))
                {
                    const ACityHUD::FWarningHit Badge = HUD->WarningHits[VisibleWaste];
                    TestTrue(TEXT("Clicking a roof badge jumps to its exact lot"), HUD->HandleClick(Badge.Bounds.GetCenter() * Layout.Scale)
                        && Controller->GetServiceTarget() == Badge.Lot && Board->GetOverlay() == ECityOverlay::Waste);
                }
            }, FPaths::Combine(CaptureFolder, TEXT("RoofBadge.png")), this));
        }
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
        {
            HUD->CloseMenus();
            Click(Layout.Layer(0));
            Click(Layout.Needs());
            Click(Layout.NeedsWarning(static_cast<int32>(ECityService::Garbage)));
        }, FPaths::Combine(CaptureFolder, TEXT("WasteWarnings.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
        {
            HUD->CloseMenus();
            Click(Layout.DockTab(CivicSlot));
            Click(Layout.TrayItem(4, UE_ARRAY_COUNT(CivicCategories)));
        }, FPaths::Combine(CaptureFolder, TEXT("Sanitation.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, OpenPower]()
        {
            HUD->CloseMenus();
            OpenPower();
        }, FPaths::Combine(CaptureFolder, TEXT("PowerSubmenu.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
        {
            HUD->CloseMenus();
            Click(Layout.DockTab(CivicSlot));
            Click(Layout.TrayItem(2, UE_ARRAY_COUNT(CivicCategories)));
        }, FPaths::Combine(CaptureFolder, TEXT("CivicCatalogue.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
        {
            HUD->CloseMenus();
            Click(Layout.Layer(0));
            Click(Layout.DockTab(TerrainSlot));
        }, FPaths::Combine(CaptureFolder, TEXT("Landscaping.png")), this));
        if (SettledGovernance)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
            {
                HUD->CloseMenus();
                Click(Layout.Needs());
                Click(Layout.HallLink(0, 265));
                Click(Layout.PolicyRow(0, 47, 42));
            }, FPaths::Combine(CaptureFolder, TEXT("Petitions.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
            {
                Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Trade)));
            }, FPaths::Combine(CaptureFolder, TEXT("WastePlans.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
            {
                Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Funding)));
            }, FPaths::Combine(CaptureFolder, TEXT("Funding.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
            {
                Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Taxes)));
                for (int32 Step = 0; Step < 6; ++Step)
                {
                    Click(Layout.PolicyStep(Layout.PolicyRow(0, 43, 36), true));
                }
            }, FPaths::Combine(CaptureFolder, TEXT("Taxes.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
            {
                Click(Layout.AdvisorTab(1));
                Click(Layout.HallLink(0, 326));
            }, FPaths::Combine(CaptureFolder, TEXT("Council.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
            {
                Click(Layout.AdvisorTab(2));
                Click(Layout.PromiseRow(0));
            }, FPaths::Combine(CaptureFolder, TEXT("Elections.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Layout, Click]()
            {
                Click(Layout.AdvisorTab(3));
                if (HUD->bShowNewsHistory) Click(Layout.InboxMode());
            }, FPaths::Combine(CaptureFolder, TEXT("MayorInbox.png")), this));
            ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Layout, Click, Settled = MoveTemp(*SettledGovernance)]()
            {
                Board->GetClock().SetSpeed(ECitySpeed::Paused);
                Board->RestoreCity(Settled);
                Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Budget)));
            }, FPaths::Combine(CaptureFolder, TEXT("ClosedBudget.png")), this));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTradeShowcaseTest, "CityPrototype.UI.RegionalTrade",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityTradeShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestNotNull(TEXT("A player HUD is available"), HUD) || !TestNotNull(TEXT("The city board is available"), Board)
        || !TestNotNull(TEXT("The traffic simulation is available"), Mobility)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    if (!TestTrue(TEXT("The diorama has a connected depot and both kinds of utility trade"), !Grid.GetFreightTerminals().IsEmpty()
        && Grid.GetUtilityTrade(ECityTradeUtility::Power).Exports > 0 && Grid.GetUtilityTrade(ECityTradeUtility::Water).Imports > 0))
    {
        return false;
    }
    FCitySnapshot Initial = Grid.Snapshot();
    Initial.MonthTime = 0;
    Initial.Trade.Materials = 0;
    Initial.Trade.Goods = 18;
    Initial.Trade.MaterialsImported = 0;
    Initial.Trade.GoodsExported = 0;
    Initial.Trade.FreightCash = 0;
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    const auto TickTrade = [Board, Mobility](int32 Frames)
    {
        AActor& BoardActor = *Board;
        AActor& Traffic = *Mobility;
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            BoardActor.Tick(0.125f);
            Traffic.Tick(0.125f);
        }
    };
    HUD->CloseMenus();
    TestTrue(TEXT("Transport exposes the trade depot"), Click(Layout.DockTab(TransportSlot)) && Click(Layout.TrayItem(0, UE_ARRAY_COUNT(TransportTools)))
        && Controller->GetTool() == ECityTool::TradeDepot);
    TestTrue(TEXT("City Hall can change a power deal from export to import"), Click(Layout.TreasuryButton())
        && Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Trade))) && Click(Layout.RegionalTab(0))
        && Click(Layout.DealMode(0)) && Grid.GetTradeMode(ECityTradeUtility::Power) == ECityTradeMode::Buy
        && Grid.GetUtilityTrade(ECityTradeUtility::Power).Imports > 0);
    TestTrue(TEXT("The water tab can sell directly to the region"), Click(Layout.RegionalTab(1))
        && Click(Layout.DealMode(1)) && Grid.GetTradeMode(ECityTradeUtility::Water) == ECityTradeMode::Sell
        && Grid.GetUtilityTrade(ECityTradeUtility::Water).Exports > 0);
    TestTrue(TEXT("Cargo toggles can stop scheduling future orders"), Click(Layout.RegionalTab(2))
        && Click(Layout.PolicyToggle(Layout.FreightShipment(0))) && !Grid.GetTradeState().bImportMaterials);
    if (!TestTrue(TEXT("Reset the depot and tariffs for the physical delivery run"), Board->RestoreCity(Initial))) return false;
    TickTrade(16);
    TestTrue(TEXT("The import and export trucks spawn in the regular traffic fleet"), Mobility->NumTrucks() == 2
        && Grid.HasFreightInTransit(true) && Grid.HasFreightInTransit(false));
    int32 VisibleTruckMeshes = 0;
    for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Mobility))
    {
        if (Mesh->GetName().StartsWith(TEXT("SM_TradeTruck")) && Mesh->GetStaticMesh() && Mesh->GetInstanceCount() > 0)
        {
            ++VisibleTruckMeshes;
        }
    }
    TestEqual(TEXT("Both directional Blender truck meshes are rendered"), VisibleTruckMeshes, 2);
    TestTrue(TEXT("A truck sighting does not count as a delivery"), Grid.GetTradeState().MaterialsImported == 0
        && Grid.GetTradeState().GoodsExported == 0);
    TickTrade(156);
    const FCityMonthlyReport& Ledger = Grid.GetLastBudget();
    TestTrue(TEXT("Actual truck arrivals post import and export quantities and charges to the monthly statement"),
        Ledger.MaterialsImported > 0 && Ledger.GoodsExported > 0 && Ledger.UtilityTradeCost < 0
        && Ledger.FreightCash == Ledger.GoodsExported * FCityGrid::GoodsPrice - Ledger.MaterialsImported * FCityGrid::MaterialPrice);
    const FCitySnapshot Settled = Grid.Snapshot();
    FString CaptureFolder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), CaptureFolder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Board, Layout, Click, TickTrade, Initial]()
        {
            TestTrue(TEXT("Reset the freight preview"), Board->RestoreCity(Initial));
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            TickTrade(21);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            HUD->SetAdvisor(ECityAdvisor::Treasury);
            HUD->CityHallPage = ECityHallPage::Trade;
            Click(Layout.RegionalTab(2));
        }, FPaths::Combine(CaptureFolder, TEXT("FreightConvoy.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
        {
            Click(Layout.RegionalTab(0));
        }, FPaths::Combine(CaptureFolder, TEXT("PowerContract.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Layout, Click]()
        {
            Click(Layout.RegionalTab(1));
        }, FPaths::Combine(CaptureFolder, TEXT("WaterContract.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, Board, Layout, Click, Settled]()
        {
            TestTrue(TEXT("Restore the closed regional trade statement"), Board->RestoreCity(Settled));
            Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Budget)));
        }, FPaths::Combine(CaptureFolder, TEXT("TradeBudget.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityMultimodalShowcaseTest, "CityPrototype.UI.MultimodalFreight",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityMultimodalShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestNotNull(TEXT("The city HUD is available"), HUD) || !TestNotNull(TEXT("The city board is available"), Board)
        || !TestNotNull(TEXT("The mobility simulation is available"), Mobility)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    if (!TestTrue(TEXT("The demo has ready road, rail and river freight"),
        Grid.HasFreightRoute(ECityFreightMode::Road) && Grid.HasFreightRoute(ECityFreightMode::Rail)
        && Grid.HasFreightRoute(ECityFreightMode::River))) return false;
    FCitySnapshot Initial = Grid.Snapshot();
    Initial.MonthTime = 0.0;
    Initial.Trade.Materials = 0;
    Initial.Trade.Goods = 54;
    Initial.Trade.MaterialsImported = 0;
    Initial.Trade.GoodsExported = 0;
    Initial.Trade.FreightCash = 0;
    Initial.Trade.FreightByMode = FIntVector::ZeroValue;
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    const auto TickFreight = [Board, Mobility](int32 Frames)
    {
        AActor& BoardActor = *Board;
        AActor& TrafficActor = *Mobility;
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            BoardActor.Tick(0.125f);
            TrafficActor.Tick(0.125f);
        }
    };
    HUD->CloseMenus();
    TestTrue(TEXT("Rail and river construction tools are available in Transport"),
        Click(Layout.DockTab(TransportSlot)) && Click(Layout.TrayItem(1, UE_ARRAY_COUNT(TransportTools)))
        && Controller->GetTool() == ECityTool::RailTrack);
    TestTrue(TEXT("City Hall can route freight by river or return to automatic"),
        Click(Layout.TreasuryButton()) && Click(Layout.CityHallTab(static_cast<int32>(ECityHallPage::Trade)))
        && Click(Layout.RegionalTab(2)) && Click(Layout.FreightChoice(3))
        && Grid.GetFreightSelection() == ECityFreightSelection::River && Click(Layout.FreightChoice(0))
        && Grid.GetFreightSelection() == ECityFreightSelection::Automatic);
    if (!TestTrue(TEXT("Restore the multimodal run"), Board->RestoreCity(Initial))) return false;
    TickFreight(33);
    TestTrue(TEXT("Automatic schedules a train and ship instead of starting trucks"), Mobility->NumTrains() == 1
        && Mobility->NumFreightShips() == 1 && Mobility->NumTrucks() == 0);
    for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Mobility))
    {
        if (Mesh->GetName().StartsWith(TEXT("SM_FreightLocomotive"))) TestEqual(TEXT("Visible locomotive"), Mesh->GetInstanceCount(), 1);
        if (Mesh->GetName().StartsWith(TEXT("SM_FreightRailcar"))) TestEqual(TEXT("Visible freight cars"), Mesh->GetInstanceCount(), 2);
        if (Mesh->GetName().StartsWith(TEXT("SM_FreightCargoShip"))) TestEqual(TEXT("Visible cargo ship"), Mesh->GetInstanceCount(), 1);
    }
    TickFreight(130);
    const FCityMonthlyReport& Ledger = Grid.GetLastBudget();
    TestTrue(TEXT("Actual train and ship arrivals close in the monthly ledger without moving road cargo"),
        Ledger.FreightByMode.X == 0 && Ledger.FreightByMode.Y > 0 && Ledger.FreightByMode.Z > 0
        && Ledger.FreightByMode.Y + Ledger.FreightByMode.Z == Ledger.MaterialsImported + Ledger.GoodsExported
        && Ledger.FreightCash == Ledger.GoodsExported * FCityGrid::GoodsPrice - Ledger.MaterialsImported * FCityGrid::MaterialPrice);
    FString CaptureFolder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), CaptureFolder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, HUD, Board, Layout, Click, TickFreight, Initial]()
        {
            TestTrue(TEXT("Reset the freight showcase for capture"), Board->RestoreCity(Initial));
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            TickFreight(43);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            HUD->SetAdvisor(ECityAdvisor::Treasury);
            HUD->CityHallPage = ECityHallPage::Trade;
            Click(Layout.RegionalTab(2));
        }, FPaths::Combine(CaptureFolder, TEXT("RailAndRiver.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityPublicTransportTest, "CityPrototype.UI.PublicTransport",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityPublicTransportTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestNotNull(TEXT("Showcase dashboard"), HUD) || !TestNotNull(TEXT("Showcase city"), Board)
        || !TestNotNull(TEXT("Showcase traffic"), Mobility)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    if (!TestEqual(TEXT("Two transit lines are installed in River Valley"), Grid.GetTransitLines().Num(), 2)) return false;
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    FCitySnapshot Initial = Grid.Snapshot();
    Initial.MonthTime = 0.0f;
    const auto Step = [Board, Mobility]()
    {
        AActor& BoardActor = *Board;
        AActor& TrafficActor = *Mobility;
        BoardActor.Tick(0.125f);
        TrafficActor.Tick(0.125f);
    };
    HUD->CloseMenus();
    const FCityTransitLine Bus = Grid.GetTransitLines()[0];
    TestTrue(TEXT("The Transport toolbar exposes the public transit tools"),
        Click(Layout.DockTab(TransportSlot)) && Click(Layout.TrayItem(5, UE_ARRAY_COUNT(TransportTools)))
        && Controller->GetTool() == ECityTool::BusRoute);
    TestTrue(TEXT("The map tool can remove and republish a route using the endpoints"),
        Controller->PickTransitStop(Bus.Start) && Controller->PickTransitStop(Bus.End) && Grid.GetTransitLines().Num() == 1
        && Controller->PickTransitStop(Bus.Start) && Controller->PickTransitStop(Bus.End) && Grid.GetTransitLines().Num() == 2);
    TestTrue(TEXT("The traffic advisor can suspend new bookings"),
        Click(Layout.DockTab(AdvisorsSlot)) && Click(Layout.AdvisorTab(3)) && Click(Layout.TransitAction(0)) && !Grid.IsTransitOpen()
        && Click(Layout.TransitAction(0)) && Grid.IsTransitOpen());

    const FIntPoint Road(9, 8), Curb(9, 9);
    Board->Paint({8, 8}, Road, ECityTool::Road);
    Board->ShowCursor(Curb, ECityTool::BusStop);
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    UInstancedStaticMeshComponent* const* Ghost = Meshes.FindByPredicate([](const UInstancedStaticMeshComponent* Mesh)
    {
        return Mesh->GetFName() == TEXT("Ghost_SM_BusShelter");
    });
    FTransform Pose;
    FCityTransitStop Stop;
    TestTrue(TEXT("The curbside ghost previews the shelter on the snapped road"),
        Ghost && (*Ghost)->GetInstanceTransform(0, Pose)
        && FCityTransitPlan::DescribeStop(Grid, Road, false, Stop, true) && Pose.Equals(Stop.Shelter, 0.01));
    Board->Paint(Curb, Curb, ECityTool::BusStop);
    TestTrue(TEXT("Painting at the preview builds the stop on its road"),
        Grid.HasTransitStop(Road, false) && !Grid.HasTransitStop(Curb, false));

    if (!TestTrue(TEXT("Restore to identical starting conditions for both traffic runs"), Board->RestoreCity(Initial))) return false;
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    bool bQueued = false;
    bool bRiding = false;
    double ActiveCars = 0;
    constexpr int32 Frames = 480;
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        Step();
        const FCityTransitStats Stats = Mobility->GetTransitStats();
        bQueued |= Stats.Waiting > 0;
        bRiding |= Stats.Onboard > 0;
        ActiveCars += Mobility->NumCars();
    }
    const FCityTransitStats WithTransit = Mobility->GetTransitStats();
    for (const auto& Line : Mobility->TransitServices)
    {
        int32 Stages[6] = {};
        for (const auto& Rider : Line.Riders) ++Stages[static_cast<int32>(Rider.Stage)];
        AddInfo(FString::Printf(TEXT("%s at end of test: stop %d, moving %d, distance %.0f/%.0f, dwell %.1f, riders %d %d %d %d %d %d"),
            Line.Plan.Line.bRail ? TEXT("Rail") : TEXT("Bus"), Line.Stop, int32(Line.bMoving), Line.Distance,
            Line.Plan.Paths[Line.Stop].Length(), Line.Dwell, Stages[0], Stages[1], Stages[2], Stages[3], Stages[4], Stages[5]));
    }
    AddInfo(FString::Printf(TEXT("Transit on: bus %d rail %d boarded %d car starts %d mean active cars %.2f"),
        WithTransit.BusTrips, WithTransit.RailTrips, WithTransit.Boarded, WithTransit.CarsStarted, ActiveCars / Frames));
    TestTrue(TEXT("Commuters queue, board and ride the vehicles"), bQueued && bRiding && WithTransit.Boarded > 0);
    TestTrue(TEXT("Bus and rail both complete trips that would have used cars"), WithTransit.BusTrips > 0
        && WithTransit.RailTrips > 0 && WithTransit.Boarded >= WithTransit.BusTrips + WithTransit.RailTrips);
    for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Mobility))
    {
        if (Mesh->GetName().StartsWith(TEXT("SM_CityBus")) || Mesh->GetName().StartsWith(TEXT("SM_PassengerTrain")))
            TestTrue(TEXT("The live vehicles have Blender models"), Mesh->GetStaticMesh() && Mesh->GetInstanceCount() == 1);
    }
    if (!Board->RestoreCity(Initial)) return false;
    Board->SetTransitOpen(false);
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    double WithoutTransit = 0;
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        Step();
        WithoutTransit += Mobility->NumCars();
    }
    const FCityTransitStats Closed = Mobility->GetTransitStats();
    AddInfo(FString::Printf(TEXT("Transit off: car starts %d mean active cars %.2f"), Closed.CarsStarted, WithoutTransit / Frames));
    TestTrue(TEXT("Suspension replaces the transit trips with road demand in the same city"), Closed.Boarded == 0
        && Closed.CarsStarted > WithTransit.CarsStarted && WithoutTransit > ActiveCars);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, Board, Mobility, HUD, Step, Initial, Layout, Click]()
        {
            TestTrue(TEXT("Restore the open transit city for the visual check"), Board->RestoreCity(Initial));
            Board->GetClock().SetSpeed(ECitySpeed::Normal);
            for (int32 Frame = 0; Frame < 300; ++Frame)
            {
                Step();
                const FCityTransitStats Stats = Mobility->GetTransitStats();
                if (Frame > 170 && Stats.Waiting > 0 && Stats.BusTrips > 0 && Stats.RailTrips > 0) break;
            }
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Click(Layout.DockTab(RoadsSlot));
            Click(Layout.TrayItem(0, UE_ARRAY_COUNT(StreetTools)));
            HUD->SetAdvisor(ECityAdvisor::Transport);
        }, FPaths::Combine(Folder, TEXT("PublicTransport.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityEconomyShowcaseTest, "CityPrototype.UI.LocalEconomy",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityEconomyShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityBoard* Board = Mode ? Mode->Board.Get() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestNotNull(TEXT("River Valley is running"), Board) || !TestNotNull(TEXT("Road traffic is running"), Mobility)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const FIntPoint Shop(10, 30), Factory(14, 31), Home(10, 34);
    if (!TestTrue(TEXT("Both branded lots have services and are operating"),
        Grid.Find(Shop)->Development == ECityDevelopment::AlderBasket && Grid.Find(Shop)->bOccupied
        && Grid.Find(Factory)->Development == ECityDevelopment::MillbankFoods && Grid.Find(Factory)->bOccupied)) return false;
    const auto HasMesh = [](const AActor& Actor, FName MeshName, bool bRequireInstance)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Components(&Actor);
        return Components.ContainsByPredicate([MeshName, bRequireInstance](const UInstancedStaticMeshComponent* Component)
        {
            return Component->GetStaticMesh() && Component->GetStaticMesh()->GetFName() == MeshName
                && (!bRequireInstance || Component->GetInstanceCount() > 0);
        });
    };
    TestTrue(TEXT("Both Blender buildings render in River Valley"), HasMesh(*Board, TEXT("SM_AlderBasket"), true)
        && HasMesh(*Board, TEXT("SM_MillbankFoods"), true));
    TestTrue(TEXT("Inspection identifies the grocery chain"), TileStatus(*Board, Shop, *Grid.Find(Shop)).Contains(TEXT("Alder Basket")));

    FCitySnapshot Initial = Grid.Snapshot();
    Initial.MonthTime = 0.0f;
    TestTrue(TEXT("Start from the loaded showcase"), Board->RestoreCity(Initial));
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    const auto Step = [Board, Mobility]()
    {
        static_cast<AActor&>(*Board).Tick(0.125f);
        static_cast<AActor&>(*Mobility).Tick(0.125f);
    };
    bool bSawVan = false;
    bool bStockArrived = false;
    for (int32 Frame = 0; Frame < 450; ++Frame)
    {
        Step();
        bSawVan |= Mobility->NumDeliveryVans() > 0 && HasMesh(*Mobility, TEXT("SM_MillbankVan"), true);
        bStockArrived |= Grid.Find(Shop)->GoodsStock > 3;
        if (bSawVan && bStockArrived && Grid.Find(Shop)->LastGoodsMoved > 0) break;
    }
    TestTrue(TEXT("A Millbank van drives through the showcase"), bSawVan);
    TestTrue(TEXT("The van's arrival restocks Alder Basket"), bStockArrived);
    TestTrue(TEXT("Local households buy goods at the month close"), Grid.Find(Shop)->LastGoodsMoved > 0);
    TestTrue(TEXT("The townhomes finish and add three household places"),
        Grid.Find(Home)->HouseholdCount() == 3 && Grid.Find(Home)->bOccupied && HasMesh(*Board, TEXT("SM_Townhomes"), true));

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Step, Initial]()
        {
            Board->RestoreCity(Initial);
            Board->GetClock().SetSpeed(ECitySpeed::Normal);
            for (int32 Frame = 0; Frame < 48; ++Frame) Step();
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
        }, FPaths::Combine(Folder, TEXT("RiverValley-Economy.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityPlacementGhostTest, "CityPrototype.UI.PlacementGhosts",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityPlacementGhostTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestNotNull(TEXT("River Valley is open"), Board)) return false;
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    const auto CountGhosts = [&Meshes](const TCHAR* Prefix)
    {
        int32 Count = 0;
        for (const UInstancedStaticMeshComponent* Mesh : Meshes)
        {
            if (Mesh->GetName().StartsWith(Prefix)) Count += Mesh->GetInstanceCount();
        }
        return Count;
    };
    const FIntPoint ClinicLot(12, 35), Street(12, 33);
    Board->ShowCursor(ClinicLot, ECityTool::Clinic);
    UInstancedStaticMeshComponent* const* Clinic = Meshes.FindByPredicate([](const UInstancedStaticMeshComponent* Mesh)
    {
        return Mesh->GetFName() == TEXT("Ghost_SM_CivicClinic");
    });
    if (!TestTrue(TEXT("Civic placement previews the existing 3D clinic mesh"),
        Clinic && (*Clinic)->GetInstanceCount() == 1 && (*Clinic)->GetStaticMesh()
        && (*Clinic)->GetStaticMesh()->GetFName() == TEXT("SM_CivicClinic"))) return false;
    UMaterialInterface* ValidMaterial = (*Clinic)->GetMaterial(0);
    FLinearColor ValidTint;
    TestTrue(TEXT("The preview is tinted teal and has no placement collision"),
        ValidMaterial && ValidMaterial->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), ValidTint)
        && ValidTint.G > ValidTint.R && ValidMaterial->CheckMaterialUsage_Concurrent(MATUSAGE_InstancedStaticMeshes)
        && (*Clinic)->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    Board->ShowCursor(Street, ECityTool::Clinic);
    TestTrue(TEXT("A blocked placement uses the alternate tint without changing the street"),
        (*Clinic)->GetMaterial(0) != ValidMaterial && Board->GetGrid().Find(Street)->Use == ECityUse::Road);

    const FIntRect Area = FCityGrid::AreaRectangle({8, 35}, {10, 36});
    TArray<FIntPoint> Lots;
    Board->GetGrid().FindAreaLots(Area, ECityTool::Residential, Lots);
    Board->ShowAreaPreview(Lots, ECityTool::Residential, true);
    const int32 HouseGhosts = CountGhosts(TEXT("Ghost_SM_House_")) + CountGhosts(TEXT("Ghost_SM_CourtyardHome")) + CountGhosts(TEXT("Ghost_SM_SolarBungalow"));
    TestTrue(TEXT("Drag zoning previews each eligible house"), Lots.Num() >= 4 && HouseGhosts == Lots.Num());
    TestEqual(TEXT("A new tool clears the old ghost"), CountGhosts(TEXT("Ghost_SM_CivicClinic")), 0);
    Board->ShowAreaPreview(Lots, ECityTool::Industrial, false);
    TestEqual(TEXT("An unaffordable industrial drag still previews its factory models"), CountGhosts(TEXT("Ghost_SM_Factory_")), Lots.Num());
    Board->ShowAreaPreview({}, ECityTool::Industrial, false);
    TestEqual(TEXT("Canceling the stroke clears every model"), CountGhosts(TEXT("Ghost_")), 0);

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Controller, Lots]()
        {
            Controller->SetActorTickEnabled(false);
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Board->ShowAreaPreview(Lots, ECityTool::Residential, true);
        }, FPaths::Combine(Folder, TEXT("ResidentialGhosts.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, ClinicLot]()
        {
            Board->ShowAreaPreview({}, ECityTool::Residential, false);
            Board->ShowCursor(ClinicLot, ECityTool::Clinic);
        }, FPaths::Combine(Folder, TEXT("ClinicGhost.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityIndustryChapterTest, "CityPrototype.UI.IndustryChapter",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityIndustryChapterTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    const ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestTrue(TEXT("The town earned the reports required for its Industrial charter"), Board && HUD && Mobility && Board->GetGrid().CanAdvanceEra()))
        return false;
    const FCityGrid& Grid = Board->GetGrid();
    const FCitySnapshot OldTown = Grid.Snapshot();
    const FIntPoint CenterRoad(11, 33), HistoricHome(8, 34);
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    TestTrue(TEXT("Blender-authored dirt meshes are visible in the original town"), Meshes.ContainsByPredicate([](const auto* Mesh)
    {
        return Mesh->GetName().StartsWith(TEXT("SM_DirtLane_")) && Mesh->GetStaticMesh() && Mesh->GetInstanceCount() > 0
            && Mesh->GetMaterial(0)->GetFName() == TEXT("M_DirtLane");
    }));
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    const auto Step = [Board, Mobility]()
    {
        static_cast<AActor&>(*Board).Tick(.125f);
        Mobility->Tick(.125f);
    };
    TestTrue(TEXT("The campaign advances from the charter with its old lanes and homes"),
        Click(Layout.EraTab(2)) && Click(Layout.NextEra()) && FinishEraShift(*Board) && Grid.GetEra() == ECityEra::Industrial
        && Grid.IsDirtRoad(*Grid.Find(CenterRoad)) && Grid.Find(HistoricHome)->Use == ECityUse::VillageCottage);
    const FIntPoint Farm(6, 32), Well(8, 35), Granary(7, 34), Monument(11, 35);
    TestTrue(TEXT("The monument stays in place while the old supply chain retrofits"),
        Grid.Find(Monument)->Use == ECityUse::FoundersMonument && Grid.Find(Monument)->bOccupied
        && Grid.Find(Farm)->RetrofitSeconds > 0 && Grid.Find(Well)->RetrofitSeconds > 0 && Grid.Find(Granary)->RetrofitSeconds > 0);
    const FCitySnapshot Charter = Grid.Snapshot();
    const uint8 RoadMask = Grid.RoadConnections(CenterRoad);
    Board->Paint(CenterRoad, CenterRoad, ECityTool::PaveRoad);
    TestTrue(TEXT("Paving upgrades only the chosen lane and keeps its connections"),
        !Grid.IsDirtRoad(*Grid.Find(CenterRoad)) && Grid.RoadConnections(CenterRoad) == RoadMask
        && Grid.IsDirtRoad(*Grid.Find({10, 33})));
    TestTrue(TEXT("Market improvement spends under the local plan without debt"),
        Click(Layout.EraTab(3, 5)) && Click(Layout.IndustryAction(0)) && Grid.GetIndustry().Choice == uint8(ECityIndustryChoice::Market)
        && Grid.GetIndustry().Debt == 0 && Grid.GetCash() == Charter.Cash - FCityGrid::MarketInvestment - FCityGrid::Cost(ECityTool::PaveRoad));
    for (int32 Frame = 0; Frame < 161; ++Frame) Step();
    TestTrue(TEXT("The improved market brings in income at the next report"), Grid.GetIndustry().LastMarketIncome > 0);
    TestTrue(TEXT("Same lots operate with their new Industrial models and levels"), Grid.Find(Farm)->IndustryLevel == 1
        && Grid.Find(Well)->IndustryLevel == 1 && Grid.Find(Granary)->IndustryLevel == 1 && Grid.Find(HistoricHome)->bOccupied);
    TestTrue(TEXT("The waterworks petition can be funded"), Grid.GetIndustry().Petition == uint8(ECityIndustrialPetition::Water)
        && Click(Layout.EraTab(4, 5)) && Click(Layout.IndustryAction(0)) && Grid.GetIndustry().WaterDecision == 1);
    for (int32 Frame = 0; Frame < 160; ++Frame) Step();
    TestTrue(TEXT("Twin pumps reach level two and the budget records the petition"), Grid.Find(Well)->IndustryLevel == 2
        && Grid.GetIndustry().MonthlyCivicCost == FCityGrid::WaterPetitionCost);
    TestTrue(TEXT("The worker-safety petition has a separate response"), Grid.GetIndustry().Petition == uint8(ECityIndustrialPetition::Safety)
        && Click(Layout.IndustryAction(0)) && Grid.GetIndustry().SafetyDecision == 1);

    if (!Board->RestoreCity(Charter)) return false;
    if (!TestTrue(TEXT("Financing the brickworks sets up a connected rail plan and a loan"), Click(Layout.EraTab(3, 5))
        && Click(Layout.IndustryAction(1)) && Grid.GetIndustry().Choice == uint8(ECityIndustryChoice::Brickworks)
        && Grid.GetIndustry().Debt == FCityGrid::BrickworksLoan && Grid.GetCash() == Charter.Cash - FCityGrid::BrickworksInvestment)) return false;
    const FIntPoint Works = Grid.GetIndustry().Site;
    TestTrue(TEXT("The brickworks begins construction"), Grid.Find(Works)->Development == ECityDevelopment::Brickworks
        && Grid.Find(Works)->BuildingStage() != EBuildingStage::Complete);
    bool bSawTrain = false;
    for (int32 Frame = 0; Frame < 720 && Grid.GetIndustry().LastGoodsShipped == 0; ++Frame)
    {
        Step();
        bSawTrain |= Mobility->NumTrains() > 0;
    }
    const FCityIndustrySave& Built = Grid.GetIndustry();
    AddInfo(FString::Printf(TEXT("Industry report M%d: %d jobs, %d bricks, %d rail goods, %d coin rail income, %d loan balance, %d nearby pollution"),
        Built.ReportMonth, Built.LastJobs, Built.LastBricks, Built.LastGoodsShipped, Built.LastRailIncome, Built.Debt, Built.LastAirPollution));
    TestTrue(TEXT("Terraces supply workers and the brickworks produces goods"), Grid.Find(Works)->bOccupied &&
        Built.LastJobs == 5 && Built.LastBricks > 0 && Grid.HasFreightRoute(ECityFreightMode::Rail));
    TestTrue(TEXT("A real cargo train carries the output and pays into the report"), bSawTrain && Built.LastGoodsShipped > 0 && Built.LastRailIncome > 0);
    TestTrue(TEXT("The monthly budget pays part of the loan"), Built.Debt < FCityGrid::BrickworksLoan && Built.LastPayment > 0);
    const int32 Pollution = Built.LastAirPollution;
    TestTrue(TEXT("Smoke at occupied homes opens a real petition"), Built.bSmokePetition && FCityGrid::Contains(Built.SmokeFocus) && Pollution >= 20);
    const FCitySnapshot WithSmoke = Grid.Snapshot();
    TestTrue(TEXT("Filters resolve the petition and charge the budget"), Click(Layout.IndustryAction(0))
        && Grid.GetIndustry().SmokeResponse == uint8(ECitySmokeResponse::Filters));
    for (int32 Frame = 0; Frame < 161; ++Frame) Step();
    TestTrue(TEXT("Smoke policy reports its cost and reduces the affected homes' pollution"), Grid.GetIndustry().LastPolicyCost == FCityGrid::SmokeFilterCost
        && Grid.GetIndustry().LastAirPollution < Pollution);

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, WithSmoke, Controller, Click, Layout]
        {
            Board->RestoreCity(WithSmoke);
            Board->GetClock().SetHourOfDay(15.0f);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Controller->FocusOnLot({19, 33});
            Click(Layout.EraTab(3, 5));
        }, FPaths::Combine(Folder, TEXT("RiverValleyBrickworks.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, OldTown, Controller, Click, Layout]
        {
            Board->RestoreCity(OldTown);
            Board->GetClock().SetHourOfDay(15.0f);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Controller->FocusOnLot({11, 33});
            Click(Layout.EraTab(2));
        }, FPaths::Combine(Folder, TEXT("RiverValleyDirtMeshes.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityModernCampaignTest, "CityPrototype.UI.ModernCampaign",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityModernCampaignTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestTrue(TEXT("Prepared village earned its charter without the debug switch"),
        Board && !ACityBoard::IsEraDebugEnabled() && Board->GetGrid().CanAdvanceEra())) return false;
    ACityHUD* HUD = Controller->GetHUD<ACityHUD>();
    if (!HUD) return false;
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    const FCityGrid& Grid = Board->GetGrid();
    const FCitySnapshot Medieval = Grid.Snapshot();
    const FIntPoint HistoricHome(8, 34);
    if (!TestTrue(TEXT("Accepting the Medieval charter keeps the established town"), Board->AdvanceCampaignEra()
        && Grid.GetEra() == ECityEra::Industrial && Grid.Find(HistoricHome)->Use == ECityUse::VillageCottage)) return false;
    TestFalse(TEXT("Passenger trains stay locked during Industrial"), Grid.IsToolAvailable(ECityTool::PassengerRoute));
    if (!TestTrue(TEXT("Fund the market"), Board->ChooseIndustry(ECityIndustryChoice::Market))) return false;
    for (FIntPoint Site : {FIntPoint(7,32), FIntPoint(14,32)})
    {
        Board->Paint(Site, Site, ECityTool::VillageCottage);
        TestTrue(TEXT("Place another home beside the existing lane"), Grid.Find(Site)->Use == ECityUse::VillageCottage);
    }
    const FIntPoint Grocer(6, 34), Store(12, 35), DryShop(25, 31);
    Board->Paint({25, 32}, {25, 32}, ECityTool::Road);
    for (FIntPoint Site : {Grocer, Store, DryShop}) Board->Paint(Site, Site, ECityTool::Commercial);
    TestTrue(TEXT("Two Industrial shops can start beside roads near village wells"),
        Grid.Find(Grocer)->bCanDevelop && Grid.Find(Store)->bCanDevelop && !Grid.Find(Grocer)->bPowered);
    TestTrue(TEXT("A shop beyond water coverage reports its actual blocker"),
        !Grid.Find(DryShop)->bCanDevelop && TileStatus(*Board, DryShop, *Grid.Find(DryShop)).Contains(TEXT("a well or water main")));
    TestTrue(TEXT("Click the Modern Charter and jump to a lot missing services"),
        Click(Layout.ModernCharterShortcut()) && Click(Layout.CharterHome()) && Controller->HasPinnedCell()
        && Controller->GetInspectedCell() == TOptional<FIntPoint>(DryShop)
        && Controller->GetNotice().Contains(TEXT("a nearby well or water main")));
    Board->Paint(DryShop, DryShop, ECityTool::Bulldoze);
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    TOptional<FCitySnapshot> FirstReport;
    int32 Month = Grid.GetMonth();
    for (int32 Step = 0; Step < 800 && !FirstReport; ++Step)
    {
        static_cast<AActor&>(*Board).Tick(.125f);
        if (Month == Grid.GetMonth()) continue;
        Month = Grid.GetMonth();
        AddInfo(FString::Printf(TEXT("Settled M%d: %d households, %d happiness, operating balance %d, qualifying reports %d"),
            Month-1, Grid.IndustrialHouseholds(), Grid.IndustrialHappiness(), Grid.GetLastBudget().OperatingBalance(), Grid.GetEraGoodMonths()));
        if (!FirstReport && Grid.GetEraGoodMonths() == 1) FirstReport = Grid.Snapshot();
    }
    TestTrue(TEXT("Both shops finish construction without a power plant and hire local residents"),
        Grid.Find(Grocer)->bOccupied && Grid.Find(Store)->bOccupied && Grid.Find(Grocer)->Workers > 0
        && Grid.Find(Store)->Workers > 0 && !Grid.Find(Grocer)->bPowered);
    if (!TestTrue(TEXT("A qualifying Industrial report survives restoration"),
        FirstReport && Board->RestoreCity(*FirstReport) && Grid.GetEraGoodMonths() == 1 && Grid.GetEra() == ECityEra::Industrial)) return false;
    FCitySnapshot BetweenReports = Grid.Snapshot();
    BetweenReports.Industry.CharterReportHistory = 0b010;
    BetweenReports.Industry.CharterHappiness = 65;
    if (!Board->RestoreCity(BetweenReports)) return false;
    Month = Grid.GetMonth();
    for (int32 Step = 0; Step < 162 && Grid.GetMonth() == Month; ++Step) static_cast<AActor&>(*Board).Tick(.125f);
    if (!TestTrue(TEXT("A new good report counts across one bad month, but the timer still holds the charter"),
        Grid.GetEra() == ECityEra::Industrial && Grid.GetIndustry().CharterReportHistory == 0b101 && !Grid.CanAdvanceEra())) return false;
    FCitySnapshot CharterReady = Grid.Snapshot();
    CharterReady.Industry.CharterPlaySeconds = FCityGrid::IndustrialTimeRequired;
    if (!TestTrue(TEXT("Modern waits for the player to accept the ready charter"),
        Board->RestoreCity(CharterReady) && Grid.CanAdvanceEra() && Grid.GetEra() == ECityEra::Industrial)) return false;
    if (!TestTrue(TEXT("Accepting the Modern Charter starts a ten second countdown"),
        Click(Layout.ModernCharterShortcut()) && Click(Layout.NextEra())
        && FMath::IsNearlyEqual(Board->GetEraShiftRemaining(), 10.0f) && Grid.GetEra() == ECityEra::Industrial)) return false;
    TestTrue(TEXT("Loading a city clears a pending shift"), Board->RestoreCity(CharterReady) && Board->GetEraShiftRemaining() == 0.0f);
    if (!Click(Layout.ModernCharterShortcut()) || !Click(Layout.NextEra())) return false;
    TickEraShift(*Board, 9.875f);
    TestTrue(TEXT("A countdown continues while paused and another acceptance cannot restart it"),
        Grid.GetEra() == ECityEra::Industrial && Click(Layout.NextEra())
        && !Board->RequestEraShift() && FMath::IsNearlyEqual(Board->GetEraShiftRemaining(), .125f));
    if (!TestTrue(TEXT("The new era and celebration event occur exactly once when the countdown ends"),
        FinishEraShift(*Board) && Board->GetEraShiftRemaining() == 0.0f && Grid.GetEra() == ECityEra::Modern)) return false;
    TestTrue(TEXT("Industrial shops survive the transition and the well connection persists after reload"),
        Board->RestoreCity(Grid.Snapshot()) && Grid.Find(Grocer)->bHistoricShop && Grid.Find(Grocer)->bOccupied);
    TestTrue(TEXT("Passenger trains, buses and hospitals unlock while solar remains locked"), Grid.IsToolAvailable(ECityTool::PassengerRoute)
        && Grid.IsToolAvailable(ECityTool::BusRoute) && Grid.IsToolAvailable(ECityTool::Hospital) && !Grid.IsToolAvailable(ECityTool::SolarFarm));
    TestTrue(TEXT("Historic home becomes a modern house on the same lot and original monument survives"),
        FString(Board->GetBuildingName(HistoricHome, ECityUse::VillageCottage)) == TEXT("Solar bungalow")
        && Grid.Find({11,35})->Use == ECityUse::FoundersMonument);
    const FCitySnapshot Modern = Grid.Snapshot();
    TestTrue(TEXT("Historic voters have a voice in Modern elections"), Grid.GetElectionPoll().Electorate >= 40);
    TestTrue(TEXT("The converted pumps supply the municipal water network"), Grid.GetUtilityTrade(ECityTradeUtility::Water).Capacity >= FCityGrid::PumpCapacity);
    TestTrue(TEXT("The city forecast includes the continuing historic economy"), Grid.GetBudgetForecast().OperatingBalance() > 0);
    FCitySnapshot Legacy = *FirstReport;
    Legacy.Industry.CharterPlaySeconds = -1.0f;
    Legacy.Industry.CharterReportHistory = 0;
    Legacy.Industry.CharterHappiness = INDEX_NONE;
    TestTrue(TEXT("Existing Industrial saves receive timer credit and retain earned reports"),
        Board->RestoreCity(Legacy) && Grid.GetEraGoodMonths() == 1
        && Grid.GetIndustry().CharterPlaySeconds == FCityGrid::IndustrialTimeRequired);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        auto Capture = [Controller, Board](const FCitySnapshot& Snapshot)
        {
            Board->RestoreCity(Snapshot);
            Board->GetClock().SetHourOfDay(15);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Controller->FocusOnLot({11,33});
        };
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Capture, Medieval]{ Capture(Medieval); }, FPaths::Combine(Folder, TEXT("CampaignMedieval.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Capture, CharterReady, Click, Layout]
        {
            Capture(CharterReady);
            Click(Layout.ModernCharterShortcut());
        }, FPaths::Combine(Folder, TEXT("CampaignIndustrial.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, Board, Click, Layout]
        {
            if (!TestTrue(TEXT("The animated offer starts the shift directly"),
                Click(Layout.EraToastAction(Layout.EraToast(0))) && Board->GetEraShiftRemaining() > 0.0f)) return;
            TickEraShift(*Board, 4.0f);
        }, FPaths::Combine(Folder, TEXT("EraShiftCountdown.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([this, Board]
        {
            TestTrue(TEXT("The offer reaches Modern and opens the celebration"), FinishEraShift(*Board)
                && Board->GetGrid().GetEra() == ECityEra::Modern);
        }, FPaths::Combine(Folder, TEXT("EraShiftCelebration.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Capture, Modern]{ Capture(Modern); }, FPaths::Combine(Folder, TEXT("CampaignModern.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityEraDebugTest, "CityPrototype.UI.EraDebug",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityEraDebugTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestTrue(TEXT("The fresh Medieval debug showcase is open"), Board && HUD && Board->GetGrid().IsVillage()
        && ACityBoard::IsEraDebugEnabled())) return false;

    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Target)
    {
        return HUD->HandleClick(FVector2D(Target.X + Target.W * .5f, Target.Y + Target.H * .5f) * Layout.Scale);
    };
    const FCityGrid& Grid = Board->GetGrid();
    const FCitySnapshot Seed = Grid.Snapshot();
    const FIntPoint Farm(6, 32), Lane(11, 33);
    TestTrue(TEXT("The normal button still needs a charter, even with the debugger enabled"),
        !Grid.CanAdvanceEra() && Click(Layout.NextEra()) && Grid.IsVillage());
    if (!TestTrue(TEXT("The debug button advances one era and runs the same map transition"),
        Click(Layout.DebugNextEra()) && Grid.GetEra() == ECityEra::Industrial
        && Grid.IsDirtRoad(*Grid.Find(Lane)) && Grid.Find(Farm)->RetrofitSeconds > 0.0f
        && Grid.IsToolAvailable(ECityTool::RailTrack) && Grid.GetCash() == Seed.Cash)) return false;

    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    for (int32 Frame = 0; Frame < 64; ++Frame) static_cast<AActor&>(*Board).Tick(.125f);
    TestEqual(TEXT("The existing farm reaches its Industrial level"), Grid.Find(Farm)->IndustryLevel, uint8(1));
    TestTrue(TEXT("The second debug advance enables Modern transit"), Click(Layout.DebugNextEra())
        && Grid.GetEra() == ECityEra::Modern && Grid.IsToolAvailable(ECityTool::BusStop));
    TestTrue(TEXT("The third debug advance enables Futuristic solar power"), Click(Layout.DebugNextEra())
        && Grid.GetEra() == ECityEra::Futuristic && Grid.IsToolAvailable(ECityTool::SolarFarm));
    TestFalse(TEXT("There is no advance beyond the final era"), Board->AdvanceCampaignEra(true));

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Seed]
        {
            Board->RestoreCity(Seed);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
        }, FPaths::Combine(Folder, TEXT("RiverValleyEraDebug.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityDisasterShowcaseTest, "CityPrototype.UI.Disasters",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityDisasterShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestTrue(TEXT("Campaign is open in Medieval River Valley"), Board && HUD && Board->GetGrid().IsVillage())) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const FCitySnapshot Seed = Grid.Snapshot();
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    const auto Simulate = [Board](int32 Seconds)
    {
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        for (int32 Step = 0; Step < Seconds * 8; ++Step) static_cast<AActor&>(*Board).Tick(.125f);
    };
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    TestTrue(TEXT("Medieval lanes instance the modeled dirt topology"), Meshes.ContainsByPredicate([](const auto* Mesh)
    {
        return Mesh->GetName().StartsWith(TEXT("SM_DirtLane_")) && Mesh->GetStaticMesh() && Mesh->GetInstanceCount() > 0;
    }));
    TestFalse(TEXT("Medieval zoning does not expose modern houses"), Grid.IsToolAvailable(ECityTool::Residential));
    TestTrue(TEXT("The zoning groups link to medieval housing"), Click(Layout.DockTab(ZonesSlot))
        && Click(Layout.TrayItem(0, 3)) && Click(Layout.TrayItem(0, 1)) && Controller->GetTool() == ECityTool::VillageCottage);
    const FIntRect Zone = FCityGrid::AreaRectangle({14, 32}, {17, 32});
    TArray<FIntPoint> Lots;
    Grid.FindAreaLots(Zone, ECityTool::VillageCottage, Lots);
    Board->ShowAreaPreview(Lots, ECityTool::VillageCottage, true);
    int32 HousesInPreview=0;
    for (const auto* Mesh : Meshes)
        if (Mesh->GetName().StartsWith(TEXT("Ghost_SM_"))) HousesInPreview+=Mesh->GetInstanceCount();
    TestTrue(TEXT("Each empty cottage lot shows its residential variant"),Lots.Num()==3 && HousesInPreview==Lots.Num());
    TestTrue(TEXT("Releasing the zone places cottages with foundations"), Board->PlaceAreaRectangle(Zone, ECityTool::VillageCottage)
        && Grid.Find({14, 32})->BuildingStage() == EBuildingStage::Foundation);
    Simulate(3);
    TestTrue(TEXT("Village zoning shows structural frames before completion"), Grid.Find({14, 32})->BuildingStage() == EBuildingStage::Frame);
    Simulate(3);
    TestTrue(TEXT("The cottage completes on the connected lane"), Grid.Find({14, 32})->bOccupied);

    if (!Board->RestoreCity(Seed)) return false;
    TestTrue(TEXT("The disaster advisor can force drought"), Click(Layout.EraTab(1)) && Click(Layout.DisasterAction(0))
        && Grid.GetHazard().Kind == uint8(ECityHazard::Drought));
    const FIntPoint Burned = Grid.GetHazard().Focus;
    Simulate(4);
    TestTrue(TEXT("Drought ignites and damages the farm"), Grid.Find(Burned)->FireTime > 0 && Grid.Find(Burned)->Damage >= 50);
    TestFalse(TEXT("A burning building must cool before repair"), Grid.CanApply(Burned, ECityTool::Repair));
    Simulate(10);
    TestTrue(TEXT("The repair tool can rebuild the damaged farm"), Grid.GetHazard().Kind == 0
        && Click(Layout.DisasterAction(3)) && Controller->GetTool() == ECityTool::Repair);
    Board->Paint(Burned, Burned, ECityTool::Repair);
    TestTrue(TEXT("Repairs start from a visible foundation"), Grid.Find(Burned)->bRepairing
        && Grid.Find(Burned)->BuildingStage() == EBuildingStage::Foundation);
    Simulate(6);
    TestTrue(TEXT("Completed repair clears damage and reopens the farm"), !Grid.Find(Burned)->bRepairing
        && Grid.Find(Burned)->Damage == 0 && Grid.Find(Burned)->bOccupied);

    if (!Board->RestoreCity(Seed)) return false;
    TestTrue(TEXT("The disaster advisor can force rainfall and floods"), Click(Layout.DisasterAction(1))
        && Grid.GetHazard().Kind == uint8(ECityHazard::Flood));
    Simulate(4);
    const FIntPoint Flooded = Grid.GetHazard().Focus;
    TestTrue(TEXT("Low river lots take damage during rain"), Grid.Find(Flooded)->bFlooded && Grid.Find(Flooded)->Damage > 0
        && Meshes.ContainsByPredicate([](const auto* Mesh) { return Mesh->GetFName() == TEXT("FloodWater") && Mesh->GetInstanceCount() > 0; }));
    FCityGrid Restored;
    TestTrue(TEXT("A save retains the live disaster and damaged lots"), Restored.Restore(Grid.Snapshot())
        && Restored.GetHazard().Kind == uint8(ECityHazard::Flood) && Restored.Find(Flooded)->Damage == Grid.Find(Flooded)->Damage);
    const FCitySnapshot InFlood = Grid.Snapshot();

    if (!Board->RestoreCity(Seed)) return false;
    TestTrue(TEXT("The disaster advisor can force plague"), Click(Layout.DisasterAction(2))
        && Grid.GetHazard().Kind == uint8(ECityHazard::Plague));
    Simulate(14);
    const int32 DeathsWithoutCare = Grid.GetHazard().Deaths;
    TestTrue(TEXT("An unprotected plague costs lives"), DeathsWithoutCare > 0);
    if (!Board->RestoreCity(Seed)) return false;
    const FIntPoint Infirmary(10, 34), Church(11, 35);
    Board->Paint(Infirmary, Infirmary, ECityTool::VillageInfirmary);
    Board->Paint(Church, Church, ECityTool::VillageChurch);
    Simulate(8);
    TestTrue(TEXT("The infirmary and church complete in the same village"), Grid.Find(Infirmary)->bOccupied && Grid.Find(Church)->bOccupied);
    TestTrue(TEXT("A second forced plague lets the player compare coverage"), Click(Layout.DisasterAction(2)));
    Simulate(12);
    TestTrue(TEXT("Infirmaries prevent deaths within coverage"), Grid.GetHazard().Deaths < DeathsWithoutCare);
    TestTrue(TEXT("The church earns donations in the town report"), Grid.GetVillage().Report.ChurchIncome > 0);

    FCitySnapshot EraReady = Seed;
    EraReady.Month = 4;
    EraReady.Village.Report.Month = 3;
    EraReady.Village.Report.Households = 6;
    EraReady.Village.Report.Happiness = 70;
    EraReady.Village.PreviousReport = EraReady.Village.Report;
    EraReady.Village.PreviousReport.Month = 2;
    EraReady.Village.PreviousReport.Happiness = 65;
    EraReady.Village.ThirdReportHappiness = 78;
    EraReady.Village.MedievalPlaySeconds = FCityGrid::MedievalTimeRequired;
    if (!TestTrue(TEXT("The rolling report fixture restores"), Board->RestoreCity(EraReady))) return false;
    TestFalse(TEXT("Happiness alone cannot grant the Industrial Charter"), Grid.CanAdvanceEra());
    FCitySavedTile& CharterWonder = EraReady.Tiles[11 + 35 * FCityGrid::Size];
    CharterWonder.Use = uint8(ECityUse::FoundersMonument);
    CharterWonder.ConstructionSeconds = 15.0f;
    FCitySnapshot NeedsWater = EraReady;
    NeedsWater.Tiles[8 + 35 * FCityGrid::Size] = FCitySavedTile{};
    NeedsWater.Tiles[13 + 31 * FCityGrid::Size] = FCitySavedTile{};
    if (!TestTrue(TEXT("The charter fixture restores without its wells"), Board->RestoreCity(NeedsWater))) return false;
    TestTrue(TEXT("The charter identifies and jumps to an occupied home without water"),
        !Grid.CanAdvanceEra() && Click(Layout.EraTab(2)) && Click(Layout.CharterHome())
        && Controller->HasPinnedCell() && Grid.Find(*Controller->GetInspectedCell())->Use == ECityUse::VillageCottage
        && !Grid.Find(*Controller->GetInspectedCell())->bWatered && Controller->GetNotice() == TEXT("This home needs a nearby well."));
    const auto FirstAffected = Controller->GetInspectedCell();
    TestTrue(TEXT("Repeated clicks jump to the next affected home"), Click(Layout.CharterHome())
        && Controller->HasPinnedCell() && Controller->GetInspectedCell() != FirstAffected);
    if (!TestTrue(TEXT("The charter fixture restores with healthy households"), Board->RestoreCity(EraReady))) return false;
    TestTrue(TEXT("The charter unlocks industrial power and freight rail while preserving homes"),
        Click(Layout.EraTab(2)) && Click(Layout.NextEra()) && FinishEraShift(*Board) && Grid.GetEra() == ECityEra::Industrial
        && Grid.IsToolAvailable(ECityTool::RailTrack) && !Grid.IsToolAvailable(ECityTool::BusStop)
        && Grid.Find({8, 34})->Use == ECityUse::VillageCottage);
    EraReady = Grid.Snapshot();
    EraReady.Industry.CharterPlaySeconds = FCityGrid::IndustrialTimeRequired;
    EraReady.Industry.CharterReportHistory = 0b101;
    EraReady.Industry.CharterHappiness = Grid.GetEraHappinessTarget();
    EraReady.Industry.Choice = uint8(ECityIndustryChoice::Market);
    EraReady.Industry.Site = {11, 34};
    EraReady.LastBudget.Month = EraReady.Month - 1;
    for (FIntPoint Lot : {FIntPoint(7, 32), FIntPoint(14, 32)})
    {
        FCitySavedTile& Home = EraReady.Tiles[Lot.X + Lot.Y * FCityGrid::Size];
        Home.Use = uint8(ECityUse::VillageCottage);
        Home.ConstructionSeconds = FCityGrid::ConstructionDuration(ECityUse::VillageCottage, ECityDevelopment::Local);
    }
    if (!Board->RestoreCity(EraReady)) return false;
    TestTrue(TEXT("Modern transit unlocks after Industrial"), Click(Layout.NextEra()) && FinishEraShift(*Board) && Grid.GetEra() == ECityEra::Modern
        && Grid.IsToolAvailable(ECityTool::BusStop) && !Grid.IsToolAvailable(ECityTool::SolarFarm));
    EraReady = Grid.Snapshot();
    EraReady.EraGoodMonths = 2;
    if (!Board->RestoreCity(EraReady)) return false;
    TestFalse(TEXT("Two saved reports alone cannot advance a Modern village without urban homes"), Grid.CanAdvanceEra());
    FCitySnapshot ReplacedWells = Grid.Snapshot();
    ReplacedWells.Tiles[8 + 35 * FCityGrid::Size] = {};
    ReplacedWells.Tiles[13 + 31 * FCityGrid::Size] = {};
    FCitySavedTile& Pump = ReplacedWells.Tiles[7 + 32 * FCityGrid::Size];
    Pump = {};
    Pump.Use = uint8(ECityUse::Pump);
    Pump.ConstructionSeconds = FCityGrid::ConstructionDuration(ECityUse::Pump, ECityDevelopment::Local);
    for (int32 X = 7; X <= 9; ++X) ReplacedWells.Tiles[X + 33 * FCityGrid::Size].bPipe = true;
    FCityGrid HistoricWater;
    TestTrue(TEXT("Historic homes keep their water when a Modern pump replaces the original wells"),
        HistoricWater.Restore(ReplacedWells) && HistoricWater.Find({8, 34})->bWatered
        && HistoricWater.AdvanceBudget(FCityGrid::MonthDuration) && HistoricWater.Find({8, 34})->bWatered);
    TestTrue(TEXT("The main can be disconnected beside the pump"), HistoricWater.Apply({7, 33}, ECityTool::Bulldoze));
    HistoricWater.RefreshNetworks();
    TestFalse(TEXT("Disconnecting the main clears water service at a historic home"), HistoricWater.Find({8, 34})->bWatered);
    EraReady.EraGoodMonths = 0;
    EraReady.Hazard.NextMonth = EraReady.Month + 10;
    const auto SetLot = [&](int32 X, int32 Y, ECityUse Use)
    {
        FCitySavedTile& Lot = EraReady.Tiles[X + Y * FCityGrid::Size];
        Lot = {};
        Lot.Use = uint8(Use);
        Lot.ConstructionSeconds = FCityGrid::ConstructionDuration(Use, ECityDevelopment::Local);
    };
    for (int32 X = 30; X <= 46; ++X)
    {
        SetLot(X, 18, ECityUse::Road);
        FCitySavedTile& Road = EraReady.Tiles[X + 18 * FCityGrid::Size];
        Road.bLine = Road.bPipe = true;
    }
    SetLot(46, 17, ECityUse::Plant);
    SetLot(30, 19, ECityUse::Pump);
    for (int32 X = 31; X <= 42; ++X) SetLot(X, 17, ECityUse::Residential);
    for (int32 X = 31; X <= 34; ++X) SetLot(X, 19, ECityUse::Commercial);
    for (int32 X = 31; X <= 43; X += 2) SetLot(X, 16, ECityUse::Park);
    SetLot(35, 19, ECityUse::Clinic);
    SetLot(37, 19, ECityUse::WasteTransfer);
    SetLot(39, 19, ECityUse::Police);
    SetLot(41, 19, ECityUse::School);
    SetLot(42, 19, ECityUse::Library);
    if (!Board->RestoreCity(EraReady)) return false;
    for (int32 Month = 0; Month < 6 && !Grid.CanAdvanceEra(); ++Month)
        Simulate(int32(FCityGrid::MonthDuration));
    const FCitySnapshot ModernCharter = Grid.Snapshot();
    AddInfo(FString::Printf(TEXT("Modern charter: %d urban households, %d%% happiness, %d%% coverage, %d operating balance, %d qualifying reports."),
        Grid.GetOccupiedHomes(), Grid.IndustrialHappiness(), Grid.MunicipalServiceCoverage(),
        Grid.GetLastBudget().OperatingBalance(), Grid.GetEraGoodMonths()));
    TestTrue(TEXT("Future-era solar power unlocks through two earned Modern reports and the charter"),
        Grid.CanAdvanceEra() && Click(Layout.CharterShortcut(false)) && Click(Layout.NextEra()) && FinishEraShift(*Board)
        && Grid.GetEra() == ECityEra::Futuristic && Grid.IsToolAvailable(ECityTool::SolarFarm));
    const FCitySnapshot FutureCity = Grid.Snapshot();
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, InFlood, Click, Layout]
        {
            Board->RestoreCity(InFlood);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Board->GetClock().SetHourOfDay(15.5f);
            Click(Layout.EraTab(1));
        }, FPaths::Combine(Folder, TEXT("RiverValleyFlood.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, NeedsWater, Click, Layout]
        {
            Board->RestoreCity(NeedsWater);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Board->GetClock().SetHourOfDay(15.5f);
            Click(Layout.EraTab(2));
            Click(Layout.CharterHome());
        }, FPaths::Combine(Folder, TEXT("IndustrialCharterHealth.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Seed, Click, Layout]
        {
            Board->RestoreCity(Seed);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Board->GetClock().SetHourOfDay(15.5f);
            Click(Layout.EraTab(0));
            Click(Layout.DockTab(ZonesSlot));
        }, FPaths::Combine(Folder, TEXT("RiverValleyDirtLanes.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, ModernCharter, Click, Layout]
        {
            Board->RestoreCity(ModernCharter);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Click(Layout.CharterShortcut(false));
        }, FPaths::Combine(Folder, TEXT("FuturisticCharter.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, FutureCity, Click, Layout]
        {
            Board->RestoreCity(FutureCity);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Click(Layout.BuildListShortcut(false));
        }, FPaths::Combine(Folder, TEXT("FuturisticBuildList.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityVillageShowcaseTest, "CityPrototype.UI.Village",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityVillageShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (Board && !ACityBoard::IsEraDebugEnabled())
    {
        TestFalse(TEXT("The debug advance is unavailable without its launch flag"), Board->AdvanceCampaignEra(true));
    }
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestTrue(TEXT("The village opens in River Valley with a petition"), Board && HUD && Board->GetGrid().HasGrainPetition())) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const FCitySnapshot StartingCity = Grid.Snapshot();
    const FIntPoint UnwateredCottage(16, 34), NewWell(17, 34);
    TestFalse(TEXT("The outer cottage starts beyond well coverage"), Grid.Find(UnwateredCottage)->bWatered);
    TestFalse(TEXT("The village uses early services"), Grid.CanApply({17, 32}, ECityTool::Plant));

    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    TestTrue(TEXT("The village toolbar selects the well tool"), Click(Layout.DockTab(UtilitiesSlot)) && Click(Layout.TrayItem(0, 2)) && Controller->GetTool() == ECityTool::VillageWell);
    Board->Paint(NewWell, NewWell, Controller->GetTool());
    TestTrue(TEXT("A new well is built in stages and charges the treasury"),
        Grid.Find(NewWell)->Use == ECityUse::VillageWell && Grid.Find(NewWell)->BuildingStage() != EBuildingStage::Complete
        && Grid.GetCash() == StartingCity.Cash - FCityGrid::Cost(ECityTool::VillageWell));
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    for (int32 Step = 0; Step < 40; ++Step) static_cast<AActor&>(*Board).Tick(.125f);
    TestTrue(TEXT("The finished well waters the nearby cottage"), Grid.Find(UnwateredCottage)->bWatered);
    TestTrue(TEXT("Cart cargo is in transit on a dirt road"), !Grid.GetVillageCarts().IsEmpty());

    FCityVillageReport Reports[5];
    FIntPoint SownField(-1, -1);
    for (int32 Choice = 0; Choice < UE_ARRAY_COUNT(Reports); ++Choice)
    {
        if (!TestTrue(TEXT("Reset to the same village for each decision"), Board->RestoreCity(StartingCity))) return false;
        if (Choice > 0)
        {
            Click(Layout.TreasuryButton());
            TestTrue(TEXT("The advisor identifies the short market"), Grid.GetHarvestFocus() == TOptional<FIntPoint>(FIntPoint(11,34)));
            TestTrue(TEXT("The petition action records the selected relief"), Click(Layout.VillagePetition(Choice - 1))
                && Grid.GetVillage().Decision == Choice);
            TestFalse(TEXT("A petition cannot charge the player twice"), Board->ResolveGrainPetition(ECityVillageDecision::ImportGrain));
            if (Choice == int32(ECityVillageDecision::SowField))
            {
                SownField = Grid.GetVillage().SownField;
                if (!TestTrue(TEXT("Sowing starts a real roadside farm at the listed price"), Grid.Find(SownField)
                    && Grid.Find(SownField)->Use == ECityUse::VillageFarm && Grid.GetCash() == StartingCity.Cash - FCityGrid::Cost(ECityTool::VillageFarm))) return false;
            }
            FCityGrid SavedChoice;
            TestTrue(TEXT("The paid or committed response survives a mid-month save"), SavedChoice.Restore(Grid.Snapshot())
                && SavedChoice.GetVillage().Decision == Choice && SavedChoice.GetCash() == Grid.GetCash()
                && SavedChoice.GetVillage().SownField == Grid.GetVillage().SownField
                && !SavedChoice.RespondToGrainPetition(ECityVillageDecision::ImportGrain));
        }
        Board->GetClock().SetSpeed(ECitySpeed::Normal);
        bool bSawReserveCart = false;
        for (int32 Step = 0; Step < 164 && Grid.GetMonth() == StartingCity.Month; ++Step)
        {
            static_cast<AActor&>(*Board).Tick(.125f);
            for (const auto& Cart : Grid.GetVillageCarts())
                bSawReserveCart |= Cart.From == FIntPoint(7,34) && Cart.Cargo == 0 && Cart.Amount > 0;
        }
        if (Choice == int32(ECityVillageDecision::ReleaseReserve)) TestTrue(TEXT("A grain wagon leaves the granary"), bSawReserveCart);
        Reports[Choice] = Grid.GetVillage().Report;
        const FCityVillageReport& Report = Reports[Choice];
        TestTrue(TEXT("The report closes one month and pauses the city"), Grid.GetMonth() == 2 && Report.Month == 1
            && Board->GetClock().GetSpeed() == ECitySpeed::Paused && Report.Decision == Choice);
        TestTrue(TEXT("Grain, flour, and bread were physically delivered through the chain"), Report.Deliveries.GetMin() > 0
            && Report.Households == 6 && Report.Watered == 5);
        AddInfo(FString::Printf(TEXT("Village choice %d: fed %d/%d, well water %d, loaves %d, deliveries %d/%d/%d, happiness %d, balance %d"),
            Choice, Report.Fed, Report.Households, Report.Watered, Report.BreadServed, Report.Deliveries.X, Report.Deliveries.Y,
            Report.Deliveries.Z, Report.Happiness, Report.Balance));
    }
    TestTrue(TEXT("Imported grain feeds more households and appears in the accounts"),
        Reports[1].Fed > Reports[0].Fed && Reports[1].ImportedGrain == 18 && Reports[1].ImportCost == 54);
    TestTrue(TEXT("Rationing feeds more households without spending coins"),
        Reports[2].Fed > Reports[0].Fed && Reports[2].ImportCost == 0 && Reports[2].BreadServed <= Reports[0].BreadServed);
    TestTrue(TEXT("Opening reserves feeds more homes and draws down the store without charging coin"),
        Reports[3].Fed > Reports[0].Fed && Reports[3].GrainReleased == 12 && Reports[3].ReserveGrain == 0 && Reports[3].ImportCost == 0);
    TestTrue(TEXT("The investment cannot feed the current harvest"), Reports[4].bFieldStanding
        && Reports[4].Fed == Reports[0].Fed && Grid.Find(SownField)->VillageStock.Y == 0
        && Reports[4].Balance == Grid.GetCash() - StartingCity.Cash);
    FCityGrid Restored;
    TestTrue(TEXT("A saved village retains its last town report and food inventory"),
        Restored.Restore(Grid.Snapshot()) && Restored.GetVillage().Report.Fed == Reports[4].Fed && Restored.GetVillageFood() == Grid.GetVillageFood());
    Restored.AdvanceVillage(1.0f);
    TestTrue(TEXT("The new farm produces grain the following month"), Restored.Find(SownField)->VillageStock.Y > 0);
    FCitySnapshot Disconnected = StartingCity;
    Disconnected.Tiles[7 + 33 * FCityGrid::Size].Use = uint8(ECityUse::Empty);
    TestTrue(TEXT("A granary cut off from the mill cannot supply emergency grain"), Restored.Restore(Disconnected)
        && !Restored.RespondToGrainPetition(ECityVillageDecision::ReleaseReserve));
    // Replay the same two months with only the new plot removed at the turn of the month.
    FCityGrid Control(Grid);
    if (!TestTrue(TEXT("The control village can remove the new field"), Control.Apply(SownField, ECityTool::Bulldoze))) return false;
    Control.RefreshNetworks();
    TestTrue(TEXT("Watch next harvest resumes the village"), Click(Layout.HarvestAction())
        && Board->GetClock().GetSpeed() == ECitySpeed::Normal);
    for (int32 Step = 0; Step < 160; ++Step)
    {
        Control.AdvanceHazard(.125f);
        Control.AdvanceVillage(.125f);
        Control.AdvanceBudget(.125f);
        Control.AdvanceConstruction(.125f);
        static_cast<AActor&>(*Board).Tick(.125f);
    }
    const FCityVillageSave& Harvest = Grid.GetVillage();
    const FCityVillageReport& Next = Harvest.Report;
    TestTrue(TEXT("The first crop reaches a mill and its two reports are available while paused"),
        Next.Month == 2 && Harvest.PreviousReport.Month == 1 && Next.FirstCropDelivered > 0
        && Harvest.PreviousReport.Balance == Reports[4].Balance && Board->GetClock().GetSpeed() == ECitySpeed::Paused);
    TestTrue(TEXT("The no-field forecast matches a full independent control month"),
        Harvest.PreviousReport.WithoutFieldFed == Control.GetVillage().Report.Fed
        && Harvest.PreviousReport.WithoutFieldHouseholds == Control.GetVillage().Report.Households);
    TestTrue(TEXT("Both harvest reports and the first crop survive reload"), Restored.Restore(Grid.Snapshot())
        && Restored.GetVillage().PreviousReport.WithoutFieldFed == Control.GetVillage().Report.Fed
        && Restored.GetVillage().Report.FirstCropDelivered == Next.FirstCropDelivered);
    AddInfo(FString::Printf(TEXT("Next harvest: month 1 fed %d/%d, month 2 fed %d/%d, without field %d/%d, field delivered %d grain, bread eaten %d, net coin %d"),
        Reports[4].Fed, Reports[4].Households, Next.Fed, Next.Households, Harvest.PreviousReport.WithoutFieldFed,
        Harvest.PreviousReport.WithoutFieldHouseholds, Next.FirstCropDelivered, Next.BreadServed, Next.Balance));
    Click(Layout.HarvestAction());
    Click(Layout.HarvestAction());
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([] {}, FPaths::Combine(Folder, TEXT("HarvestComparison.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board] { Board->GetClock().SetHourOfDay(20.5f); },
            FPaths::Combine(Folder, TEXT("VillageLanterns.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityLargeHarvestTest, "CityPrototype.UI.LargeHarvest",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityLargeHarvestTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* Board = Controller ? Controller->GetBoard() : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestTrue(TEXT("River Valley and its HUD opened"), Board && HUD)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const auto& Village = Grid.GetVillage();
    if (!TestTrue(TEXT("The larger village opens paused at the second harvest"), Grid.GetMonth() == 2
        && Village.Report.Households == 22 && Village.Report.bFieldStanding
        && Board->GetClock().GetSpeed() == ECitySpeed::Paused)) return false;

    FCityGrid Control(Grid);
    if (!Control.Apply(Village.FirstCropField, ECityTool::Bulldoze)) return false;
    Control.RefreshNetworks();
    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    Click(Layout.TreasuryButton());
    TestTrue(TEXT("Watch next harvest starts the carts"), Click(Layout.HarvestAction())
        && Board->GetClock().GetSpeed() == ECitySpeed::Normal);
    for (int32 Step = 0; Step < 160; ++Step)
    {
        Control.AdvanceHazard(.125f);
        Control.AdvanceVillage(.125f);
        Control.AdvanceBudget(.125f);
        Control.AdvanceConstruction(.125f);
        static_cast<AActor&>(*Board).Tick(.125f);
    }
    const auto& Actual = Village.Report;
    const auto& Forecast = Village.PreviousReport;
    const auto& Without = Control.GetVillage().Report;
    AddInfo(FString::Printf(TEXT("Larger village: month 1 %d/%d; month 2 with %d/%d without %d/%d; loaves %d/%d; mill grain %d/%d; field %d; reserve %d/%d; happiness %d/%d; net coin %d/%d"),
        Forecast.Fed, Forecast.Households, Actual.Fed, Actual.Households, Without.Fed, Without.Households,
        Actual.BreadServed, Without.BreadServed, Actual.Deliveries.X, Without.Deliveries.X, Actual.FirstCropDelivered,
        Actual.ReserveGrain, Without.ReserveGrain, Actual.Happiness, Without.Happiness, Actual.Balance, Without.Balance));
    TestTrue(TEXT("The extra crop feeds more homes in the larger village"), Actual.Month == 2 && Actual.Households == 22
        && Actual.Fed > Without.Fed && Actual.BreadServed > Without.BreadServed && Actual.FirstCropDelivered > 0
        && Board->GetClock().GetSpeed() == ECitySpeed::Paused);
    TestTrue(TEXT("Every forecast column agrees with the independently simulated comparison"), Forecast.WithoutFieldHouseholds == Without.Households
        && Forecast.WithoutFieldFed == Without.Fed && Forecast.WithoutFieldBread == Without.BreadServed
        && Forecast.WithoutFieldGrain == Without.Deliveries.X && Forecast.WithoutFieldReserve == Without.ReserveGrain
        && Forecast.WithoutFieldHappiness == Without.Happiness && Forecast.WithoutFieldBalance == Without.Balance);
    FCityGrid Reloaded;
    TestTrue(TEXT("The two harvests and forecast survive reload"), Reloaded.Restore(Grid.Snapshot())
        && Reloaded.GetVillage().PreviousReport.WithoutFieldBread == Without.BreadServed
        && Reloaded.GetVillage().Report.Fed == Actual.Fed);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        Click(Layout.TreasuryButton());
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([] {}, FPaths::Combine(Folder, TEXT("LargerHarvest.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityReserveHarvestTest, "CityPrototype.UI.ReserveHarvest",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityReserveHarvestTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* Board = Controller ? Controller->GetBoard() : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestTrue(TEXT("The reserve village opened"), Board && HUD)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const int32 Stored = Grid.GetGranaryReserve().X;
    const int32 Cartage = Grid.GetReserveCartage();
    const int32 OpeningCash = Grid.GetCash();
    if (!TestTrue(TEXT("An actual surplus harvest filled the working granaries before the frost"),
        Grid.GetMonth() == 7 && Grid.GetVillage().Report.Month == 6 && Grid.HasGrainPetition()
        && Grid.GetVillage().bReservePolicy && Stored >= 16 && Cartage > 0)) return false;

    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W * .5f, Rect.Y + Rect.H * .5f) * Layout.Scale);
    };
    TestTrue(TEXT("The reserves tab can turn stockpiling off and back on"), Click(Layout.EraTab(3))
        && Click(Layout.VillagePetition(0)) && !Grid.GetVillage().bReservePolicy
        && Click(Layout.VillagePetition(0)) && Grid.GetVillage().bReservePolicy);
    FCityGrid Held(Grid);
    TestTrue(TEXT("Holding incurs no fee"), Held.RespondToGrainPetition(ECityVillageDecision::HoldReserve) && Held.GetCash() == OpeningCash);
    TestTrue(TEXT("The reserve action charges exactly the quoted fee once"), Click(Layout.VillagePetition(1))
        && Grid.GetCash() == OpeningCash - Cartage && Board->GetClock().GetSpeed() == ECitySpeed::Normal
        && !Board->ResolveGrainPetition(ECityVillageDecision::ReleaseReserve));
    FCityGrid Reloaded;
    TestTrue(TEXT("Policy, choice and fee survive a save before the wagons depart"), Reloaded.Restore(Grid.Snapshot())
        && Reloaded.GetVillage().bReservePolicy && Reloaded.GetVillage().ReserveCartage == Cartage
        && !Reloaded.RespondToGrainPetition(ECityVillageDecision::ReleaseReserve));
    bool bSawReserveCart = false;
    for (int32 Step = 0; Step < 160; ++Step)
    {
        Held.AdvanceHazard(.125f);
        Held.AdvanceVillage(.125f);
        Held.AdvanceBudget(.125f);
        Held.AdvanceConstruction(.125f);
        static_cast<AActor&>(*Board).Tick(.125f);
        for (const auto& Cart : Grid.GetVillageCarts())
            bSawReserveCart |= Grid.Find(Cart.From)->Use == ECityUse::VillageGranary && Cart.Amount > 0;
    }
    const auto& Actual = Grid.GetVillage().Report;
    const auto& Control = Held.GetVillage().Report;
    const auto& Forecast = Actual.ReserveAlternative;
    AddInfo(FString::Printf(TEXT("Reserve harvest: opening grain %d; held %d/%d fed, %d loaves, %d grain left, %d cartage, %+d net; released %d/%d fed, %d loaves, %d grain left, %d cartage, %+d net"),
        Stored, Control.Fed, Control.Households, Control.BreadServed, Control.ReserveGrain, Control.ReserveCartage, Control.Balance,
        Actual.Fed, Actual.Households, Actual.BreadServed, Actual.ReserveGrain, Actual.ReserveCartage, Actual.Balance));
    TestTrue(TEXT("Release wagons improve bread access and their charge is booked"), bSawReserveCart && Actual.Month == 7
        && Actual.Fed > Control.Fed && Actual.ReserveGrain < Control.ReserveGrain && Actual.ReserveCartage == Cartage
        && Grid.GetCash() - OpeningCash == Actual.Balance && Board->GetClock().GetSpeed() == ECitySpeed::Paused);
    TestTrue(TEXT("Both forecast directions match the other simulated harvest"), Forecast.Fed == Control.Fed
        && Forecast.Households == Control.Households && Forecast.BreadServed == Control.BreadServed
        && Forecast.ClosingGrain == Control.ReserveGrain && Forecast.Cartage == Control.ReserveCartage && Forecast.NetCoin == Control.Balance
        && Control.ReserveAlternative.Fed == Actual.Fed && Control.ReserveAlternative.NetCoin == Actual.Balance);
    TestTrue(TEXT("The comparison survives a save after the harvest"), Reloaded.Restore(Grid.Snapshot())
        && Reloaded.GetVillage().Report.ReserveAlternative.Fed == Control.Fed);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([] {}, FPaths::Combine(Folder, TEXT("ReserveHarvest.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityDowntownShowcaseTest, "CityPrototype.UI.Downtown",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityDowntownShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    if (!TestTrue(TEXT("River Valley opens with the downtown comparison"), Board && HUD && Mobility && Board->HasDowntownTrial())) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const int32 StartMonth = Grid.GetMonth();
    const int32 StartCash = Grid.GetCash();
    const FIntPoint Court(18, 34), Apartments(17, 34), Office(20, 34);
    TestTrue(TEXT("Downtown opens with serviced apartments and offices"),
        Grid.Find(Court)->bOccupied && Grid.Find(Office)->bOccupied && Grid.Find(Office)->IsOffice()
        && Grid.Find(Office)->GoodsCapacity() == 0);
    TestTrue(TEXT("The hotel and market remain connected"),
        Grid.Find({4, 34})->Use == ECityUse::Hotel && Grid.Find({4, 34})->HasServices()
        && Grid.GetMarketWeekend().Month == StartMonth);
    const TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(Board);
    for (const FName OfficeMesh : {FName(TEXT("SM_QuayExchange")), FName(TEXT("SM_FoundryHouse"))})
    {
        TestTrue(TEXT("The Blender office mesh is instanced in River Valley"), Meshes.ContainsByPredicate([OfficeMesh](const auto* Mesh)
        {
            return Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == OfficeMesh && Mesh->GetInstanceCount() > 0;
        }));
    }

    int32 Width = 0, Height = 0;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    for (ECityDowntownChoice Choice : {ECityDowntownChoice::Baseline, ECityDowntownChoice::Apartments, ECityDowntownChoice::Shuttle})
    {
        const FHUDRect Action = Layout.DowntownDecision(static_cast<int32>(Choice));
        const FVector2D Click = FVector2D(Action.X + Action.W * 0.5f, Action.Y + Action.H * 0.5f) * Layout.Scale;
        if (!TestTrue(TEXT("The comparison action starts its run"), HUD->HandleClick(Click) && Board->GetDowntownChoice() == Choice)) return false;
        const int32 Cost = ACityBoard::DowntownCost(Choice);
        TestEqual(TEXT("A new run restores the same month"), Grid.GetMonth(), StartMonth);
        TestEqual(TEXT("Only this run's investment is charged"), Grid.GetCash(), StartCash - Cost);
        TestEqual(TEXT("Apartments start construction only in the housing run"), Grid.Find(Apartments)->Use == ECityUse::Residential,
            Choice == ECityDowntownChoice::Apartments);
        TestEqual(TEXT("The shuttle is added only in the bus run"), Grid.GetTransitLines().Num(), Choice == ECityDowntownChoice::Shuttle ? 2 : 1);

        for (int32 Frame = 0; Frame < 200 && Board->GetDowntownChoice(); ++Frame)
        {
            static_cast<AActor&>(*Board).Tick(0.125f);
            Mobility->Tick(0.125f);
        }
        const TOptional<FCityDowntownResult>& Result = Board->GetDowntownResult(Choice);
        if (!TestTrue(TEXT("The comparison records results and pauses at the next month"), Result.IsSet()
            && Grid.GetMonth() == StartMonth + 1 && Board->GetClock().GetSpeed() == ECitySpeed::Paused)) return false;
        TestEqual(TEXT("Investment appears in the monthly budget"), Grid.GetLastBudget().Construction, Cost);
        AddInfo(FString::Printf(TEXT("Downtown %d: jobs %d/%d, cars %d, sales %d, rent %.2f, boardings %d"),
            static_cast<int32>(Choice), Result->OfficeJobs, Result->OfficeCapacity, Result->CarDepartures,
            Result->ShopSales, Result->AverageRent, Result->TransitBoardings));
        if (Choice == ECityDowntownChoice::Apartments)
        {
            TestTrue(TEXT("The funded apartments complete and house residents by month end"), Grid.Find(Apartments)->bOccupied);
        }
    }
    const FCityDowntownResult& Baseline = *Board->GetDowntownResult(ECityDowntownChoice::Baseline);
    const FCityDowntownResult& Housing = *Board->GetDowntownResult(ECityDowntownChoice::Apartments);
    const FCityDowntownResult& Shuttle = *Board->GetDowntownResult(ECityDowntownChoice::Shuttle);
    TestTrue(TEXT("More homes fill office jobs and lower rents"), Housing.OfficeJobs > Baseline.OfficeJobs && Housing.AverageRent < Baseline.AverageRent);
    TestTrue(TEXT("The shuttle attracts riders and reduces car departures"), Shuttle.TransitBoardings > Baseline.TransitBoardings
        && Shuttle.CarDepartures < Baseline.CarDepartures);
    TestTrue(TEXT("New households lift downtown shop sales"), Housing.ShopSales > Baseline.ShopSales);
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([] {}, FPaths::Combine(Folder, TEXT("DowntownComparison.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityHousingShowcaseTest, "CityPrototype.UI.Housing",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityHousingShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestNotNull(TEXT("The housing showcase is open"), Board) || !TestNotNull(TEXT("The city HUD is available"), HUD)) return false;
    const FIntPoint Court(8, 34), Shelter(13, 35), SideStreet(13, 34);
    const FCityGrid& Grid = Board->GetGrid();
    if (!TestTrue(TEXT("The showcase has both housing types"),
        Grid.Find(Court)->Development == ECityDevelopment::Apartments && Grid.Find(Shelter)->IsInformalHome())) return false;
    TestTrue(TEXT("A household can live at an unserved self-built site"), Grid.Find(Shelter)->bOccupied && !Grid.Find(Shelter)->HasServices());
    TestFalse(TEXT("Zoning a self-built home waits for services"), Grid.CanApply(Shelter, ECityTool::Residential));
    const auto HasMesh = [Board](FName Name)
    {
        for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
        {
            if (Mesh->GetFName() == Name) return Mesh->GetStaticMesh() && Mesh->GetInstanceCount() > 0;
        }
        return false;
    };
    TestTrue(TEXT("The self-built model is visible"), HasMesh(TEXT("SM_RiversideShelter")));
    FCitySnapshot Finishing = Grid.Snapshot();
    Finishing.Tiles[Court.Y * FCityGrid::Size + Court.X].ConstructionSeconds = 9.0f;
    TestTrue(TEXT("Restore the neighborhood during the apartment finishing stage"), Board->RestoreCity(Finishing));
    TestTrue(TEXT("Apartments have a visible finishing stage"), Grid.Find(Court)->BuildingStage() == EBuildingStage::Finishing
        && HasMesh(TEXT("SM_CourtApartments")));
    const TOptional<FIntPoint> Focus = Grid.GetHousing().Focus;
    int32 Width, Height;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    TestTrue(TEXT("The Growth advisor locates and inspects the housing pressure hotspot"), Focus
        && Click(Layout.Demand(0)) && Click(Layout.FindHousing()) && Controller->GetInspectedCell() == Focus);

    Board->Paint(SideStreet, SideStreet, ECityTool::Line);
    Board->Paint(SideStreet, SideStreet, ECityTool::Pipe);
    TestTrue(TEXT("Extending services makes the self-built site eligible for formal zoning"),
        Grid.Find(Shelter)->HasServices() && Grid.CanApply(Shelter, ECityTool::Residential));
    TestTrue(TEXT("The residential brush formalizes a serviced self-built site"),
        Board->PlaceAreaRectangle(FCityGrid::AreaRectangle(Shelter, Shelter), ECityTool::Residential)
        && Grid.Find(Shelter)->Development == ECityDevelopment::Local);

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Click, Layout, Finishing]()
        {
            Board->RestoreCity(Finishing);
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Click(Layout.Demand(0));
        }, FPaths::Combine(Folder, TEXT("HousingGrowth.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Click, Layout, Court, Finishing]() mutable
        {
            Finishing.Tiles[Court.Y * FCityGrid::Size + Court.X].ConstructionSeconds = 11.0f;
            Board->RestoreCity(Finishing);
            Click(Layout.Demand(0));
        }, FPaths::Combine(Folder, TEXT("ApartmentAndSelfBuiltHome.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityTourismShowcaseTest, "CityPrototype.UI.Tourism",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityTourismShowcaseTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Mode = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityController* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    ACityMobility* Mobility = Mode ? Mode->Mobility.Get() : nullptr;
    ACityHUD* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    if (!TestNotNull(TEXT("The tourism showcase loads its city"), Board) || !TestNotNull(TEXT("Traffic is running"), Mobility)
        || !TestNotNull(TEXT("The tourism UI is available"), HUD)) return false;
    const FCityGrid& Grid = Board->GetGrid();
    const FIntPoint Venue(2, 34), Shop(3, 34), Hotel(4, 34), NearStop(1, 33), TownStop(7, 33);
    if (!TestTrue(TEXT("The riverfront showcase starts with a booked weekend and a serviced hotel"),
        Grid.GetMarketWeekend().Venue == Venue && Grid.GetMarketWeekend().Hotel == Hotel
        && Grid.Find(Venue)->IsTourismOnline() && Grid.Find(Hotel)->IsTourismOnline())) return false;
    TestTrue(TEXT("The showcase opens paused before its first visitors"), Board->GetClock().SimulationSeconds(1.0f) == 0.0f);

    Board->ShowBusRoutePreview(NearStop, TownStop);
    bool bRouteVisible = false;
    for (const UInstancedStaticMeshComponent* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
    {
        if (Mesh->GetFName() == TEXT("TransitRoutePreview")) bRouteVisible = Mesh->GetInstanceCount() > 8;
    }
    TestTrue(TEXT("Selecting a destination highlights the actual bus path"), bRouteVisible);
    Board->ShowBusRoutePreview({}, {});

    const FCitySnapshot Opening = Grid.Snapshot();
    Board->GetClock().SetSpeed(ECitySpeed::Normal);
    const auto Step = [Board, Mobility]()
    {
        static_cast<AActor&>(*Board).Tick(0.125f);
        static_cast<AActor&>(*Mobility).Tick(0.125f);
    };
    bool bSawArrivalCars = false;
    bool bSawVisitorWalkers = false;
    for (int32 Frame = 0; Frame < 170 && Grid.GetMonth() == Opening.Month; ++Frame)
    {
        Step();
        bSawArrivalCars |= Mobility->NumVisitorCars() > 0;
        bSawVisitorWalkers |= Mobility->NumVisitorWalkers() > 0;
    }
    const FCityMonthlyReport& Closed = Grid.GetLastBudget();
    AddInfo(FString::Printf(TEXT("Weekend totals: %d arrivals, %d purchases, %d stays, $%d cost, $%d revenue"),
        Closed.MarketVisitors, Closed.VisitorPurchases, Closed.HotelStays, Closed.MarketCost, Closed.VisitorIncome()));
    TestTrue(TEXT("Tourists arrive by car and continue on sidewalks"), bSawArrivalCars && bSawVisitorWalkers);
    TestTrue(TEXT("Visitors purchased local goods and checked into the inn"), Closed.MarketVisitors > 0
        && Closed.VisitorPurchases > 0 && Closed.HotelStays > 0 && Grid.Find(Shop)->VisitorSales > 0);
    TestTrue(TEXT("The next budget separates hosting expense and earned revenue"),
        Closed.MarketCost == FCityGrid::WeekendCost && Closed.VisitorIncome() > 0);

    const FCitySnapshot Settled = Grid.Snapshot();
    int32 Width, Height;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    TestTrue(TEXT("The market inspector books the next event"), Click(Layout.WeekendBooking())
        && Grid.GetMarketWeekend().Month == Grid.GetMonth() + 1);

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Controller, Mobility, Opening, Step, NearStop, TownStop]()
        {
            Board->RestoreCity(Opening);
            Board->GetClock().SetSpeed(ECitySpeed::Normal);
            for (int32 Frame = 0; Frame < 120; ++Frame)
            {
                Step();
                if (Mobility->NumVisitorWalkers() >= 2 && Board->GetGrid().GetMarketWeekend().Purchases > 0) break;
            }
            Board->GetClock().SetHourOfDay(FCityClock::AfternoonHour);
            Board->GetClock().SetSpeed(ECitySpeed::Paused);
            Controller->SetActorTickEnabled(false);
            Board->ShowBusRoutePreview(NearStop, TownStop);
        }, FPaths::Combine(Folder, TEXT("RiverfrontWeekend.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Board, Settled, Click, Layout]()
        {
            Board->RestoreCity(Settled);
            Board->ShowBusRoutePreview({}, {});
            Click(Layout.TreasuryButton());
        }, FPaths::Combine(Folder, TEXT("WeekendBudget.png")), this));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityLightingTest, "CityPrototype.UI.Lighting",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityLightingTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    ACityGameMode* Game = World ? World->GetAuthGameMode<ACityGameMode>() : nullptr;
    ACityBoard* Board = Game ? Game->Board.Get() : nullptr;
    if (!TestTrue(TEXT("River Valley village can be rendered"), Board && Board->GetGrid().IsVillage())) return false;
    const TActorIterator<ADirectionalLight> Sun(World);
    const TActorIterator<ASkyLight> Sky(World);
    if (!TestTrue(TEXT("The sunlight and sky fill are active"), bool(Sun) && bool(Sky))) return false;
    const auto* Key = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    const USkyLightComponent* Fill = Sky->GetLightComponent();
    TestTrue(TEXT("The sun has a broad penumbra and shallow contact shadows"),
        Key->LightSourceAngle >= 5.0f && Key->ContactShadowLength < 12.0f);
    const TActorIterator<AExponentialHeightFog> FogActor(World);
    const TActorIterator<APostProcessVolume> PostProcess(World);
    if (!TestTrue(TEXT("River Valley has fog and a post-process volume"), bool(FogActor) && bool(PostProcess))) return false;
    const UExponentialHeightFogComponent* Mist = FogActor->GetComponent();
    TestTrue(TEXT("Volumetric fog extends from ground level across the map"),
        Mist->bEnableVolumetricFog && Mist->VolumetricFogDistance >= 20000.f && Key->VolumetricScatteringIntensity > 0.f);
    TestTrue(TEXT("The unbound post-process strengthens contact shading with a small world-space radius"),
        PostProcess->bUnbound && PostProcess->Settings.bOverride_AmbientOcclusionIntensity
        && PostProcess->Settings.AmbientOcclusionIntensity >= .34f && PostProcess->Settings.AmbientOcclusionRadius < 60.f);
    const IConsoleVariable* AntiAliasing = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
    TestTrue(TEXT("Temporal Super Resolution is selected"), AntiAliasing && AntiAliasing->GetInt() == 4);

    struct FFinish { const TCHAR* Palette; const TCHAR* Parent; };
    const FFinish Finishes[] = {
        {TEXT("MI_HoneyThatch"), TEXT("M_CityThatch")}, {TEXT("MI_Oak"), TEXT("M_CityTimber")},
        {TEXT("MI_HearthBrick"), TEXT("M_CityBrick")}, {TEXT("MI_Iron"), TEXT("M_CityMetal")}
    };
    for (const FFinish& Finish : Finishes)
    {
        const FString Path = FString::Printf(TEXT("/Game/City/Diorama/Borough/Materials/%s.%s"), Finish.Palette, Finish.Palette);
        const UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, *Path);
        TestTrue(Finish.Palette, Paint && Paint->GetMaterial()->GetFName() == FName(Finish.Parent));
    }
    auto Scene = Board->GetGrid().Snapshot();
    static const TPair<FIntPoint, ECityUse> Trades[] = {
        {FIntPoint(6,34), ECityUse::Butcher}, {FIntPoint(10,34), ECityUse::Tannery}, {FIntPoint(14,32), ECityUse::Smithy}
    };
    for (const auto& [Lot, Use] : Trades)
    {
        FCitySavedTile& Site = Scene.Tiles[Lot.X + Lot.Y * FCityGrid::Size];
        Site.Use = uint8(Use);
        Site.ConstructionSeconds = FCityGrid::ConstructionDuration(Use, ECityDevelopment::Local);
        Site.Landscaping = uint8(ECityLandscaping::Cleared);
    }
    if (!Board->RestoreCity(Scene)) return false;
    Board->GetClock().SetSpeed(ECitySpeed::Paused);
    const UMaterialInterface* Window = nullptr;
    for (const auto* Mesh : TInlineComponentArray<UInstancedStaticMeshComponent*>(Board))
    {
        if (!Mesh->GetInstanceCount() || !Mesh->GetName().StartsWith(TEXT("SM_"))) continue;
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            const UMaterialInterface* Surface = Mesh->GetMaterial(Slot);
            float Glow;
            if (Surface && Surface->GetScalarParameterValue(FMaterialParameterInfo(TEXT("NightGlow")), Glow))
            {
                Window = Surface;
                break;
            }
        }
        if (Window) break;
    }
    if (!TestTrue(TEXT("Placed buildings expose their window light parameter"), Window != nullptr)) return false;
    const auto Check = [this, Game, Board, Fill, Window](float Hour)
    {
        Board->GetClock().SetHourOfDay(Hour);
        Game->Tick(0.f);
        float Glow = 0.0f;
        Window->GetScalarParameterValue(FMaterialParameterInfo(TEXT("NightGlow")), Glow);
        FLinearColor Amber;
        Window->GetVectorParameterValue(FMaterialParameterInfo(TEXT("GlowTint")), Amber);
        const FLinearColor SkyColor = Fill->GetLightColor();
        if (Hour < 16.0f) TestTrue(TEXT("Daylight windows are unlit and fill is nearly neutral"),
            FMath::IsNearlyZero(Glow) && SkyColor.R > .85f);
        else if (Hour < 20.0f) TestTrue(TEXT("At dusk the fill is blue and windows are already warm"),
            SkyColor.B > 1.35f * SkyColor.R && Glow > .75f && Glow < 1.75f && Amber.R > 2.0f * Amber.G);
        else TestTrue(TEXT("Night retains a cool fill and reaches full amber glow"), Glow >= 1.9f && SkyColor.B > 2.0f * SkyColor.R);
    };
    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Check] { Check(13.5f); }, FPaths::Combine(Folder, TEXT("Daylight.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Check] { Check(21.5f); }, FPaths::Combine(Folder, TEXT("Night.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Check] { Check(18.1f); }, FPaths::Combine(Folder, TEXT("Dusk.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([Fog = FogActor->GetComponent()]
        {
            Fog->SetVisibility(false);
        }, FPaths::Combine(Folder, TEXT("DuskNoFog.png")), this));
    }
    else
    {
        for (float Hour : {13.5f, 18.1f, 21.5f}) Check(Hour);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityCatalogTest, "CityPrototype.UI.Catalog",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCityCatalogTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* HUD = Controller ? Controller->GetHUD<ACityHUD>() : nullptr;
    ACityBoard* Board = Controller ? Controller->GetBoard() : nullptr;
    if (!TestTrue(TEXT("The catalog opens in the River Valley village"), HUD && Board && Board->GetGrid().IsVillage())) return false;
    TestTrue(TEXT("The building art is loaded from the existing project asset"), HUD->BuildCatalogArt && HUD->BuildCatalogArt->GetSizeX() == 1024);

    for (const FIntPoint Size : {FIntPoint(960, 540), FIntPoint(1280, 720), FIntPoint(1440, 900), FIntPoint(2560, 1080)})
    {
        const FHUDLayout Candidate(Size.X, Size.Y);
        const auto Palette = Candidate.TrayPanel(ECityBuildMenu::Zoning, &Board->GetGrid());
        const auto Last = Candidate.TrayItem(6, 7);
        TestTrue(TEXT("Palette and dock remain in bounds at every tested size"),
            Candidate.Dock.X >= 0 && Candidate.Dock.Y > Palette.Y + Palette.H
            && (Candidate.Dock.Y + Candidate.Dock.H) * Candidate.Scale < Size.Y
            && Palette.Contains({Last.X + Last.W / 2, Last.Y + Last.H / 2}));
        TestTrue(TEXT("An open catalog leaves at least two thirds of the viewport height above it"),
            Palette.Y * Candidate.Scale >= Size.Y * (2.0f / 3.0f));
        TestTrue(TEXT("The command bar, quick links, review ribbon and service strip fit the viewport"),
            Candidate.Clock().X + Candidate.Clock().W < Candidate.Speed(0).X
            && Candidate.Speed(4).X + Candidate.Speed(4).W < Candidate.CityMenu().X
            && Candidate.NewsRibbon().X > Candidate.Quick(3).X + Candidate.Quick(3).W
            && Candidate.NewsRibbon().X + Candidate.NewsRibbon().W < Candidate.Services.X);
    }
    int32 Width, Height;
    Controller->GetViewportSize(Width, Height);
    const FHUDLayout Layout(Width, Height);
    const auto Click = [HUD, Layout](FHUDRect Rect)
    {
        return HUD->HandleClick(FVector2D(Rect.X + Rect.W / 2, Rect.Y + Rect.H / 2) * Layout.Scale);
    };
    HUD->CloseMenus();
    TestTrue(TEXT("The relocated dock opens an illustrated directory of zoning groups"), Click(Layout.DockTab(ZonesSlot))
        && HUD->BuildMenu == ECityBuildMenu::Zoning
        && AvailableMenuTools(HUD->BuildMenu, &Board->GetGrid()).Num() == 3);
    TestTrue(TEXT("The butcher card selects the same world placement tool"),
        Click(Layout.TrayItem(1, 3)) && HUD->BuildMenu == ECityBuildMenu::Shops
        && Click(Layout.TrayItem(1, 3)) && Controller->GetTool() == ECityTool::Butcher
        && HUD->BuildMenu == ECityBuildMenu::None);
    TestTrue(TEXT("Housing has a direct cottage shortcut"),
        Click(Layout.DockTab(HousingSlot)) && Click(Layout.TrayItem(0, 1)) && Controller->GetTool() == ECityTool::VillageCottage);
    TestTrue(TEXT("Shops has a direct market shortcut"),
        Click(Layout.DockTab(ShopsSlot)) && Click(Layout.TrayItem(0, 3)) && Controller->GetTool() == ECityTool::VillageMarket);
    TestTrue(TEXT("Industry has a direct farming shortcut"),
        Click(Layout.DockTab(IndustrySlot)) && Click(Layout.TrayItem(0, 6)) && Controller->GetTool() == ECityTool::VillageFarm);
    TestTrue(TEXT("The medieval Transport catalog waits for the Industrial charter"),
        Click(Layout.DockTab(TransportSlot)) && HUD->BuildMenu == ECityBuildMenu::None
        && AvailableMenuTools(ECityBuildMenu::Transport, &Board->GetGrid()).IsEmpty());
    TestTrue(TEXT("The Inspect shortcut closes the catalog without placing anything"),
        Click(Layout.Quick(2)) && HUD->BuildMenu == ECityBuildMenu::None && Controller->GetTool() == ECityTool::Inspect);
    TestTrue(TEXT("The palette close button releases the map"),
        Click(Layout.DockTab(UtilitiesSlot)) && HUD->BuildMenu == ECityBuildMenu::Utilities
        && Click(Layout.TrayClose(Layout.TrayPanel(ECityBuildMenu::Utilities, &Board->GetGrid()))) && HUD->BuildMenu == ECityBuildMenu::None);
    TestTrue(TEXT("The well is the single Medieval utility"),
        Click(Layout.DockTab(UtilitiesSlot)) && Click(Layout.TrayItem(0, 1)) && Controller->GetTool() == ECityTool::VillageWell);
    TestTrue(TEXT("The top pause and speed controls still control simulation"),
        Click(Layout.Speed(2)) && Board->GetClock().GetSpeed() == ECitySpeed::Normal
        && Click(Layout.Speed(0)) && Board->GetClock().GetSpeed() == ECitySpeed::Paused);
    TestTrue(TEXT("The clock opens a daylight picker and applies Night and Day"),
        Click(Layout.Clock()) && HUD->bClockOpen && Click(Layout.ClockChoice(2))
        && !HUD->bClockOpen && FMath::IsNearlyEqual(Board->GetClock().GetHourOfDay(), FCityClock::NightHour)
        && Click(Layout.Clock()) && Click(Layout.ClockChoice(0))
        && FMath::IsNearlyEqual(Board->GetClock().GetHourOfDay(), FCityClock::AfternoonHour));
    TestTrue(TEXT("Each later era has an era-appropriate residential preview"),
        ThumbnailCell(ECityTool::Residential, 0) != ThumbnailCell(ECityTool::Residential, 1)
        && ThumbnailCell(ECityTool::Residential, 2) != ThumbnailCell(ECityTool::Residential, 3));
    const FCityGrid& City = Board->GetGrid();
    FCityGrid CatalogGrid;
    if (!TestTrue(TEXT("The town can be restored for the era catalog audit"), CatalogGrid.Restore(City.Snapshot()))) return false;
    for (int32 Era = int32(ECityEra::Medieval); Era <= int32(ECityEra::Futuristic); ++Era)
    {
        TSet<ECityTool> Listed;
        for (const FEraBuildEntry& Entry : EraBuildList(CatalogGrid))
        {
            TestTrue(TEXT("Each list contains a single entry for an available tool"),
                !Listed.Contains(Entry.Tool) && CatalogGrid.IsToolAvailable(Entry.Tool));
            Listed.Add(Entry.Tool);
        }
        for (int32 Index = int32(ECityTool::Road); Index < int32(ECityTool::Count); ++Index)
        {
            const auto Tool = ECityTool(Index);
            if (Tool == ECityTool::Inspect || Tool == ECityTool::Bulldoze
                || Tool == ECityTool::Repair || Tool == ECityTool::StyleBrush) continue;
            TestEqual(FString::Printf(TEXT("Era %d catalog includes tool %d only when available"), Era, Index),
                Listed.Contains(Tool), CatalogGrid.IsToolAvailable(Tool));
        }
        TestEqual(TEXT("The monument is offered in the Medieval era only"), Listed.Contains(ECityTool::FoundersMonument),
            Era == int32(ECityEra::Medieval));
        TestEqual(TEXT("Brickworks replace the Medieval tanner until the Modern era"), Listed.Contains(ECityTool::Brickworks),
            Era == int32(ECityEra::Industrial));
        TestEqual(TEXT("Solar farms appear only in the final era"), Listed.Contains(ECityTool::SolarFarm),
            Era == int32(ECityEra::Futuristic));
        if (Era < int32(ECityEra::Futuristic)
            && !TestTrue(TEXT("The next era can be loaded for the catalog audit"), CatalogGrid.AdvanceEra(true))) return false;
    }
    TestTrue(TEXT("The guide opens a paged build list"), Click(Layout.BuildListShortcut(true))
        && HUD->bEraPanelOpen && HUD->EraPanelPage == EraBuildListPanel);
    TestTrue(TEXT("The build list can page and select a listed tool"),
        Click(Layout.EraBuildStep(1)) && HUD->EraBuildPage == 1
        && Click(Layout.EraBuildStep(-1)) && HUD->EraBuildPage == 0
        && Click(Layout.EraBuildRow(0)) && Controller->GetTool() == ECityTool::Road && !HUD->bEraPanelOpen);
    const int32 StyleCount = FCityGrid::ArchitectureStyles().Num();
    const auto Pick = [Click, Layout, StyleCount](ECityArchitecture Style)
    {
        return Click(Layout.TrayItem(int32(Style), StyleCount));
    };
    TestTrue(TEXT("The Style button opens the architecture picker"), Click(Layout.DockTab(ArchitectureSlot))
        && HUD->BuildMenu == ECityBuildMenu::Architecture);
    TestTrue(TEXT("The locked Mill Town card cannot change the Medieval selection"),
        Pick(ECityArchitecture::MillTown) && City.GetArchitecture() == ECityArchitecture::RegionalMix);
    const FIntPoint TimberHome(21, 29), ThatchHome(22, 29);
    TestTrue(TEXT("Placing a cottage stamps the picked style onto the lot"),
        Pick(ECityArchitecture::TimberBorough) && City.GetArchitecture() == ECityArchitecture::TimberBorough
        && Board->PlaceAreaRectangle(FCityGrid::AreaRectangle(TimberHome, TimberHome), ECityTool::VillageCottage)
        && City.Find(TimberHome)->Architecture == ECityArchitecture::TimberBorough);
    const FString TimberName = Board->GetBuildingName(TimberHome, ECityUse::VillageCottage);
    TestTrue(TEXT("Timber Borough uses the timber cottage models"),
        TimberName == TEXT("Jettied house") || TimberName == TEXT("Shepherd's longhouse"));
    TestTrue(TEXT("Switching collections changes the next cottage and preserves the earlier one"),
        Pick(ECityArchitecture::ThatchedHamlet)
        && Board->PlaceAreaRectangle(FCityGrid::AreaRectangle(ThatchHome, ThatchHome), ECityTool::VillageCottage)
        && City.Find(ThatchHome)->Architecture == ECityArchitecture::ThatchedHamlet
        && TimberName == Board->GetBuildingName(TimberHome, ECityUse::VillageCottage)
        && TimberName != Board->GetBuildingName(ThatchHome, ECityUse::VillageCottage));
    TestTrue(TEXT("Redo restores the original design even after selecting another collection"),
        Board->ReplayPlacement(false) && Board->SelectArchitecture(ECityArchitecture::RegionalMix)
        && Board->ReplayPlacement(true) && City.Find(ThatchHome)->Architecture == ECityArchitecture::ThatchedHamlet);
    TestTrue(TEXT("The city snapshot saves the default and both placed designs"), Pick(ECityArchitecture::TimberBorough));
    const FCitySnapshot StyledCity = City.Snapshot();
    FCityGrid Progression;
    if (TestTrue(TEXT("The styled snapshot can be restored"), Progression.Restore(StyledCity)))
    {
        TestTrue(TEXT("Save and load preserve the preference and the earlier lots"),
            Progression.GetArchitecture() == ECityArchitecture::TimberBorough
            && Progression.Find(TimberHome)->Architecture == ECityArchitecture::TimberBorough
            && Progression.Find(ThatchHome)->Architecture == ECityArchitecture::ThatchedHamlet);
        for (int32 Era = int32(ECityEra::Industrial); Era <= int32(ECityEra::Futuristic); ++Era)
        {
            TestTrue(TEXT("Each era unlocks its two styles and refreshes existing buildings to the new era"),
                Progression.AdvanceEra(true) && int32(Progression.GetEra()) == Era
                && Progression.GetArchitecture() == ECityArchitecture::RegionalMix
                && Progression.Find(TimberHome)->Architecture == ECityArchitecture::RegionalMix
                && Progression.IsArchitectureUnlocked(ECityArchitecture(2 * Era + 1))
                && Progression.IsArchitectureUnlocked(ECityArchitecture(2 * Era + 2))
                && Progression.IsArchitectureUnlocked(ECityArchitecture::TimberBorough));
        }
    }

    const FIntPoint Home(8, 34), Market(11, 34), Well(8, 35);
    const FIntRect Neighborhood = FCityGrid::AreaRectangle({8, 32}, {12, 35});
    TestTrue(TEXT("Paint style switches to the rectangle brush"),
        Click(Layout.StyleBrushButton(Layout.TrayPanel(ECityBuildMenu::Architecture, &City)))
        && Controller->GetTool() == ECityTool::StyleBrush && HUD->BuildMenu == ECityBuildMenu::None);
    TArray<FIntPoint> PreviewLots;
    City.FindAreaLots(Neighborhood, ECityTool::StyleBrush, PreviewLots);
    TestTrue(TEXT("The brush picks three cottages and a market, excluding the well and roads"),
        PreviewLots.Num() == 4 && PreviewLots.Contains(Home) && PreviewLots.Contains(Market) && !PreviewLots.Contains(Well));

    Board->ShowAreaPreview(PreviewLots, ECityTool::StyleBrush, true);
    int32 GhostCount = 0;
    for (const auto& Ghost : Board->PlacementGhosts) GhostCount += Ghost->GetInstanceCount();
    const auto* Original = Board->StylePreviewInstances.Find(Home);
    FTransform Shown;
    TestTrue(TEXT("Preview displays replacement meshes without changing the lots"),
        GhostCount == 4 && City.Find(Home)->Architecture == ECityArchitecture::RegionalMix && Original
        && Board->BuildingMeshes[Original->Mesh]->GetInstanceTransform(Original->Instance, Shown)
        && Shown.GetLocation().Z < Original->Transform.GetLocation().Z);
    Board->ShowAreaPreview({}, ECityTool::StyleBrush, false);
    TestTrue(TEXT("Cancelling restores the original building instance"),
        Board->StylePreviewLots.IsEmpty() && Original
        && Board->BuildingMeshes[Original->Mesh]->GetInstanceTransform(Original->Instance, Shown)
        && Shown.Equals(Original->Transform));

    const int32 BeforeBrushCash = City.GetCash();
    const uint32 BeforeBrushStreets = Board->GetStreetRevision();
    const float HomeProgress = City.Find(Home)->ConstructionSeconds;
    const FIntPoint InitialStock = City.Find(Market)->VillageStock;
    TestTrue(TEXT("One free brush drag restyles the selected neighborhood in place"),
        Board->PlaceAreaRectangle(Neighborhood, ECityTool::StyleBrush)
        && City.Find(Home)->Architecture == ECityArchitecture::TimberBorough
        && City.Find(Market)->Architecture == ECityArchitecture::TimberBorough
        && City.Find(Well)->Architecture == ECityArchitecture::RegionalMix
        && City.Find(Home)->ConstructionSeconds == HomeProgress && City.GetCash() == BeforeBrushCash
        && Board->GetStreetRevision() == BeforeBrushStreets);
    TestFalse(TEXT("Repainting the same collection does not add another Undo action"),
        Board->PlaceAreaRectangle(Neighborhood, ECityTool::StyleBrush));
    const_cast<FCityGrid&>(City).AdvanceBudget(FCityGrid::MonthDuration);
    const FIntPoint SettledStock = City.Find(Market)->VillageStock;
    const int32 SettledCash = City.GetCash();
    TestTrue(TEXT("Stock changes after a town report"), SettledStock != InitialStock);
    TestTrue(TEXT("Top-bar Undo reverses the entire brush drag and keeps the current market stock"),
        Click(Layout.History(0)) && City.Find(Home)->Architecture == ECityArchitecture::RegionalMix
        && City.Find(Market)->Architecture == ECityArchitecture::RegionalMix && City.Find(Market)->VillageStock == SettledStock
        && City.GetCash() == SettledCash && Board->GetStreetRevision() == BeforeBrushStreets);
    TestTrue(TEXT("Redo restores the brushed style and uses the latest simulation data"),
        Board->SelectArchitecture(ECityArchitecture::ThatchedHamlet) && Click(Layout.History(1))
        && City.Find(Home)->Architecture == ECityArchitecture::TimberBorough
        && City.Find(Market)->Architecture == ECityArchitecture::TimberBorough
        && City.Find(Market)->VillageStock == SettledStock && City.GetCash() == SettledCash);

    FString Folder;
    if (FParse::Value(FCommandLine::Get(), TEXT("CityHUDCapture="), Folder))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Click, Layout]()
        {
            HUD->CloseMenus();
            Click(Layout.DockTab(RoadsSlot));
        }, FPaths::Combine(Folder, TEXT("StreetCatalog.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Click, Layout]()
        {
            HUD->CloseMenus();
            Click(Layout.DockTab(ZonesSlot));
        }, FPaths::Combine(Folder, TEXT("BuildingCatalog.png")), this));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureCityHUD([HUD, Click, Layout]()
        {
            HUD->CloseMenus();
            Click(Layout.DockTab(ArchitectureSlot));
        }, FPaths::Combine(Folder, TEXT("Architecture.png")), this));
    }
    return true;
}
#endif

#include "CityCameraPerf.inl"
