#pragma once

#include "CoreMinimal.h"

enum class ECityTradeMode : uint8 { Off, Buy, Sell };
enum class ECityTradeUtility : uint8 { Power, Water };
enum class ECityFreightMode : uint8 { Road, Rail, River, Count };
enum class ECityFreightSelection : uint8 { Automatic, Road, Rail, River };
constexpr int32 CityFreightModeCount = static_cast<int32>(ECityFreightMode::Count);

struct FCityUtilityTrade
{
    int32 Capacity = 0;
    int32 Demand = 0;
    int32 Served = 0;
    int32 Imports = 0;
    int32 Exports = 0;
    int32 BorderSurplus = 0;
    TOptional<FIntPoint> Border;
};

struct FCityFreightTerminal
{
    FIntPoint Depot;
    FIntPoint Gate;
    ECityFreightMode Mode = ECityFreightMode::Road;

    bool operator==(const FCityFreightTerminal& Other) const
    {
        return Depot == Other.Depot && Gate == Other.Gate && Mode == Other.Mode;
    }
};

struct FCityFreightOrder
{
    FCityFreightTerminal Route;
    int32 Units = 0;
    uint32 Id = 0;
    bool bInbound = false;
};
