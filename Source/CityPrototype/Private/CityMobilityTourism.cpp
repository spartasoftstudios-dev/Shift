#include "CityMobility.h"
#include "CityBoard.h"

int32 ACityMobility::NumVisitorCars() const
{
    int32 Count = 0;
    for (const FTraveler& Driver : Drivers) Count += Driver.Visitor.IsSet();
    return Count;
}

int32 ACityMobility::NumVisitorWalkers() const
{
    int32 Count = 0;
    for (const FTraveler& Walker : Walkers) Count += Walker.Visitor.IsSet();
    return Count;
}

void ACityMobility::TryDepartVisitor()
{
    const FCityGrid& Grid = Board->GetGrid();
    FCityVisitor Visit;
    if (!Grid.QuoteVisitor(Visit)) return;
    FTraveler Car;
    if (!FCityStreets::BuildVisitorArrival(Grid, Visit.From, Visit.To, Car.Trip, RoadStopFractions)) return;
    const FVector At = Car.Trip.Points[0].Position;
    if (Drivers.ContainsByPredicate([At](const FTraveler& Other)
        { return FVector::DistSquaredXY(At, Other.Motion.At) < FMath::Square(59.0); })) return;
    Board->DispatchVisitor(Visit);
    Car.Motion = {At, (Car.Trip.Points[1].Position - At).GetSafeNormal(), 1};
    Car.Variant = 2;
    Car.Speed = 156.0;
    Car.Visitor = Visit;
    Drivers.Add(MoveTemp(Car));
}

void ACityMobility::FinishVisitorLeg(const FCityVisitor& Visit)
{
    FCityVisitor Next;
    if (Board->CompleteVisitorLeg(Visit, Next)) VisitorTransfers.Add(Next);
}

void ACityMobility::LaunchVisitorWalks()
{
    for (const FCityVisitor& Visit : VisitorTransfers)
    {
        FTraveler Walker;
        if (!FCityStreets::BuildTrip(Board->GetGrid(), Visit.From, Visit.To, true, Walker.Trip) || Walker.Trip.Points.Num() < 2)
        {
            Board->CancelVisitor(Visit);
            continue;
        }
        const FVector At = Walker.Trip.Points[0].Position;
        Walker.Motion = {At, (Walker.Trip.Points[1].Position - At).GetSafeNormal(), 1};
        Walker.Speed = 76.0;
        Walker.Variant = 1;
        Walker.Visitor = Visit;
        Walkers.Add(MoveTemp(Walker));
    }
    VisitorTransfers.Reset();
}
