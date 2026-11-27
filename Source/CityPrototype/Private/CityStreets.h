#pragma once

#include "CityGrid.h"

enum class ECitySignalPhase : uint8 { EastWest, EastWestAmber, NorthSouth, NorthSouthAmber, Walk, AllRed };

struct FCitySignalTiming
{
    ECitySignalPhase Phase = ECitySignalPhase::AllRed;
    double SecondsLeft = 0.0;

    bool AllowsCars(bool bAlongX) const { return Phase == (bAlongX ? ECitySignalPhase::EastWest : ECitySignalPhase::NorthSouth); }
    bool AllowsWalking() const { return Phase == ECitySignalPhase::Walk; }
};

struct FCityStreetPoint
{
    FVector Position;
    bool bCrossing = false;
};

struct FCityStreetTrip
{
    TArray<FCityStreetPoint> Points;
    TArray<TPair<FIntPoint, uint8>> RoadMasks;
    FIntPoint FromLot;
    FIntPoint ToLot;
    ECityUse FromUse = ECityUse::Empty;
    ECityUse ToUse = ECityUse::Empty;
    bool bFreight = false;
    bool bVisitorArrival = false;
};

struct FCityStreets
{
    static constexpr double AsphaltHalfWidth = 56.0;
    static constexpr double CurbHalfWidth = 70.0;
    static constexpr double WalkOffset = (AsphaltHalfWidth + CurbHalfWidth) * 0.5;
    static constexpr double LaneOffset = 26.0;
    static constexpr double RoadHeight = 9.0;
    static constexpr double WalkHeight = 10.0;
    static constexpr int32 TileCount = FCityGrid::Size * FCityGrid::Size;

    static int32 TileIndex(FIntPoint Tile);
    static FIntPoint TilePosition(int32 Index);
    static uint8 RoadMask(const FCityGrid& Grid, FIntPoint Tile);
    static bool HasCrosswalk(uint8 Mask);
    static FCitySignalTiming SignalTiming(FIntPoint Junction, double SimulationSeconds);
    static bool FindFrontage(const FCityGrid& Grid, FIntPoint Lot, FIntPoint& Road);
    static bool BuildTrip(const FCityGrid& Grid, FIntPoint From, FIntPoint To, bool bWalking, FCityStreetTrip& Trip,
        TConstArrayView<float> RoadStopFractions = {});
    static FIntPoint BorderOutward(FIntPoint Gate, uint8 RoadMask);
    static bool BuildBusLink(const FCityGrid& Grid, FIntPoint From, FIntPoint To, FCityStreetTrip& Trip);
    static bool BuildStopWalk(const FCityGrid& Grid, FIntPoint Lot, FIntPoint Road, FIntPoint Side, bool bToStop, FCityStreetTrip& Trip);
    static bool BuildFreightTrip(const FCityGrid& Grid, const FCityFreightOrder& Order, FCityStreetTrip& Trip,
        TConstArrayView<float> RoadStopFractions = {});
    static bool BuildVisitorArrival(const FCityGrid& Grid, FIntPoint Gate, FIntPoint Venue, FCityStreetTrip& Trip,
        TConstArrayView<float> RoadStopFractions = {});
    static bool IsValid(const FCityGrid& Grid, const FCityStreetTrip& Trip);
};
