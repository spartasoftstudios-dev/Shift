#pragma once

#include "CityFreightRoutes.h"
#include "CityStreets.h"

struct FCityTransitStop
{
    FIntPoint Tile;
    FIntPoint Road;
    FIntPoint Side;
    FVector QueuePosition;
    FTransform Shelter;
};

struct FCityTransitPlan
{
    static constexpr double BusBayOffset = 60.0;
    static constexpr double BusBayDepth = 43.0;
    static constexpr double BusPadOffset = 89.5;
    static constexpr double BusPadDepth = 21.0;
    static constexpr double BusShelterDepthScale = .44;
    FCityTransitLine Line;
    FCityTransitStop Stops[2];
    FCityFreightPath Paths[2];
    FVector Door[2];
    FTransform Parked[2];
    TArray<TPair<FIntPoint, uint8>> RoadMasks;

    static bool DescribeStop(const FCityGrid& Grid, FIntPoint Tile, bool bRail, FCityTransitStop& Out, bool bPreview = false);
    static bool Build(const FCityGrid& Grid, const FCityTransitLine& Line, FCityTransitPlan& Out);
    bool SameInfrastructure(const FCityTransitPlan& Other) const;
};
