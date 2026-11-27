#include "CityBoard.h"
#include "CityPlayer.h"

#include "Algo/Find.h"

#include "CityFreightRoutes.h"
#include "CityStreets.h"
#include "CityTransit.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
struct FSignalApproach
{
    FVector Outward;
    FVector Post;
    FVector Head;

    FSignalApproach(FIntPoint Junction, FIntPoint Direction)
        : Outward(Direction.X, Direction.Y, 0)
    {
        const FVector Across(-Outward.Y, Outward.X, 0);
        Post = FCityGrid::Center(Junction) + Outward * 72.0 + Across * 81.0;
        Head = Post - Across * 22.0;
    }

    FVector Size(double Depth, double Width, double Height) const
    {
        return Outward.X != 0 ? FVector(Depth, Width, Height) : FVector(Width, Depth, Height);
    }
};

struct FBuildingAsset
{
    const TCHAR* Mesh;
    const TCHAR* Label;
    const TCHAR* Category = TEXT("Architecture");
    double FacadeCorrection = 0.0;
    double EntryX = 0.0;
    double EntryDepth = 0.0;
};

constexpr int32 VariantsPerZone = 3;
constexpr int32 StreetLightLimit = 24;
constexpr float StreetLightRadius = 155.0f;
constexpr FBuildingAsset BuildingAssets[] = {
    {TEXT("SM_House_Cottage"), TEXT("Garden cottage"), TEXT("Architecture"), 0.0, -15.0},
    {TEXT("SM_House_Gable"), TEXT("Gable house"), TEXT("Architecture"), 0.0, -13.0},
    {TEXT("SM_House_Duplex"), TEXT("Brick duplex"), TEXT("Architecture"), 0.0, 32.0},
    {TEXT("SM_Shop_Market"), TEXT("Neighborhood market")},
    {TEXT("SM_Shop_Corner"), TEXT("Corner shop")},
    {TEXT("SM_Shop_Showroom"), TEXT("Showroom")},
    {TEXT("SM_Factory_Workshop"), TEXT("Brick workshop")},
    {TEXT("SM_Factory_Silos"), TEXT("Silo works")},
    {TEXT("SM_Factory_Warehouse"), TEXT("Warehouse")},
    {TEXT("SM_PowerPlant"), TEXT("Power plant")},
    {TEXT("SM_WaterPump"), TEXT("Water station"), TEXT("Utilities")},
    {TEXT("SM_CivicClinic"), TEXT("Clinic"), TEXT("Civic"), 0.0, -9.0},
    {TEXT("SM_CivicPolice"), TEXT("Police station"), TEXT("Civic")},
    {TEXT("SM_CivicFire"), TEXT("Fire station"), TEXT("Civic")},
    {TEXT("SM_CivicSchool"), TEXT("Elementary school"), TEXT("Civic")},
    {TEXT("SM_CivicLibrary"), TEXT("Library"), TEXT("Civic")},
    {TEXT("SM_CivicHospital"), TEXT("Hospital"), TEXT("Civic"), 0.0, 24.0},
    {TEXT("SM_CivicCollege"), TEXT("College"), TEXT("Civic")},
    {TEXT("SM_CivicMuseum"), TEXT("Museum"), TEXT("Civic")},
    {TEXT("SM_CivicWasteTransfer"), TEXT("Waste transfer station"), TEXT("Civic")},
    {TEXT("SM_CivicRecycling"), TEXT("Recycling centre"), TEXT("Civic")},
    {TEXT("SM_TradeDepot"), TEXT("Regional trade depot"), TEXT("Trade"), 0.0, -15.0},
    {TEXT("SM_FreightRailTerminal"), TEXT("Freight rail terminal"), TEXT("Freight")},
    {TEXT("SM_FreightPort"), TEXT("River shipyard"), TEXT("Freight")},
    {TEXT("SM_AlderBasket"), TEXT("Alder Basket grocery"), TEXT("Economy"), 180.0},
    {TEXT("SM_MillbankFoods"), TEXT("Millbank Foods plant"), TEXT("Economy"), 180.0},
    {TEXT("SM_Townhomes"), TEXT("Market Street townhomes"), TEXT("Economy"), 180.0},
    {TEXT("SM_CourtApartments"), TEXT("Market Court apartments"), TEXT("Housing"), 180.0},
    {TEXT("SM_RiversideShelter"), TEXT("Self-built home"), TEXT("Housing"), 180.0, 22.0, 44.0},
    {TEXT("SM_RiverfrontMarket"), TEXT("Riverfront market"), TEXT("Tourism"), 180.0},
    {TEXT("SM_RiverInn"), TEXT("River Inn"), TEXT("Tourism"), 180.0},
    {TEXT("SM_QuayExchange"), TEXT("Quay Exchange offices"), TEXT("Downtown"), 180.0},
    {TEXT("SM_FoundryHouse"), TEXT("Foundry House offices"), TEXT("Downtown"), 180.0},
    {TEXT("SM_VillageCottage"), TEXT("Thatched-lane cottage"), TEXT("Medieval"), 180.0, 0.0, 56.0},
    {TEXT("SM_VillageWell"), TEXT("Stone well"), TEXT("Medieval"), 180.0, 0.0, 36.0},
    {TEXT("SM_VillageFarm"), TEXT("Grain farm"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageMill"), TEXT("Grain mill"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageBakery"), TEXT("Bakehouse"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageMarket"), TEXT("Village market"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageHall"), TEXT("Town hall"), TEXT("Medieval"), 180.0},
    {TEXT("SM_GardenCroft"), TEXT("Garden croft"), TEXT("EraLife"), 180.0},
    {TEXT("SM_VillageChurch"), TEXT("Village church"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageInfirmary"), TEXT("Village infirmary"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageFireWatch"), TEXT("Fire watch"), TEXT("Medieval"), 180.0},
    {TEXT("SM_VillageSolar"), TEXT("Solar park"), TEXT("Medieval"), 180.0},
    {TEXT("SM_RiverBrickworks"), TEXT("River Valley Brickworks"), TEXT("Industry"), 180.0},
    {TEXT("SM_WorkersRow"), TEXT("Brick terrace houses"), TEXT("EraLife"), 180.0},
    {TEXT("SM_FoundersMonument"), TEXT("Founders' Monument"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_VillageGranary"), TEXT("Village granary"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_SteamFarm"), TEXT("Steam farm"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_MechanisedFarm"), TEXT("Mechanised farm"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_SteamWell"), TEXT("Steam waterworks"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_TwinPumpWell"), TEXT("Twin-pump waterworks"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_GrainElevator"), TEXT("Grain elevator"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_GrainTerminal"), TEXT("Grain terminal"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_RollerMill"), TEXT("Roller mill"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_RollerMillAnnex"), TEXT("Roller mill with annex"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_BrickBakery"), TEXT("Brick bakery"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_CoveredMarket"), TEXT("Covered market"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_IndustrialRailTerminal"), TEXT("Steam freight station"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_BoroughHall"), TEXT("Borough hall"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_BoroughInfirmary"), TEXT("Borough infirmary"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_BoroughFire"), TEXT("Borough fire brigade"), TEXT("IndustrialEra"), 180.0},
    {TEXT("SM_BrickTerraces"), TEXT("Mill lane terraces"), TEXT("Industry"), 180.0},
    {TEXT("SM_Skyline0"), TEXT("Quay Tower"), TEXT("Founding"), 180.0},
    {TEXT("SM_Skyline1"), TEXT("Lantern Spire"), TEXT("Founding"), 180.0},
    {TEXT("SM_Skyline2"), TEXT("Terrace Exchange"), TEXT("Founding"), 180.0},
    {TEXT("SM_Longhouse"), TEXT("Shepherd's longhouse"), TEXT("Borough"), 180.0, 25.0, 17.0},
    {TEXT("SM_JettyHouse"), TEXT("Jettied house"), TEXT("Borough"), 180.0, -17.0, 33.0},
    {TEXT("SM_Roundhouse"), TEXT("Thatched roundhouse"), TEXT("Borough"), 180.0, 0.0, 46.0},
    {TEXT("SM_Butcher"), TEXT("Butcher's stall"), TEXT("Borough"), 180.0},
    {TEXT("SM_Clothier"), TEXT("Village clothier"), TEXT("Borough"), 180.0},
    {TEXT("SM_Tannery"), TEXT("Tannery"), TEXT("Borough"), 180.0},
    {TEXT("SM_Smithy"), TEXT("Smithy"), TEXT("Borough"), 180.0},
    {TEXT("SM_YardCottages"), TEXT("Mill yard cottages"), TEXT("Borough"), 180.0, 42.0, 27.0},
    {TEXT("SM_OverseerVilla"), TEXT("Overseer's villa"), TEXT("Borough"), 180.0, 26.0, 27.0},
    {TEXT("SM_CanalLoft"), TEXT("Canal loft"), TEXT("Borough"), 180.0, 32.0, 27.0},
    {TEXT("SM_Greengrocer"), TEXT("Greengrocer"), TEXT("Borough"), 180.0},
    {TEXT("SM_Draper"), TEXT("Draper's shop"), TEXT("Borough"), 180.0},
    {TEXT("SM_ClockShop"), TEXT("Clockmaker"), TEXT("Borough"), 180.0},
    {TEXT("SM_IronFoundry"), TEXT("Iron foundry"), TEXT("Borough"), 180.0},
    {TEXT("SM_Cooperage"), TEXT("Cooperage"), TEXT("Borough"), 180.0},
    {TEXT("SM_Sawmill"), TEXT("Steam sawmill"), TEXT("Borough"), 180.0},
    {TEXT("SM_CourtyardHome"), TEXT("Courtyard house"), TEXT("Borough"), 180.0, -27.0, 36.0},
    {TEXT("SM_SolarBungalow"), TEXT("Solar bungalow"), TEXT("Borough"), 180.0, -27.0, 36.0},
    {TEXT("SM_GardenPod"), TEXT("Garden pod"), TEXT("Borough"), 180.0},
    {TEXT("SM_SkyDuplex"), TEXT("Sky duplex"), TEXT("Borough"), 180.0},
    {TEXT("SM_HelixHome"), TEXT("Helix home"), TEXT("Borough"), 180.0},
    {TEXT("SM_CanopyHome"), TEXT("Canopy house"), TEXT("Borough"), 180.0},
    {TEXT("SM_GlassLoft"), TEXT("Glass loft"), TEXT("Borough"), 180.0},
    {TEXT("SM_HydroMarket"), TEXT("Hydroponic market"), TEXT("Borough"), 180.0},
    {TEXT("SM_ArcadeKiosk"), TEXT("Arcade kiosk"), TEXT("Borough"), 180.0},
    {TEXT("SM_DesignStudio"), TEXT("Design studio"), TEXT("Borough"), 180.0},
    {TEXT("SM_SolarWorks"), TEXT("Solar works"), TEXT("Borough"), 180.0},
    {TEXT("SM_BioWorks"), TEXT("Biofabrication works"), TEXT("Borough"), 180.0},
    {TEXT("SM_CellFoundry"), TEXT("Battery foundry"), TEXT("Borough"), 180.0}
};
constexpr int32 DepotAsset = 3 * VariantsPerZone + 2 + CivicServiceCount;
constexpr int32 DevelopmentAsset = DepotAsset + 3;
constexpr int32 TourismAsset = DevelopmentAsset + static_cast<int32>(ECityDevelopment::InformalHome);
constexpr int32 OfficeAsset = TourismAsset + 2;
constexpr int32 VillageAsset = OfficeAsset + 2;
constexpr int32 SolarAsset = VillageAsset + 11;
constexpr int32 BrickworksAsset = SolarAsset + 1;
constexpr int32 BrickTerraceAsset = BrickworksAsset + 1;
enum : int32
{
    MonumentAsset = BrickTerraceAsset + 1, GranaryAsset, SteamFarmAsset, MechanisedFarmAsset,
    SteamWellAsset, TwinPumpAsset, GrainElevatorAsset, GrainTerminalAsset, RollerMillAsset, MillAnnexAsset,
    BrickBakeryAsset, CoveredMarketAsset, SteamFreightAsset, BoroughHallAsset, BoroughInfirmaryAsset, BoroughFireAsset
};
constexpr int32 MillTerraceAsset = BoroughFireAsset + 1;
enum : int32
{
    Longhouse = MillTerraceAsset + 4, JettyHouse, Roundhouse, ButcherStall, ClothShop, TanneryYard, SmithyYard,
    YardCottages, OverseerVilla, CanalLoft, GrocerShop, DraperShop, ClockShop, FoundryWorks, Cooperage, Sawmill,
    CourtyardHome, SolarBungalow, GardenPod, SkyDuplex, HelixHome, CanopyHome, GlassLoft,
    HydroMarket, ArcadeKiosk, DesignStudio, SolarWorks, BioWorks, CellFoundry
};
static_assert(UE_ARRAY_COUNT(BuildingAssets) == CellFoundry + 1);
constexpr int32 ParkGhost = UE_ARRAY_COUNT(BuildingAssets);
constexpr int32 BusStopGhost = ParkGhost + 1;
constexpr int32 RailStopGhost = BusStopGhost + 1;

int32 StyledBuildingIndex(ECityUse Use, ECityArchitecture Style, uint32 Street)
{
    if (Style == ECityArchitecture::RegionalMix || !FCityGrid::SupportsArchitecture(Use)) return INDEX_NONE;
    // Each collection uses two silhouettes for homes, shops and workplaces.
    static constexpr int32 Assets[][3][2] = {
        {{VillageAsset, Roundhouse}, {VillageAsset + 5, ButcherStall}, {TanneryYard, SmithyYard}},
        {{JettyHouse, Longhouse}, {ClothShop, VillageAsset + 5}, {SmithyYard, TanneryYard}},
        {{MillTerraceAsset, YardCottages}, {GrocerShop, DraperShop}, {Sawmill, Cooperage}},
        {{CanalLoft, OverseerVilla}, {ClockShop, DraperShop}, {FoundryWorks, Cooperage}},
        {{CourtyardHome, SolarBungalow}, {5, 3}, {8, 7}},
        {{2, 1}, {4, 3}, {6, 7}},
        {{CanopyHome, GardenPod}, {HydroMarket, ArcadeKiosk}, {BioWorks, SolarWorks}},
        {{GlassLoft, HelixHome}, {DesignStudio, ArcadeKiosk}, {CellFoundry, SolarWorks}}
    };
    static_assert(UE_ARRAY_COUNT(Assets) + 1 == int32(ECityArchitecture::Count));
    const int32 Category = Use == ECityUse::Industrial ? 2
        : Use == ECityUse::Commercial || Use == ECityUse::VillageMarket ? 1 : 0;
    return Assets[int32(Style) - 1][Category][Street % 2];
}

int32 BuildingIndex(FIntPoint Position, ECityUse Use, ECityDevelopment Development = ECityDevelopment::Local,
    int32 Level = 0, ECityEra Era = ECityEra::Medieval, int32 OccupiedHomes = 0,
    ECityArchitecture Architecture = ECityArchitecture::RegionalMix)
{
    const uint32 Street = uint32(Position.X)*17u + uint32(Position.Y)*11u + uint32(Position.X/3)*7u;
    if (Development == ECityDevelopment::Local)
    {
        const int32 Styled = StyledBuildingIndex(Use, Architecture, Street);
        if (Styled != INDEX_NONE) return Styled;
    }
    static constexpr int32 Homes[4][5] = {
        {VillageAsset,VillageAsset+7,Longhouse,JettyHouse,Roundhouse},
        {BrickTerraceAsset,MillTerraceAsset,YardCottages,OverseerVilla,CanalLoft},
        {0,1,2,CourtyardHome,SolarBungalow},
        {GardenPod,SkyDuplex,HelixHome,CanopyHome,GlassLoft}};
    const bool bCottage = Use == ECityUse::VillageCottage;
    const bool bRetiredTerrace = Development == ECityDevelopment::BrickTerrace && Era >= ECityEra::Modern;
    if (bCottage || (Use == ECityUse::Residential && (Development == ECityDevelopment::Local || bRetiredTerrace)))
    {
        const ECityEra HouseEra = bCottage && Era == ECityEra::Industrial && Level == 0 ? ECityEra::Medieval : Era;
        return Homes[int32(HouseEra)][Street%5];
    }
    if (Use >= ECityUse::Butcher && Use <= ECityUse::Smithy)
    {
        static constexpr int32 Shops[4][4] = {
            {ButcherStall,ClothShop,TanneryYard,SmithyYard}, {GrocerShop,DraperShop,Cooperage,FoundryWorks},
            {DevelopmentAsset,VariantsPerZone+1,2*VariantsPerZone+2,2*VariantsPerZone},
            {HydroMarket,DesignStudio,BioWorks,CellFoundry}};
        return Shops[int32(Era)][int32(Use)-int32(ECityUse::Butcher)];
    }
    if (Development == ECityDevelopment::Local && (Use == ECityUse::Commercial || Use == ECityUse::Industrial))
    {
        const bool bWork = Use == ECityUse::Industrial;
        if (Era == ECityEra::Futuristic) return (bWork ? SolarWorks : HydroMarket) + Street%3;
        if (Era == ECityEra::Industrial) return (bWork ? FoundryWorks : GrocerShop) + Street%3;
    }
    if (Era >= ECityEra::Modern)
    {
        switch (Use)
        {
        case ECityUse::VillageWell: return 3 * VariantsPerZone + 1;
        case ECityUse::VillageFarm: return MechanisedFarmAsset;
        case ECityUse::VillageGranary: return GrainTerminalAsset;
        case ECityUse::VillageMill: return MillAnnexAsset;
        case ECityUse::VillageBakery: return BrickBakeryAsset;
        case ECityUse::VillageMarket: return Era == ECityEra::Futuristic ? HydroMarket : VariantsPerZone;
        case ECityUse::VillageHall: return BoroughHallAsset;
        case ECityUse::VillageInfirmary: return 3 * VariantsPerZone + 2;
        case ECityUse::VillageFireWatch: return 3 * VariantsPerZone + 4;
        case ECityUse::RailTerminal: return DepotAsset + 1;
        default: break;
        }
    }
    if (Level > 0)
    {
        switch (Use)
        {
        case ECityUse::VillageFarm: return Level == 1 ? SteamFarmAsset : MechanisedFarmAsset;
        case ECityUse::VillageWell: return Level == 1 ? SteamWellAsset : TwinPumpAsset;
        case ECityUse::VillageGranary: return Level == 1 ? GrainElevatorAsset : GrainTerminalAsset;
        case ECityUse::VillageMill: return Level == 1 ? RollerMillAsset : MillAnnexAsset;
        case ECityUse::VillageBakery: return BrickBakeryAsset;
        case ECityUse::VillageMarket: return CoveredMarketAsset;
        case ECityUse::VillageHall: return BoroughHallAsset;
        case ECityUse::VillageInfirmary: return BoroughInfirmaryAsset;
        case ECityUse::VillageFireWatch: return BoroughFireAsset;
        case ECityUse::RailTerminal: return SteamFreightAsset;
        default: break;
        }
    }
    if (Use == ECityUse::FoundersMonument) return MonumentAsset;
    if (Use == ECityUse::VillageGranary) return GranaryAsset;
    if (Use >= ECityUse::VillageChurch && Use <= ECityUse::VillageFireWatch) return VillageAsset + 8 + int32(Use) - int32(ECityUse::VillageChurch);
    if (FCityGrid::IsVillageSite(Use)) return VillageAsset + int32(Use) - int32(ECityUse::VillageCottage);
    if (Development == ECityDevelopment::Solar) return SolarAsset;
    if (Development == ECityDevelopment::Brickworks)
        return Era == ECityEra::Futuristic ? CellFoundry : Era == ECityEra::Modern ? 2 * VariantsPerZone : BrickworksAsset;
    if (Development == ECityDevelopment::BrickTerrace) return BrickTerraceAsset;
    if (Development == ECityDevelopment::Office && Era >= ECityEra::Modern && OccupiedHomes >= 60
        && (Position.X + Position.Y * 3) % 4 != 0)
        return MillTerraceAsset + 1 + (Position.X * 7 + Position.Y * 11) % 3;
    if (Development == ECityDevelopment::Office) return OfficeAsset + ((Position.X + Position.Y) & 1);
    if (Development != ECityDevelopment::Local) return DevelopmentAsset + static_cast<int32>(Development) - 1;
    if (FCityGrid::CivicSpec(Use))
    {
        return 3 * VariantsPerZone + 2 + static_cast<int32>(Use) - static_cast<int32>(ECityUse::Clinic);
    }
    // Select from the whole category without changing a site's design when its services change.
    constexpr int32 Inset = (FCityGrid::Size - FCityGrid::LegacySize) / 2;
    uint32 Seed = uint32(Position.X - Inset) * 0x9E3779B9u ^ uint32(Position.Y - Inset) * 0x85EBCA6Bu;
    Seed ^= Seed >> 16;
    Seed *= 0x7FEB352Du;
    const int32 Variant = (Seed ^ (Seed >> 15)) % VariantsPerZone;
    switch (Use)
    {
    case ECityUse::Residential: return Variant;
    case ECityUse::Commercial: return VariantsPerZone + Variant;
    case ECityUse::Industrial: return 2 * VariantsPerZone + Variant;
    case ECityUse::Plant: return 3 * VariantsPerZone;
    case ECityUse::Pump: return 3 * VariantsPerZone + 1;
    case ECityUse::TradeDepot: return DepotAsset;
    case ECityUse::RailTerminal: return DepotAsset + 1;
    case ECityUse::Shipyard: return DepotAsset + 2;
    case ECityUse::MarketGrounds: return TourismAsset;
    case ECityUse::Hotel: return TourismAsset + 1;
    default: return INDEX_NONE;
    }
}

int32 BuildingModelForLot(const FCityGrid& Grid, FIntPoint Position, const FCityCell& Cell, ECityArchitecture Architecture)
{
    const bool bRetrofitting = Cell.RetrofitSeconds > 0.0f && !Cell.IsDisabled();
    const int32 Level = Cell.Use == ECityUse::RailTerminal && Grid.GetEra() == ECityEra::Industrial ? 1
        : Cell.IndustryLevel + int32(bRetrofitting && Cell.RetrofitSeconds >= FCityGrid::RetrofitDuration * .55f);
    return BuildingIndex(Position, Cell.Use, Cell.Development, Level, Grid.GetEra(), Grid.GetOccupiedHomes(), Architecture);
}

FTransform HideBuildingForStylePreview(FTransform Transform)
{
    Transform.SetScale3D(FVector(.001));
    Transform.AddToTranslation(FVector(0, 0, -350));
    return Transform;
}

double TerrainHeight(double X, double Y)
{
    const double Blend = FMath::Clamp((FMath::Max(FMath::Abs(X), FMath::Abs(Y)) - 65) / 15, 0.0, 1.0);
    const double Hills = 6.7 * FMath::Exp(-FMath::Square((X - 101) / 25) - FMath::Square((Y - 24) / 62))
        + 7.1 * FMath::Exp(-FMath::Square((X + 3) / 37) - FMath::Square((Y + 104) / 27))
        + 3.8 * FMath::Exp(-FMath::Square((X - 38) / 48) - FMath::Square((Y - 107) / 24));
    const double Undulation = 0.63 + 0.46 * FMath::Sin(X * 0.20 + Y * 0.17) + 0.51 * FMath::Cos(X * 0.12 - Y * 0.13);
    return (Hills + Undulation) * FMath::SmoothStep(0.0, 1.0, Blend);
}

double FrontageYaw(FIntPoint Frontage)
{
    return FMath::RadiansToDegrees(FMath::Atan2(double(Frontage.Y), double(Frontage.X))) - 90.0;
}

FIntPoint LotFrontage(const FCityGrid& Grid, FIntPoint Lot)
{
    FIntPoint Road;
    if (Grid.FindRoadAccess(Lot, Road)) return Road - Lot;
    const FCityCell* Cell = Grid.Find(Lot);
    return Cell ? Cell->RoadFrontage : FIntPoint(0, 1);
}

FRotator BuildingFacing(FIntPoint Frontage, int32 Index)
{
    const double Correction = Index >= 0 && Index < UE_ARRAY_COUNT(BuildingAssets) ? BuildingAssets[Index].FacadeCorrection : 0.0;
    return FRotator(0, FrontageYaw(Frontage) + Correction, 0);
}
}

FLinearColor ACityBoard::AnalysisColor(ECityOverlay Choice, int32 Band)
{
    static const FColor Land[] = {{220, 113, 98}, {222, 165, 106}, {199, 200, 132}, {123, 196, 149}, {65, 223, 198}};
    static const FColor Air[] = {{95, 171, 157}, {172, 183, 119}, {235, 179, 91}, {240, 125, 79}, {224, 83, 93}};
    static const FColor Traffic[] = {{77, 188, 178}, {180, 198, 111}, {240, 187, 87}, {240, 127, 74}, {227, 68, 64}};
    static const FColor Waste[] = {{239, 211, 105}, {242, 179, 80}, {235, 137, 65}, {210, 87, 56}, {166, 67, 78}};
    return FLinearColor::FromSRGBColor(Choice == ECityOverlay::LandValue ? Land[Band]
        : Choice == ECityOverlay::Traffic ? Traffic[Band] : Choice == ECityOverlay::Waste ? Waste[Band] : Air[Band]);
}

ACityBoard::ACityBoard()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GridOrigin")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SurfaceMaterial(
        TEXT("/Game/City/Diorama/Materials/M_MattePaint.M_MattePaint"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> InkMaterial(
        TEXT("/Game/City/Diorama/Materials/M_MapInk.M_MapInk"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlassMaterial(
        TEXT("/Game/City/Diorama/Materials/M_CityLitGlass.M_CityLitGlass"));
    PoweredGlass = GlassMaterial.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostMaterial(
        TEXT("/Game/City/Diorama/Materials/M_PlacementGhost.M_PlacementGhost"));
    PlacementGhostMaterial = GhostMaterial.Object;
    const auto AddGhost = [this](const TCHAR* AssetName, UStaticMesh* Model)
    {
        UInstancedStaticMeshComponent* Ghost = CreateDefaultSubobject<UInstancedStaticMeshComponent>(
            FName(*FString::Printf(TEXT("Ghost_%s"), AssetName)));
        Ghost->SetupAttachment(RootComponent);
        Ghost->SetStaticMesh(Model);
        Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Ghost->SetCanEverAffectNavigation(false);
        Ghost->SetCastShadow(false);
        Ghost->SetTranslucentSortPriority(1);
        PlacementGhosts.Add(Ghost);
    };
    static const TCHAR* Names[] = {
        TEXT("Asphalt"), TEXT("Curb"), TEXT("RoadMark"), TEXT("Crosswalk"),
        TEXT("HomeLot"), TEXT("ShopLot"), TEXT("WorkLot"), TEXT("Foundation"), TEXT("Framing"),
        TEXT("SiteMarker"), TEXT("LineLive"), TEXT("LineIdle"), TEXT("PipeLive"), TEXT("PipeIdle"),
        TEXT("Land1"), TEXT("Land2"), TEXT("Land3"), TEXT("Land4"), TEXT("Land5"),
        TEXT("Air1"), TEXT("Air2"), TEXT("Air3"), TEXT("Air4"), TEXT("Air5"),
        TEXT("Traffic1"), TEXT("Traffic2"), TEXT("Traffic3"), TEXT("Traffic4"), TEXT("Traffic5"),
        TEXT("Waste1"), TEXT("Waste2"), TEXT("Waste3"), TEXT("Waste4"), TEXT("Waste5"),
        TEXT("SignalPost"), TEXT("SignalHousing"), TEXT("SignalRed"), TEXT("SignalAmber"), TEXT("SignalGreen"), TEXT("SignalWalk"),
        TEXT("MeadowRock"), TEXT("MeadowScrub"), TEXT("ZonePreview"), TEXT("ZoneTooExpensive"), TEXT("ServiceGap"), TEXT("ServiceFocus"),
        TEXT("CivicLive"), TEXT("CivicProjected"),
        TEXT("RailBallast"), TEXT("RailSleeper"), TEXT("RailSteel"), TEXT("RailCrossing"), TEXT("QuayDeck"), TEXT("QuayStripe"),
        TEXT("TransitRoutePreview"), TEXT("FloodRipple"),
        TEXT("FloodWater"), TEXT("StormMud"), TEXT("DisasterDebris"),
        TEXT("FootpathSoil"), TEXT("FootpathStone"), TEXT("FootpathBrick"),
        TEXT("FootpathConcrete"), TEXT("FootpathPorcelain"), TEXT("GardenBed"),
        TEXT("GardenLeaf"), TEXT("GardenBloom"), TEXT("YardTimber"), TEXT("YardStone"), TEXT("YardIron")
    };
    static_assert(UE_ARRAY_COUNT(Names) == StyleCount);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> NaturalDetail(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (const TCHAR* Name : Names)
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Mesh->SetupAttachment(RootComponent);
        const int32 Style = Meshes.Num();
        const bool bMeadowDetail = Style == MeadowRock || Style == MeadowScrub || Style == GardenLeaf || Style == GardenBloom;
        Mesh->SetStaticMesh(bMeadowDetail ? NaturalDetail.Object : Cube.Object);
        const bool bInk = Style == TransitRoutePreview
            || (Style >= LineLive && Style < RailBallast && Style != SignalPost && Style != SignalHousing && !bMeadowDetail);
        Mesh->SetMaterial(0, bInk ? InkMaterial.Object : SurfaceMaterial.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        const bool bCastsShadow = Style == Curb || Style == Foundation || Style == Framing || Style == SiteMarker
            || Style == QuayDeck || Style >= YardTimber;
        Mesh->SetCastShadow(bCastsShadow);
        Meshes.Add(Mesh);
    }
    for (const FBuildingAsset& Asset : BuildingAssets)
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Asset.Mesh));
        Mesh->SetupAttachment(RootComponent);
        const FString Path = FString::Printf(TEXT("/Game/City/Diorama/%s/%s.%s"), Asset.Category, Asset.Mesh, Asset.Mesh);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Model(*Path);
        Mesh->SetStaticMesh(Model.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetNumCustomDataFloats(1);
        BuildingMeshes.Add(Mesh);
        AddGhost(Asset.Mesh, Model.Object);
    }
    for (int32 Mask = 0; Mask < 16; ++Mask)
    {
        const FString Name = FString::Printf(TEXT("SM_DirtLane_%02d"), Mask);
        UInstancedStaticMeshComponent* Lane = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(*Name));
        Lane->SetupAttachment(RootComponent);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(*FString::Printf(TEXT("/Game/City/Diorama/DirtLanes/%s.%s"), *Name, *Name));
        Lane->SetStaticMesh(Shape.Object);
        Lane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Lane->SetCanEverAffectNavigation(false);
        Lane->SetCastShadow(false);
        DirtLaneMeshes.Add(Lane);
    }
    for (const TCHAR* ModelRole : {TEXT("Villager"), TEXT("Worker"), TEXT("Cart"), TEXT("Wagon")})
    {
        for (int32 Frame = 0; Frame < 8; ++Frame)
        {
            const FString Name = FString::Printf(TEXT("SM_%s%d"), ModelRole, Frame);
            auto* Pose = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(*Name));
            Pose->SetupAttachment(RootComponent);
            ConstructorHelpers::FObjectFinder<UStaticMesh> Model(*FString::Printf(TEXT("/Game/City/Diorama/EraLife/%s.%s"), *Name, *Name));
            Pose->SetStaticMesh(Model.Object);
            Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Pose->SetCanEverAffectNavigation(false);
            StreetLifePoses.Add(Pose);
        }
    }
    for (const TCHAR* Name : {TEXT("SM_MillbankVan"), TEXT("SM_Walker_Jacket"), TEXT("SM_Walker_Leg")})
    {
        auto* Part = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Part->SetupAttachment(RootComponent);
        const TCHAR* Folder = StreetLifePoses.Num() == 32 ? TEXT("/Game/City/Diorama/Economy") : TEXT("/Game/City/Traffic");
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(*FString::Printf(TEXT("%s/%s.%s"), Folder, Name, Name));
        Part->SetStaticMesh(Mesh.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        StreetLifePoses.Add(Part);
    }
    for (const TCHAR* ModelRole : {TEXT("Scribe"), TEXT("Porter"), TEXT("Cyclist"), TEXT("Omnibus"), TEXT("Cistern")})
    {
        for (int32 Frame = 0; Frame < 8; ++Frame)
        {
            const FString Name = FString::Printf(TEXT("SM_%s%d"), ModelRole, Frame);
            auto* Pose = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(*Name));
            Pose->SetupAttachment(RootComponent);
            ConstructorHelpers::FObjectFinder<UStaticMesh> Model(*FString::Printf(TEXT("/Game/City/Diorama/Founding/%s.%s"), *Name, *Name));
            Pose->SetStaticMesh(Model.Object);
            Pose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Pose->SetCanEverAffectNavigation(false);
            StreetLifePoses.Add(Pose);
        }
    }
    QuayCranes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FreightQuayCranes"));
    QuayCranes->SetupAttachment(RootComponent);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Crane(TEXT("/Game/City/Diorama/Freight/SM_FreightQuayCrane.SM_FreightQuayCrane"));
    QuayCranes->SetStaticMesh(Crane.Object);
    QuayCranes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    QuayCranes->SetCanEverAffectNavigation(false);
    const auto EnvironmentMesh = [this](const TCHAR* Name, const TCHAR* Folder = TEXT("Environment"))
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Mesh->SetupAttachment(RootComponent);
        const FString Path = FString::Printf(TEXT("/Game/City/Diorama/%s/%s.%s"), Folder, Name, Name);
        ConstructorHelpers::FObjectFinder<UStaticMesh> Model(*Path);
        Mesh->SetStaticMesh(Model.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        return Mesh;
    };
    Valley = EnvironmentMesh(TEXT("SM_RiverValleyPainted"), TEXT("RiverLook"));
    Valley->SetCastShadow(false);
    RiverReeds = EnvironmentMesh(TEXT("SM_RiverReeds"), TEXT("RiverLook"));
    RiverReeds->SetCastShadow(false);
    BankStones = EnvironmentMesh(TEXT("SM_BankStones"), TEXT("RiverLook"));
    MeadowTufts = EnvironmentMesh(TEXT("SM_MeadowTuft"), TEXT("RiverLook"));
    MeadowTufts->SetCastShadow(false);
    Park = EnvironmentMesh(TEXT("SM_CivicFountain"));
    AddGhost(TEXT("SM_CivicFountain"), Park->GetStaticMesh());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BusShelter(TEXT("/Game/City/Diorama/Transit/SM_BusShelter.SM_BusShelter"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> RailPlatform(TEXT("/Game/City/Diorama/Transit/SM_RailPlatform.SM_RailPlatform"));
    AddGhost(TEXT("SM_BusShelter"), BusShelter.Object);
    AddGhost(TEXT("SM_RailPlatform"), RailPlatform.Object);
    Trees.Add(EnvironmentMesh(TEXT("SM_ValleyOak")));
    Trees.Add(EnvironmentMesh(TEXT("SM_ValleyFir")));
    Trees.Add(EnvironmentMesh(TEXT("SM_ValleyAutumnOak")));
    Streetlamps = EnvironmentMesh(TEXT("SM_CivicStreetlamp"));
    Streetlamps->SetNumCustomDataFloats(1);
    const TCHAR* WoodlandLayers[] = {TEXT("MeadowOaks"), TEXT("MeadowFirs"), TEXT("MeadowAutumnOaks")};
    for (const TCHAR* Name : WoodlandLayers)
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetStaticMesh(Trees[GridTrees.Num()]->GetStaticMesh());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        GridTrees.Add(Mesh);
    }

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Particle(
        TEXT("/Game/City/Environment/Materials/M_AtmosphereSprite.M_AtmosphereSprite"));
    for (const TCHAR* Name : {TEXT("IndustrialExhaust"), TEXT("PumpMist"), TEXT("FountainSpray"), TEXT("RiverMist"), TEXT("Fireflies"),
        TEXT("ConstructionDust"), TEXT("DisasterFlame"), TEXT("DisasterRain"), TEXT("PlagueHaze"), TEXT("PlacementPuffs")})
    {
        UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(FName(Name));
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetStaticMesh(Plane.Object);
        Mesh->SetMaterial(0, Particle.Object);
        Mesh->SetVisibility(Particle.Succeeded());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetNumCustomDataFloats(1);
        Effects.Add(Mesh);
    }
    Cursor = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GridCursor"));
    Cursor->SetupAttachment(RootComponent);
    Cursor->SetStaticMesh(Cube.Object);
    Cursor->SetMaterial(0, InkMaterial.Object);
    Cursor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cursor->SetCastShadow(false);
    Cursor->SetVisibility(false);
}

void ACityBoard::BeginPlay()
{
    Super::BeginPlay();
    static const FColor Colors[] = {
        {78, 88, 94}, {190, 183, 161}, {235, 193, 111}, {244, 230, 201},
        {131, 181, 99}, {113, 166, 191}, {200, 155, 88}, {178, 151, 119}, {116, 133, 145},
        {237, 160, 65}, {86, 247, 234}, {215, 140, 75}, {87, 179, 255}, {180, 132, 228}
    };
    static_assert(UE_ARRAY_COUNT(Colors) == Land1);
    static const FColor FixtureColors[] = {
        {70, 91, 105}, {39, 49, 63}, {255, 61, 45}, {255, 188, 59}, {62, 247, 137}, {150, 217, 255},
        {139, 150, 151}, {99, 147, 65},
        {137, 246, 219}, {253, 108, 73}, {253, 122, 80}, {255, 214, 139},
        {77, 248, 220}, {255, 192, 80},
        {132, 126, 112}, {146, 103, 73}, {201, 205, 191}, {113, 115, 115}, {167, 166, 150}, {240, 185, 92},
        {77, 244, 232}, {145, 191, 196},
        {83, 154, 172}, {97, 71, 49}, {75, 56, 48},
        {151, 116, 78}, {176, 162, 127}, {171, 111, 76}, {176, 176, 155}, {170, 203, 195},
        {111, 91, 62}, {102, 156, 69}, {246, 222, 160}, {125, 94, 63}, {162, 147, 116}, {76, 100, 105}
    };
    static_assert(UE_ARRAY_COUNT(FixtureColors) == StyleCount - SignalPost);
    for (int32 Index = 0; Index < StyleCount; ++Index)
    {
        if (UMaterialInstanceDynamic* Material = Meshes[Index]->CreateDynamicMaterialInstance(0))
        {
            const FLinearColor Color = Index < Land1 ? FLinearColor::FromSRGBColor(Colors[Index])
                : Index < Air1 ? AnalysisColor(ECityOverlay::LandValue, Index - Land1)
                : Index < Traffic1 ? AnalysisColor(ECityOverlay::Pollution, Index - Air1)
                : Index < Waste1 ? AnalysisColor(ECityOverlay::Traffic, Index - Traffic1)
                : Index < SignalPost ? AnalysisColor(ECityOverlay::Waste, Index - Waste1)
                : FLinearColor::FromSRGBColor(FixtureColors[Index - SignalPost]);
            Material->SetVectorParameterValue(TEXT("Color"), Color);
        }
    }
    const FLinearColor ParticleTints[] = {
        {0.43f, 0.46f, 0.53f}, {0.67f, 0.85f, 0.96f}, {0.70f, 0.98f, 1.10f},
        {0.56f, 0.75f, 0.81f}, {1.17f, 0.90f, 0.33f}, {0.75f, 0.62f, 0.46f},
        {2.5f, 0.59f, .12f}, {.72f, .89f, 1.05f}, {.75f, .43f, .78f}, {.87f, .72f, .51f}
    };
    static_assert(UE_ARRAY_COUNT(ParticleTints) == static_cast<int32>(EEffect::Count));
    for (int32 Index = 0; Index < Effects.Num(); ++Index)
    {
        if (UMaterialInstanceDynamic* Material = Effects[Index]->CreateDynamicMaterialInstance(0))
        {
            Material->SetVectorParameterValue(TEXT("Tint"), ParticleTints[Index]);
        }
    }
    struct FPaint { FName Slot; FColor Tint; };
    static const FPaint Paints[] = {
        {TEXT("MI_CW_Cream"), {238, 212, 170}}, {TEXT("MI_CW_Plaster"), {224, 201, 170}},
        {TEXT("MI_CW_Brick"), {171, 86, 67}}, {TEXT("MI_CW_Clay"), {210, 115, 72}},
        {TEXT("MI_CW_Slate"), {73, 115, 151}}, {TEXT("MI_CW_Blue"), {74, 117, 173}},
        {TEXT("MI_CW_Teal"), {61, 144, 137}}, {TEXT("MI_CW_Ochre"), {218, 156, 66}},
        {TEXT("MI_CW_Rust"), {162, 83, 54}},
        {TEXT("MI_LeafDark"), {53, 108, 67}}, {TEXT("MI_LeafMid"), {104, 157, 63}},
        {TEXT("MI_LeafLight"), {167, 196, 82}}, {TEXT("MI_AmberMid"), {213, 113, 57}}
    };
    TMap<UMaterialInterface*, UMaterialInstanceDynamic*> PaintedMaterials;
    const auto ApplyPaint = [&](UInstancedStaticMeshComponent& Mesh)
    {
        for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
        {
            UMaterialInterface* Original = Mesh.GetMaterial(Index);
            if (!Original) continue;
            if (UMaterialInstanceDynamic* const* Cached = PaintedMaterials.Find(Original))
            {
                Mesh.SetMaterial(Index, *Cached);
                continue;
            }
            const FPaint* Paint = Algo::FindByPredicate(Paints,
                [Original](const auto& Item) { return Item.Slot == Original->GetFName(); });
            if (!Paint) continue;
            if (UMaterialInstanceDynamic* Painted = UMaterialInstanceDynamic::Create(Original, this))
            {
                Painted->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Paint->Tint));
                Mesh.SetMaterial(Index, Painted);
                PaintedMaterials.Add(Original, Painted);
            }
        }
    };
    for (UInstancedStaticMeshComponent* Mesh : BuildingMeshes) ApplyPaint(*Mesh);
    for (UInstancedStaticMeshComponent* Mesh : Trees) ApplyPaint(*Mesh);
    for (UInstancedStaticMeshComponent* Mesh : GridTrees) ApplyPaint(*Mesh);
    ApplyPaint(*Park);

    Cursor->CreateDynamicMaterialInstance(0);
    if (PlacementGhostMaterial)
    {
        ValidPlacementGhost = UMaterialInstanceDynamic::Create(PlacementGhostMaterial, this);
        BlockedPlacementGhost = UMaterialInstanceDynamic::Create(PlacementGhostMaterial, this);
        ValidPlacementGhost->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.08f, 0.86f, 0.68f));
        BlockedPlacementGhost->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.20f, 0.09f));
    }
    for (const double Side : {-1.0, 1.0})
    {
        Cursor->AddInstance(FTransform(FQuat::Identity, {Side * 94, 0, 0}, {0.04, 1.92, 0.025}));
        Cursor->AddInstance(FTransform(FQuat::Identity, {0, Side * 94, 0}, {1.84, 0.04, 0.025}));
    }
    if (PoweredGlass)
    {
        for (UInstancedStaticMeshComponent* Building : BuildingMeshes)
        {
            InstallPoweredGlass(*Building, *PoweredGlass, false);
        }
        InstallPoweredGlass(*Streetlamps, *PoweredGlass, true);
    }
    BuildGround();
    Redraw();
}

void ACityBoard::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (EraShiftRemaining > 0.0f)
    {
        EraShiftRemaining = FMath::Max(0.0f, EraShiftRemaining - DeltaTime);
        // A charter is approved when accepted. Later reports cannot revoke it during the countdown.
        if (EraShiftRemaining == 0.0f && Grid.AdvanceEra(true))
        {
            ++CompletedEraShifts;
            FinishCampaignTransition();
        }
    }
    constexpr float SimulationStep = 0.125f;
    bool bConstructionChanged = false;
    bool bMonthSettled = false;
    bool bDisasterChanged = false;
    const bool bAwaitingVillageReport = Grid.HasGrainPetition() || (Grid.IsVillage() && Grid.GetVillage().Report.bFieldStanding);
    float Seconds = Clock.SimulationSeconds(DeltaTime);
    bool bTrialEndsThisFrame = false;
    if (DowntownChoice)
    {
        const double Remaining = FMath::Max(0.0, FCityGrid::MonthDuration - SimulationElapsed);
        bTrialEndsThisFrame = Seconds > 0.0f && Seconds >= Remaining;
        Seconds = static_cast<float>(FMath::Min(double(Seconds), Remaining));
        DowntownFrameSeconds = Seconds;
    }
    if (bTitleCity)
    {
        SimulationElapsed += Seconds;
        UpdateEffects(Seconds);
        UpdateSignalLights();
        UpdateStreetLighting(DeltaTime);
        return;
    }
    if (Seconds > 0.0f) Grid.AddEraPlayTime(FMath::Clamp(DeltaTime, 0.0f, .2f));
    Clock.AdvanceTimeOfDay(Seconds);
    SimulationElapsed += Seconds;
    PendingSimulationSeconds += Seconds;
    const ECityEra OpeningEra = Grid.GetEra();
    while (PendingSimulationSeconds >= SimulationStep
        || (bTrialEndsThisFrame && PendingSimulationSeconds >= SimulationStep - UE_KINDA_SMALL_NUMBER))
    {
        PendingSimulationSeconds -= SimulationStep;
        bDisasterChanged |= Grid.AdvanceHazard(SimulationStep);
        Grid.AdvanceVillage(SimulationStep);
        bMonthSettled |= Grid.AdvanceBudget(SimulationStep);
        bConstructionChanged |= Grid.AdvanceConstruction(SimulationStep);
    }
    if (bMonthSettled && bAwaitingVillageReport && !Grid.GetVillage().bFoundedOnEmptyLand) Clock.SetSpeed(ECitySpeed::Paused);
    if (Grid.GetEra() != OpeningEra)
    {
        FinishCampaignTransition();
    }
    else if (bConstructionChanged || bMonthSettled || bDisasterChanged)
    {
        ++StreetRevision;
        Redraw();
    }
    if (Grid.HasEraCampaign() && (Seconds > 0.0f || bRefreshNeighborhoodWalkers))
    {
        bRefreshNeighborhoodWalkers = false;
        TArray<TArray<FTransform>, TInlineAllocator<75>> Moving;
        Moving.SetNum(StreetLifePoses.Num());
        const bool bSteam = !Grid.IsVillage();
        const bool bModern = Grid.GetEra() >= ECityEra::Modern;
        for (const FCityVillageCart& Cart : Grid.GetVillageCarts())
        {
            // Simulation runs at 8 Hz. Sample the same route at render time between simulation ticks.
            const double Distance = FMath::Clamp(Cart.Distance + PendingSimulationSeconds * FCityVillageCart::TravelSpeed,
                0., Cart.Route.Length());
            const FTransform Pose = Cart.Route.Pose(Distance);
            if (bModern)
            {
                Moving[32].Add(Pose);
                continue;
            }
            const int32 Frame = FMath::FloorToInt(Distance / 6.5) % 8;
            const int32 Base = !bSteam ? 16 : Cart.Cargo == 1 ? 67 : 24;
            Moving[Base + Frame].Add(
                FTransform(Pose.GetRotation() * FRotator(0, -90, 0).Quaternion(), Pose.GetLocation()));
        }
        for (int32 Index = 0; Index < VillageWalks.Num(); ++Index)
        {
            const TPair<FVector, FVector>& Path = VillageWalks[Index];
            const float Phase = FMath::Frac(float(SimulationElapsed * .16 + Index * .39));
            const FVector Facing = (Path.Value - Path.Key) * (Phase < .5f ? 1 : -1);
            const FVector At = FMath::Lerp(Path.Key, Path.Value, 1.0f - FMath::Abs(2.0f * Phase - 1.0f));
            const double Distance = FVector::Dist(At, Path.Key);
            if (bModern && Index % 2 == 0)
            {
                const FRotator Yaw = Facing.Rotation();
                const FVector Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
                const double Swing = FMath::Sin(Distance * (UE_TWO_PI / 28.0));
                const FVector Body = At + FVector(0, 0, FMath::Abs(Swing) * .85);
                Moving[33].Add(FTransform(Yaw, Body));
                for (double Side : {-1.0, 1.0})
                    Moving[34].Add(FTransform(FRotator(Swing * Side * 24., Yaw.Yaw, 0.), Body + Right * (Side * 2.3) + FVector(0, 0, 10)));
                continue;
            }
            const int32 Frame = (FMath::FloorToInt(Distance / 2.7) + Index) % 8;
            const int32 Base = bModern ? 51 : bSteam ? (Index % 2 ? 43 : 8) : (Index % 2 ? 35 : 0);
            Moving[Base + Frame].Add(FTransform(Facing.Rotation() + FRotator(0, -90, 0), At, FVector(.48)));
        }
        for (int32 I=0; I<Moving.Num(); ++I)
        {
            auto& Mesh = *StreetLifePoses[I];
            if (Mesh.GetInstanceCount() != Moving[I].Num())
            {
                Mesh.ClearInstances();
                if (!Moving[I].IsEmpty()) Mesh.AddInstances(Moving[I],false,false,false);
            }
            else if (!Moving[I].IsEmpty()) Mesh.BatchUpdateInstancesTransforms(0,Moving[I],false,true,false);
        }
    }
    UpdateEffects(Seconds);
    if (Seconds > 0.0f)
    {
        UpdateSignalLights();
    }
    UpdateStreetLighting(DeltaTime);
}

void ACityBoard::SetOverlay(ECityOverlay Choice)
{
    if (Overlay != Choice)
    {
        Overlay = Choice;
        Redraw();
    }
}

void ACityBoard::UpdateTrafficOverlay(TConstArrayView<float> StopFractions)
{
    if (Overlay != ECityOverlay::Traffic || StopFractions.Num() != FCityStreets::TileCount)
    {
        return;
    }
    TArray<FTransform> Marks[5];
    for (int32 Index = 0; Index < StopFractions.Num(); ++Index)
    {
        const FIntPoint Position = FCityStreets::TilePosition(Index);
        if (Grid.Find(Position)->Use != ECityUse::Road)
        {
            continue;
        }
        const int32 Band = FMath::Clamp(FMath::FloorToInt(StopFractions[Index] * 5.0f), 0, 4);
        const FVector At = FCityGrid::Center(Position) + FVector(0, 0, 11.0);
        Marks[Band].Emplace(FQuat::Identity, At, FVector(0.15, 0.15, 0.008));
        const uint8 Mask = FCityStreets::RoadMask(Grid, Position);
        for (int32 Side = 0; Side < 4; ++Side)
        {
            if (Mask & (1 << Side))
            {
                const FIntPoint Direction = FCityGrid::Directions[Side];
                Marks[Band].Emplace(FQuat::Identity, At + FVector(Direction.X * 53, Direction.Y * 53, 0),
                    Direction.X ? FVector(0.92, 0.11, 0.008) : FVector(0.11, 0.92, 0.008));
            }
        }
    }
    for (int32 Band = 0; Band < UE_ARRAY_COUNT(Marks); ++Band)
    {
        UInstancedStaticMeshComponent* Layer = Meshes[Traffic1 + Band];
        Layer->ClearInstances();
        Layer->AddInstances(Marks[Band], false, false, false);
    }
}

bool ACityBoard::RestoreCity(const FCitySnapshot& Snapshot)
{
    const bool bWasVillage = Grid.IsVillage();
    if (!Grid.Restore(Snapshot))
    {
        return false;
    }
    if (!StylePreviewLots.IsEmpty()) ShowAreaPreview({}, ECityTool::StyleBrush, false);
    PlacementBursts.Reset();
    bEffectsDirty = true;
    bTitleCity = false;
    EraShiftRemaining = 0.0f;
    PendingSimulationSeconds = 0.0f;
    SimulationElapsed = 0.0;
    DowntownChoice.Reset();
    for (const auto& Pose : StreetLifePoses) Pose->ClearInstances();
    if (bWasVillage != Grid.IsVillage())
    {
        Overlay = ECityOverlay::None;
    }
    ++MapGeneration;
    ++StreetRevision;
    Redraw();
    return true;
}

bool ACityBoard::StartDisaster(ECityHazard Kind)
{
    if (!Grid.StartHazard(Kind)) return false;
    ++StreetRevision;
    Redraw();
    Clock.SetSpeed(ECitySpeed::Normal);
    return true;
}

bool ACityBoard::IsEraDebugEnabled()
{
#if UE_BUILD_SHIPPING
    return false;
#else
    return FParse::Param(FCommandLine::Get(), TEXT("CityEraDebug"));
#endif
}

bool ACityBoard::RequestEraShift()
{
    if (bTitleCity || EraShiftRemaining > 0.0f || !Grid.CanAdvanceEra()) return false;
    EraShiftRemaining = EraShiftDelay;
    return true;
}

bool ACityBoard::AdvanceCampaignEra(bool bDebug)
{
    if (EraShiftRemaining > 0.0f || (bDebug && !IsEraDebugEnabled()) || !Grid.AdvanceEra(bDebug)) return false;
    FinishCampaignTransition();
    return true;
}

void ACityBoard::FinishCampaignTransition()
{
    if (!StylePreviewLots.IsEmpty()) ShowAreaPreview({}, ECityTool::StyleBrush, false);
    Overlay = ECityOverlay::None;
    if (auto* Controller = Cast<ACityController>(GetWorld()->GetFirstPlayerController()); Controller && Controller->GetBoard() == this)
        Controller->SelectTool(ECityTool::Inspect);
    ++StreetRevision;
    Redraw();
}

bool ACityBoard::VoteBudget()
{
    if (!Grid.VoteBudget())
    {
        return false;
    }
    Redraw();
    return true;
}

bool ACityBoard::VoteLaw(ECityOrdinance Ordinance)
{
    if (!Grid.VoteLaw(Ordinance))
    {
        return false;
    }
    Redraw();
    return true;
}

bool ACityBoard::DecideAgenda(int32 Card, int32 Choice)
{
    if (!Grid.DecideAgenda(Card, Choice))
    {
        return false;
    }
    Redraw();
    return true;
}

bool ACityBoard::SetTradeMode(ECityTradeUtility Utility, ECityTradeMode Mode)
{
    if (!Grid.SetTradeMode(Utility, Mode)) return false;
    ++StreetRevision;
    Redraw();
    return true;
}

TOptional<FIntPoint> ACityBoard::PrepareTradeShowcase()
{
    // Find an existing serviced street with a clear corridor to the west border.
    for (int32 X = 5; X < 24; ++X)
    {
        for (int32 Y = 6; Y < FCityGrid::Size - 6; ++Y)
        {
            const FCityCell& Street = *Grid.Find({X, Y});
            if (Street.Use != ECityUse::Road || !Street.bLine || !Street.bPipe || !Street.bPowered || !Street.bWatered) continue;
            bool bCorridor = true;
            for (int32 West = 0; West < X; ++West)
            {
                const ECityUse Use = Grid.Find({West, Y})->Use;
                bCorridor &= Use == ECityUse::Empty || Use == ECityUse::Road;
            }
            const FIntPoint Depot(4, Y + 1);
            if (!bCorridor || Grid.Find(Depot)->Use != ECityUse::Empty) continue;
            bool bDemoBlock = true;
            for (int32 OffsetY = 1; OffsetY <= 5; ++OffsetY)
            {
                for (int32 West = 0; West <= 3; ++West)
                {
                    const FCityCell& Cell = *Grid.Find({West, Y + OffsetY});
                    bDemoBlock &= Cell.Use == ECityUse::Empty && !Cell.bLine && !Cell.bPipe;
                }
            }
            if (!bDemoBlock) continue;

            FCitySnapshot Setup = Grid.Snapshot();
            const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
            const auto Road = [&](FIntPoint Position, bool bUtility)
            {
                FCitySavedTile& Saved = Tile(Position);
                Saved.Use = uint8(ECityUse::Road);
                Saved.Landscaping = uint8(ECityLandscaping::Cleared);
                Saved.bLine = bUtility;
                Saved.bPipe = bUtility;
            };
            for (int32 West = 0; West < X; ++West) Road({West, Y}, true);
            for (int32 South = 1; South <= 3; ++South) Road({2, Y + South}, false);
            for (int32 West = 0; West <= 3; ++West) Road({West, Y + 4}, true);
            for (int32 West = 1; West <= 2; ++West)
            {
                FCitySavedTile& Home = Tile({West, Y + 5});
                Home.Use = uint8(ECityUse::Residential);
                Home.Frontage = {0, -1};
                Home.ConstructionSeconds = 6.0f;
            }
            FCitySavedTile& DepotSite = Tile(Depot);
            DepotSite = {};
            DepotSite.Use = uint8(ECityUse::TradeDepot);
            DepotSite.Frontage = {0, -1};
            DepotSite.ConstructionSeconds = FCityGrid::TradeDepotBuildTime;
            Setup.Trade = {};
            Setup.Trade.PowerMode = uint8(ECityTradeMode::Sell);
            Setup.Trade.WaterMode = uint8(ECityTradeMode::Buy);
            Setup.Trade.bImportMaterials = true;
            Setup.Trade.bExportGoods = true;
            Setup.Trade.Goods = 18;
            if (RestoreCity(Setup)) return Depot;
        }
    }
    return {};
}

TOptional<FIntPoint> ACityBoard::PrepareMultimodalShowcase()
{
    const TOptional<FIntPoint> Depot = Grid.GetTradeDepot();
    if (!Depot) return {};
    const int32 Row = Depot->Y - 1;
    const FIntPoint Port(0, Row - 1);
    const FIntPoint RailSite(3, Row - 1);
    if (!FCityFreightRoutes::CanBerth(Port) || !Grid.Find(RailSite)
        || Grid.Find(Port)->Use != ECityUse::Empty || Grid.Find(RailSite)->Use != ECityUse::Empty) return {};
    FCitySnapshot Setup = Grid.Snapshot();
    const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
    for (int32 X = 0; X <= 5; ++X)
    {
        if (!FCityGrid::Contains({X, Row - 2})) return {};
        FCitySavedTile& Track = Tile({X, Row - 2});
        if (Track.Use != uint8(ECityUse::Empty) && Track.Use != uint8(ECityUse::Road)) return {};
        Track.bRail = true;
        Track.Landscaping = uint8(ECityLandscaping::Cleared);
    }
    for (int32 Y = Row - 3; Y < Row; ++Y)
    {
        if (!FCityGrid::Contains({1, Y})) return {};
        FCitySavedTile& Street = Tile({1, Y});
        if (Street.Use != uint8(ECityUse::Empty) && Street.Use != uint8(ECityUse::Road)) return {};
        Street.Use = uint8(ECityUse::Road);
        Street.Landscaping = uint8(ECityLandscaping::Cleared);
    }
    const auto Facility = [&](FIntPoint Position, ECityUse Use, float CompleteTime)
    {
        FCitySavedTile& Site = Tile(Position);
        Site = {};
        Site.Use = uint8(Use);
        Site.Frontage = {0, 1};
        Site.ConstructionSeconds = CompleteTime;
    };
    Facility(Port, ECityUse::Shipyard, FCityGrid::ShipyardBuildTime);
    Facility(RailSite, ECityUse::RailTerminal, FCityGrid::RailTerminalBuildTime);
    Setup.Trade.Goods = 54;
    Setup.Trade.FreightSelection = uint8(ECityFreightSelection::Automatic);
    return RestoreCity(Setup) ? TOptional<FIntPoint>(Port) : TOptional<FIntPoint>();
}

TOptional<FIntPoint> ACityBoard::PrepareTransitShowcase()
{
    // The workshop showcase has an existing neighborhood just north of this corridor.
    const FIntPoint West(8, 36), East(17, 36), BusNorth(7, 28), BusEast(13, 28);
    if (Grid.Find(BusNorth)->Use != ECityUse::Road || Grid.Find(BusEast)->Use != ECityUse::Road) return {};
    FCitySnapshot Setup = Grid.Snapshot();
    const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
    const auto Street = [&](FIntPoint Position)
    {
        FCitySavedTile& Cell = Tile(Position);
        if (Cell.Use != uint8(ECityUse::Empty) && Cell.Use != uint8(ECityUse::Road)) return false;
        Cell.Use = uint8(ECityUse::Road);
        Cell.bLine = Cell.bPipe = true;
        return true;
    };
    if (!Street({6, 34}) || !Street({13, 34}) || !Street({17, 34})) return {};
    // The station approaches need a marked street crossing on both sides of the corridor.
    FCitySavedTile& WestApproach = Tile({8, 34});
    if (WestApproach.Use != uint8(ECityUse::Empty) && WestApproach.Use != uint8(ECityUse::Residential)) return {};
    WestApproach = {};
    if (!Street({8, 34})) return {};
    for (int32 X = 6; X <= 19; ++X)
    {
        if (!Street({X, 35})) return {};
        if (X == 6) continue;
        FCitySavedTile& Track = Tile({X, 36});
        if (Track.Use != uint8(ECityUse::Empty)) return {};
        Track.bRail = true;
    }
    for (int32 X = 7; X <= 11; ++X)
    {
        FCitySavedTile& Home = Tile({X, 34});
        if (Home.Use == uint8(ECityUse::Residential)) Home.Frontage = {0, 1};
    }
    for (int32 X : {15, 16, 18, 19})
    {
        FCitySavedTile& Jobs = Tile({X, 34});
        if (Jobs.Use != uint8(ECityUse::Empty)) return {};
        const ECityUse Use = X == 18 ? ECityUse::Industrial : ECityUse::Commercial;
        Jobs.Use = uint8(Use);
        Jobs.Frontage = {0, 1};
        Jobs.ConstructionSeconds = Use == ECityUse::Industrial ? 8.0f : 7.0f;
    }
    Tile(West).bPassengerStation = Tile(East).bPassengerStation = true;
    Tile(BusNorth).bBusStop = Tile(BusEast).bBusStop = true;
    Setup.TransitLines = {{false, BusNorth, BusEast}, {true, West, East}};
    Setup.bTransitOpen = true;
    return RestoreCity(Setup) ? TOptional<FIntPoint>(FIntPoint(11, 33)) : TOptional<FIntPoint>();
}

bool ACityBoard::ToggleTransitLine(const FCityTransitLine& Line)
{
    if (!Grid.ToggleTransitLine(Line)) return false;
    Grid.ClearPlacementHistory();
    ++StreetRevision;
    return true;
}

TOptional<FIntPoint> ACityBoard::PrepareEconomyShowcase()
{
    const FIntPoint Shop(10, 30), Factory(14, 31), Workshop(12, 32), Home(10, 34);
    if (Grid.Find(Shop)->Use != ECityUse::Commercial || Grid.Find(Factory)->Use != ECityUse::Industrial
        || Grid.Find(Workshop)->Use != ECityUse::Empty || Grid.Find(Home)->Use != ECityUse::Residential) return {};

    FCitySnapshot Setup = Grid.Snapshot();
    const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
    Tile(Shop).Development = uint8(ECityDevelopment::AlderBasket);
    Tile(Shop).ConstructionSeconds = 7.0f;
    Tile(Shop).GoodsStock = 3;
    Tile(Factory).Development = uint8(ECityDevelopment::MillbankFoods);
    Tile(Factory).ConstructionSeconds = 8.0f;
    Tile(Factory).GoodsStock = 24;
    if (Tile({8, 32}).Use == uint8(ECityUse::Commercial)) Tile({8, 32}).GoodsStock = 7;
    Tile(Home).Development = uint8(ECityDevelopment::Townhomes);
    Tile(Home).ConstructionSeconds = 2.8f;
    Tile(Workshop).Use = uint8(ECityUse::Industrial);
    Tile(Workshop).Frontage = {1, 0};
    Tile(Workshop).ConstructionSeconds = 8.0f;
    return RestoreCity(Setup) ? TOptional<FIntPoint>(FIntPoint(11, 32)) : TOptional<FIntPoint>();
}

const TCHAR* ACityBoard::GetBuildingName(FIntPoint Position, ECityUse Use) const
{
    const FCityCell* Cell = Grid.Find(Position);
    const bool bBuilt = Cell && Cell->Use == Use;
    const bool bSteamStation = Use == ECityUse::RailTerminal && Grid.GetEra() == ECityEra::Industrial;
    const int32 Level = bSteamStation ? 1 : bBuilt ? Cell->IndustryLevel : 0;
    const int32 Index = BuildingIndex(Position, Use, bBuilt ? Cell->Development : ECityDevelopment::Local, Level,
        Grid.GetEra(), Grid.GetOccupiedHomes(), bBuilt ? Cell->Architecture : ECityArchitecture::RegionalMix);
    if (Use == ECityUse::Park)
    {
        return TEXT("Fountain square");
    }
    return Index == INDEX_NONE ? TEXT("") : BuildingAssets[Index].Label;
}

TOptional<FIntPoint> ACityBoard::PrepareHousingShowcase()
{
    const FIntPoint Court(8, 34), SideStreet(13, 34), Shelter(13, 35);
    if (Grid.Find(Court)->Use != ECityUse::Residential || Grid.Find(SideStreet)->Use != ECityUse::Empty
        || Grid.Find(Shelter)->Use != ECityUse::Empty) return {};

    FCitySnapshot Setup = Grid.Snapshot();
    const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
    Tile(Court).Development = uint8(ECityDevelopment::Apartments);
    Tile(Court).ConstructionSeconds = 4.6f;
    Tile(SideStreet).Use = uint8(ECityUse::Road);
    Tile(Shelter).Use = uint8(ECityUse::Residential);
    Tile(Shelter).Development = uint8(ECityDevelopment::InformalHome);
    Tile(Shelter).ConstructionSeconds = 4.0f;
    Tile(Shelter).Frontage = {0, -1};
    return RestoreCity(Setup) ? TOptional<FIntPoint>(FIntPoint(11, 33)) : TOptional<FIntPoint>();
}

void ACityBoard::Box(EStyle Style, const FVector& Position, const FVector& Size)
{
    Meshes[Style]->AddInstance(FTransform(FQuat::Identity, Position, Size / 100.0));
}

TOptional<FIntPoint> ACityBoard::PrepareTourismShowcase()
{
    const FIntPoint Market(2, 34), Hotel(4, 34), Shop(3, 34), WestStop(1, 33), TownStop(7, 33);
    const FCityCell& Link = *Grid.Find({6, 33});
    if (Link.Use != ECityUse::Road || !Link.bPowered || !Link.bWatered) return {};
    for (FIntPoint Site : {Market, Hotel, Shop, FIntPoint(2, 32), FIntPoint(3, 32), FIntPoint(4, 32)})
    {
        const FCityCell& Lot = *Grid.Find(Site);
        if (Lot.Use != ECityUse::Empty || Lot.bLine || Lot.bPipe || Lot.bRail) return {};
    }
    FCitySnapshot Setup = Grid.Snapshot();
    const auto Tile = [&](FIntPoint Position) -> FCitySavedTile& { return Setup.Tiles[Position.Y * FCityGrid::Size + Position.X]; };
    for (int32 X = 0; X < 6; ++X)
    {
        FCitySavedTile& Street = Tile({X, 33});
        if (Street.Use != uint8(ECityUse::Empty) && Street.Use != uint8(ECityUse::Road)) return {};
        Street.Use = uint8(ECityUse::Road);
        Street.bLine = Street.bPipe = true;
    }
    const auto Open = [&](FIntPoint Site, ECityUse Use, float Seconds, FIntPoint Frontage)
    {
        FCitySavedTile& Lot = Tile(Site);
        Lot.Use = uint8(Use);
        Lot.ConstructionSeconds = Seconds;
        Lot.Frontage = Frontage;
    };
    Open(Market, ECityUse::MarketGrounds, FCityGrid::MarketBuildTime, {0, -1});
    Open(Hotel, ECityUse::Hotel, FCityGrid::HotelBuildTime, {0, -1});
    Open(Shop, ECityUse::Commercial, 7.0f, {0, -1});
    Tile(Shop).Development = uint8(ECityDevelopment::AlderBasket);
    Tile(Shop).GoodsStock = 22;
    Open({2, 32}, ECityUse::Residential, 6.0f, {0, 1});
    Open({3, 32}, ECityUse::Residential, 6.0f, {0, 1});
    Open({4, 32}, ECityUse::Residential, 6.0f, {0, 1});
    Tile(WestStop).bBusStop = Tile(TownStop).bBusStop = true;
    Setup.TransitLines.Add({false, WestStop, TownStop});
    Setup.MonthTime = 0.0f;
    return RestoreCity(Setup) && Grid.ScheduleWeekend(Market, true) ? TOptional<FIntPoint>(Market) : TOptional<FIntPoint>();
}

void ACityBoard::BuildGround()
{
    Valley->AddInstance(FTransform::Identity);
    FRandomStream Random(2934);
    for (int32 Patch = 0; Patch < 95; ++Patch)
    {
        const double X = Random.FRandRange(-63.0f, 123.0f);
        const double Y = Random.FRandRange(-135.0f, 135.0f);
        if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < 69.0 || X < FCityFreightRoutes::RiverBank(Y) + 6.5)
        {
            continue;
        }
        for (int32 Tree = 0; Tree < 11; ++Tree)
        {
            const double PX = X + Random.FRandRange(-4.5f, 4.5f);
            const double PY = Y + Random.FRandRange(-4.5f, 4.5f);
            if (FMath::Max(FMath::Abs(PX), FMath::Abs(PY)) < 65.0 || PX < FCityFreightRoutes::RiverBank(PY) + 5.5)
            {
                continue;
            }
            const float Scale = Random.FRandRange(0.62f, 1.32f);
            const FVector At(PX * 100, -PY * 100, TerrainHeight(PX, PY) * 100 - 7);
            const int32 Species = Tree == 9 && Patch % 3 == 0 ? 2 : (Patch + Tree / 5) % 2;
            Trees[Species]->AddInstance(
                FTransform(FRotator(0, Random.FRandRange(0, 360), 0), At, FVector(Scale)));
        }
    }
}

void ACityBoard::ShowCursor(TOptional<FIntPoint> Cell, ECityTool Tool)
{
    if (Cell && Tool == ECityTool::BusStop)
    {
        Cell = Grid.BusStopPlacementAt(*Cell).Get(*Cell);
    }
    const bool bValid = Cell && (Tool == ECityTool::Inspect ||
        (Grid.CanApply(*Cell, Tool) && (Tool == ECityTool::StyleBrush || Grid.GetCash() >= Grid.CostAt(*Cell, Tool))));
    if (PreviewedLot == Cell && PreviewedTool == Tool && PreviewedRevision == StreetRevision && bPreviewedValid == bValid)
    {
        return;
    }
    PreviewedLot = Cell;
    PreviewedTool = Tool;
    PreviewedRevision = StreetRevision;
    bPreviewedValid = bValid;
    Cursor->SetVisibility(Cell.IsSet());
    DrawPlacementGhosts(Cell ? TConstArrayView<FIntPoint>(&*Cell, 1) : TConstArrayView<FIntPoint>(), Tool, bValid);
    if (!Cell.IsSet())
    {
        return;
    }
    Cursor->SetRelativeLocation(FCityGrid::Center(*Cell) + FVector(0, 0, 12.0));
    if (UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Cursor->GetMaterial(0)))
    {
        Material->SetVectorParameterValue(TEXT("Color"), bValid
            ? FLinearColor(0.6f, 1.0f, 0.8f) : FLinearColor(1.0f, 0.17f, 0.09f));
    }
}

void ACityBoard::DrawPlacementGhosts(TConstArrayView<FIntPoint> Lots, ECityTool Tool, bool bValid)
{
    for (UInstancedStaticMeshComponent* Ghost : PlacementGhosts)
    {
        if (Ghost->GetInstanceCount() > 0) Ghost->ClearInstances();
    }
    const bool bStyling = Tool == ECityTool::StyleBrush;
    const bool bShowStylePreview = bStyling && bValid && ValidPlacementGhost;
    if (bShowStylePreview || !StylePreviewLots.IsEmpty())
    {
        UpdateStylePreview(bShowStylePreview ? Lots : TConstArrayView<FIntPoint>{});
    }
    if (Lots.IsEmpty() || !ValidPlacementGhost || (bStyling && !bValid)) return;

    const ECityUse Use = FCityGrid::PlacementUse(Tool);
    TArray<FTransform> Poses[RailStopGhost + 1];
    for (FIntPoint Lot : Lots)
    {
        const FCityCell* Existing = bStyling ? Grid.Find(Lot) : nullptr;
        if (bStyling && !StylePreviewLots.Contains(Lot)) continue;
        const int32 Index = Existing ? BuildingModelForLot(Grid, Lot, *Existing, Grid.GetArchitecture())
            : Tool == ECityTool::BusStop ? BusStopGhost : Tool == ECityTool::PassengerStation ? RailStopGhost
            : Tool == ECityTool::SolarFarm ? SolarAsset : Tool == ECityTool::Brickworks ? BrickworksAsset
            : Tool == ECityTool::BrickTerrace ? BrickTerraceAsset
            : Use == ECityUse::Park ? ParkGhost : BuildingIndex(Lot, Use, ECityDevelopment::Local,
                Grid.GetEra() == ECityEra::Industrial && (FCityGrid::MaxIndustryLevel(Use) > 0 || Use == ECityUse::RailTerminal) ? 1 : 0,
                Grid.GetEra(), Grid.GetOccupiedHomes(), Grid.GetArchitecture());
        if (Index == INDEX_NONE || !PlacementGhosts[Index]->GetStaticMesh()) continue;
        FCityTransitStop Stop;
        if ((Index == BusStopGhost || Index == RailStopGhost) && FCityTransitPlan::DescribeStop(Grid, Lot, Index == RailStopGhost, Stop, true))
        {
            Poses[Index].Add(Stop.Shelter);
            continue;
        }
        const FIntPoint Frontage = LotFrontage(Grid, Lot);
        const double Height = Existing && Existing->Damage >= 50 && !Existing->bRepairing ? .65 : 1.0;
        Poses[Index].Emplace(BuildingFacing(Frontage, Index), FCityGrid::Center(Lot) + FVector(0, 0, 3), FVector(1, 1, Height));
    }
    UMaterialInstanceDynamic* Tint = bValid ? ValidPlacementGhost.Get() : BlockedPlacementGhost.Get();
    for (int32 Index = 0; Index < PlacementGhosts.Num(); ++Index)
    {
        if (Poses[Index].IsEmpty()) continue;
        UInstancedStaticMeshComponent& Ghost = *PlacementGhosts[Index];
        for (int32 Slot = 0; Slot < Ghost.GetNumMaterials(); ++Slot) Ghost.SetMaterial(Slot, Tint);
        Ghost.AddInstances(Poses[Index], false, false, false);
    }
}

void ACityBoard::UpdateStylePreview(TConstArrayView<FIntPoint> Lots)
{
    TSet<FIntPoint> NextLots;
    NextLots.Reserve(Lots.Num());
    for (FIntPoint Lot : Lots)
    {
        if (Grid.CanApply(Lot, ECityTool::StyleBrush)) NextLots.Add(Lot);
    }

    TArray<UInstancedStaticMeshComponent*, TInlineAllocator<16>> ChangedMeshes;
    const auto SetHidden = [&](FIntPoint Lot, bool bHideBuilding)
    {
        const FStylePreviewInstance* Entry = StylePreviewInstances.Find(Lot);
        if (!Entry) return;
        UInstancedStaticMeshComponent* Mesh = BuildingMeshes[Entry->Mesh];
        Mesh->UpdateInstanceTransform(Entry->Instance,
            bHideBuilding ? HideBuildingForStylePreview(Entry->Transform) : Entry->Transform, false, false, true);
        ChangedMeshes.AddUnique(Mesh);
    };
    for (FIntPoint Lot : StylePreviewLots)
    {
        if (!NextLots.Contains(Lot)) SetHidden(Lot, false);
    }
    for (FIntPoint Lot : NextLots)
    {
        if (!StylePreviewLots.Contains(Lot)) SetHidden(Lot, true);
    }
    for (UInstancedStaticMeshComponent* Mesh : ChangedMeshes) Mesh->MarkRenderStateDirty();
    StylePreviewLots = MoveTemp(NextLots);
}

void ACityBoard::QueuePlacement(FIntPoint Site, bool bRoad)
{
    if (PlacementBursts.Num() >= 48) PlacementBursts.RemoveAt(0,1,EAllowShrinking::No);
    PlacementBursts.Add({Site,GetWorld()->GetTimeSeconds(),bRoad});
    bEffectsDirty = true;
}

void ACityBoard::Paint(FIntPoint From, FIntPoint To, ECityTool Tool)
{
    if (Tool == ECityTool::StyleBrush)
    {
        PlaceAreaRectangle(FCityGrid::AreaRectangle(From, To), Tool);
        return;
    }
    const bool bUndoable = Tool != ECityTool::Bulldoze && Tool != ECityTool::Repair;
    if (bUndoable) Grid.BeginPlacementEdit();
    auto Apply = [&](FIntPoint Site)
    {
        if (Tool==ECityTool::BusStop) Site=Grid.BusStopPlacementAt(Site).Get(Site);
        if (!Grid.Apply(Site,Tool)) return false;
        if (Tool != ECityTool::Bulldoze && Tool != ECityTool::ClearTrees)
            QueuePlacement(Site,
                Tool==ECityTool::Road || Tool==ECityTool::PaveRoad || Tool==ECityTool::RailTrack);
        return true;
    };
    bool bChanged = false;
    if (Tool == ECityTool::Plant || Tool == ECityTool::Pump || Tool == ECityTool::Park
        || Tool == ECityTool::TradeDepot || Tool == ECityTool::RailTerminal || Tool == ECityTool::Shipyard
        || Tool == ECityTool::Signal || Tool == ECityTool::BusStop || Tool == ECityTool::PassengerStation || FCityGrid::CivicSpec(Tool)
        || FCityGrid::IsTourismSite(FCityGrid::PlacementUse(Tool)) || FCityGrid::IsVillageSite(FCityGrid::PlacementUse(Tool))
        || Tool == ECityTool::Repair || Tool == ECityTool::SolarFarm || Tool == ECityTool::Brickworks)
    {
        bChanged = Apply(To);
    }
    else
    {
        // Move one axis at a time so fast or diagonal drags still build connected networks.
        const FIntPoint Delta = To - From;
        const int32 StepsX = FMath::Abs(Delta.X);
        const int32 StepsY = FMath::Abs(Delta.Y);
        int32 X = 0;
        int32 Y = 0;
        bChanged = Apply(From);
        while (X < StepsX || Y < StepsY)
        {
            if (Y == StepsY || (X < StepsX && (2 * X + 1) * StepsY <= (2 * Y + 1) * StepsX))
            {
                From.X += FMath::Sign(Delta.X);
                ++X;
            }
            else
            {
                From.Y += FMath::Sign(Delta.Y);
                ++Y;
            }
            bChanged |= Apply(From);
        }
    }
    if (bUndoable) Grid.EndPlacementEdit();
    else if (bChanged) Grid.ClearPlacementHistory();
    if (bChanged)
    {
        if (!FCityGrid::IsLandscapingTool(Tool))
        {
            Grid.RefreshNetworks();
            ++StreetRevision;
        }
        Redraw();
    }
}

void ACityBoard::Redraw()
{
    StylePreviewInstances.Reset();
    for (int32 Style = Asphalt; Style < ZonePreview; ++Style)
    {
        Meshes[Style]->ClearInstances();
    }
    for (UInstancedStaticMeshComponent* Mesh : BuildingMeshes)
    {
        Mesh->ClearInstances();
    }
    for (int32 Style = RailBallast; Style < TransitRoutePreview; ++Style) Meshes[Style]->ClearInstances();
    for (int32 Style = FloodRipple; Style < StyleCount; ++Style) Meshes[Style]->ClearInstances();
    for (UInstancedStaticMeshComponent* Lane : DirtLaneMeshes) Lane->ClearInstances();
    VillageWalks.Reset();
    bRefreshNeighborhoodWalkers = true;
    QuayCranes->ClearInstances();
    MeadowTufts->ClearInstances();
    Park->ClearInstances();
    Streetlamps->ClearInstances();
    PoweredLampHeads.Reset();
    Signals.Reset();
    LotWarnings.Reset();
    StreetLightingRefresh = 0.0f;
    for (UInstancedStaticMeshComponent* Mesh : GridTrees)
    {
        Mesh->ClearInstances();
    }
    Emitters.Reset();
    DrawShoreline();
    bEffectsDirty = true;
    ZonedLots = 0;
    DevelopedLots = 0;
    BuildingSites = 0;
    for (int32 Y = 0; Y < FCityGrid::Size; ++Y)
    {
        for (int32 X = 0; X < FCityGrid::Size; ++X)
        {
            const FIntPoint Position(X, Y);
            const FCityCell& Cell = *Grid.Find(Position);
            if (Grid.GetHazard().Kind == uint8(ECityHazard::Flood) && Grid.IsRainFloodplain(Position)
                && FCityGrid::InCivicRange(Position, Grid.GetHazard().Focus, 13))
            {
                const FVector At = FCityGrid::Center(Position);
                Box(Puddle, At + FVector(0, 0, 13), {FCityGrid::TileSize + 1, FCityGrid::TileSize + 1, 2});
                if ((X + 2 * Y) % 4 == 0) Box(FloodRipple, At + FVector(19, -15, 14.4), {48, 4, 1});
            }
            if (Cell.Use == ECityUse::VillageCottage && Cell.bOccupied)
            {
                FIntPoint Road;
                if (Grid.FindRoadAccess(Position, Road))
                {
                    const FVector Along = FCityGrid::Center(Road) - FCityGrid::Center(Position);
                    const FVector Side = FVector(-Along.Y, Along.X, 0).GetSafeNormal() * 65.0;
                    const FVector Entry = FCityGrid::Center(Position) + Along * .40 + FVector(0, 0, 5);
                    VillageWalks.Emplace(Entry, FCityGrid::Center(Road) - Along * .23 + Side + FVector(0, 0, 5));
                }
            }
            if (Overlay == ECityOverlay::None && Cell.Use == ECityUse::Empty && !Cell.bRail)
            {
                DrawWoodland(Position, Cell.Landscaping);
            }
            if (Cell.Use == ECityUse::Road)
            {
                DrawRoad(Position);
                if (Cell.bTrafficSignal)
                {
                    DrawSignal(Position, Grid.RoadConnections(Position));
                }
            }
            if (Cell.bBusStop)
            {
                FIntPoint Road, Side;
                if (Grid.FindTransitCurb(Position, false, Road, Side))
                {
                    const FVector Across(Side.X, Side.Y, 0);
                    const FVector At = FCityGrid::Center(Position);
                    const double Bay = FCityTransitPlan::BusBayDepth;
                    const double Pad = FCityTransitPlan::BusPadDepth;
                    Box(Asphalt, At + Across * FCityTransitPlan::BusBayOffset + FVector(0, 0, 6.5), Side.Y
                        ? FVector(148, Bay, 4.0) : FVector(Bay, 148, 4.0));
                    Box(Curb, At + Across * FCityTransitPlan::BusPadOffset + FVector(0, 0, 6.5), Side.Y
                        ? FVector(139, Pad, 5.0) : FVector(Pad, 139, 5.0));
                }
            }
            if (Cell.bRail) DrawRail(Position, Cell);
            const bool bZone = FCityGrid::IsZone(Cell.Use) || Cell.Use == ECityUse::VillageCottage
                || Cell.Use == ECityUse::VillageMarket || Cell.Use == ECityUse::VillageFarm || (Cell.Use >= ECityUse::Butcher && Cell.Use <= ECityUse::Smithy);
            if (bZone)
            {
                DrawZone(Position, Cell);
            }
            else if (FCityGrid::IsUtilityBuilding(Cell.Use) || FCityGrid::CivicSpec(Cell.Use) || FCityGrid::FreightModeFor(Cell.Use)
                || FCityGrid::IsTourismSite(Cell.Use) || FCityGrid::IsVillageSite(Cell.Use))
            {
                DrawBuilding(Position, Cell);
            }
            if (Cell.Use == ECityUse::Park)
            {
                Park->AddInstance(FTransform(BuildingFacing(LotFrontage(Grid, Position), ParkGhost), FCityGrid::Center(Position)));
            }
            RegisterEffects(Position, Cell);
            if (Overlay == ECityOverlay::Power && Cell.bLine)
            {
                DrawUtility(Position, Cell, false);
            }
            else if (Overlay == ECityOverlay::Water && Cell.bPipe)
            {
                DrawUtility(Position, Cell, true);
            }
            else if (Overlay == ECityOverlay::LandValue || Overlay == ECityOverlay::Pollution || Overlay == ECityOverlay::Waste)
            {
                DrawAnalysis(Position, Cell);
            }
        }
    }
    if (Grid.GetHazard().Kind == uint8(ECityHazard::Flood))
    {
        const FVector Focus = FCityGrid::Center(Grid.GetHazard().Focus);
        for (int32 Y = -2; Y <= 2; ++Y)
        {
            for (int32 X = -2; X <= 2; ++X) Emitters.Add({EEffect::Rain, Focus + FVector(X * 550, Y * 550, 0), float(X * 19 + Y * 11) / 31.0f});
        }
    }

    UpdateSignalLights();
}

bool ACityBoard::BuildRoad(FIntPoint Start, FIntPoint End, bool bFlip)
{
    TArray<FIntPoint> Route;
    int32 Price;
    if (!Grid.PlanRoad(Start, End, bFlip, Route, Price) || Price==0 || Price>Grid.GetCash()) return false;
    Grid.BeginPlacementEdit();
    for (FIntPoint Site : Route)
    {
        if (Grid.Find(Site)->Use != ECityUse::Road && Grid.Apply(Site,ECityTool::Road)) QueuePlacement(Site, true);
    }
    Grid.EndPlacementEdit();
    Grid.RefreshNetworks();
    ++StreetRevision;
    Redraw();
    return true;
}

bool ACityBoard::PlaceAreaRectangle(FIntRect Area, ECityTool Tool)
{
    TArray<FIntPoint> Changed;
    Grid.FindAreaLots(Area,Tool,Changed);
    const bool bStyling = Tool == ECityTool::StyleBrush;
    Grid.BeginPlacementEdit(bStyling);
    const bool bChanged = Grid.ApplyAreaRectangle(Area, Tool);
    Grid.EndPlacementEdit();
    if (!bChanged)
    {
        return false;
    }
    if (bStyling) ShowAreaPreview({}, Tool, false);
    else if (Tool!=ECityTool::ClearTrees)
    {
        const int32 Stride=FMath::Max(1,FMath::DivideAndRoundUp(Changed.Num(),32));
        for (int I=0; I<Changed.Num(); I+=Stride) QueuePlacement(Changed[I],false);
    }
    if (!bStyling && !FCityGrid::IsLandscapingTool(Tool))
    {
        ++StreetRevision;
    }
    Redraw();
    return true;
}

bool ACityBoard::ReplayPlacement(bool bRedo)
{
    bool bArchitectureOnly = false;
    if (!Grid.ReplayPlacement(bRedo, bArchitectureOnly)) return false;
    if (!StylePreviewLots.IsEmpty()) ShowAreaPreview({}, ECityTool::StyleBrush, false);
    if (bArchitectureOnly) PreviewedRevision = MAX_uint32;
    else
    {
        PlacementBursts.Reset();
        bEffectsDirty = true;
        ++StreetRevision;
    }
    Redraw();
    return true;
}

bool ACityBoard::SelectArchitecture(ECityArchitecture Style)
{
    if (!Grid.SelectArchitecture(Style)) return false;
    PreviewedRevision = MAX_uint32;
    return true;
}

void ACityBoard::ShowAreaPreview(TConstArrayView<FIntPoint> Lots, ECityTool Tool, bool bAffordable)
{
    Cursor->SetVisibility(false);
    PreviewedRevision = MAX_uint32;
    DrawPlacementGhosts(Lots, Tool, bAffordable);
    Meshes[ZonePreview]->ClearInstances();
    Meshes[ZoneTooExpensive]->ClearInstances();
    if (Tool==ECityTool::Road)
    {
        const EStyle Style=bAffordable ? ZonePreview : ZoneTooExpensive;
        for (int32 I=0; I<Lots.Num(); ++I)
        {
            const FVector At=FCityGrid::Center(Lots[I])+FVector(0,0,13);
            if (I==0 || I==Lots.Num()-1) OutlineLot(Style,Lots[I],18.0,3.0);
            if (I==0) continue;
            const FVector Previous=FCityGrid::Center(Lots[I-1])+FVector(0,0,13);
            const bool bAcross=Lots[I].Y==Lots[I-1].Y;
            Box(Style,(At+Previous)*.5,bAcross ? FVector(200,36,2) : FVector(36,200,2));
        }
        return;
    }
    for (FIntPoint Lot : Lots)
    {
        OutlineLot(bAffordable ? ZonePreview : ZoneTooExpensive, Lot, 18.0, 3.0);
    }
}

void ACityBoard::ShowBusRoutePreview(TOptional<FIntPoint> Origin, TOptional<FIntPoint> Destination)
{
    if (PreviewRouteStart == Origin && PreviewRouteEnd == Destination && PreviewRouteRevision == StreetRevision) return;
    PreviewRouteStart = Origin;
    PreviewRouteEnd = Destination;
    PreviewRouteRevision = StreetRevision;
    UInstancedStaticMeshComponent& Visual = *Meshes[TransitRoutePreview];
    Visual.ClearInstances();
    if (!Origin) return;
    OutlineLot(TransitRoutePreview, *Origin, 15.0, 4.0);
    FCityTransitPlan Plan;
    if (!Destination || !FCityTransitPlan::Build(Grid, {false, *Origin, *Destination}, Plan)) return;
    OutlineLot(TransitRoutePreview, *Destination, 15.0, 4.0);
    const TArray<FVector>& Route = Plan.Paths[0].Points;
    for (int32 Index = 1; Index < Route.Num(); ++Index)
    {
        const FVector Along = Route[Index] - Route[Index - 1];
        const FVector Center = (Route[Index] + Route[Index - 1]) * .5 + FVector(0, 0, 4.0);
        Visual.AddInstance(FTransform(Along.Rotation(), Center, {Along.Size() / 100.0, .047, .026}));
    }
}

void ACityBoard::ShowServiceGaps(TConstArrayView<FIntPoint> Lots, TOptional<FIntPoint> FocusedLot)
{
    Meshes[ServiceGap]->ClearInstances();
    Meshes[ServiceFocus]->ClearInstances();
    for (FIntPoint Lot : Lots)
    {
        const bool bFocused = FocusedLot.IsSet() && Lot == *FocusedLot;
        OutlineLot(bFocused ? ServiceFocus : ServiceGap, Lot, 28.0, bFocused ? 8.0 : 4.0);
    }
}

void ACityBoard::OutlineLot(EStyle Style, FIntPoint Position, double Height, double Width)
{
    constexpr double Edge = FCityGrid::TileSize * 0.5 - 6.0;
    const FVector Center = FCityGrid::Center(Position) + FVector(0, 0, Height);
    for (double Side : {-Edge, Edge})
    {
        Box(Style, Center + FVector(Side, 0, 0), {Width, 2.0 * Edge, 2.0});
        Box(Style, Center + FVector(0, Side, 0), {2.0 * Edge, Width, 2.0});
    }
}

void ACityBoard::ShowCivicCoverage(TOptional<FIntPoint> Origin, const FCityCivicSpec* Spec, bool bLive)
{
    if (Origin == CoverageOrigin && Spec == CoverageSpec && bLiveCoverage == bLive)
    {
        return;
    }
    CoverageOrigin = Origin;
    CoverageSpec = Spec;
    bLiveCoverage = bLive;
    Meshes[CivicLive]->ClearInstances();
    Meshes[CivicProjected]->ClearInstances();
    if (!Origin.IsSet() || !Spec)
    {
        return;
    }
    const EStyle Style = bLive ? CivicLive : CivicProjected;
    const auto WithinCoverage = [&](FIntPoint Tile)
    {
        return FCityGrid::Contains(Tile) && FCityGrid::InCivicRange(*Origin, Tile, Spec->Radius);
    };
    constexpr double HalfTile = FCityGrid::TileSize / 2.0;
    for (int32 Y = -Spec->Radius; Y <= Spec->Radius; ++Y)
    {
        for (int32 X = -Spec->Radius; X <= Spec->Radius; ++X)
        {
            const FIntPoint Tile = *Origin + FIntPoint(X, Y);
            if (!WithinCoverage(Tile))
            {
                continue;
            }
            for (FIntPoint Direction : FCityGrid::Directions)
            {
                if (!WithinCoverage(Tile + Direction))
                {
                    const FVector Edge(Direction.X * HalfTile, Direction.Y * HalfTile, 18.0);
                    const bool bVerticalEdge = Direction.X != 0;
                    const FVector Size = bVerticalEdge ? FVector(6, FCityGrid::TileSize + 5, 2)
                        : FVector(FCityGrid::TileSize + 5, 6, 2);
                    Box(Style, FCityGrid::Center(Tile) + Edge, Size);
                }
            }
        }
    }
}

void ACityBoard::DrawShoreline()
{
    RiverReeds->ClearInstances();
    BankStones->ClearInstances();
    if (Overlay != ECityOverlay::None) return;

    for (int32 Y = 0; Y < FCityGrid::Size; ++Y)
    {
        bool bQuay = false;
        for (int32 Offset = -1; Offset <= 1; ++Offset)
        {
            const FCityCell* Cell = Grid.Find({0, Y + Offset});
            bQuay |= Cell && Cell->Use == ECityUse::Shipyard;
        }
        if (bQuay) continue;

        FRandomStream Scatter(30007 + Y * 319);
        const double CenterY = -FCityGrid::Center({0, Y}).Y * .01;
        const double Bank = FCityFreightRoutes::RiverBank(CenterY);
        if (Y % 5 == 0)
        {
            const float Seed = Scatter.FRand();
            Emitters.Add({EEffect::RiverMist, FVector((Bank - 3.7) * 100, -CenterY * 100, -64), Seed});
            Emitters.Add({EEffect::Fireflies, FVector((Bank + 1.4) * 100, -CenterY * 100, 28), Seed});
        }
        const double Patch = FMath::Sin(Y * .36) + .55 * FMath::Sin(Y * .83 + 1.2);
        const int32 Groups = Patch > .35 ? 5 : Patch > -.12 ? 2 : 0;
        const auto OnBank = [](double Along, double Offset)
        {
            const double X = FCityFreightRoutes::RiverBank(Along) + Offset;
            const double Height = Offset < 0.0 ? -.21 + Offset * .54
                : FMath::Lerp(-.21, TerrainHeight(X, Along), FMath::Min(1.0, Offset / 5.0));
            return FVector(X * 100, -Along * 100, Height * 100 - 2);
        };
        for (int32 Group = 0; Group < Groups; ++Group)
        {
            const double WorldY = CenterY + Scatter.FRandRange(-.98, .98);
            const double Offset = Scatter.FRandRange(-.42, 1.45);
            const double Scale = Scatter.FRandRange(.76, 1.39);
            RiverReeds->AddInstance(FTransform(FRotator(0, Scatter.FRandRange(-180, 180), 0),
                OnBank(WorldY, Offset), FVector(Scale)));
        }
        if (Groups < 5 || Y % 4 == 0)
        {
            const double Scale = Scatter.FRandRange(.73, 1.30);
            BankStones->AddInstance(FTransform(FRotator(0, Scatter.FRandRange(-180, 180), 0),
                OnBank(CenterY + Scatter.FRandRange(-.85, .85), Scatter.FRandRange(.7, 2.9)), FVector(Scale)));
        }
        // Keep the roots outside the buildable grid and leave stretches of open shore.
        if (Patch > .15 && Y % 3 == 0)
        {
            const double GridEdge = (FCityGrid::Center({0, Y}).X - FCityGrid::TileSize * .5) * .01;
            for (int32 Tree = 0; Tree < 3; ++Tree)
            {
                const double WorldY = CenterY + Scatter.FRandRange(-1.7, 1.7);
                const double Offset = Scatter.FRandRange(4.3, 7.2);
                if (FCityFreightRoutes::RiverBank(WorldY) + Offset > GridEdge - .65) continue;
                const int32 Species = Tree == 2 && Y % 9 == 0 ? 2 : 0;
                const double Scale = Scatter.FRandRange(.42, .78);
                GridTrees[Species]->AddInstance(FTransform(FRotator(0, Scatter.FRandRange(-180, 180), 0),
                    OnBank(WorldY, Offset), FVector(Scale)));
            }
        }
    }
}

void ACityBoard::DrawWoodland(FIntPoint Position, ECityLandscaping Landscaping)
{
    if (Landscaping == ECityLandscaping::Cleared)
    {
        return;
    }
    FRandomStream Random(Position.X * 257 + Position.Y * 1087 + 78463);
    const FVector Center = FCityGrid::Center(Position);
    if (Landscaping == ECityLandscaping::Planted)
    {
        const int32 Species = Random.FRand() < .21f ? 2 : Random.RandRange(0, 1);
        const double Yaw = Random.FRandRange(0, 360);
        const FVector Lead = FRotator(0, Yaw, 0).RotateVector(FVector(-28, 5, 0));
        const FVector Companion = FRotator(0, Yaw, 0).RotateVector(FVector(37, -14, 0));
        GridTrees[Species]->AddInstance(FTransform(FRotator(0, Yaw, 0), Center + Lead, FVector(.68)));
        GridTrees[(Species + 1) % GridTrees.Num()]->AddInstance(
            FTransform(FRotator(0, Yaw + 72, 0), Center + Companion, FVector(.46)));
        return;
    }
    const double X = Position.X;
    const double Y = Position.Y;
    const double Canopy = FMath::Sin(X * .19 + Y * .07) + FMath::Cos(Y * .17 - X * .08)
        + .44 * FMath::Sin(Y * .49 + X * .41);
    const double Copse = FMath::Sin(.34 * X - .21 * Y + 1.3) + FMath::Cos(.27 * X + .41 * Y);
    const float TreeChance = Canopy > 1.25 ? .89f : Canopy > .59 ? .47f : Copse > .96 ? .30f : .10f;
    const bool bHasTrees = Random.FRand() < TreeChance;
    if (bHasTrees)
    {
        const int32 Count = Canopy > 1.25 ? 2 + int32(Random.FRand() < .43) : 1;
        for (int32 Tree = 0; Tree < Count; ++Tree)
        {
            const bool bAmber = Random.FRand() < .07f;
            const int32 Species = bAmber ? 2 : int32(Random.FRand() < (Canopy > 1.25 ? .62f : .24f));
            const double Scale = Tree == 0 ? Random.FRandRange(.64f, .93f) : Random.FRandRange(.43f, .67f);
            const FVector Offset(Random.FRandRange(-47, 47), Random.FRandRange(-47, 47), 0);
            GridTrees[Species]->AddInstance(FTransform(FRotator(0, Random.FRandRange(0, 360), 0),
                Center + Offset, FVector(Scale)));
        }
    }
    if (Random.FRand() < (bHasTrees ? .37f : .23f))
    {
        const FVector Scrub = Center + FVector(Random.FRandRange(-69, 69), Random.FRandRange(-67, 67), 4);
        Box(MeadowScrub, Scrub, {34, 30, 20});
        Box(MeadowScrub, Scrub + FVector(13, 7, 2), {20, 20, 17});
        Box(MeadowScrub, Scrub + FVector(-12, 4, -1), {18, 20, 14});
    }
    if (!bHasTrees && Random.FRand() < (Copse > .57 ? .35f : .11f))
    {
        const FVector Grass = Center + FVector(Random.FRandRange(-55, 55), Random.FRandRange(-55, 55), 1);
        const double Rotation = Random.FRandRange(-180, 180);
        MeadowTufts->AddInstance(FTransform(FRotator(0, Rotation, 0), Grass, FVector(Random.FRandRange(.64, .97))));
        // Use the existing instanced garden meshes so flowers clear with their lot.
        if (Copse > .38 && Random.FRand() < .42f)
        {
            const FVector Bloom = Grass + FVector(22, -9, 0);
            Box(GardenLeaf, Bloom + FVector(0, 0, 3), {19, 14, 10});
            Box(GardenBloom, Bloom + FVector(-9, -3, 9), {8, 7, 5});
            Box(GardenBloom, Bloom + FVector(2, 5, 11), {9, 8, 6});
            Box(GardenBloom, Bloom + FVector(11, -4, 8), {7, 8, 5});
        }
    }
    if (Random.FRand() < .09f)
    {
        const FVector Rock = Center + FVector(Random.FRandRange(-68, 68), Random.FRandRange(-66, 66), 2);
        Box(MeadowRock, Rock, {29, 20, 19});
        Box(MeadowRock, Rock + FVector(16, -6, -1), {13, 10, 11});
    }
}

void ACityBoard::DrawAnalysis(FIntPoint Position, const FCityCell& Cell)
{
    if (Overlay == ECityOverlay::Waste)
    {
        if (const int32 Waste = Cell.WasteTotal(); Waste > 0)
        {
            const int32 Band = FMath::Clamp((Waste - 1) / 4, 0, 4);
            OutlineLot(static_cast<EStyle>(Waste1 + Band), Position, 20.0, 7.0);
        }
        return;
    }
    const bool bLand = Overlay == ECityOverlay::LandValue;
    const float Value = bLand ? Cell.LandValue : Cell.Pollution;
    const int32 Band = FMath::Clamp(FMath::FloorToInt32(Value / 20.0f), 0, 4);
    const EStyle Style = static_cast<EStyle>((bLand ? Land1 : Air1) + Band);
    const FVector At = FCityGrid::Center(Position);
    if (Cell.Use == ECityUse::Empty)
    {
        Box(Style, At + FVector(0, 0, 1), {194, 194, 1});
        return;
    }
    for (const double Side : {-1.0, 1.0})
    {
        Box(Style, At + FVector(Side * 95, 0, 11), {6, 196, 1});
        Box(Style, At + FVector(0, Side * 95, 11), {184, 6, 1});
    }
}

void ACityBoard::RegisterEffects(FIntPoint Position, const FCityCell& Cell)
{
    const FVector At = FCityGrid::Center(Position);
    const float Seed = static_cast<float>((Position.X * 73 + Position.Y * 131) % 97) / 97.0f;
    if (Cell.FireTime > 0.0f)
    {
        Emitters.Add({EEffect::Flame, At + FVector(-26, 11, 45), Seed});
        Emitters.Add({EEffect::Flame, At + FVector(26, -14, 32), Seed + .36f});
        Emitters.Add({EEffect::Exhaust, At + FVector(2, 1, 92), Seed});
    }
    if (Cell.Exposure > 0.0f) Emitters.Add({EEffect::Plague, At + FVector(37, 37, 72), Seed});
    if (Cell.Use == ECityUse::Park)
    {
        Emitters.Add({EEffect::Fountain, At + FVector(0, 0, 24), Seed});
        return;
    }
    const EBuildingStage Stage = Cell.BuildingStage();
    if (Stage != EBuildingStage::Complete)
    {
        if (Stage == EBuildingStage::Frame && (!FCityGrid::IsZone(Cell.Use) || Cell.bCanDevelop))
        {
            Emitters.Add({EEffect::ConstructionDust, At + FVector(-33, 46, 17), Seed});
        }
        return;
    }
    const FIntPoint Frontage = LotFrontage(Grid, Position);
    const FRotator Rotation(0, FrontageYaw(Frontage), 0);
    if (Cell.Use == ECityUse::VillageBakery && Cell.bOccupied)
    {
        Emitters.Add({EEffect::Exhaust, At + Rotation.RotateVector({40, -35, 113}), Seed});
    }
    if (Cell.Use == ECityUse::VillageMill && Cell.bOccupied)
    {
        Emitters.Add({EEffect::ConstructionDust, At + Rotation.RotateVector({-44, 65, 22}), Seed});
    }
    if (Cell.Use == ECityUse::VillageWell && Cell.bOccupied)
    {
        Emitters.Add({EEffect::Mist, At + Rotation.RotateVector(Cell.IndustryLevel > 0 ? FVector(40, -41, 25) : FVector(0, 0, 19)), Seed});
    }
    if (Cell.RetrofitSeconds > 0.0f)
    {
        Emitters.Add({EEffect::ConstructionDust, At + FVector(-45, 53, 17), Seed});
    }
    if (Cell.Use == ECityUse::Plant && Cell.Development != ECityDevelopment::Solar)
    {
        Emitters.Add({EEffect::Exhaust, At + Rotation.RotateVector({50, -45, 174}), Seed});
        Emitters.Add({EEffect::Exhaust, At + Rotation.RotateVector({50, -5, 146}), Seed + 0.39f});
    }
    else if (Cell.Use == ECityUse::Pump)
    {
        Emitters.Add({EEffect::Mist, At + Rotation.RotateVector({46, -29, 102}), Seed});
    }
    else if (Cell.Use == ECityUse::Industrial && Cell.HasServices())
    {
        if (Cell.Development == ECityDevelopment::Brickworks)
        {
            const FCityIndustrySave& Industry = Grid.GetIndustry();
            const bool bFiltered = Position == Industry.Site && Industry.SmokeResponse == uint8(ECitySmokeResponse::Filters);
            Emitters.Add({bFiltered ? EEffect::Mist : EEffect::Exhaust, At + Rotation.RotateVector({59, -45, 156}), Seed});
            if (!bFiltered) Emitters.Add({EEffect::Exhaust, At + Rotation.RotateVector({56, -9, 156}), Seed + .39f});
            return;
        }
        static const FVector Exhausts[] = {{64, -40, 97}, {48, -29, 98}, {16, -6, 86}};
        const int32 Variant = BuildingIndex(Position, Cell.Use) % VariantsPerZone;
        const FVector Vent = Cell.Development == ECityDevelopment::MillbankFoods ? FVector(65, -50, 82) : Exhausts[Variant];
        Emitters.Add({Cell.Development == ECityDevelopment::MillbankFoods ? EEffect::Mist : EEffect::Exhaust,
            At + Rotation.RotateVector(Vent), Seed});
    }
}

void ACityBoard::UpdateEffects(float Seconds)
{
    if ((Emitters.IsEmpty() && PlacementBursts.IsEmpty() && !bEffectsDirty) || !GetWorld())
    {
        return;
    }
    const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller)
    {
        return;
    }
    FVector ViewLocation;
    FRotator ViewRotation;
    Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
    if (PlacementBursts.IsEmpty() && !bEffectsDirty && Seconds <= 0.0f && ViewRotation.Equals(EffectView, 0.01f))
    {
        return;
    }
    EffectView = ViewRotation;
    bEffectsDirty = false;
    const FVector Forward = ViewRotation.Vector();
    const FVector Focus = ViewLocation - Forward * (ViewLocation.Z / FMath::Min(Forward.Z, -0.1));
    const FQuat FaceView = FRotationMatrix::MakeFromZ(-Forward).ToQuat();
    constexpr int32 EffectCount = static_cast<int32>(EEffect::Count);
    constexpr int32 ParticleLimit = 420;
    TArray<FTransform, TInlineAllocator<128>> Transforms[EffectCount];
    TArray<float, TInlineAllocator<128>> Alpha[EffectCount];
    const double Now = GetWorld()->GetTimeSeconds();
    PlacementBursts.RemoveAll([Now](const FPlacementBurst& B){return Now-B.Started >= .72;});
    constexpr int PlacementLayer=int(EEffect::Placement);
    for (const FPlacementBurst& B : PlacementBursts)
    {
        const double T=FMath::Clamp((Now-B.Started)/.72,0.,1.);
        const FVector Center=FCityGrid::Center(B.Site);
        const int Count=B.bRoad ? 4 : 7;
        for (int I=0; I<Count; ++I)
        {
            const double Angle=2.*UE_PI*I/Count + .47*B.Site.X+.31*B.Site.Y;
            const double Radius=(B.bRoad ? 24. : 55.)+34.*T;
            const FVector Pos=Center+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,9.+(B.bRoad?27.:48.)*T);
            const double Size=(B.bRoad?.25:.38)*(.6+T);
            Transforms[PlacementLayer].Emplace(FaceView,Pos,FVector(Size,Size*.84,1));
            Alpha[PlacementLayer].Add(float(.78*(1.-T)*(1.-T)));
        }
    }
    for (const FEmitter& Emitter : Emitters)
    {
        if (FVector::DistSquared2D(Focus, Emitter.Origin) > FMath::Square(11000.0))
        {
            continue;
        }
        const bool bFountain = Emitter.Effect == EEffect::Fountain;
        const bool bMist = Emitter.Effect == EEffect::Mist;
        const bool bRiverMist = Emitter.Effect == EEffect::RiverMist;
        const bool bFireflies = Emitter.Effect == EEffect::Fireflies;
        const bool bDust = Emitter.Effect == EEffect::ConstructionDust;
        const bool bFlame = Emitter.Effect == EEffect::Flame;
        const bool bRain = Emitter.Effect == EEffect::Rain;
        const bool bPlague = Emitter.Effect == EEffect::Plague;
        if (bFireflies && NightLighting < 0.52f) continue;
        const int32 Layer = static_cast<int32>(Emitter.Effect);
        if (Transforms[Layer].Num() >= ParticleLimit)
        {
            continue;
        }
        const int32 Count = bRain ? 16 : bFountain ? 13 : bRiverMist ? 3 : bDust || bFireflies ? 4 : 6;
        const double Lifetime = bRain ? .69 : bFlame ? .81 : bFountain ? .78
            : bMist || bDust || bPlague ? 1.60 : bRiverMist ? 11.0 : bFireflies ? 5.2 : 2.9;
        for (int32 Particle = 0; Particle < Count; ++Particle)
        {
            const double Phase = Emitter.Seed + double(Particle) / Count;
            const float Age = static_cast<float>(FMath::Frac(SimulationElapsed / Lifetime + Phase));
            const double Turn = Phase * UE_TWO_PI * 2.618;
            FVector Offset;
            double Size;
            float Opacity;
            if (bRain)
            {
                Offset = {FMath::Sin(Turn * 5.1) * 287 + 61 * Age, FMath::Cos(Turn * 7.3) * 287, 42 + (1 - Age) * 425};
                Size = .07;
                Opacity = .71f * FMath::Sin(Age * UE_PI);
            }
            else if (bFlame)
            {
                Offset = {FMath::Sin(Turn) * 22, FMath::Cos(Turn) * 19, 4 + Age * 63};
                Size = .25 + .08 * (1 - Age);
                Opacity = .93f * FMath::Sin(Age * UE_PI);
            }
            else if (bPlague)
            {
                Offset = {FMath::Sin(Turn) * 24, FMath::Cos(Turn) * 24, Age * 27};
                Size = .18 + Age * .23;
                Opacity = .51f * FMath::Sin(Age * UE_PI);
            }
            else if (bFountain)
            {
                const double Travel = Age * (12 + (Particle % 4) * 4);
                Offset = {FMath::Cos(Turn) * Travel, FMath::Sin(Turn) * Travel, (1 - Age) * (4 + 137 * Age) - 8 * Age};
                Size = 0.035 + 0.020 * (1 - Age);
                Opacity = 0.86f * (1 - FMath::Square(Age));
            }
            else if (bRiverMist)
            {
                Offset = {FMath::Sin(Turn) * 88 + Age * 24, -162 + Age * 325, Age * 19 + Particle * 8};
                Size = 0.85 + Age * .61;
                Opacity = FMath::Sin(Age * UE_PI) * FMath::Lerp(.070f, .15f, NightLighting);
            }
            else if (bFireflies)
            {
                const double Drift = Phase * 7.1 + Age * UE_TWO_PI;
                Offset = {FMath::Cos(Drift) * (35 + Particle * 12), FMath::Sin(Drift * 1.38) * 62,
                    14 + 19 * FMath::Sin(Drift + Turn)};
                Size = 0.043 + 0.022 * FMath::Sin(Turn);
                Opacity = 0.74f * NightLighting * FMath::Square(FMath::Sin(Age * UE_PI * 2));
            }
            else if (bDust)
            {
                Offset = {Age * 39, Age * 19 + FMath::Sin(Turn) * 15, Age * 22};
                Size = .14 + Age * .36;
                Opacity = .28f * FMath::Sin(Age * UE_PI);
            }
            else
            {
                Offset = {Age * (bMist ? 34 : 98), Age * (bMist ? 12 : 29) + FMath::Sin(Turn + Age * 5) * Age * 15,
                    Age * (bMist ? 25 : 115)};
                Size = (bMist ? 0.11 : 0.16) + Age * (bMist ? 0.36 : 0.72);
                Opacity = (bMist ? 0.34f : 0.43f) * FMath::Sin(Age * UE_PI);
            }
            const FVector Scale = bRain ? FVector(Size * .20, Size * 3.1, 1)
                : bRiverMist ? FVector(Size * 2.25, Size * .56, 1.0) : FVector(Size);
            Transforms[Layer].Emplace(FaceView, Emitter.Origin + Offset, Scale);
            Alpha[Layer].Add(Opacity);
        }
    }
    for (int32 Layer = 0; Layer < EffectCount; ++Layer)
    {
        UInstancedStaticMeshComponent* Mesh = Effects[Layer];
        const TConstArrayView<FTransform> Instances(Transforms[Layer]);
        if (Mesh->GetInstanceCount() != Instances.Num())
        {
            Mesh->ClearInstances();
            if (!Instances.IsEmpty())
            {
                Mesh->AddInstances(TArray<FTransform>(Instances), false, false, false);
            }
        }
        if (!Instances.IsEmpty())
        {
            Mesh->SetCustomData(0, Instances.Num() - 1, TConstArrayView<float>(Alpha[Layer]));
            Mesh->BatchUpdateInstancesTransforms(0, Instances, false, true, true);
        }
    }
}

void ACityBoard::DrawRoad(FIntPoint Position)
{
    const FVector At = FCityGrid::Center(Position);
    constexpr double CurbWidth = 2 * FCityStreets::CurbHalfWidth;
    constexpr double RoadWidth = 2 * FCityStreets::AsphaltHalfWidth;
    constexpr double CurbArm = (FCityGrid::TileSize - CurbWidth) / 2;
    constexpr double RoadArm = (FCityGrid::TileSize - RoadWidth) / 2;
    const uint8 Mask = FCityStreets::RoadMask(Grid, Position);
    if (Grid.IsDirtRoad(*Grid.Find(Position)))
    {
        DirtLaneMeshes[Mask]->AddInstance(FTransform(At));
        return;
    }
    const FIntPoint Portal = FCityGrid::IsBorder(Position) ? FCityStreets::BorderOutward(Position, Mask) : FIntPoint(0, 0);
    Box(Curb, At + FVector(0, 0, 4), {CurbWidth, CurbWidth, 8});
    Box(Asphalt, At + FVector(0, 0, FCityStreets::RoadHeight - 2), {RoadWidth, RoadWidth, 4});
    if (Mask && (FCityStreets::HasCrosswalk(Mask) || (Position.X * 5 + Position.Y * 3) % 4 == 0))
    {
        const bool bMainX = (Mask & 5) != 0;
        const FVector Verge = bMainX ? FVector(-45, 93, 0) : FVector(-93, -45, 0);
        const FTransform Placement(FRotator(0, bMainX ? 0 : 90, 0), At + Verge, FVector(.78));
        const int32 Instance = Streetlamps->AddInstance(Placement);
        if (Grid.Find(Position)->bPowered)
        {
            Streetlamps->SetCustomDataValue(Instance, 0, 1.0f);
            // Corresponds to the lens center on SM_CivicStreetlamp.
            const FVector Aim = bMainX ? FVector(0, -.48, -1) : FVector(.48, 0, -1);
            PoweredLampHeads.Emplace(Aim.Rotation(), Placement.TransformPosition(FVector(0, -13, 87)));
        }
    }
    for (int32 Side = 0; Side < 4; ++Side)
    {
        if ((Mask & (1 << Side)) || (Portal == FCityGrid::Directions[Side]))
        {
            const FIntPoint Direction = FCityGrid::Directions[Side];
            const FVector Along(Direction.X, Direction.Y, 0);
            const FVector Across(-Direction.Y, Direction.X, 0);
            const bool bX = Direction.X != 0;
            Box(Curb, At + Along * (FCityStreets::CurbHalfWidth + CurbArm / 2) + FVector(0, 0, 4),
                bX ? FVector(CurbArm, CurbWidth, 8) : FVector(CurbWidth, CurbArm, 8));
            Box(Asphalt, At + Along * (FCityStreets::AsphaltHalfWidth + RoadArm / 2)
                + FVector(0, 0, FCityStreets::RoadHeight - 2),
                bX ? FVector(RoadArm, RoadWidth, 4) : FVector(RoadWidth, RoadArm, 4));
            Box(RoadMark, At + Along * 86 + FVector(0, 0, 9.5), bX ? FVector(15, 3, 1) : FVector(3, 15, 1));
            if (Portal == Direction)
            {
                Box(RoadMark, At + Along * 94 + FVector(0, 0, 9.7), bX ? FVector(3, 98, 1) : FVector(98, 3, 1));
            }
            if (FCityStreets::HasCrosswalk(Mask))
            {
                for (int32 Stripe = -3; Stripe <= 3; ++Stripe)
                {
                    Box(Crosswalk, At + Along * FCityStreets::WalkOffset + Across * (Stripe * 13)
                        + FVector(0, 0, 9.6), bX ? FVector(12, 6, 1) : FVector(6, 12, 1));
                }
            }
        }
    }
}

void ACityBoard::DrawRail(FIntPoint Position, const FCityCell& Cell)
{
    const FVector Center = FCityGrid::Center(Position);
    const uint8 Mask = FCityFreightRoutes::RailMask(Grid, Position);
    const FIntPoint Outside = FCityGrid::IsBorder(Position) ? FCityStreets::BorderOutward(Position, Mask) : FIntPoint(0, 0);
    TArray<FVector, TInlineAllocator<4>> Arms;
    for (int32 Side = 0; Side < UE_ARRAY_COUNT(FCityGrid::Directions); ++Side)
    {
        const FIntPoint Direction = FCityGrid::Directions[Side];
        if ((Mask & (1u << Side)) || Outside == Direction) Arms.Emplace(Direction.X, Direction.Y, 0);
    }
    const auto ArmLength = [Outside](FVector Direction)
    {
        return Direction.X == Outside.X && Direction.Y == Outside.Y ? 322.0 : 100.0;
    };
    const auto Beam = [this](EStyle Style, FVector At, FVector Size, FRotator Rotation)
    {
        Meshes[Style]->AddInstance(FTransform(Rotation, At, Size / 100.0));
    };
    const auto Lay = [&](TArray<FVector> Points)
    {
        const bool bCrossing = Cell.Use == ECityUse::Road;
        const EStyle BaseStyle = bCrossing ? RailCrossing : RailBallast;
        const double BaseHeight = bCrossing ? 9.9 : 5.4;
        for (int32 Index = 1; Index < Points.Num(); ++Index)
        {
            const FVector From = Points[Index - 1];
            const FVector To = Points[Index];
            const FVector Delta = To - From;
            const FVector Right = FVector::CrossProduct(FVector::UpVector, Delta.GetSafeNormal());
            const FVector Mid = (From + To) * 0.5;
            Beam(BaseStyle, Mid + FVector(0, 0, BaseHeight), {Delta.Length() + 4, 55, 3.4}, Delta.Rotation());
            for (const double Side : {-1.0, 1.0})
            {
                Beam(RailSteel, Mid + Right * (Side * 15.0) + FVector(0, 0, 13.5),
                    {Delta.Length() + 3, 3.3, 3.0}, Delta.Rotation());
            }
        }
        FCityFreightPath Path;
        Path.Points = MoveTemp(Points);
        Path.Measure();
        for (double Distance = 10.0; Distance < Path.Length(); Distance += 21.0)
        {
            const FTransform Sleeper = Path.Pose(Distance);
            if (!bCrossing) Beam(RailSleeper, Sleeper.GetLocation() + FVector(0, 0, 9.5), {7, 44, 2.7}, Sleeper.Rotator());
        }
    };
    if (Arms.Num() == 2)
    {
        TArray<FVector> Points{Center + Arms[0] * ArmLength(Arms[0])};
        FCityFreightRoutes::RoundRailTurn(Center, -Arms[0], Arms[1], Points);
        Points.Add(Center + Arms[1] * ArmLength(Arms[1]));
        Lay(MoveTemp(Points));
    }
    else if (Arms.IsEmpty())
    {
        Lay({Center - FVector(74, 0, 0), Center + FVector(74, 0, 0)});
    }
    else
    {
        for (FVector Direction : Arms) Lay({Center, Center + Direction * ArmLength(Direction)});
    }
}

void ACityBoard::DrawHarbor(FIntPoint Port)
{
    const FVector Land = FCityGrid::Center(Port);
    const FVector Dock = FCityFreightRoutes::Berth(Port);
    const double End = Dock.X + 61;
    const double Start = Land.X - 68;
    const double Length = Start - End;
    Box(QuayDeck, {(End + Start) * .5, Land.Y, -4}, {Length, 141, 22});
    Box(QuayDeck, {End + 64, Land.Y, -4}, {143, 302, 22});
    Box(QuayStripe, {End - 3, Land.Y, 7.5}, {5, 294, 3});
    for (double X = End + 92; X < Start; X += 158)
    {
        for (double Side : {-1.0, 1.0})
        {
            Box(QuayDeck, {X, Land.Y + Side * 52, -88}, {17, 17, 168});
            Box(QuayStripe, {X, Land.Y + Side * 60, 11}, {15, 8, 8});
        }
    }
    for (double Side : {-1.0, 1.0})
    {
        Box(QuayDeck, {End + 28, Land.Y + Side * 129, -88}, {21, 21, 166});
        Box(RailSleeper, {End + 7, Land.Y + Side * 124, 20}, {17, 16, 28});
    }
    QuayCranes->AddInstance(FTransform(FVector(End + 82, Land.Y + 25, 7)));
    const bool bLit = Grid.Find(Port)->bPowered;
    for (const double Side : {-1.0, 1.0})
    {
        const FVector Lamp(End + 114, Land.Y + Side * 126, 8);
        const FRotator Facing(0, Side > 0 ? 180 : 0, 0);
        const int32 Instance = Streetlamps->AddInstance(FTransform(Facing, Lamp));
        Streetlamps->SetCustomDataValue(Instance, 0, bLit ? 1.0f : 0.0f);
        if (bLit)
        {
            const FTransform Pose(Facing, Lamp);
            PoweredLampHeads.Emplace(FRotator(-78.0, Side > 0 ? -90.0 : 90.0, 0),
                Pose.TransformPosition(FVector(0, -13, 87)));
        }
    }
}

void ACityBoard::DrawSignal(FIntPoint Position, uint8 Approaches)
{
    Signals.Add({Position, Approaches, {}});
    for (int32 Side = 0; Side < UE_ARRAY_COUNT(FCityGrid::Directions); ++Side)
    {
        if (Approaches & (1 << Side))
        {
            const FSignalApproach Stand(Position, FCityGrid::Directions[Side]);
            Box(SignalPost, Stand.Post + FVector(0, 0, 2), {10, 10, 4});
            Box(SignalPost, Stand.Post + FVector(0, 0, 46), {5, 5, 92});
            Box(SignalPost, (Stand.Post + Stand.Head) * 0.5 + FVector(0, 0, 89), Stand.Size(4, 24, 4));
            Box(SignalHousing, Stand.Head + FVector(0, 0, 91), Stand.Size(12, 15, 33));
            Box(SignalHousing, Stand.Head + FVector(0, 0, 68), Stand.Size(10, 13, 12));
        }
    }
}

void ACityBoard::UpdateSignalLights()
{
    bool bChanged = false;
    for (FSignalFixture& Signal : Signals)
    {
        const ECitySignalPhase Phase = FCityStreets::SignalTiming(Signal.Junction, SimulationElapsed).Phase;
        if (!Signal.Phase.IsSet() || *Signal.Phase != Phase)
        {
            Signal.Phase = Phase;
            bChanged = true;
        }
    }
    if (!bChanged)
    {
        return;
    }
    for (int32 Style = SignalRed; Style <= SignalWalk; ++Style)
    {
        Meshes[Style]->ClearInstances();
    }
    for (const FSignalFixture& Signal : Signals)
    {
        const ECitySignalPhase Phase = *Signal.Phase;
        for (int32 Side = 0; Side < UE_ARRAY_COUNT(FCityGrid::Directions); ++Side)
        {
            if (!(Signal.Approaches & (1 << Side)))
            {
                continue;
            }
            const FIntPoint Direction = FCityGrid::Directions[Side];
            const FSignalApproach Stand(Signal.Junction, Direction);
            const bool bAlongX = Direction.X != 0;
            const bool bGreen = Phase == (bAlongX ? ECitySignalPhase::EastWest : ECitySignalPhase::NorthSouth);
            const bool bAmber = Phase == (bAlongX ? ECitySignalPhase::EastWestAmber : ECitySignalPhase::NorthSouthAmber);
            const EStyle Lamp = bGreen ? SignalGreen : bAmber ? SignalAmber : SignalRed;
            const double Height = bGreen ? 81.0 : bAmber ? 91.0 : 101.0;
            Box(Lamp, Stand.Head + Stand.Outward * 7.0 + FVector(0, 0, Height), Stand.Size(3, 10, 8));
            if (Phase == ECitySignalPhase::Walk)
            {
                Box(SignalWalk, Stand.Head + Stand.Outward * 6.0 + FVector(0, 0, 68), Stand.Size(3, 9, 7));
            }
        }
    }
}

void ACityBoard::DrawZone(FIntPoint Position, const FCityCell& Cell)
{
    ++ZonedLots;
    const FVector At = FCityGrid::Center(Position);
    const bool bHome = Cell.Use == ECityUse::Residential || Cell.Use == ECityUse::VillageCottage;
    const bool bShop = Cell.Use == ECityUse::Commercial || Cell.Use == ECityUse::VillageMarket || Cell.Use == ECityUse::Butcher || Cell.Use == ECityUse::Clothier;
    const EStyle Lot = bHome ? HomeLot : bShop ? ShopLot : WorkLot;
    const EBuildingStage Stage = Cell.BuildingStage();
    if (Stage != EBuildingStage::Complete)
    {
        Box(Lot, At + FVector(0, 0, 1), {178, 178, 2});
    }
    if (Stage == EBuildingStage::Unstarted)
    {
        return;
    }
    DevelopedLots += Stage == EBuildingStage::Complete;
    BuildingSites += Stage != EBuildingStage::Complete;
    DrawBuilding(Position, Cell);
}

void ACityBoard::DrawFrontage(FIntPoint Position, FIntPoint Road, int32 ModelIndex, const FCityCell& Cell)
{
    const UStaticMesh* Model = BuildingMeshes[ModelIndex]->GetStaticMesh();
    if (!Model || Cell.IsDisabled()) return;

    const FBuildingAsset& Asset = BuildingAssets[ModelIndex];
    const FBox Bounds = Model->GetBoundingBox();
    const FVector At = FCityGrid::Center(Position);
    const FIntPoint Front = Road - Position;
    const FRotator Rotation(0, FrontageYaw(Front), 0);
    const auto Place = [&](EStyle Style, FVector Offset, FVector Size)
    {
        Box(Style, At + Rotation.RotateVector(Offset), Rotation.RotateVector(Size).GetAbs());
    };
    const ECityEra Era = Grid.GetEra();
    const bool bDirt = Grid.IsDirtRoad(*Grid.Find(Road));
    const bool bHome = Cell.Use == ECityUse::Residential || Cell.Use == ECityUse::VillageCottage;
    const bool bLoading = FCityGrid::FreightModeFor(Cell.Use).IsSet() || Cell.Use == ECityUse::Industrial
        || Cell.Use == ECityUse::Smithy || Cell.Use == ECityUse::Tannery;
    const bool bHighTraffic = !bHome && (bLoading || FCityGrid::CivicSpec(Cell.Use) || Cell.Use == ECityUse::VillageMarket);
    const double Width = bLoading ? 62.0 : bHighTraffic ? 48.0 : 27.0;
    const double ModelFront = Asset.FacadeCorrection == 180.0 ? -Bounds.Min.Y : Bounds.Max.Y;
    const double Start = Asset.EntryDepth > 0.0 ? Asset.EntryDepth : FMath::Clamp(ModelFront - 11.0, 24.0, 89.0);
    const double End = FCityGrid::TileSize - (bDirt ? 62.0 : FCityStreets::CurbHalfWidth - 2.0);
    const double EntryX = Asset.EntryX;
    const double Length = End - Start;
    const double Surface = bDirt ? 1.1 : 1.6;
    const EStyle Paving = Era == ECityEra::Futuristic ? FootpathPorcelain
        : Era == ECityEra::Modern ? FootpathConcrete
        : Era == ECityEra::Industrial ? FootpathBrick : FootpathStone;

    // Long, flat paving meets the footway outside the traffic lanes.
    if (bDirt)
    {
        Place(FootpathSoil, {EntryX, (Start + End) * .5, Surface}, {Width + 8, Length, 1.2});
    }
    const int32 Slabs = FMath::Max(2, FMath::RoundToInt(Length / (bDirt ? 15.0 : 21.0)));
    for (int32 Slab = 0; Slab < Slabs; ++Slab)
    {
        const double Thickness = Length / Slabs;
        const double Sway = bDirt ? (Slab % 3 - 1) * 1.8 : 0;
        Place(bDirt && Slab % 4 == 0 ? FootpathSoil : Paving,
            {EntryX + Sway, Start + (Slab + .5) * Thickness, Surface + .8 + Slab * (bDirt ? 0.0 : .45)},
            {Width + Sway, Thickness - (bDirt ? 2.2 : 1.1), 1.6});
    }

    const int32 Pattern = (Position.X * 17 + Position.Y * 29) % 7;
    if (!bHome && (bLoading || bHighTraffic || Pattern > 2)) return;
    const double Side = EntryX >= 0.0 ? -1.0 : 1.0;
    const double BedX = Side * 55.0;
    if (ModelFront < 82.0)
    {
        const double BedY = FMath::Clamp(ModelFront + 8.0, 62.0, 90.0);
        Place(Era >= ECityEra::Modern ? YardStone : GardenBed, {BedX, BedY, 2.6}, {34, 15, 5});
        for (int32 Shrub = -1; Shrub <= 1; ++Shrub)
        {
            const double X = BedX + Shrub * 10.0;
            const double Height = 6.0 + (Position.X + Position.Y + Shrub + 1) % 4;
            Place(GardenLeaf, {X, BedY, Height}, {14, 11, 12});
            if ((Pattern + Shrub + 1) % 3 == 0) Place(GardenBloom, {X + 2, BedY, Height + 6}, {6, 6, 5});
        }
    }
    if (!bHome) return;

    const double FenceSide = Side * 89.0;
    const double FenceDepth = (Pattern % 2) ? 83.0 : 68.0;
    const FIntPoint Neighbor = Position + FIntPoint(Front.Y, -Front.X) * int32(Side);
    const FCityCell* NextLot = Grid.Find(Neighbor);
    const bool bSharedYard = NextLot && (NextLot->Use == ECityUse::Residential || NextLot->Use == ECityUse::VillageCottage);
    // One divider per shared boundary, with the front approach left open.
    if (bSharedYard && (Position.X > Neighbor.X || Position.Y > Neighbor.Y)) return;
    if (FMath::Max(-Bounds.Min.X, Bounds.Max.X) > 86.0) return;
    if (Era == ECityEra::Medieval)
    {
        for (double Y : {-22.0, 20.0, FenceDepth})
            Place(YardTimber, {FenceSide, Y, 12.0}, {6, 6, 24});
        for (double Z : {8.0, 17.0})
            Place(YardTimber, {FenceSide, (FenceDepth - 22.0) * .5, Z}, {3, FenceDepth + 23.0, 4});
    }
    else if (Era == ECityEra::Industrial)
    {
        Place(FootpathBrick, {FenceSide, 33, 6}, {8, 92, 12});
        for (double Y : {-13.0, 10.0, 33.0, 56.0, 79.0})
            Place(YardIron, {FenceSide, Y, 13}, {3, 3, 17});
        Place(YardIron, {FenceSide, 33, 20}, {3, 94, 3});
    }
    else
    {
        Place(Era == ECityEra::Modern ? YardStone : Paving, {FenceSide, 36, 4}, {10, 81, 8});
        for (double Y : {6.0, 21.0, 36.0, 51.0, 66.0})
            Place(GardenLeaf, {FenceSide, Y, 10}, {15, 19, 16});
    }
}

void ACityBoard::DrawBuilding(FIntPoint Position, const FCityCell& Cell)
{
    const FVector At = FCityGrid::Center(Position);
    const EBuildingStage Stage = Cell.BuildingStage();
    const bool bCivic = FCityGrid::CivicSpec(Cell.Use) != nullptr;
    const bool bDepot = FCityGrid::FreightModeFor(Cell.Use).IsSet();
    const bool bGarbage = Cell.WasteTotal() >= FCityGrid::WasteWarningThreshold;
    const bool bRetrofitting = Cell.RetrofitSeconds > 0.0f && !Cell.IsDisabled();
    const int32 Index = BuildingModelForLot(Grid, Position, Cell, Cell.Architecture);
    if (Cell.Damage > 0)
    {
        const EStyle DamageStyle = Cell.bFlooded ? Mud : Debris;
        Box(DamageStyle, At + FVector(0, 0, 1.7), {161, 152, 3.1});
        for (int32 Piece = 0; Piece < 7; ++Piece)
        {
            const FVector Corner((Piece * 59) % 146 - 73, (Piece * 47) % 154 - 77, 5.0 + Piece);
            Box(Piece % 3 == 0 ? SiteMarker : DamageStyle, At + Corner, {9.0 + Piece, 6.0 + Piece, 8.0 + Piece});
        }
    }
    if ((bCivic || bDepot || FCityGrid::IsZone(Cell.Use) || FCityGrid::IsTourismSite(Cell.Use)) && (Cell.NeedsPower() || !Cell.bWatered || bGarbage))
    {
        double Height = Stage == EBuildingStage::Foundation ? 40.0 : 95.0;
        if (Stage == EBuildingStage::Complete)
        {
            const UStaticMesh* Asset = BuildingMeshes[Index]->GetStaticMesh();
            Height = Asset ? Asset->GetBoundingBox().Max.Z + 27.0 : 140.0;
        }
        LotWarnings.Add({At + FVector(0, 0, Height), Cell.NeedsPower(), !Cell.bWatered, bGarbage});
    }
    if (Stage == EBuildingStage::Complete || Stage == EBuildingStage::Finishing)
    {
        if (Cell.Use == ECityUse::Shipyard && Stage == EBuildingStage::Complete) DrawHarbor(Position);
        const FIntPoint Frontage = LotFrontage(Grid, Position);
        const FRotator Facing = BuildingFacing(Frontage, Index);
        UInstancedStaticMeshComponent* Mesh = BuildingMeshes[Index];
        const double HeightScale = Cell.Damage >= 50 && !Cell.bRepairing ? .65 : 1.0;
        const FTransform Transform(Facing, At, FVector(1, 1, HeightScale));
        const bool bStyleable = FCityGrid::IsStyleableLot(Cell);
        const int32 Instance = Mesh->AddInstance(bStyleable && StylePreviewLots.Contains(Position)
            ? HideBuildingForStylePreview(Transform) : Transform);
        if (bStyleable) StylePreviewInstances.Add(Position, {Index, Instance, Transform});
        const bool bLightsOn = (Cell.bOccupied && !Cell.NeedsPower()) || Cell.IsCivicOnline() || Cell.IsDepotOnline()
            || Cell.IsTourismOnline() || (Cell.Use == ECityUse::Plant && Cell.bPowered)
            || (Cell.Use == ECityUse::Pump && Cell.bWatered) || (FCityGrid::IsVillageSite(Cell.Use) && Cell.bOccupied);
        if (bLightsOn)
        {
            const float Brightness = 0.72f + 0.07f * ((Position.X * 17 + Position.Y * 29) % 5);
            Mesh->SetCustomDataValue(Instance, 0, Brightness);
            if (Cell.Use == ECityUse::VillageHall || Cell.Use == ECityUse::VillageCottage || Cell.Use == ECityUse::VillageBakery
                || Cell.Use == ECityUse::VillageChurch || Cell.Use == ECityUse::VillageInfirmary)
            {
                const FRotator DoorFacing(0, FrontageYaw(Frontage), 0);
                const double Height = Cell.Use == ECityUse::VillageHall ? 66.0 : 44.0;
                PoweredLampHeads.Emplace(DoorFacing.RotateVector({0, .68, -.82}).Rotation(),
                    At + DoorFacing.RotateVector({32.0, 61.0, Height}));
            }
        }
        FIntPoint Road;
        if (Overlay == ECityOverlay::None && Stage == EBuildingStage::Complete && !Cell.bFlooded
            && !Cell.bRail && Grid.FindRoadAccess(Position, Road))
        {
            DrawFrontage(Position, Road, Index, Cell);
        }
        if (Stage == EBuildingStage::Complete && !bRetrofitting) return;
    }

    if (bRetrofitting && Stage == EBuildingStage::Complete)
    {
        const UStaticMesh* Asset = BuildingMeshes[Index]->GetStaticMesh();
        const double Height = Asset ? FMath::Clamp(double(Asset->GetBoundingBox().Max.Z), 70.0, 171.0) : 100.0;
        for (const double X : {-88.0, 88.0})
        {
            for (const double Y : {-74.0, 74.0}) Box(SiteMarker, At + FVector(X, Y, Height * .5), {5, 5, Height});
            for (const double Z : {.33, .65, .94}) Box(Framing, At + FVector(X, 0, Z * Height), {9, 153, 4});
        }
        return;
    }

    Box(Foundation, At + FVector(0, 0, 6), {156, 150, 12});
    for (const double X : {-69.0, 69.0})
    {
        for (const double Y : {-66.0, 66.0})
        {
            Box(SiteMarker, At + FVector(X, Y, 16), {7, 7, 15});
        }
    }
    if (Stage == EBuildingStage::Finishing)
    {
        const bool bApartments = Cell.Development == ECityDevelopment::Apartments;
        const double ScaffoldHeight = bApartments ? 156.0 : 75.0;
        for (const double X : {-87.0, 87.0})
        {
            for (const double Y : {-69.0, 0.0, 69.0})
            {
                Box(SiteMarker, At + FVector(X, Y, ScaffoldHeight / 2), {5, 5, ScaffoldHeight});
            }
            Box(Framing, At + FVector(X, 0, 28), {18, 146, 6});
            Box(Framing, At + FVector(X, 0, 58), {18, 146, 6});
            if (bApartments)
            {
                Box(Framing, At + FVector(X, 0, 97), {18, 146, 6});
                Box(Framing, At + FVector(X, 0, 133), {18, 146, 6});
            }
        }
        return;
    }
    if (Stage == EBuildingStage::Frame)
    {
        const double Eave = Cell.Development == ECityDevelopment::Apartments ? 146.0 : Cell.IsInformalHome() ? 50.0
            : Cell.Development != ECityDevelopment::Local ? 95.0
            : FCityGrid::IsUtilityBuilding(Cell.Use) || bCivic || bDepot ? 80.0 : Cell.Use == ECityUse::Commercial ? 66.0 : 51.0;
        for (const double Side : {-1.0, 1.0})
        {
            Box(Framing, At + FVector(0, Side * 51, Eave), {111, 7, 7});
            Box(Framing, At + FVector(Side * 52, 0, Eave), {7, 107, 7});
            for (const double Y : {-51.0, 51.0})
            {
                Box(Framing, At + FVector(Side * 52, Y, (Eave + 12) / 2), {7, 7, Eave - 12});
            }
            Box(SiteMarker, At + FVector(Side * 82, 0, 24), {5, 133, 4});
            if (Cell.Development == ECityDevelopment::Apartments)
            {
                Box(Framing, At + FVector(0, Side * 51, 60), {111, 7, 7});
                Box(Framing, At + FVector(0, Side * 51, 105), {111, 7, 7});
            }
        }
        Box(Foundation, At + FVector(0, 48, 30), {94, 8, 36});
        Box(Foundation, At + FVector(-48, 14, 24), {8, 61, 24});
    }
}

void ACityBoard::InstallPoweredGlass(UInstancedStaticMeshComponent& Mesh, UMaterialInterface& Parent, bool bStreetlamp)
{
    if (!Mesh.GetStaticMesh())
    {
        return;
    }
    const TArray<FStaticMaterial>& Slots = Mesh.GetStaticMesh()->GetStaticMaterials();
    for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
    {
        const UMaterialInterface* Original = Slots[Slot].MaterialInterface;
        const FName Name = Original ? Original->GetFName() : NAME_None;
        const bool bGlass = bStreetlamp ? Name == TEXT("MI_Limestone")
            : Name == TEXT("MI_CW_Glass") || Name == TEXT("MI_CW_GlassLight") || Name == TEXT("MI_CW_WaterGlass")
                || Name == TEXT("MI_CC_Glass") || Name == TEXT("MI_Ember") || Name == TEXT("MI_Glass");
        if (!bGlass)
        {
            continue;
        }
        FLinearColor Color;
        if (Original->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Color))
        {
            if (UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(Slot, &Parent))
            {
                Material->SetVectorParameterValue(TEXT("Color"), Color);
                Material->SetVectorParameterValue(TEXT("GlowTint"), bStreetlamp
                    ? FLinearColor(1.18f, 0.68f, 0.31f) : FLinearColor(1.0f, 0.49f, 0.19f));
                NightMaterials.Add(Material);
            }
        }
    }
}

void ACityBoard::SetNightLighting(float Blend)
{
    if ((NightLighting < 0.02f) != (Blend < 0.02f))
    {
        StreetLightingRefresh = 0.0f;
    }
    bEffectsDirty |= !FMath::IsNearlyEqual(NightLighting, Blend, .008f);
    NightLighting = Blend;
    for (UMaterialInstanceDynamic* Material : NightMaterials)
    {
        Material->SetScalarParameterValue(TEXT("NightGlow"), NightLighting * 1.95f);
    }
}

void ACityBoard::UpdateStreetLighting(float DeltaTime)
{
    if (PoweredLampHeads.IsEmpty() && StreetLights.IsEmpty())
    {
        return;
    }
    StreetLightingRefresh -= DeltaTime;
    if (StreetLightingRefresh > 0.0f)
    {
        return;
    }
    StreetLightingRefresh = 0.18f;

    TArray<FTransform> Nearby;
    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    if (Player && NightLighting >= 0.02f)
    {
        FVector Location;
        FRotator View;
        Player->GetPlayerViewPoint(Location, View);
        const FVector Forward = View.Vector();
        const FVector Focus = Location - Forward * (Location.Z / FMath::Min(Forward.Z, -0.1));
        Nearby.Reserve(PoweredLampHeads.Num());
        for (const FTransform& Head : PoweredLampHeads)
        {
            if (FVector::DistSquaredXY(Head.GetLocation(), Focus) < FMath::Square(9000.0))
            {
                Nearby.Add(Head);
            }
        }
        Nearby.Sort([&Focus](const FTransform& A, const FTransform& B)
        {
            return FVector::DistSquaredXY(A.GetLocation(), Focus) < FVector::DistSquaredXY(B.GetLocation(), Focus);
        });
    }

    const int32 Active = FMath::Min(Nearby.Num(), StreetLightLimit);
    while (StreetLights.Num() < Active)
    {
        USpotLightComponent* Light = NewObject<USpotLightComponent>(this);
        Light->SetupAttachment(GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCastShadows(false);
        Light->SetUseInverseSquaredFalloff(false);
        Light->SetLightFalloffExponent(3.8f);
        Light->SetAttenuationRadius(StreetLightRadius);
        Light->SetInnerConeAngle(25.0f);
        Light->SetOuterConeAngle(58.0f);
        Light->SetLightColor(FLinearColor(1.0f, 0.70f, 0.36f));
        Light->SetVisibility(false);
        Light->RegisterComponent();
        StreetLights.Add(Light);
    }
    for (int32 Index = 0; Index < StreetLights.Num(); ++Index)
    {
        USpotLightComponent* Light = StreetLights[Index];
        if (Index < Active)
        {
            Light->SetRelativeTransform(Nearby[Index]);
            Light->SetIntensity(6.8f * NightLighting);
        }
        Light->SetVisibility(Index < Active);
    }
}

void ACityBoard::DrawUtility(FIntPoint Position, const FCityCell& Cell, bool bWater)
{
    // Buried conduits have no physical mesh. These thin marks only appear in the utility overlay.
    const FVector At = FCityGrid::Center(Position) + FVector(0, 0, 11.0);
    const EStyle Wire = bWater ? (Cell.bWatered ? PipeLive : PipeIdle) : (Cell.bPowered ? LineLive : LineIdle);
    Box(Wire, At, {16, 16, 1.2});
    for (const FIntPoint Direction : FCityGrid::Directions)
    {
        const FCityCell* Neighbor = Grid.Find(Position + Direction);
        if (Neighbor && (bWater ? (Neighbor->bPipe || Neighbor->Use == ECityUse::Pump) : (Neighbor->bLine || Neighbor->Use == ECityUse::Plant)))
        {
            const FVector Along(Direction.X, Direction.Y, 0);
            Box(Wire, At + Along * 53,
                Direction.X != 0 ? FVector(94, 5, 1) : FVector(5, 94, 1));
        }
    }
}
