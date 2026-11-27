#include "CityFreightRoutes.h"

#include "Algo/Reverse.h"
#include "CityGrid.h"
#include "CityStreets.h"

namespace
{
FVector Along(FIntPoint Offset)
{
    return FVector(Offset.X, Offset.Y, 0);
}

bool HasRail(const FCityGrid& Grid, FIntPoint Tile)
{
    const FCityCell* Cell = Grid.Find(Tile);
    return Cell && Cell->bRail;
}

bool FindRailRoute(const FCityGrid& Grid, FIntPoint Terminal, TOptional<FIntPoint> Destination, TArray<FIntPoint>& Route)
{
    TArray<int32> Parents;
    Parents.Init(INDEX_NONE, FCityStreets::TileCount);
    TArray<FIntPoint> Queue;
    for (FIntPoint Direction : FCityGrid::Directions)
    {
        const FIntPoint Start = Terminal + Direction;
        if (HasRail(Grid, Start))
        {
            const int32 Index = FCityStreets::TileIndex(Start);
            Parents[Index] = Index;
            Queue.Add(Start);
        }
    }
    for (int32 Head = 0; Head < Queue.Num(); ++Head)
    {
        const FIntPoint Tile = Queue[Head];
        if (Destination ? Tile == *Destination : FCityGrid::IsBorder(Tile))
        {
            for (int32 Index = FCityStreets::TileIndex(Tile); ; Index = Parents[Index])
            {
                Route.Add(FCityStreets::TilePosition(Index));
                if (Parents[Index] == Index) break;
            }
            return true;
        }
        for (FIntPoint Direction : FCityGrid::Directions)
        {
            const FIntPoint Next = Tile + Direction;
            if (!HasRail(Grid, Next)) continue;
            const int32 Index = FCityStreets::TileIndex(Next);
            if (Parents[Index] != INDEX_NONE) continue;
            Parents[Index] = FCityStreets::TileIndex(Tile);
            Queue.Add(Next);
        }
    }
    return false;
}
}

void FCityFreightPath::Measure()
{
    Distances.Reset(Points.Num());
    double Distance = 0;
    for (int32 Index = 0; Index < Points.Num(); ++Index)
    {
        if (Index > 0) Distance += FVector::Distance(Points[Index - 1], Points[Index]);
        Distances.Add(Distance);
    }
}

FTransform FCityFreightPath::Pose(double Distance) const
{
    if (Points.Num() < 2) return FTransform::Identity;
    int32 First = 0;
    int32 Last = Distances.Num() - 1;
    while (Last - First > 1)
    {
        const int32 Middle = (First + Last) / 2;
        if (Distances[Middle] <= Distance) First = Middle;
        else Last = Middle;
    }
    const FVector Direction = (Points[Last] - Points[First]).GetSafeNormal();
    return FTransform(Direction.Rotation(), Points[First] + Direction * (Distance - Distances[First]));
}

double FCityFreightRoutes::RiverBank(double BlenderY)
{
    return -74.5 + 2.4 * FMath::Sin(.071 * BlenderY) + .7 * FMath::Sin(.183 * BlenderY + 1.0);
}

bool FCityFreightRoutes::CanBerth(FIntPoint Port)
{
    return FCityGrid::Contains(Port) && Port.X == 0;
}

FVector FCityFreightRoutes::Berth(FIntPoint Port)
{
    const double WorldY = FCityGrid::Center(Port).Y;
    return FVector((RiverBank(-WorldY / 100.0) - 4.7) * 100.0, WorldY, RiverHeight);
}

uint8 FCityFreightRoutes::RailMask(const FCityGrid& Grid, FIntPoint Track)
{
    uint8 Mask = 0;
    for (int32 Side = 0; Side < UE_ARRAY_COUNT(FCityGrid::Directions); ++Side)
    {
        if (HasRail(Grid, Track + FCityGrid::Directions[Side])) Mask |= 1u << Side;
    }
    return Mask;
}

bool FCityFreightRoutes::FindRailGate(const FCityGrid& Grid, FIntPoint Terminal, FIntPoint& Gate)
{
    TArray<FIntPoint> Route;
    if (!FindRailRoute(Grid, Terminal, {}, Route)) return false;
    Gate = Route[0];
    return true;
}

void FCityFreightRoutes::RoundRailTurn(FVector Center, FVector Incoming, FVector Outgoing, TArray<FVector>& Points)
{
    if (Incoming.Equals(Outgoing))
    {
        Points.Add(Center);
        return;
    }
    const FVector Entry = Center - Incoming * 61.0;
    const FVector Exit = Center + Outgoing * 61.0;
    for (int32 Step = 0; Step <= 5; ++Step)
    {
        const double T = Step / 5.0;
        Points.Add(FMath::Lerp(FMath::Lerp(Entry, Center, T), FMath::Lerp(Center, Exit, T), T));
    }
}

bool FCityFreightRoutes::Build(const FCityGrid& Grid, const FCityFreightOrder& Order, FCityFreightPath& Path)
{
    Path = {};
    if (!Grid.IsFreightRouteConnected(Order.Route)) return false;
    if (Order.Route.Mode == ECityFreightMode::Rail)
    {
        TArray<FIntPoint> Route;
        if (!FindRailRoute(Grid, Order.Route.Depot, Order.Route.Gate, Route)) return false;
        Path.TrackTiles = Route;
        const FIntPoint Gate = Route[0];
        const FVector Outward = Along(FCityStreets::BorderOutward(Gate, RailMask(Grid, Gate)));
        const FVector GateCenter = FCityGrid::Center(Gate) + FVector(0, 0, RailHeight);
        Path.Points.Add(GateCenter + Outward * 320.0);
        for (int32 Index = 0; Index < Route.Num(); ++Index)
        {
            const FIntPoint Tile = Route[Index];
            const FVector Center = FCityGrid::Center(Tile) + FVector(0, 0, RailHeight);
            if (Index + 1 == Route.Num())
            {
                Path.Points.Add(Center);
                break;
            }
            const FVector Incoming = Index == 0 ? -Outward : Along(Tile - Route[Index - 1]);
            RoundRailTurn(Center, Incoming, Along(Route[Index + 1] - Tile), Path.Points);
        }
    }
    else if (Order.Route.Mode == ECityFreightMode::River)
    {
        const FVector Dock = Berth(Order.Route.Depot);
        for (int32 Step = 0; Step <= 12; ++Step)
        {
            const double T = Step / 12.0;
            const double Y = Dock.Y - 1750.0 * (1.0 - T);
            const double Approach = 580.0 * (1.0 - FMath::SmoothStep(0.08, 0.96, T));
            Path.Points.Emplace((RiverBank(-Y / 100.0) - 4.7) * 100.0 - Approach, Y, RiverHeight);
        }
    }
    else
    {
        return false;
    }
    if (!Order.bInbound) Algo::Reverse(Path.Points);
    Path.Measure();
    return Path.Length() > 0.0;
}
