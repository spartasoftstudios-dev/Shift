#include "CityGrid.h"

namespace
{
int32 TouristDistance(FIntPoint A, FIntPoint B)
{
    return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
}
}

bool FCityCell::IsTourismOnline() const
{
    return FCityGrid::IsTourismSite(Use) && HasServices() && BuildingStage() == EBuildingStage::Complete;
}

bool FCityGrid::FindVisitorGateway(FIntPoint Venue, FIntPoint& Gate) const
{
    const FCityCell* Site = Find(Venue);
    const int32 District = LotDistrict(Venue);
    if (!Site || Site->Use != ECityUse::MarketGrounds || !Site->IsTourismOnline() || District == INDEX_NONE) return false;
    int32 Nearest = MAX_int32;
    for (int32 Along = 0; Along < Size; ++Along)
    {
        const FIntPoint Border[] = {{0, Along}, {Size - 1, Along}, {Along, 0}, {Along, Size - 1}};
        for (FIntPoint Edge : Border)
        {
            const int32 Distance = TouristDistance(Edge, Venue);
            if (Distance < Nearest && RoadDistrict(Edge) == District)
            {
                Nearest = Distance;
                Gate = Edge;
            }
        }
    }
    return Nearest != MAX_int32;
}

bool FCityGrid::CanScheduleWeekend(FIntPoint Venue) const
{
    FIntPoint Gate;
    return MarketWeekend.Month == 0 && Month < MAX_int32 && Cash >= WeekendCost && FindVisitorGateway(Venue, Gate);
}

bool FCityGrid::ScheduleWeekend(FIntPoint Venue, bool bStartNow)
{
    if (!CanScheduleWeekend(Venue)) return false;
    MarketWeekend.Month = bStartNow ? Month : Month + 1;
    MarketWeekend.Venue = Venue;
    const int32 District = LotDistrict(Venue);
    int32 Nearest = 7;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Cell = Cells[Tile];
        Cell.VisitorSales = 0;
        if (Cell.Use != ECityUse::Hotel || !Cell.IsTourismOnline()) continue;
        const FIntPoint Site = PositionAt(Tile);
        const int32 Distance = TouristDistance(Venue, Site);
        if (Distance < Nearest && LotDistrict(Site) == District)
        {
            Nearest = Distance;
            MarketWeekend.Hotel = Site;
        }
    }
    FillTourismReport(BudgetForecast);
    PublishNews(ECityNewsKind::Resolution, TEXT("Riverfront market weekend booked"),
        FString::Printf(TEXT("Month %d. The city has committed $%d for the weekend."), MarketWeekend.Month, WeekendCost));
    return true;
}

bool FCityGrid::QuoteVisitor(FCityVisitor& Visit) const
{
    if (MarketWeekend.Month != Month || GetMonthProgress() >= .58f || MarketWeekend.Visitors >= WeekendLimit) return false;
    int32 ArrivalsDue = 0;
    for (const auto& Booking : ActiveVisitors) ArrivalsDue += Booking.Value.Stop == ECityVisitorStop::Market;
    if (MarketWeekend.Visitors + ArrivalsDue >= WeekendLimit) return false;
    FIntPoint Gate;
    if (!FindVisitorGateway(MarketWeekend.Venue, Gate)) return false;
    Visit = {Gate, MarketWeekend.Venue, 0, ECityVisitorStop::Market, false};
    return true;
}

void FCityGrid::DispatchVisitor(FCityVisitor& Visit)
{
    Visit.Id = ++NextVisitorId;
    ActiveVisitors.Add(Visit.Id, Visit);
}

bool FCityGrid::CompleteVisitorLeg(const FCityVisitor& Visit, FCityVisitor& NextLeg)
{
    const FCityVisitor* Booking = ActiveVisitors.Find(Visit.Id);
    if (!Booking || MarketWeekend.Month != Month || Booking->Stop != Visit.Stop || Booking->To != Visit.To || !Contains(Visit.To)) return false;
    ActiveVisitors.Remove(Visit.Id);
    const FCityCell* Venue = Find(MarketWeekend.Venue);
    if (!Venue || Venue->Use != ECityUse::MarketGrounds || !Venue->IsTourismOnline()) return false;

    FCityCell& Destination = Cells[Index(Visit.To)];
    NextLeg = Visit;
    NextLeg.From = Visit.To;
    if (Visit.Stop == ECityVisitorStop::Market)
    {
        ++MarketWeekend.Visitors;
        NextLeg.bOvernight = MarketWeekend.Visitors % 2 == 1;
        int32 Nearest = 7;
        const int32 District = LotDistrict(Visit.To);
        for (FIntPoint Shop : LocalShops)
        {
            const FCityCell& Stock = Cells[Index(Shop)];
            const int32 Distance = TouristDistance(Shop, Visit.To);
            if (Distance < Nearest && Stock.bOccupied && Stock.Workers > 0 && Stock.GoodsStock > 0 && LotDistrict(Shop) == District)
            {
                Nearest = Distance;
                NextLeg.To = Shop;
                NextLeg.Stop = ECityVisitorStop::Shop;
            }
        }
    }
    else if (Visit.Stop == ECityVisitorStop::Shop && Destination.Use == ECityUse::Commercial
        && Destination.bOccupied && Destination.Workers > 0 && Destination.GoodsStock > 0)
    {
        --Destination.GoodsStock;
        ++Destination.VisitorSales;
        ++MarketWeekend.Purchases;
    }
    else if (Visit.Stop == ECityVisitorStop::Hotel && Destination.Use == ECityUse::Hotel
        && Destination.IsTourismOnline() && MarketWeekend.Stays < HotelRooms)
    {
        ++MarketWeekend.Stays;
    }
    FillTourismReport(BudgetForecast);

    if (Visit.Stop == ECityVisitorStop::Market && NextLeg.Stop == ECityVisitorStop::Shop)
    {
        ActiveVisitors.Add(Visit.Id, NextLeg);
        return true;
    }
    const FCityCell* Hotel = Find(MarketWeekend.Hotel);
    if (Visit.Stop != ECityVisitorStop::Hotel && NextLeg.bOvernight && MarketWeekend.Stays < HotelRooms
        && Hotel && Hotel->Use == ECityUse::Hotel && Hotel->IsTourismOnline() && LotDistrict(Visit.To) == LotDistrict(MarketWeekend.Hotel))
    {
        NextLeg.To = MarketWeekend.Hotel;
        NextLeg.Stop = ECityVisitorStop::Hotel;
        ActiveVisitors.Add(Visit.Id, NextLeg);
        return true;
    }
    return false;
}

void FCityGrid::FillTourismReport(FCityMonthlyReport& Report) const
{
    const bool bThisMonth = MarketWeekend.Month == Month;
    Report.MarketCost = bThisMonth ? WeekendCost : 0;
    Report.MarketVisitors = bThisMonth ? MarketWeekend.Visitors : 0;
    Report.VisitorPurchases = bThisMonth ? MarketWeekend.Purchases : 0;
    Report.HotelStays = bThisMonth ? MarketWeekend.Stays : 0;
    Report.MarketFees = Report.MarketVisitors * MarketFeePerGuest;
    Report.VisitorTaxes = Report.VisitorPurchases + Report.HotelStays * HotelTaxPerGuest;
}
