#include "CityTransit.h"

#include "Algo/Reverse.h"

namespace
{
FVector Flat(FIntPoint Direction)
{
    return {static_cast<double>(Direction.X), static_cast<double>(Direction.Y), 0.0};
}

bool FindRailLink(const FCityGrid& Grid, FIntPoint From, FIntPoint To, TArray<FIntPoint>& Waypoints)
{
    TArray<int32> Parent;
    Parent.Init(INDEX_NONE, FCityStreets::TileCount);
    TArray<FIntPoint> Search{From};
    Parent[FCityStreets::TileIndex(From)] = FCityStreets::TileIndex(From);
    for (int32 Head = 0; Head < Search.Num(); ++Head)
    {
        const FIntPoint Tile = Search[Head];
        if (Tile == To)
        {
            for (int32 Node = FCityStreets::TileIndex(To); ; Node = Parent[Node])
            {
                Waypoints.Add(FCityStreets::TilePosition(Node));
                if (Parent[Node] == Node) break;
            }
            Algo::Reverse(Waypoints);
            return true;
        }
        for (FIntPoint Side : FCityGrid::Directions)
        {
            const FIntPoint Next = Tile + Side;
            const FCityCell* Cell = Grid.Find(Next);
            if (!Cell || !Cell->bRail) continue;
            const int32 Index = FCityStreets::TileIndex(Next);
            if (Parent[Index] != INDEX_NONE) continue;
            Parent[Index] = FCityStreets::TileIndex(Tile);
            Search.Add(Next);
        }
    }
    return false;
}

void AddRailPoints(const TArray<FIntPoint>& Tiles, FCityFreightPath& Path)
{
    Path.TrackTiles = Tiles;
    for (int32 Index = 0; Index < Tiles.Num(); ++Index)
    {
        const FVector Position = FCityGrid::Center(Tiles[Index]) + FVector(0, 0, FCityFreightRoutes::RailHeight);
        if (Index == 0 || Index == Tiles.Num() - 1) Path.Points.Add(Position);
        else FCityFreightRoutes::RoundRailTurn(Position, Flat(Tiles[Index] - Tiles[Index - 1]), Flat(Tiles[Index + 1] - Tiles[Index]), Path.Points);
    }
}
}

bool FCityGrid::HasTransitStop(FIntPoint Tile, bool bRail) const
{
    const FCityCell* Cell = Find(Tile);
    return Cell && (bRail ? Cell->bPassengerStation : Cell->bBusStop);
}

bool FCityGrid::HasConnectedBusRoad(FIntPoint Tile) const
{
    const FCityCell* Cell = Find(Tile);
    return Cell && Cell->Use == ECityUse::Road && !Cell->bRail && RoadConnections(Tile) != 0;
}

TOptional<FIntPoint> FCityGrid::BusStopPlacementAt(FIntPoint Tile) const
{
    const FCityCell* Cell = Find(Tile);
    if (!Cell || Cell->bRail) return {};
    if (Cell->Use == ECityUse::Road)
    {
        if (!Cell->bBusStop && HasConnectedBusRoad(Tile)) return Tile;
        return {};
    }
    if (Cell->Use != ECityUse::Empty) return {};

    TOptional<FIntPoint> NearestRoad;
    for (const FIntPoint Direction : Directions)
    {
        const FIntPoint Neighbor = Tile + Direction;
        if (!HasConnectedBusRoad(Neighbor) || HasTransitStop(Neighbor, false)) continue;
        FIntPoint Road, Side;
        if (FindTransitCurb(Neighbor, false, Road, Side) && Road + Side == Tile) return Road;
        if (!NearestRoad) NearestRoad = Neighbor;
    }
    return NearestRoad;
}

bool FCityGrid::FindTransitCurb(FIntPoint Tile, bool bRail, FIntPoint& Road, FIntPoint& Side) const
{
    const FCityCell* Cell = Find(Tile);
    if (!Cell) return false;
    if (bRail)
    {
        if (!Cell->bRail || !FindRoadAccess(Tile, Road)) return false;
        Side = Tile - Road;
        return true;
    }
    if (Cell->Use != ECityUse::Road) return false;
    Road = Tile;
    const uint8 Mask = RoadConnections(Road);
    const int32 X = ((Mask & 1) != 0) + ((Mask & 4) != 0);
    const int32 Y = ((Mask & 2) != 0) + ((Mask & 8) != 0);
    Side = X >= Y ? FIntPoint(0, 1) : FIntPoint(1, 0);
    return true;
}

bool FCityGrid::ToggleTransitLine(const FCityTransitLine& Line)
{
    if (TransitLines.RemoveSingle(Line) > 0)
    {
        RefreshDemandAndBudget();
        return true;
    }
    FCityTransitPlan Plan;
    const auto SharesStop = [&](const FCityTransitLine& Other)
    {
        return Other.bRail == Line.bRail && (Other.Start == Line.Start || Other.End == Line.Start || Other.Start == Line.End || Other.End == Line.End);
    };
    if (TransitLines.Num() >= MaxTransitLines || TransitLines.ContainsByPredicate(SharesStop)
        || !FCityTransitPlan::Build(*this, Line, Plan)) return false;
    TransitLines.Add(Line);
    RefreshDemandAndBudget();
    return true;
}

void FCityGrid::SetTransitOpen(bool bOpen)
{
    if (bTransitOpen == bOpen) return;
    bTransitOpen = bOpen;
    RefreshDemandAndBudget();
}

bool FCityTransitPlan::DescribeStop(const FCityGrid& Grid, FIntPoint Tile, bool bRail, FCityTransitStop& Out, bool bPreview)
{
    if ((!bPreview && !Grid.HasTransitStop(Tile, bRail)) || !Grid.FindTransitCurb(Tile, bRail, Out.Road, Out.Side)) return false;
    Out.Tile = Tile;
    const FVector Across = Flat(Out.Side);
    const FVector Center = FCityGrid::Center(Tile);
    const FVector Facing(-Across.Y, Across.X, 0);
    const FVector Shelter = Center + Across * (bRail ? -69.0 : BusPadOffset) + FVector(0, 0, bRail ? 6.0 : 9.0);
    Out.Shelter = FTransform((bRail ? Facing : -Facing).Rotation(), Shelter,
        FVector(1.0, bRail ? 1.0 : BusShelterDepthScale, 1.0));
    Out.QueuePosition = Center + Across * (bRail ? -91.0 : 81.0) + FVector(0, 0, 11.0);
    return true;
}

bool FCityTransitPlan::Build(const FCityGrid& Grid, const FCityTransitLine& Line, FCityTransitPlan& Out)
{
    if (Line.Start == Line.End) return false;
    Out = {};
    Out.Line = Line;
    if (!DescribeStop(Grid, Line.Start, Line.bRail, Out.Stops[0]) || !DescribeStop(Grid, Line.End, Line.bRail, Out.Stops[1])) return false;
    for (int32 Direction = 0; Direction < 2; ++Direction)
    {
        FCityFreightPath& Path = Out.Paths[Direction];
        const FIntPoint From = Out.Stops[Direction].Tile;
        const FIntPoint To = Out.Stops[1 - Direction].Tile;
        if (Line.bRail)
        {
            TArray<FIntPoint> Tiles;
            if (!FindRailLink(Grid, From, To, Tiles) || Tiles.Num() < 2) return false;
            AddRailPoints(Tiles, Path);
        }
        else
        {
            FCityStreetTrip Trip;
            if (!FCityStreets::BuildBusLink(Grid, From, To, Trip)) return false;
            for (const FCityStreetPoint& Point : Trip.Points) Path.Points.Add(Point.Position);
            for (const auto& Road : Trip.RoadMasks) Out.RoadMasks.AddUnique(Road);
        }
        Path.Measure();
        const double Length = Path.Length();
        if (Length <= 0.0) return false;
        const FVector First = Path.Points[0];
        const FVector Last = Path.Points.Last();
        const FVector FirstCurb = Flat(Out.Stops[Direction].Side);
        const FVector LastCurb = Flat(Out.Stops[1 - Direction].Side);
        // Pull the shuttle to the curb or turnout so a stop dwell leaves the main approach open.
        const double VehicleOffset = Line.bRail ? -39.0 : BusBayOffset;
        const double Height = Line.bRail ? FCityFreightRoutes::RailHeight : FCityStreets::RoadHeight;
        const FVector StartBay = FCityGrid::Center(From) + FirstCurb * VehicleOffset + FVector(0, 0, Height);
        const FVector EndBay = FCityGrid::Center(To) + LastCurb * VehicleOffset + FVector(0, 0, Height);
        const double Merge = FMath::Min(96.0, Length * 0.23);
        const FVector Join = Path.Pose(Merge).GetLocation();
        const FVector Leave = Path.Pose(Length - Merge).GetLocation();
        Path.Points.Insert(Join + (StartBay - First) * 0.55, 1);
        Path.Points.Insert(Leave + (EndBay - Last) * 0.55, Path.Points.Num() - 1);
        Path.Points[0] = StartBay;
        Path.Points.Last() = EndBay;
        if (!Line.bRail)
        {
            const auto AlongCurb = [](FVector Curb, FVector Travel)
            {
                const FVector Along(-Curb.Y, Curb.X, 0);
                return FVector::DotProduct(Along, Travel) < 0.0 ? -Along : Along;
            };
            const FVector Depart = AlongCurb(FirstCurb, Join - First);
            const FVector Arrive = AlongCurb(LastCurb, Last - Leave);
            const double Straight = FMath::Min(32.0, Merge * .40);
            Path.Points.Insert(StartBay + Depart * Straight, 1);
            Path.Points.Insert(EndBay - Arrive * Straight, Path.Points.Num() - 1);
        }
        Path.Measure();
        Out.Parked[Direction] = Path.Pose(0.0);
        const FVector Facing = Out.Parked[Direction].GetRotation().GetForwardVector();
        Out.Door[Direction] = StartBay + Facing * (Line.bRail ? 29.0 : 23.0) + FirstCurb * (Line.bRail ? -23.0 : 19.0)
            + FVector(0, 0, 9.0);
    }
    return true;
}

bool FCityTransitPlan::SameInfrastructure(const FCityTransitPlan& Other) const
{
    return Line.Start == Other.Line.Start && Line.End == Other.Line.End && Line.bRail == Other.Line.bRail
        && Stops[0].Road == Other.Stops[0].Road && Stops[0].Side == Other.Stops[0].Side
        && Stops[1].Road == Other.Stops[1].Road && Stops[1].Side == Other.Stops[1].Side
        && RoadMasks == Other.RoadMasks && Paths[0].TrackTiles == Other.Paths[0].TrackTiles;
}
