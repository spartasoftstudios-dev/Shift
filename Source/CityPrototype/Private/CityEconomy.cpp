#include "CityGrid.h"
#include "CityTransit.h"

namespace
{
constexpr int32 LocalCommute = 6;
constexpr int32 StopWalk = 3;

int32 TileDistance(FIntPoint From, FIntPoint To)
{
    return FMath::Abs(From.X - To.X) + FMath::Abs(From.Y - To.Y);
}
}

int32 FCityCell::GoodsCapacity() const
{
    if (IsOffice()) return 0;
    if (Development == ECityDevelopment::Brickworks) return 36;
    if (Use == ECityUse::Industrial) return Development == ECityDevelopment::MillbankFoods ? 40 : 18;
    if (Use == ECityUse::Commercial) return Development == ECityDevelopment::AlderBasket ? 28 : 12;
    return 0;
}

int32 FCityCell::JobCapacity() const
{
    if (IsOffice()) return OfficeJobCapacity;
    if (Development == ECityDevelopment::Brickworks) return 5;
    if (Use == ECityUse::Industrial) return Development == ECityDevelopment::MillbankFoods ? 4 : 2;
    if (Use == ECityUse::Commercial) return Development == ECityDevelopment::AlderBasket ? 2 : 1;
    return 0;
}

int32 FCityCell::WagePerWorker() const
{
    if (IsOffice()) return 9;
    return Use == ECityUse::Industrial ? 8 : 6;
}

int32 FCityGrid::LotDistrict(FIntPoint Position) const
{
    FIntPoint Road;
    return FindRoadAccess(Position, Road) ? RoadDistrict(Road) : INDEX_NONE;
}

void FCityGrid::RefreshWorkforce()
{
    struct FApplicant
    {
        int32 Tile;
        int32 Distance;
        bool bByTransit;
    };
    struct FWorkplace
    {
        int32 Tile;
        TArray<FApplicant> Applicants;
    };
    struct FHiringLink
    {
        FIntPoint Stop[2];
        int32 District[2];
    };

    Employment = {};
    Employment.Workforce = OccupiedHomes + GetVillageHouseholds();
    DistrictWages.Init(0, DistrictCount);
    TransitCommutes.Reset();
    HousingTransitStops.Reset();
    TArray<FHiringLink> Links;
    if (bTransitOpen && OccupiedHomes > 0)
    {
        for (const FCityTransitLine& Line : TransitLines)
        {
            FCityTransitPlan Plan;
            if (!FCityTransitPlan::Build(*this, Line, Plan)) continue;
            HousingTransitStops.AddUnique(Plan.Stops[0].Road);
            HousingTransitStops.AddUnique(Plan.Stops[1].Road);
            Links.Add({{Plan.Stops[0].Road, Plan.Stops[1].Road},
                {RoadDistrict(Plan.Stops[0].Road), RoadDistrict(Plan.Stops[1].Road)}});
        }
    }
    TArray<FWorkplace> Workplaces;
    const auto AddWorkplaces = [&](TConstArrayView<FIntPoint> Lots)
    {
        for (FIntPoint Lot : Lots)
        {
            const int32 District = LotDistrict(Lot);
            const int32 WorkTile = Index(Lot);
            const bool bHistoricShop = Cells[WorkTile].bHistoricShop;
            Employment.Jobs += Cells[WorkTile].JobCapacity();
            const auto AddApplicants = [&](TArray<FApplicant>& Applicants, FIntPoint Origin, int32 Radius,
                int32 HomeDistrict, int32 DistanceToStop, bool bByTransit)
            {
                for (int32 Y = FMath::Max(0, Origin.Y - Radius); Y <= FMath::Min(Size - 1, Origin.Y + Radius); ++Y)
                {
                    for (int32 X = FMath::Max(0, Origin.X - Radius); X <= FMath::Min(Size - 1, Origin.X + Radius); ++X)
                    {
                        const FIntPoint Home(X, Y);
                        const FCityCell& Cell = Cells[Index(Home)];
                        if (!Cell.bOccupied || (Cell.Use != ECityUse::Residential && !(bHistoricShop && Cell.Use == ECityUse::VillageCottage))) continue;
                        if (PacesGrowth() && Cell.SettlingSeconds < MoveInDelay(Home) + JobSearchDelay) continue;
                        const int32 Distance = TileDistance(Home, Origin);
                        if (Distance <= Radius && LotDistrict(Home) == HomeDistrict)
                        {
                            Applicants.Add({Index(Home), Distance + DistanceToStop, bByTransit});
                        }
                    }
                }
            };
            FWorkplace& Work = Workplaces.AddDefaulted_GetRef();
            Work.Tile = WorkTile;
            AddApplicants(Work.Applicants, Lot, LocalCommute, District, 0, false);
            for (const FHiringLink& Link : Links)
            {
                for (int32 Stop = 0; Stop < 2; ++Stop)
                {
                    const int32 WalkToWork = TileDistance(Lot, Link.Stop[Stop]);
                    if (District == Link.District[Stop] && WalkToWork <= StopWalk)
                    {
                        AddApplicants(Work.Applicants, Link.Stop[1 - Stop], StopWalk, Link.District[1 - Stop],
                            LocalCommute + 1 + WalkToWork, true);
                    }
                }
            }
            Work.Applicants.Sort([](const FApplicant& A, const FApplicant& B)
            {
                return A.Distance == B.Distance ? A.Tile < B.Tile : A.Distance < B.Distance;
            });
        }
    };
    AddWorkplaces(LocalFactories);
    AddWorkplaces(LocalShops);
    AddWorkplaces(LocalOffices);

    // Keep a whole factory or shop from claiming every worker before its neighbors can open.
    for (int32 Shift = 0; Shift < FCityCell::OfficeJobCapacity && Employment.Filled < Employment.Workforce; ++Shift)
    {
        const int32 FilledBefore = Employment.Filled;
        for (const FWorkplace& Work : Workplaces)
        {
            FCityCell& Business = Cells[Work.Tile];
            const int32 Openings = PacesGrowth() ? FMath::Min(Business.JobCapacity(), int32(Business.SettlingSeconds / HireInterval))
                : Business.JobCapacity();
            if (Business.Workers >= Openings) continue;
            const FApplicant* Applicant = Work.Applicants.FindByPredicate([this](const FApplicant& Candidate)
            {
                const FCityCell& Home = Cells[Candidate.Tile];
                return Home.Workers < Home.Residents();
            });
            if (!Applicant) continue;
            FCityCell& Home = Cells[Applicant->Tile];
            const int32 Pay = Business.WagePerWorker();
            ++Home.Workers;
            Home.Wages += Pay;
            ++Business.Workers;
            Business.Wages += Pay;
            ++Employment.Filled;
            if (Applicant->bByTransit)
            {
                ++Employment.ReachedByTransit;
                TransitCommutes.Emplace(PositionAt(Applicant->Tile), PositionAt(Work.Tile));
            }
            Employment.MonthlyWages += Pay;
            DistrictWages[LotDistrict(PositionAt(Applicant->Tile))] += Pay;
        }
        if (Employment.Filled == FilledBefore) break;
    }
}

void FCityGrid::ManufactureGoods()
{
    for (const FIntPoint Position : LocalFactories)
    {
        FCityCell& Factory = Cells[Index(Position)];
        const int32 District = LotDistrict(Position);
        Factory.LastGoodsMoved = 0;
        if (Factory.Workers == 0) continue;

        const bool bMillbank = Factory.Development == ECityDevelopment::MillbankFoods;
        const bool bBrickworks = Factory.Development == ECityDevelopment::Brickworks;
        const int32 Batch = Factory.Workers * (bBrickworks ? 7 : 6);
        const int32 LocalSpace = Factory.GoodsCapacity() - Factory.GoodsStock;
        const bool bFreight = FreightDistricts.Contains(District);
        const int32 ExportSpace = bFreight ? FMath::Max(0, GetFreightStorage(false) - Trade.Goods) : 0;
        const int32 MaterialUse = bFreight ? FMath::Min3(2, Trade.Materials, FMath::Max(0, ExportSpace + LocalSpace - Batch) / 2) : 0;
        const int32 Output = Batch + 2 * MaterialUse;
        const int32 Exported = FMath::Min3(ExportSpace, Output, bBrickworks ? 24 : bMillbank ? 12 : 8);
        const int32 Shelved = FMath::Min(LocalSpace, Output - Exported);
        Trade.Materials -= MaterialUse;
        Trade.Goods += Exported;
        Factory.GoodsStock += Shelved;
        Factory.LastGoodsMoved = Exported + Shelved;
    }

    // Households have a small baseline allowance. Wages support additional purchases.
    TArray<int32> ShopsPerDistrict;
    ShopsPerDistrict.Init(0, DistrictCount);
    TArray<int32> Spending;
    Spending.SetNum(DistrictCount);
    for (int32 Index = 0; Index < DistrictCount; ++Index)
    {
        const int32 Homes = DistrictHouseholds[Index];
        Spending[Index] = FMath::Min(Homes * 2, (Homes + 1) / 2 + DistrictWages[Index] / 3);
        Spending[Index] = FMath::Max(0, Spending[Index] - HousingDistricts[Index].Burdened / 2);
    }
    for (const FIntPoint Position : LocalShops)
    {
        const int32 District = LotDistrict(Position);
        if (Cells[Index(Position)].Workers > 0 && ShopsPerDistrict.IsValidIndex(District)) ++ShopsPerDistrict[District];
    }
    TMap<FIntPoint, int32> OfficeCustomers;
    for (const FIntPoint Office : LocalOffices)
    {
        const int32 Customers = (Cells[Index(Office)].Workers + 1) / 2;
        if (Customers == 0) continue;
        const int32 District = LotDistrict(Office);
        TOptional<FIntPoint> NearestShop;
        int32 NearestDistance = 4;
        for (const FIntPoint Shop : LocalShops)
        {
            const FCityCell& Retail = Cells[Index(Shop)];
            const int32 Distance = TileDistance(Office, Shop);
            if (Distance < NearestDistance && Retail.Workers > 0 && Retail.GoodsStock > 0 && LotDistrict(Shop) == District)
            {
                NearestShop = Shop;
                NearestDistance = Distance;
            }
        }
        if (NearestShop) OfficeCustomers.FindOrAdd(*NearestShop) += Customers;
    }
    for (const FIntPoint Position : LocalShops)
    {
        FCityCell& Shop = Cells[Index(Position)];
        const int32 District = LotDistrict(Position);
        Shop.LastGoodsMoved = 0;
        if (Shop.Workers == 0 || !ShopsPerDistrict.IsValidIndex(District)) continue;
        const int32 Traffic = FMath::DivideAndRoundUp(Spending[District], ShopsPerDistrict[District]--);
        const int32 Sales = FMath::Min3(Shop.GoodsStock, Traffic + OfficeCustomers.FindRef(Position), 12 * Shop.Workers);
        Spending[District] -= FMath::Min(Sales, Traffic);
        Shop.GoodsStock -= Sales;
        Shop.LastGoodsMoved = Sales;
    }
}

bool FCityGrid::QuoteLocalDelivery(FCityLocalDelivery& Delivery) const
{
    if (LocalDeliveries.Num() >= 4) return false;
    int32 LowestFill = MAX_int32;
    for (const FIntPoint Position : LocalShops)
    {
        const FCityCell& Shop = Cells[Index(Position)];
        const int32 Space = Shop.GoodsCapacity() - Shop.GoodsStock;
        if (Space < 3 || Shop.Workers == 0) continue;
        const int32 Fill = 100 * Shop.GoodsStock / Shop.GoodsCapacity();
        if (Fill >= LowestFill || LocalDeliveries.ContainsByPredicate([Position](const FCityLocalDelivery& Order)
            { return Order.Shop == Position; })) continue;
        const int32 District = LotDistrict(Position);
        if (District == INDEX_NONE) continue;
        int32 Nearest = MAX_int32;
        for (const FIntPoint Source : LocalFactories)
        {
            const FCityCell& Factory = Cells[Index(Source)];
            const int32 Distance = FMath::Abs(Source.X - Position.X) + FMath::Abs(Source.Y - Position.Y);
            if (Factory.GoodsStock == 0 || Distance >= Nearest || LotDistrict(Source) != District
                || LocalDeliveries.ContainsByPredicate([Source](const FCityLocalDelivery& Order) { return Order.Factory == Source; })) continue;
            const int32 VanCapacity = Factory.Development == ECityDevelopment::MillbankFoods ? 8 : 5;
            LowestFill = Fill;
            Nearest = Distance;
            Delivery = {Source, Position, FMath::Min3(Space, Factory.GoodsStock, VanCapacity), 0};
        }
    }
    return LowestFill != MAX_int32;
}

void FCityGrid::DispatchLocalDelivery(FCityLocalDelivery& Delivery)
{
    Delivery.Id = ++NextLocalDeliveryId;
    LocalDeliveries.Add(Delivery);
}

void FCityGrid::ResolveLocalDelivery(const FCityLocalDelivery& Delivery, bool bArrived)
{
    const int32 Active = LocalDeliveries.IndexOfByPredicate([&Delivery](const FCityLocalDelivery& Order)
        { return Order.Id == Delivery.Id; });
    if (Active == INDEX_NONE) return;
    const FCityLocalDelivery Order = LocalDeliveries[Active];
    LocalDeliveries.RemoveAtSwap(Active);
    if (!bArrived) return;
    FCityCell& Factory = Cells[Index(Order.Factory)];
    FCityCell& Shop = Cells[Index(Order.Shop)];
    const int32 District = LotDistrict(Order.Factory);
    if (!Factory.bOccupied || !Shop.bOccupied || Factory.Use != ECityUse::Industrial || Shop.Use != ECityUse::Commercial
        || District == INDEX_NONE || District != LotDistrict(Order.Shop)) return;

    const int32 Units = FMath::Min3(Order.Goods, Factory.GoodsStock, Shop.GoodsCapacity() - Shop.GoodsStock);
    Factory.GoodsStock -= Units;
    Shop.GoodsStock += Units;
}

void FCityGrid::RedevelopLots()
{
    if (Month < 3) return;

    const auto ImproveBusiness = [this](TConstArrayView<FIntPoint> Sites, ECityDevelopment Brand, int32 RequiredHomes, int32 TradedUnits, int32 MinSeparation)
    {
        TArray<FIntPoint> Established;
        for (const FIntPoint Position : Sites)
        {
            if (Cells[Index(Position)].Development == Brand) Established.Add(Position);
        }
        for (const FIntPoint Position : Sites)
        {
            FCityCell& Cell = Cells[Index(Position)];
            const int32 District = LotDistrict(Position);
            if (Cell.Development != ECityDevelopment::Local || Cell.Workers == 0 || !DistrictHouseholds.IsValidIndex(District)
                || DistrictHouseholds[District] < RequiredHomes || Cell.LastGoodsMoved < TradedUnits
                || Established.ContainsByPredicate([Position, MinSeparation](FIntPoint Branch)
                    { return TileDistance(Position, Branch) < MinSeparation; })
                || LocalDeliveries.ContainsByPredicate([Position](const FCityLocalDelivery& Order)
                    { return Order.Shop == Position || Order.Factory == Position; })) continue;
            Cell.Development = Brand;
            Cell.ConstructionSeconds = 0.0f;
            Established.Add(Position);
        }
    };
    ImproveBusiness(LocalShops, ECityDevelopment::AlderBasket, 7, 6, 8);
    ImproveBusiness(LocalFactories, ECityDevelopment::MillbankFoods, 9, 12, 12);

}

