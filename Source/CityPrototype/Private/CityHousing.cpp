#include "CityGrid.h"

namespace
{
constexpr int32 EntryLevelRent = 3;
constexpr int32 BaseHouseholdIncome = 4;

int32 Distance(FIntPoint A, FIntPoint B)
{
    return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
}
}

int32 FCityCell::HouseholdCount() const
{
    if (Development == ECityDevelopment::Apartments) return 6;
    return Development == ECityDevelopment::Townhomes || Development == ECityDevelopment::BrickTerrace ? 3 : 1;
}

int32 FCityGrid::HousingShortageAt(FIntPoint Position) const
{
    const int32 District = LotDistrict(Position);
    return HousingDistricts.IsValidIndex(District) ? HousingDistricts[District].Waiting : 0;
}

void FCityGrid::RefreshHousing()
{
    Housing = {};
    HousingDistricts.Empty(DistrictCount);
    HousingDistricts.AddDefaulted(DistrictCount);

    const auto CountJobs = [&](TConstArrayView<FIntPoint> Sites)
    {
        for (FIntPoint Site : Sites)
        {
            const int32 District = LotDistrict(Site);
            if (!HousingDistricts.IsValidIndex(District)) continue;
            FDistrictHousing& Market = HousingDistricts[District];
            const int32 Jobs = Cells[Index(Site)].JobCapacity();
            Market.Target += Jobs;
            if (!Market.Workplace || Jobs > Cells[Index(*Market.Workplace)].JobCapacity()) Market.Workplace = Site;
        }
    };
    CountJobs(LocalFactories);
    CountJobs(LocalShops);
    CountJobs(LocalOffices);
    for (const auto& Commute : TransitCommutes)
    {
        const int32 WorkDistrict = LotDistrict(Commute.Value);
        if (WorkDistrict != LotDistrict(Commute.Key) && HousingDistricts.IsValidIndex(WorkDistrict))
        {
            // The household already has somewhere to live at the other end of the line.
            --HousingDistricts[WorkDistrict].Target;
        }
    }
    for (int32 District = 0; District < DistrictCount; ++District)
    {
        FDistrictHousing& Market = HousingDistricts[District];
        if (Market.Workplace)
        {
            Market.Target += 2 + FMath::Min(2, DistrictWages[District] / 18);
        }
    }

    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const FCityCell& Home = Cells[Tile];
        if (Home.Use != ECityUse::Residential) continue;
        const FIntPoint Position = PositionAt(Tile);
        const int32 District = LotDistrict(Position);
        if (!HousingDistricts.IsValidIndex(District)) continue;
        FDistrictHousing& Market = HousingDistricts[District];
        if (Home.IsInformalHome())
        {
            if (!Market.InformalSite) Market.InformalSite = Position;
            Housing.InformalHouseholds += Home.bOccupied;
        }
        else if (Home.HasServices())
        {
            if (Home.BuildingStage() == EBuildingStage::Complete) Market.Capacity += Home.HouseholdCount();
            else if (Home.bCanDevelop) Market.Pending += Home.HouseholdCount();
        }
    }

    int32 TotalRent = 0;
    int32 TotalIncome = 0;
    int32 HousedHouseholds = 0;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Home = Cells[Tile];
        if (Home.Use != ECityUse::Residential) continue;
        const int32 District = LotDistrict(PositionAt(Tile));
        if (!HousingDistricts.IsValidIndex(District)) continue;
        FDistrictHousing& Market = HousingDistricts[District];
        const int32 Units = Home.HouseholdCount();
        const bool bFormal = !Home.IsInformalHome();
        if (bFormal)
        {
            const int32 BaseRent = Home.Development == ECityDevelopment::Townhomes ? 3 : 2;
            const int32 LandPremium = FMath::Clamp(FMath::FloorToInt((Home.LandValue - 60.0f) / 18.0f), 0, 2);
            const int32 SupplyPremium = FMath::Clamp((Market.Target - Market.Capacity + 1) / 4, 0, 2);
            Home.Rent = FMath::Max(1, BaseRent + LandPremium + SupplyPremium - int32(Home.Development == ECityDevelopment::Apartments));
            if (Home.HasServices() && Home.BuildingStage() == EBuildingStage::Complete)
            {
                const bool bAffordable = Home.Rent <= EntryLevelRent;
                if (!Market.HousingSample || Home.Rent > Cells[Index(*Market.HousingSample)].Rent)
                {
                    Market.HousingSample = PositionAt(Tile);
                }
                Housing.FormalUnits += Units;
                if (bAffordable) Market.Affordable += Units;
                if (!Home.bOccupied)
                {
                    Housing.Vacancies += Units;
                    if (bAffordable) Housing.AffordableVacancies += Units;
                }
            }
        }
        if (Home.bOccupied)
        {
            Home.HouseholdIncome = BaseHouseholdIncome + Home.Wages / Units;
            if (bFormal)
            {
                TotalRent += Home.Rent * Units;
                TotalIncome += Home.HouseholdIncome * Units;
                HousedHouseholds += Units;
            }
            if (Home.IsRentBurdened()) Market.Burdened += Units;
        }
    }
    if (HousedHouseholds > 0)
    {
        Housing.AverageRent = FMath::RoundToInt(float(TotalRent) / HousedHouseholds);
        Housing.AverageIncome = FMath::RoundToInt(float(TotalIncome) / HousedHouseholds);
    }

    int32 WorstShortage = 0;
    for (FDistrictHousing& Market : HousingDistricts)
    {
        Market.Waiting = FMath::Max(0, Market.Target - Market.Affordable);
        Housing.Waiting += Market.Waiting;
        Housing.RentBurdened += Market.Burdened;
        if (Market.Waiting > WorstShortage)
        {
            WorstShortage = Market.Waiting;
            Housing.Focus = Market.InformalSite ? Market.InformalSite
                : Market.HousingSample ? Market.HousingSample : Market.Workplace;
        }
        else if (!Housing.Focus && Market.InformalSite)
        {
            Housing.Focus = Market.InformalSite;
        }
    }
}

bool FCityGrid::RedevelopHousing()
{
    if (Month < 3 || HousingDistricts.IsEmpty()) return false;
    TSet<int32> TownhomeDistricts;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        if (Cells[Tile].Development == ECityDevelopment::Townhomes) TownhomeDistricts.Add(LotDistrict(PositionAt(Tile)));
    }
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Home = Cells[Tile];
        if (Home.Use != ECityUse::Residential || !Home.bOccupied || !Home.HasServices()
            || Home.LandValue < 68.0f || Home.Happiness < 65.0f) continue;
        const FIntPoint Position = PositionAt(Tile);
        const int32 District = LotDistrict(Position);
        if (!HousingDistricts.IsValidIndex(District)) continue;
        FDistrictHousing& Market = HousingDistricts[District];
        const bool bNearTransit = HousingTransitStops.ContainsByPredicate([this, Position, District](FIntPoint Stop)
        {
            return RoadDistrict(Stop) == District && Distance(Stop, Position) <= 4;
        });
        if (Home.Development == ECityDevelopment::Townhomes && Month >= 4 && Market.Waiting >= 2
            && Market.Pending == 0 && DistrictHouseholds[District] >= 8 && (bNearTransit || Home.LandValue >= 74.0f))
        {
            Home.Development = ECityDevelopment::Apartments;
            Home.ConstructionSeconds = 0.0f;
            Market.Pending += Home.HouseholdCount();
            TownhomeDistricts.Add(District);
        }
        else if (Home.Development == ECityDevelopment::Local && !TownhomeDistricts.Contains(District)
            && DistrictHouseholds[District] >= 9)
        {
            Home.Development = ECityDevelopment::Townhomes;
            Home.ConstructionSeconds = 0.0f;
            Market.Pending += Home.HouseholdCount();
            TownhomeDistricts.Add(District);
        }
    }

    bool bSitesChanged = false;
    if (Month < 4) return bSitesChanged;
    for (int32 District = 0; District < DistrictCount; ++District)
    {
        const FDistrictHousing& Market = HousingDistricts[District];
        if (Market.InformalSite)
        {
            if (Market.Affordable > 0 && Market.Waiting == 0 && Market.Pending == 0)
            {
                FCityCell& Lot = Cells[Index(*Market.InformalSite)];
                if (Lot.BuildingStage() == EBuildingStage::Complete)
                {
                    Lot = {};
                    Lot.Landscaping = ECityLandscaping::Cleared;
                    bSitesChanged = true;
                }
            }
            continue;
        }
        if (Market.Waiting < 2 || Market.Capacity < 3 || Market.Pending > 0 || !Market.Workplace) continue;
        const FIntPoint Anchor = *Market.Workplace;
        TOptional<FIntPoint> Best;
        FIntPoint BestFrontage = {0, 1};
        int32 BestScore = MAX_int32;
        for (int32 Y = FMath::Max(0, Anchor.Y - 6); Y <= FMath::Min(Size - 1, Anchor.Y + 6); ++Y)
        {
            for (int32 X = FMath::Max(0, Anchor.X - 6); X <= FMath::Min(Size - 1, Anchor.X + 6); ++X)
            {
                const FIntPoint Position(X, Y);
                const FCityCell& Lot = Cells[Index(Position)];
                FIntPoint Road;
                const int32 Trip = Distance(Anchor, Position);
                if (Trip > 6 || Lot.Use != ECityUse::Empty || Lot.bPassengerStation || !CanApply(Position, ECityTool::Residential)
                    || !FindRoadAccess(Position, Road) || RoadDistrict(Road) != District) continue;
                const int32 Score = 4 * Trip + FMath::RoundToInt(Lot.LandValue / 8.0f);
                if (Score >= BestScore) continue;
                BestScore = Score;
                Best = Position;
                BestFrontage = Road - Position;
            }
        }
        if (Best)
        {
            FCityCell& Lot = Cells[Index(*Best)];
            Lot.Use = ECityUse::Residential;
            Lot.Development = ECityDevelopment::InformalHome;
            Lot.Landscaping = ECityLandscaping::Cleared;
            Lot.RoadFrontage = BestFrontage;
            Lot.ConstructionSeconds = 0.15f;
            bSitesChanged = true;
        }
    }
    return bSitesChanged;
}
