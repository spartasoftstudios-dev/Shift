#include "CityMobility.h"

#include "CityBoard.h"
#include "Algo/AnyOf.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace
{
constexpr double DoorTime = 0.52;
constexpr double MinimumDwell = 2.3;
constexpr double Reach = 840.0;

double WalkLength(const FCityStreetTrip& Trip)
{
    double Distance = 0.0;
    for (int32 Index = 1; Index < Trip.Points.Num(); ++Index)
    {
        Distance += FVector::Distance(Trip.Points[Index].Position, Trip.Points[Index - 1].Position);
    }
    return Distance;
}

bool SharesTrack(TConstArrayView<FIntPoint> A, TConstArrayView<FIntPoint> B)
{
    return !A.IsEmpty() && !B.IsEmpty() && Algo::AnyOf(A, [B](FIntPoint Tile) { return B.Contains(Tile); });
}
}

void ACityMobility::RefreshTransit()
{
    const FCityGrid& Grid = Board->GetGrid();
    TArray<FTransitService> Previous = MoveTemp(TransitServices);
    TransitServices.Reset();
    for (const FCityTransitLine& Line : Grid.GetTransitLines())
    {
        FTransitService Service;
        if (!FCityTransitPlan::Build(Grid, Line, Service.Plan)) continue;
        const int32 Existing = Previous.IndexOfByPredicate([&](const FTransitService& Old) { return Service.Plan.SameInfrastructure(Old.Plan); });
        if (Existing != INDEX_NONE)
        {
            Service = MoveTemp(Previous[Existing]);
            Service.Riders.RemoveAll([&](const FTransitRider& Rider)
            {
                const auto LinksOpen = [&Grid](const FCityStreetTrip& Trip)
                {
                    return !Algo::AnyOf(Trip.RoadMasks, [&Grid](const auto& Segment)
                    {
                        const FCityCell* Road = Grid.Find(Segment.Key);
                        return !Road || Road->Use != ECityUse::Road;
                    });
                };
                FIntPoint AccessRoad;
                const FCityStreetTrip& Exit = Rider.Stage == ERiderStage::Exit ? Rider.Walking.Trip : Rider.ExitTrip;
                return !FCityStreets::FindFrontage(Grid, Exit.ToLot, AccessRoad) || !LinksOpen(Exit)
                    || (Rider.Stage == ERiderStage::Approach && (!LinksOpen(Rider.Walking.Trip)
                        || !FCityStreets::FindFrontage(Grid, Rider.Walking.Trip.FromLot, AccessRoad)));
            });
        }
        else if (Line.bRail)
        {
            Service.Dwell = -0.55;
        }
        TransitServices.Add(MoveTemp(Service));
    }
    TransitVisuals[2]->ClearInstances();
    TransitVisuals[3]->ClearInstances();
    for (int32 Index = 0; Index < FCityStreets::TileCount; ++Index)
    {
        const FIntPoint Tile = FCityStreets::TilePosition(Index);
        const FCityCell& Cell = *Grid.Find(Tile);
        FCityTransitStop Stop;
        if (Cell.bBusStop && FCityTransitPlan::DescribeStop(Grid, Tile, false, Stop)) TransitVisuals[2]->AddInstance(Stop.Shelter);
        if (Cell.bPassengerStation && FCityTransitPlan::DescribeStop(Grid, Tile, true, Stop)) TransitVisuals[3]->AddInstance(Stop.Shelter);
    }
}

FCityTransitStats ACityMobility::GetTransitStats() const
{
    FCityTransitStats Stats = TransitTotals;
    for (const FTransitService& Service : TransitServices)
    {
        if (Service.Plan.Line.bRail) ++Stats.RailLines;
        else ++Stats.BusLines;
        for (const FTransitRider& Rider : Service.Riders)
        {
            if (Rider.Stage == ERiderStage::Wait || Rider.Stage == ERiderStage::Board) ++Stats.Waiting;
            if (Rider.Stage == ERiderStage::Ride) ++Stats.Onboard;
        }
    }
    return Stats;
}

void ACityMobility::GetTransitPlans(TArray<const FCityTransitPlan*>& Plans) const
{
    Plans.Reset();
    for (const FTransitService& Service : TransitServices) Plans.Add(&Service.Plan);
}

bool ACityMobility::TryBookTransit(FIntPoint From, FIntPoint To)
{
    const FCityGrid& Grid = Board->GetGrid();
    const int32 Direct = FMath::Abs(From.X - To.X) + FMath::Abs(From.Y - To.Y);
    if (!Grid.IsTransitOpen() || Direct < 3 || TransitServices.IsEmpty()) return false;
    FTransitService* Best = nullptr;
    FTransitRider Rider;
    double BestScore = MAX_dbl;
    for (FTransitService& Service : TransitServices)
    {
        for (int32 Stop = 0; Stop < 2; ++Stop)
        {
            const FCityTransitStop& Origin = Service.Plan.Stops[Stop];
            const FCityTransitStop& Destination = Service.Plan.Stops[1 - Stop];
            if (FVector::DistSquaredXY(FCityGrid::Center(From), Origin.QueuePosition) > FMath::Square(Reach)
                || FVector::DistSquaredXY(FCityGrid::Center(To), Destination.QueuePosition) > FMath::Square(Reach)
                || Service.Plan.Paths[Stop].Length() > (Direct + 7) * FCityGrid::TileSize) continue;

            int32 Reserved = 0;
            for (const FTransitRider& Other : Service.Riders)
            {
                if (Other.Origin == Stop && Other.Stage < ERiderStage::Alight) ++Reserved;
            }
            if (Reserved >= Service.Capacity()) continue;

            FCityStreetTrip Access, Exit;
            if (!FCityStreets::BuildStopWalk(Grid, From, Origin.Road, Origin.Side, true, Access)
                || !FCityStreets::BuildStopWalk(Grid, To, Destination.Road, Destination.Side, false, Exit)) continue;
            const double AccessLength = WalkLength(Access);
            const double ExitLength = WalkLength(Exit);
            if (AccessLength > Reach || ExitLength > Reach
                || AccessLength + ExitLength > Direct * FCityGrid::TileSize * 0.95) continue;
            const double Score = AccessLength + ExitLength + Service.Plan.Paths[Stop].Length() * (Service.Plan.Line.bRail ? 0.28 : 0.48)
                + Reserved * 25.0;
            if (Score >= BestScore) continue;
            const FRotator Along = Origin.Shelter.Rotator();
            Rider.Queue = Origin.QueuePosition + Along.Vector() * ((Reserved % 5 - 2) * 10.0)
                + FVector(0, 0, 1);
            Access.Points.Add({Rider.Queue});
            Rider.Walking.Trip = MoveTemp(Access);
            Rider.Walking.Motion = {Rider.Walking.Trip.Points[0].Position,
                (Rider.Walking.Trip.Points[1].Position - Rider.Walking.Trip.Points[0].Position).GetSafeNormal(), 1};
            Rider.Walking.Speed = 70.0;
            Rider.Walking.Variant = Reserved % 2;
            Rider.ExitTrip = MoveTemp(Exit);
            Rider.Origin = Stop;
            BestScore = Score;
            Best = &Service;
        }
    }
    if (!Best) return false;
    Best->Riders.Add(MoveTemp(Rider));
    return true;
}

void ACityMobility::WalkTransitRider(FTraveler& Walker, float Seconds, double SignalTime)
{
    const FStep Next = Walker.Ahead(Walker.Speed * Seconds, true);
    const FIntPoint CurrentTile = FCityGrid::CellAt(Walker.Motion.At);
    const FIntPoint NextTile = FCityGrid::CellAt(Next.At);
    const FCityGrid& Grid = Board->GetGrid();
    if (NextTile != CurrentTile && RailBlocksRoad(NextTile)) return;
    if (Walker.IsAtCrosswalkEntrance())
    {
        const FCityCell* Cell = Grid.Find(CurrentTile);
        if (Cell && Cell->bTrafficSignal && !FCityStreets::SignalTiming(CurrentTile, SignalTime).AllowsWalking()) return;
        const FVector End = Walker.Trip.Points[Walker.Motion.NextPoint].Position;
        if (Drivers.ContainsByPredicate([&](const FTraveler& Driver)
            { return FMath::PointDistToSegment(Driver.Motion.At, Walker.Motion.At, End) < 33.0; })) return;
    }
    Walker.Stride += FVector::Distance(Walker.Motion.At, Next.At);
    Walker.Motion = Next;
}

bool ACityMobility::PassengerUsesTracks(TConstArrayView<FIntPoint> Tiles, const FTransitService* Ignore) const
{
    return !Tiles.IsEmpty() && TransitServices.ContainsByPredicate([&](const FTransitService& Train)
    {
        return &Train != Ignore && Train.bMoving && Train.Plan.Line.bRail && SharesTrack(Tiles, Train.Plan.Paths[Train.Stop].TrackTiles);
    });
}

bool ACityMobility::PassengerBlocksRoad(FIntPoint Tile) const
{
    return TransitServices.ContainsByPredicate([Tile](const FTransitService& Train)
    {
        if (!Train.bMoving || !Train.Plan.Line.bRail) return false;
        const FCityFreightPath& Path = Train.Plan.Paths[Train.Stop];
        for (double Offset = -83.0; Offset <= 117.0; Offset += 25.0)
        {
            const double At = FMath::Clamp(Train.Distance + Offset, 0.0, Path.Length());
            if (FCityGrid::CellAt(Path.Pose(At).GetLocation()) == Tile) return true;
        }
        return false;
    });
}

bool ACityMobility::RoadUsersInCrossing(FIntPoint Tile) const
{
    const FCityCell* Cell = Board->GetGrid().Find(Tile);
    if (!Cell || !Cell->bRail || Cell->Use != ECityUse::Road) return false;
    const auto IsHere = [Tile](const FTraveler& Traveler) { return FCityGrid::CellAt(Traveler.Motion.At) == Tile; };
    if (Drivers.ContainsByPredicate(IsHere) || Walkers.ContainsByPredicate(IsHere)) return true;
    return TransitServices.ContainsByPredicate([&](const FTransitService& Service)
    {
        if (!Service.Plan.Line.bRail && FCityGrid::CellAt(Service.Pose().GetLocation()) == Tile) return true;
        return Service.Riders.ContainsByPredicate([&](const FTransitRider& Rider)
        {
            return (Rider.Stage == ERiderStage::Approach || Rider.Stage == ERiderStage::Exit) && IsHere(Rider.Walking);
        });
    });
}

bool ACityMobility::BusBlocksRoad(FVector Position, FVector Heading, double LookAhead, const FTransitService* Ignore) const
{
    return TransitServices.ContainsByPredicate([&](const FTransitService& Service)
    {
        if (&Service == Ignore || Service.Plan.Line.bRail) return false;
        if (!Board->GetGrid().IsTransitOpen() && !Service.bMoving && Service.Riders.IsEmpty()) return false;
        const FTransform Pose = Service.Pose();
        const FVector Offset = Pose.GetLocation() - Position;
        const double Ahead = FVector::DotProduct(Offset, Heading);
        return Ahead > 0.8 && Ahead < LookAhead
            && (Offset - Ahead * Heading).SizeSquared() < FMath::Square(26.0)
            && FVector::DotProduct(Heading, Pose.GetRotation().GetForwardVector()) > 0.35;
    });
}

void ACityMobility::AdvanceTransit(float Seconds, double SignalTime)
{
    const FCityGrid& Grid = Board->GetGrid();
    for (FTransitService& Service : TransitServices)
    {
        const bool bRail = Service.Plan.Line.bRail;
        const FCityFreightPath& Path = Service.Plan.Paths[Service.Stop];
        const auto SetDoorWalk = [&](FTransitRider& Rider, bool bBoarding)
        {
            const FVector Start = bBoarding ? Rider.Queue : Service.Plan.Door[Service.Stop];
            const FVector End = bBoarding ? Service.Plan.Door[Service.Stop] : Service.Plan.Stops[Service.Stop].QueuePosition;
            Rider.Walking.Motion = {Start, (End - Start).GetSafeNormal(), 1};
            Rider.Walking.Trip.Points = {{Start}, {End}};
            Rider.StepTime = 0.0;
        };
        if (Service.bMoving)
        {
            const double Advance = bRail ? 255.0 : 110.0 * Grid.GetDrivingSpeedFactor();
            const double Next = FMath::Min(Path.Length(), Service.Distance + Seconds * Advance);
            const FTransform Pose = Service.Pose();
            const FTransform Target = Path.Pose(Next);
            const FIntPoint CurrentTile = FCityGrid::CellAt(Pose.GetLocation());
            const FIntPoint NextTile = FCityGrid::CellAt(Target.GetLocation());
            bool bBlocked = false;
            if (bRail)
            {
                bBlocked = RoadUsersInCrossing(FCityGrid::CellAt(Path.Pose(FMath::Min(Next + 77.0, Path.Length())).GetLocation()));
            }
            else
            {
                const FVector Heading = Pose.GetRotation().GetForwardVector();
                const FCityCell* Cell = Grid.Find(NextTile);
                bBlocked = BusBlocksRoad(Pose.GetLocation(), Heading, 82.0, &Service)
                    || (NextTile != CurrentTile && Cell && ((Cell->bRail && RailBlocksRoad(NextTile))
                        || (Cell->bTrafficSignal && !CanEnterSignal(NextTile, NextTile.X != CurrentTile.X, SignalTime))));
                bBlocked |= Drivers.ContainsByPredicate([&](const FTraveler& Driver)
                {
                    const FVector Offset = Driver.Motion.At - Pose.GetLocation();
                    const double Ahead = FVector::DotProduct(Offset, Heading);
                    return Ahead >= 0.0 && Ahead < 68.0 && FVector::DotProduct(Driver.Motion.Heading, Heading) > 0.5
                        && (Offset - Ahead * Heading).SizeSquared() < FMath::Square(22.0);
                });
                const FVector Ahead = Path.Pose(FMath::Min(Next + 46.0, Path.Length())).GetLocation();
                const auto Crossing = [&](const FTraveler& Walker)
                {
                    return Walker.IsCrossing() && FMath::PointDistToSegment(Walker.Motion.At, Pose.GetLocation(), Ahead) < 19.0;
                };
                bBlocked |= Walkers.ContainsByPredicate(Crossing) || Service.Riders.ContainsByPredicate([&](const FTransitRider& Rider)
                {
                    return (Rider.Stage == ERiderStage::Approach || Rider.Stage == ERiderStage::Exit) && Crossing(Rider.Walking);
                });
                if (FCityGrid::Contains(CurrentTile))
                {
                    FRoadSample& Sample = RoadSamples[FCityStreets::TileIndex(CurrentTile)];
                    Sample.VehicleSeconds += Seconds;
                    if (bBlocked) Sample.StoppedSeconds += Seconds;
                }
            }
            if (!bBlocked) Service.Distance = Next;
            if (Service.Distance >= Path.Length())
            {
                Service.bMoving = false;
                Service.Stop = 1 - Service.Stop;
                Service.Distance = Service.Dwell = 0.0;
                for (FTransitRider& Rider : Service.Riders)
                {
                    if (Rider.Stage != ERiderStage::Ride) continue;
                    Rider.Stage = ERiderStage::Alight;
                    SetDoorWalk(Rider, false);
                }
            }
        }
        if (!Service.bMoving) Service.Dwell += Seconds;

        bool bDoorBusy = false;
        for (FTransitRider& Rider : Service.Riders)
        {
            if (Rider.Stage == ERiderStage::Approach || Rider.Stage == ERiderStage::Exit)
            {
                WalkTransitRider(Rider.Walking, Seconds, SignalTime);
                if (Rider.Stage == ERiderStage::Approach && Rider.Walking.Motion.NextPoint >= Rider.Walking.Trip.Points.Num())
                {
                    Rider.Stage = ERiderStage::Wait;
                }
            }
            if (Rider.Stage == ERiderStage::Board || Rider.Stage == ERiderStage::Alight)
            {
                Rider.StepTime = FMath::Min(DoorTime, Rider.StepTime + Seconds);
                const FVector Start = Rider.Walking.Trip.Points[0].Position;
                const FVector End = Rider.Walking.Trip.Points[1].Position;
                Rider.Walking.Motion.At = FMath::Lerp(Start, End, Rider.StepTime / DoorTime);
                Rider.Walking.Stride += FVector::Distance(Start, End) * Seconds / DoorTime;
                if (Rider.StepTime < DoorTime)
                {
                    bDoorBusy = true;
                    continue;
                }
                if (Rider.Stage == ERiderStage::Board)
                {
                    Rider.Stage = ERiderStage::Ride;
                    ++TransitTotals.Boarded;
                }
                else
                {
                    Rider.Stage = ERiderStage::Exit;
                    if (bRail) ++TransitTotals.RailTrips;
                    else ++TransitTotals.BusTrips;
                    const FVector Exit = Rider.Walking.Motion.At;
                    Rider.Walking.Trip = MoveTemp(Rider.ExitTrip);
                    Rider.Walking.Trip.Points.Insert({Exit}, 0);
                    Rider.Walking.Motion.NextPoint = 1;
                }
            }
        }
        Service.Riders.RemoveAll([](const FTransitRider& Rider)
        {
            return Rider.Stage == ERiderStage::Exit && Rider.Walking.Motion.NextPoint >= Rider.Walking.Trip.Points.Num();
        });
        if (Service.bMoving || bDoorBusy) continue;
        if (Service.Dwell >= 0.65)
        {
            if (FTransitRider* Boarder = Service.Riders.FindByPredicate([&](const FTransitRider& Rider)
                { return Rider.Origin == Service.Stop && Rider.Stage == ERiderStage::Wait; }))
            {
                Boarder->Stage = ERiderStage::Board;
                SetDoorWalk(*Boarder, true);
                continue;
            }
        }
        if (Service.Dwell < MinimumDwell) continue;
        const bool bMayLeave = Service.Riders.ContainsByPredicate([&](const FTransitRider& Rider)
        {
            return Rider.Stage == ERiderStage::Ride || (Rider.Origin != Service.Stop && Rider.Stage == ERiderStage::Wait);
        });
        if (!bMayLeave && (!Grid.IsTransitOpen() || Service.Dwell < 7.0)) continue;
        if (bRail)
        {
            const TArray<FIntPoint>& Track = Service.Plan.Paths[Service.Stop].TrackTiles;
            if ((RegionalFreight[0] && SharesTrack(Track, RegionalFreight[0]->Path.TrackTiles))
                || PassengerUsesTracks(Track, &Service)) continue;
        }
        Service.bMoving = true;
        Service.Distance = 0.0;
    }
}

void ACityMobility::DrawTransit()
{
    TArray<FTransform> Models[2];
    for (const FTransitService& Service : TransitServices)
    {
        if (!Service.Plan.Line.bRail && Board && Board->GetGrid().GetEra()==ECityEra::Industrial) continue;
        Models[Service.Plan.Line.bRail ? 1 : 0].Add(Service.Pose());
    }
    for (int32 Mode = 0; Mode < 2; ++Mode)
    {
        UInstancedStaticMeshComponent& Mesh = *TransitVisuals[Mode];
        if (Mesh.GetInstanceCount() != Models[Mode].Num())
        {
            Mesh.ClearInstances();
            Mesh.AddInstances(Models[Mode], false, false, false);
        }
        else if (!Models[Mode].IsEmpty())
        {
            Mesh.BatchUpdateInstancesTransforms(0, Models[Mode], false, true, false);
        }
    }
}
