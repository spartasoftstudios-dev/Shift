#pragma once

#include "CityTrade.h"

class FCityGrid;

struct FCityFreightPath
{
    TArray<FVector> Points;
    TArray<double> Distances;
    TArray<FIntPoint> TrackTiles;
    void Measure();
    double Length() const { return Distances.IsEmpty() ? 0.0 : Distances.Last(); }
    FTransform Pose(double Distance) const;
};

struct FCityFreightRoutes
{
    static constexpr double RailHeight = 15.0;
    static constexpr double RiverHeight = -77.0;
    static constexpr double RailcarSpacing = 112.0;
    static bool CanBerth(FIntPoint Port);
    static FVector Berth(FIntPoint Port);
    static double RiverBank(double BlenderY);
    static uint8 RailMask(const FCityGrid& Grid, FIntPoint Track);
    static bool FindRailGate(const FCityGrid& Grid, FIntPoint Terminal, FIntPoint& Gate);
    static bool Build(const FCityGrid& Grid, const FCityFreightOrder& Order, FCityFreightPath& Path);
    static void RoundRailTurn(FVector Center, FVector Incoming, FVector Outgoing, TArray<FVector>& Points);
};
