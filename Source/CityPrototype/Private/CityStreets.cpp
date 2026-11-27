#include "CityStreets.h"
#include "Algo/Reverse.h"

namespace
{
constexpr int32 CornersPerTile = 4;

bool IsRoad(const FCityGrid& Grid, FIntPoint Tile)
{
    const FCityCell* Cell = Grid.Find(Tile);
    return Cell && Cell->Use == ECityUse::Road;
}

bool CanVisit(const FCityCell* Cell)
{
    return Cell && (Cell->bOccupied || Cell->IsTourismOnline());
}

FVector VectorFor(FIntPoint Direction)
{
    return FVector(Direction.X, Direction.Y, 0);
}

FVector LaneRight(FVector Heading)
{
    return FVector(-Heading.Y, Heading.X, 0) * FCityStreets::LaneOffset;
}

void RememberRoad(const FCityGrid& Grid, FCityStreetTrip& Trip, FIntPoint Tile)
{
    Trip.RoadMasks.AddUnique({Tile, FCityStreets::RoadMask(Grid, Tile)});
}

TArray<int32> Unwind(const TArray<int32>& Previous, int32 Last)
{
    TArray<int32> Route;
    for (int32 Node = Last; ; Node = Previous[Node])
    {
        Route.Add(Node);
        if (Previous[Node] == Node)
        {
            break;
        }
    }
    Algo::Reverse(Route);
    return Route;
}

bool Drive(const FCityGrid& Grid, FIntPoint From, FIntPoint To, FCityStreetTrip& Trip, TConstArrayView<float> StopFractions)
{
    if (From == To)
    {
        return false;
    }
    struct FRouteEntry
    {
        int32 Tile;
        int32 Cost;
        int32 Order;

        bool operator<(const FRouteEntry& Other) const
        {
            return Cost != Other.Cost ? Cost < Other.Cost : Order < Other.Order;
        }
    };
    TArray<int32> Previous, Costs;
    Previous.Init(INDEX_NONE, FCityStreets::TileCount);
    Costs.Init(MAX_int32, FCityStreets::TileCount);
    const int32 Start = FCityStreets::TileIndex(From);
    const int32 Finish = FCityStreets::TileIndex(To);
    int32 Order = 0;
    TArray<FRouteEntry> Queue{{Start, 0, Order++}};
    Previous[Start] = Start;
    Costs[Start] = 0;
    while (!Queue.IsEmpty())
    {
        FRouteEntry Entry;
        Queue.HeapPop(Entry, EAllowShrinking::No);
        if (Entry.Cost != Costs[Entry.Tile])
        {
            continue;
        }
        if (Entry.Tile == Finish)
        {
            break;
        }
        const FIntPoint Tile = FCityStreets::TilePosition(Entry.Tile);
        const uint8 Mask = FCityStreets::RoadMask(Grid, Tile);
        for (int32 Side = 0; Side < 4; ++Side)
        {
            if (Mask & (1 << Side))
            {
                const int32 Neighbor = FCityStreets::TileIndex(Tile + FCityGrid::Directions[Side]);
                const float Delay = StopFractions.IsValidIndex(Neighbor) ? FMath::Clamp(StopFractions[Neighbor], 0.0f, 1.0f) : 0.0f;
                const int32 Cost = Entry.Cost + 100 + FMath::RoundToInt(300.0f * Delay);
                if (Cost < Costs[Neighbor])
                {
                    Previous[Neighbor] = Entry.Tile;
                    Costs[Neighbor] = Cost;
                    Queue.HeapPush(FRouteEntry{Neighbor, Cost, Order++});
                }
            }
        }
    }
    if (Previous[Finish] == INDEX_NONE)
    {
        return false;
    }

    const TArray<int32> Route = Unwind(Previous, Finish);
    for (int32 Index = 0; Index < Route.Num(); ++Index)
    {
        const FIntPoint Tile = FCityStreets::TilePosition(Route[Index]);
        const FVector Center = FCityGrid::Center(Tile) + FVector(0, 0, FCityStreets::RoadHeight);
        RememberRoad(Grid, Trip, Tile);
        if (Index == 0 || Index == Route.Num() - 1)
        {
            const bool bFirst = Index == 0;
            const FIntPoint Neighbor = FCityStreets::TilePosition(Route[bFirst ? Index + 1 : Index - 1]);
            const FVector Heading = VectorFor(bFirst ? Neighbor - Tile : Tile - Neighbor);
            Trip.Points.Add({Center + LaneRight(Heading)});
            continue;
        }

        const FVector Incoming = VectorFor(Tile - FCityStreets::TilePosition(Route[Index - 1]));
        const FVector Outgoing = VectorFor(FCityStreets::TilePosition(Route[Index + 1]) - Tile);
        if (Incoming == Outgoing)
        {
            Trip.Points.Add({Center + LaneRight(Outgoing)});
            continue;
        }

        constexpr double BendRadius = 48.0;
        const FVector Entry = Center - Incoming * BendRadius + LaneRight(Incoming);
        const FVector Control = Center + LaneRight(Incoming) + LaneRight(Outgoing);
        const FVector Exit = Center + Outgoing * BendRadius + LaneRight(Outgoing);
        for (int32 Step = 0; Step <= 6; ++Step)
        {
            const double T = Step / 6.0;
            Trip.Points.Add({FMath::Lerp(FMath::Lerp(Entry, Control, T), FMath::Lerp(Control, Exit, T), T)});
        }
    }
    return true;
}

FVector WalkCorner(FIntPoint Tile, int32 Corner)
{
    const double X = (Corner & 1) ? FCityStreets::WalkOffset : -FCityStreets::WalkOffset;
    const double Y = (Corner & 2) ? FCityStreets::WalkOffset : -FCityStreets::WalkOffset;
    return FCityGrid::Center(Tile) + FVector(X, Y, FCityStreets::WalkHeight);
}

bool Faces(int32 Corner, FIntPoint Direction)
{
    if (Direction.X != 0)
    {
        return ((Corner & 1) != 0) == (Direction.X > 0);
    }
    return ((Corner & 2) != 0) == (Direction.Y > 0);
}

bool Walk(const FCityGrid& Grid, FIntPoint From, FIntPoint To, FCityStreetTrip& Trip)
{
    const FIntPoint StartSide = Trip.FromLot - From;
    const FIntPoint EndSide = Trip.ToLot - To;
    TArray<int32> Previous;
    Previous.Init(INDEX_NONE, FCityStreets::TileCount * CornersPerTile);
    TBitArray<> Crossing(false, Previous.Num());
    TArray<int32> Queue;
    for (int32 Corner = 0; Corner < CornersPerTile; ++Corner)
    {
        if (Faces(Corner, StartSide))
        {
            const int32 Node = FCityStreets::TileIndex(From) * CornersPerTile + Corner;
            Previous[Node] = Node;
            Queue.Add(Node);
        }
    }

    int32 Finish = INDEX_NONE;
    for (int32 Head = 0; Head < Queue.Num(); ++Head)
    {
        const int32 Node = Queue[Head];
        const FIntPoint Tile = FCityStreets::TilePosition(Node / CornersPerTile);
        const int32 Corner = Node % CornersPerTile;
        if (Tile == To && Faces(Corner, EndSide))
        {
            Finish = Node;
            break;
        }

        const uint8 Mask = FCityStreets::RoadMask(Grid, Tile);
        const auto Enqueue = [&](int32 Next, bool bCrossing)
        {
            if (Previous[Next] == INDEX_NONE)
            {
                Previous[Next] = Node;
                Crossing[Next] = bCrossing;
                Queue.Add(Next);
            }
        };
        for (int32 Side = 0; Side < 4; ++Side)
        {
            const FIntPoint Direction = FCityGrid::Directions[Side];
            if (!Faces(Corner, Direction))
            {
                continue;
            }
            const int32 AcrossAxis = Direction.X ? 1 : 2;
            const bool bConnected = (Mask & (1 << Side)) != 0;
            if (bConnected)
            {
                const int32 NextTile = FCityStreets::TileIndex(Tile + Direction);
                Enqueue(NextTile * CornersPerTile + (Corner ^ AcrossAxis), false);
            }
            if (!bConnected || FCityStreets::HasCrosswalk(Mask))
            {
                Enqueue((Node - Corner) + (Corner ^ (3 ^ AcrossAxis)), bConnected);
            }
        }
    }
    if (Finish == INDEX_NONE)
    {
        return false;
    }

    const TArray<int32> Route = Unwind(Previous, Finish);
    for (int32 Node : Route)
    {
        const FIntPoint Tile = FCityStreets::TilePosition(Node / CornersPerTile);
        Trip.Points.Add({WalkCorner(Tile, Node % CornersPerTile), Crossing[Node]});
        RememberRoad(Grid, Trip, Tile);
    }
    const double AccessLength = FCityGrid::TileSize * 0.5 + 12.0 - FCityStreets::WalkOffset;
    Trip.Points.Insert({Trip.Points[0].Position + VectorFor(StartSide) * AccessLength}, 0);
    Trip.Points.Add({Trip.Points.Last().Position + VectorFor(EndSide) * AccessLength});
    return true;
}
}

int32 FCityStreets::TileIndex(FIntPoint Tile)
{
    return Tile.Y * FCityGrid::Size + Tile.X;
}

FIntPoint FCityStreets::TilePosition(int32 Index)
{
    return {Index % FCityGrid::Size, Index / FCityGrid::Size};
}

uint8 FCityStreets::RoadMask(const FCityGrid& Grid, FIntPoint Tile)
{
    return Grid.RoadConnections(Tile);
}

bool FCityStreets::HasCrosswalk(uint8 Mask)
{
    // Straight midblock tiles keep continuous side paths. Corners and intersections connect both sides.
    return Mask != 0b0101 && Mask != 0b1010 && (Mask & (Mask - 1)) != 0;
}

FCitySignalTiming FCityStreets::SignalTiming(FIntPoint Junction, double SimulationSeconds)
{
    // Amber and all-red leave time for traffic already in the junction to clear.
    constexpr FCitySignalTiming Schedule[] = {
        {ECitySignalPhase::EastWest, 4.5}, {ECitySignalPhase::EastWestAmber, 5.3}, {ECitySignalPhase::AllRed, 6.5},
        {ECitySignalPhase::NorthSouth, 11.0}, {ECitySignalPhase::NorthSouthAmber, 11.8}, {ECitySignalPhase::AllRed, 13.0},
        {ECitySignalPhase::Walk, 16.8}, {ECitySignalPhase::AllRed, 18.1}
    };
    constexpr double Cycle = Schedule[UE_ARRAY_COUNT(Schedule) - 1].SecondsLeft;
    const double Stagger = ((Junction.X * 3 + Junction.Y * 5) % 7) * 0.6;
    double IntoCycle = FMath::Fmod(SimulationSeconds + Stagger, Cycle);
    if (IntoCycle < 0.0)
    {
        IntoCycle += Cycle;
    }
    for (const FCitySignalTiming& Entry : Schedule)
    {
        if (IntoCycle < Entry.SecondsLeft)
        {
            return {Entry.Phase, Entry.SecondsLeft - IntoCycle};
        }
    }
    return Schedule[0];
}

bool FCityStreets::FindFrontage(const FCityGrid& Grid, FIntPoint Lot, FIntPoint& Road)
{
    return CanVisit(Grid.Find(Lot)) && Grid.FindRoadAccess(Lot, Road);
}

bool FCityStreets::BuildTrip(const FCityGrid& Grid, FIntPoint From, FIntPoint To, bool bWalking, FCityStreetTrip& Trip,
    TConstArrayView<float> RoadStopFractions)
{
    FIntPoint StartRoad;
    FIntPoint EndRoad;
    if (From == To || !FindFrontage(Grid, From, StartRoad) || !FindFrontage(Grid, To, EndRoad))
    {
        return false;
    }
    Trip = FCityStreetTrip();
    Trip.FromLot = From;
    Trip.ToLot = To;
    Trip.FromUse = Grid.Find(From)->Use;
    Trip.ToUse = Grid.Find(To)->Use;
    return bWalking ? Walk(Grid, StartRoad, EndRoad, Trip) : Drive(Grid, StartRoad, EndRoad, Trip, RoadStopFractions);
}

bool FCityStreets::BuildBusLink(const FCityGrid& Grid, FIntPoint From, FIntPoint To, FCityStreetTrip& Trip)
{
    Trip = {};
    return IsRoad(Grid, From) && IsRoad(Grid, To) && Grid.RoadDistrict(From) == Grid.RoadDistrict(To)
        && Drive(Grid, From, To, Trip, {});
}

bool FCityStreets::BuildStopWalk(const FCityGrid& Grid, FIntPoint Lot, FIntPoint Road, FIntPoint Side, bool bToStop, FCityStreetTrip& Trip)
{
    FIntPoint LotRoad;
    if (!FindFrontage(Grid, Lot, LotRoad) || !IsRoad(Grid, Road) || Grid.RoadDistrict(LotRoad) != Grid.RoadDistrict(Road)) return false;
    Trip = {};
    Trip.FromLot = bToStop ? Lot : Road + Side;
    Trip.ToLot = bToStop ? Road + Side : Lot;
    if (!Walk(Grid, bToStop ? LotRoad : Road, bToStop ? Road : LotRoad, Trip)) return false;
    if (bToStop) Trip.Points.Pop();
    else Trip.Points.RemoveAt(0);
    return Trip.Points.Num() >= 2;
}

FIntPoint FCityStreets::BorderOutward(FIntPoint Gate, uint8 RoadMask)
{
    FIntPoint Outward(0, 0);
    for (int32 Side = 0; Side < UE_ARRAY_COUNT(FCityGrid::Directions); ++Side)
    {
        const FIntPoint Direction = FCityGrid::Directions[Side];
        if (!FCityGrid::Contains(Gate + Direction))
        {
            Outward = Direction;
            if (RoadMask & (1u << ((Side + 2) % 4))) break;
        }
    }
    return Outward;
}

bool FCityStreets::BuildFreightTrip(const FCityGrid& Grid, const FCityFreightOrder& Order, FCityStreetTrip& Trip,
    TConstArrayView<float> RoadStopFractions)
{
    const FIntPoint Gate = Order.Route.Gate;
    const FIntPoint Depot = Order.Route.Depot;
    FIntPoint Curb;
    if (!FCityGrid::IsBorder(Gate) || !IsRoad(Grid, Gate) || !Grid.IsDepotConnected(Depot)
        || !Grid.FindRoadAccess(Depot, Curb) || Grid.RoadDistrict(Gate) != Grid.RoadDistrict(Curb))
    {
        return false;
    }
    Trip = {};
    Trip.bFreight = true;
    Trip.FromLot = Order.bInbound ? Gate : Depot;
    Trip.ToLot = Order.bInbound ? Depot : Gate;
    Trip.FromUse = Order.bInbound ? ECityUse::Road : ECityUse::TradeDepot;
    Trip.ToUse = Order.bInbound ? ECityUse::TradeDepot : ECityUse::Road;
    const FVector Outward = VectorFor(BorderOutward(Gate, RoadMask(Grid, Gate)));
    if (Gate == Curb)
    {
        RememberRoad(Grid, Trip, Gate);
        Trip.Points.Add({FCityGrid::Center(Gate) + FVector(0, 0, RoadHeight) + LaneRight(Order.bInbound ? -Outward : Outward)});
    }
    else if (!Drive(Grid, Order.bInbound ? Gate : Curb, Order.bInbound ? Curb : Gate, Trip, RoadStopFractions))
    {
        return false;
    }
    const FVector Yard = FCityGrid::Center(Depot) - VectorFor(Depot - Curb) * 63.0 + FVector(0, 0, 5.5);
    if (Order.bInbound)
    {
        Trip.Points.Insert(FCityStreetPoint{Trip.Points[0].Position + Outward * 128.0}, 0);
        Trip.Points.Add({Yard});
    }
    else
    {
        Trip.Points.Insert(FCityStreetPoint{Yard}, 0);
        Trip.Points.Add({Trip.Points.Last().Position + Outward * 128.0});
    }
    return Trip.Points.Num() > 1;
}

bool FCityStreets::IsValid(const FCityGrid& Grid, const FCityStreetTrip& Trip)
{
    const FCityCell* From = Grid.Find(Trip.FromLot);
    const FCityCell* To = Grid.Find(Trip.ToLot);
    if (!From || !To || From->Use != Trip.FromUse || To->Use != Trip.ToUse)
    {
        return false;
    }
    const FIntPoint Depot = Trip.FromUse == ECityUse::TradeDepot ? Trip.FromLot : Trip.ToLot;
    const bool bFromOpen = Trip.bVisitorArrival ? FCityGrid::IsBorder(Trip.FromLot) && IsRoad(Grid, Trip.FromLot) : CanVisit(From);
    if (Trip.bFreight ? !Grid.IsDepotConnected(Depot) : !bFromOpen || !CanVisit(To))
    {
        return false;
    }
    for (const auto& Road : Trip.RoadMasks)
    {
        if (!IsRoad(Grid, Road.Key) || RoadMask(Grid, Road.Key) != Road.Value)
        {
            return false;
        }
    }
    return true;
}

bool FCityStreets::BuildVisitorArrival(const FCityGrid& Grid, FIntPoint Gate, FIntPoint Venue, FCityStreetTrip& Trip,
    TConstArrayView<float> RoadStopFractions)
{
    const FCityCell* Market = Grid.Find(Venue);
    FIntPoint Curb;
    if (!Market || Market->Use != ECityUse::MarketGrounds || !Market->IsTourismOnline()
        || !FCityGrid::IsBorder(Gate) || !IsRoad(Grid, Gate) || !Grid.FindRoadAccess(Venue, Curb)
        || Grid.RoadDistrict(Gate) != Grid.RoadDistrict(Curb)) return false;
    Trip = {};
    Trip.FromLot = Gate;
    Trip.ToLot = Venue;
    Trip.FromUse = ECityUse::Road;
    Trip.ToUse = ECityUse::MarketGrounds;
    Trip.bVisitorArrival = true;
    const FVector Outward = VectorFor(BorderOutward(Gate, RoadMask(Grid, Gate)));
    if (Gate == Curb)
    {
        RememberRoad(Grid, Trip, Gate);
        Trip.Points.Add({FCityGrid::Center(Gate) + FVector(0, 0, RoadHeight) + LaneRight(-Outward)});
    }
    else if (!Drive(Grid, Gate, Curb, Trip, RoadStopFractions)) return false;

    Trip.Points.Insert(FCityStreetPoint{Trip.Points[0].Position + Outward * 128.0}, 0);
    const FVector DropOff = FCityGrid::Center(Curb) + VectorFor(Venue - Curb) * 58.0 + FVector(0, 0, RoadHeight);
    Trip.Points.Add({DropOff});
    return true;
}
