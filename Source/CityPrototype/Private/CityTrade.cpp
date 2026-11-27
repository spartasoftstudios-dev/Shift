#include "CityTrade.h"

#include "CityGrid.h"
#include "CityFreightRoutes.h"

TOptional<ECityFreightMode> FCityGrid::FreightModeFor(ECityUse Use)
{
    switch (Use)
    {
    case ECityUse::TradeDepot: return ECityFreightMode::Road;
    case ECityUse::RailTerminal: return ECityFreightMode::Rail;
    case ECityUse::Shipyard: return ECityFreightMode::River;
    default: return {};
    }
}

int32 FCityGrid::TerminalUpkeep(ECityUse Use)
{
    switch (Use)
    {
    case ECityUse::TradeDepot: return TradeDepotUpkeep;
    case ECityUse::RailTerminal: return 23;
    case ECityUse::Shipyard: return 28;
    default: return 0;
    }
}

bool FCityCell::IsDepotOnline() const
{
    return FCityGrid::FreightModeFor(Use).IsSet() && HasServices() && BuildingStage() == EBuildingStage::Complete;
}

bool FCityGrid::IsBorder(FIntPoint Position)
{
    return Contains(Position) && (Position.X == 0 || Position.Y == 0 || Position.X == Size - 1 || Position.Y == Size - 1);
}

ECityTradeMode FCityGrid::GetTradeMode(ECityTradeUtility Utility) const
{
    return ECityTradeMode(Utility == ECityTradeUtility::Power ? Trade.PowerMode : Trade.WaterMode);
}

int32 FCityGrid::ContractPrice(ECityTradeUtility Utility, ECityTradeMode Mode)
{
    if (Mode == ECityTradeMode::Buy) return Utility == ECityTradeUtility::Power ? 4 : 3;
    if (Mode == ECityTradeMode::Sell) return Utility == ECityTradeUtility::Power ? 2 : 1;
    return 0;
}

bool FCityGrid::SetTradeMode(ECityTradeUtility Utility, ECityTradeMode Mode)
{
    if (Mode > ECityTradeMode::Sell || Utility > ECityTradeUtility::Water || Mode == GetTradeMode(Utility))
    {
        return false;
    }
    uint8& Setting = Utility == ECityTradeUtility::Power ? Trade.PowerMode : Trade.WaterMode;
    Setting = uint8(Mode);
    RefreshNetworks();
    return true;
}

void FCityGrid::PropagateUtility(ECityTradeUtility Utility, ECityUse Source, bool FCityCell::*HasConduit,
    bool FCityCell::*HasService, int32 Capacity)
{
    struct FNetwork
    {
        int32 Remaining = 0;
        bool bRegional = false;
    };
    FCityUtilityTrade& Summary = RegionalUtilities[static_cast<int32>(Utility)];
    Summary = {};
    TArray<int32> NetworksByTile;
    NetworksByTile.Init(INDEX_NONE, Cells.Num());
    TArray<FNetwork> Networks;
    TArray<int32> Queue;
    const bool bModernPumps = Utility == ECityTradeUtility::Water && HasEraCampaign() && GetEra() >= ECityEra::Modern;
    const auto IsSource = [Source, bModernPumps](const FCityCell& Cell)
    {
        const bool bPump = bModernPumps && Cell.Use == ECityUse::VillageWell && Cell.IndustryLevel > 0;
        return (Cell.Use == Source || bPump) && !Cell.IsDisabled() && Cell.BuildingStage() == EBuildingStage::Complete;
    };
    const auto IsNetworkNode = [&](const FCityCell& Cell) { return Cell.*HasConduit || IsSource(Cell); };
    for (int32 Start = 0; Start < Cells.Num(); ++Start)
    {
        Cells[Start].*HasService = false;
        if (NetworksByTile[Start] != INDEX_NONE || !IsNetworkNode(Cells[Start]))
        {
            continue;
        }
        const int32 NetworkIndex = Networks.AddDefaulted();
        FNetwork& Network = Networks[NetworkIndex];
        NetworksByTile[Start] = NetworkIndex;
        Queue.Reset();
        Queue.Add(Start);
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            const int32 Node = Queue[Head];
            const FIntPoint Position = PositionAt(Node);
            if (IsSource(Cells[Node]))
            {
                Network.Remaining += Capacity;
                Summary.Capacity += Capacity;
            }
            if (Cells[Node].*HasConduit && IsBorder(Position))
            {
                Network.bRegional = true;
                if (!Summary.Border) Summary.Border = Position;
            }
            for (FIntPoint Direction : Directions)
            {
                const FIntPoint Neighbor = Position + Direction;
                if (!Contains(Neighbor)) continue;
                const int32 Tile = Index(Neighbor);
                if (NetworksByTile[Tile] == INDEX_NONE && IsNetworkNode(Cells[Tile]))
                {
                    NetworksByTile[Tile] = NetworkIndex;
                    Queue.Add(Tile);
                }
            }
        }
    }
    const ECityTradeMode Mode = GetTradeMode(Utility);
    int32 AvailableImports = Mode == ECityTradeMode::Buy ? UtilityQuota : 0;
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const int32 NetworkIndex = NetworksByTile[Tile];
        if (NetworkIndex != INDEX_NONE)
        {
            const FNetwork& Network = Networks[NetworkIndex];
            Cells[Tile].*HasService = Network.Remaining > 0 || (Network.bRegional && AvailableImports > 0);
        }
    }
    // Prefer a local source when a lot has access to multiple conduits. A regional quota is shared by all border networks.
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        FCityCell& Cell = Cells[Tile];
        const bool bHistoricHome = Utility == ECityTradeUtility::Water && Cell.Use == ECityUse::VillageCottage;
        if (!bHistoricHome && !TracksMunicipalServices(Cell.Use)) continue;
        ++Summary.Demand;
        int32 Local = INDEX_NONE;
        int32 Regional = INDEX_NONE;
        for (FIntPoint Direction : Directions)
        {
            const FIntPoint Neighbor = PositionAt(Tile) + Direction;
            if (!Contains(Neighbor)) continue;
            const int32 NetworkIndex = NetworksByTile[Index(Neighbor)];
            if (NetworkIndex == INDEX_NONE) continue;
            const FNetwork& Network = Networks[NetworkIndex];
            if (Network.Remaining > 0)
            {
                Local = NetworkIndex;
                break;
            }
            if (Network.bRegional) Regional = NetworkIndex;
        }
        if (Local != INDEX_NONE)
        {
            --Networks[Local].Remaining;
            Cell.*HasService = true;
        }
        else if (Regional != INDEX_NONE && AvailableImports > 0)
        {
            --AvailableImports;
            ++Summary.Imports;
            Cell.*HasService = true;
        }
        Summary.Served += Cell.*HasService;
    }
    for (const FNetwork& Network : Networks)
    {
        if (Network.bRegional) Summary.BorderSurplus += Network.Remaining;
    }
    if (Mode == ECityTradeMode::Sell) Summary.Exports = FMath::Min(UtilityQuota, Summary.BorderSurplus);
}

void FCityGrid::RefreshFreightTerminals()
{
    for (TOptional<FIntPoint>& Site : FirstFreightSites) Site.Reset();
    FreightTerminals.Reset();
    FreightDistricts.Reset();
    TArray<FIntPoint, TInlineAllocator<16>> Gates;
    for (int32 IndexOnEdge = 0; IndexOnEdge < Size; ++IndexOnEdge)
    {
        for (FIntPoint Gate : {FIntPoint(0, IndexOnEdge), FIntPoint(Size - 1, IndexOnEdge),
            FIntPoint(IndexOnEdge, 0), FIntPoint(IndexOnEdge, Size - 1)})
        {
            if (RoadDistrict(Gate) != INDEX_NONE) Gates.AddUnique(Gate);
        }
    }
    for (int32 Tile = 0; Tile < Cells.Num(); ++Tile)
    {
        const FCityCell& Cell = Cells[Tile];
        const TOptional<ECityFreightMode> Mode = FreightModeFor(Cell.Use);
        if (!Mode) continue;
        const FIntPoint Depot = PositionAt(Tile);
        TOptional<FIntPoint>& Site = FirstFreightSites[static_cast<int32>(*Mode)];
        if (!Site) Site = Depot;
        FIntPoint Road;
        if (!Cell.IsDepotOnline() || !FindRoadAccess(Depot, Road)) continue;
        const int32 District = RoadDistrict(Road);
        FIntPoint ClosestGate(0, 0);
        if (*Mode == ECityFreightMode::Rail || *Mode == ECityFreightMode::River)
        {
            const bool bLinked = *Mode == ECityFreightMode::Rail ? FCityFreightRoutes::FindRailGate(*this, Depot, ClosestGate)
                : FCityFreightRoutes::CanBerth(Depot);
            if (bLinked)
            {
                FreightTerminals.Add({Depot, *Mode == ECityFreightMode::River ? Depot : ClosestGate, *Mode});
                FreightDistricts.Add(District);
            }
            continue;
        }
        int32 ClosestDistance = MAX_int32;
        for (FIntPoint Gate : Gates)
        {
            const int32 Distance = FMath::Abs(Gate.X - Road.X) + FMath::Abs(Gate.Y - Road.Y);
            if (Distance < ClosestDistance && RoadDistrict(Gate) == District)
            {
                ClosestGate = Gate;
                ClosestDistance = Distance;
            }
        }
        if (ClosestDistance != MAX_int32)
        {
            FreightTerminals.Add({Depot, ClosestGate});
            FreightDistricts.Add(District);
        }
    }
}

bool FCityGrid::IsDepotConnected(FIntPoint Depot) const
{
    return FreightTerminals.ContainsByPredicate([Depot](const FCityFreightTerminal& Terminal) { return Terminal.Depot == Depot; });
}

bool FCityGrid::IsFreightRouteConnected(const FCityFreightTerminal& Route) const
{
    if (Route.Mode == ECityFreightMode::Road)
    {
        FIntPoint Road;
        return IsDepotConnected(Route.Depot) && FindRoadAccess(Route.Depot, Road)
            && IsBorder(Route.Gate) && RoadDistrict(Road) == RoadDistrict(Route.Gate);
    }
    return FreightTerminals.Contains(Route);
}

bool FCityGrid::HasFreightRoute(ECityFreightMode Mode) const
{
    return FreightTerminals.ContainsByPredicate([Mode](const FCityFreightTerminal& Terminal) { return Terminal.Mode == Mode; });
}

void FCityGrid::SetFreightSelection(ECityFreightSelection Selection)
{
    if (Selection <= ECityFreightSelection::River) Trade.FreightSelection = uint8(Selection);
}

int32 FCityGrid::FreightCapacity(ECityFreightMode Mode)
{
    constexpr int32 Capacity[] = {TruckCapacity, 24, 36};
    static_assert(UE_ARRAY_COUNT(Capacity) == CityFreightModeCount);
    return static_cast<int32>(Mode) < CityFreightModeCount ? Capacity[static_cast<int32>(Mode)] : 0;
}

int32 FCityGrid::GetFreightStorage(bool bInbound) const
{
    return (bInbound ? MaterialsStorage : GoodsStorage)
        + (HasFreightRoute(ECityFreightMode::Rail) ? 48 : 0) + (HasFreightRoute(ECityFreightMode::River) ? 72 : 0);
}

void FCityGrid::SetFreightEnabled(bool bInbound, bool bEnabled)
{
    (bInbound ? Trade.bImportMaterials : Trade.bExportGoods) = bEnabled;
}

bool FCityGrid::HasFreightInTransit(bool bInbound) const
{
    for (const auto& Mode : ActiveFreight)
    {
        if (Mode[bInbound ? 0 : 1]) return true;
    }
    return false;
}

bool FCityGrid::QuoteFreight(bool bInbound, FCityFreightOrder& Out, ECityFreightMode Mode) const
{
    const int32 ModeIndex = static_cast<int32>(Mode);
    const int32 Direction = bInbound ? 0 : 1;
    if (ModeIndex >= CityFreightModeCount || !(bInbound ? Trade.bImportMaterials : Trade.bExportGoods)
        || ActiveFreight[ModeIndex][Direction] || (Mode != ECityFreightMode::Road && ActiveFreight[ModeIndex][1 - Direction]))
        return false;
    const ECityFreightSelection Selection = GetFreightSelection();
    if (Selection != ECityFreightSelection::Automatic && static_cast<int32>(Selection) - 1 != ModeIndex) return false;
    if (Selection == ECityFreightSelection::Automatic && Mode == ECityFreightMode::Road
        && (HasFreightRoute(ECityFreightMode::Rail) || HasFreightRoute(ECityFreightMode::River))) return false;
    const FCityFreightTerminal* Terminal = FreightTerminals.FindByPredicate([Mode](const FCityFreightTerminal& Entry)
    {
        return Entry.Mode == Mode;
    });
    if (!Terminal) return false;
    int32 Reserved = 0;
    for (const auto& Other : ActiveFreight)
    {
        if (Other[Direction]) Reserved += Other[Direction]->Units;
    }
    const int32 Units = bInbound ? FMath::Min3(FreightCapacity(Mode), GetFreightStorage(true) - Trade.Materials - Reserved,
        Cash / MaterialPrice - Reserved) : FMath::Min(FreightCapacity(Mode), Trade.Goods - Reserved);
    if (Units <= 0) return false;
    Out = {*Terminal, Units, 0, bInbound};
    return true;
}

bool FCityGrid::DispatchFreight(FCityFreightOrder& Order)
{
    FCityFreightOrder Current;
    if (!QuoteFreight(Order.bInbound, Current, Order.Route.Mode) || !(Current.Route == Order.Route))
    {
        return false;
    }
    Order = Current;
    if (++NextFreightId == 0) ++NextFreightId;
    Order.Id = NextFreightId;
    ActiveFreight[static_cast<int32>(Order.Route.Mode)][Order.bInbound ? 0 : 1] = Order;
    return true;
}

void FCityGrid::CancelFreight(const FCityFreightOrder& Order)
{
    if (Order.Route.Mode >= ECityFreightMode::Count) return;
    TOptional<FCityFreightOrder>& Shipment = ActiveFreight[static_cast<int32>(Order.Route.Mode)][Order.bInbound ? 0 : 1];
    if (Shipment && Shipment->Id == Order.Id) Shipment.Reset();
}

bool FCityGrid::CompleteFreight(const FCityFreightOrder& Order)
{
    if (Order.Route.Mode >= ECityFreightMode::Count) return false;
    TOptional<FCityFreightOrder>& Pending = ActiveFreight[static_cast<int32>(Order.Route.Mode)][Order.bInbound ? 0 : 1];
    if (!Pending || Pending->Id != Order.Id) return false;
    const FCityFreightOrder Shipment = *Pending;
    Pending.Reset();
    if (!IsFreightRouteConnected(Shipment.Route)) return false;
    const int32 Units = Shipment.bInbound
        ? FMath::Min3(Shipment.Units, GetFreightStorage(true) - Trade.Materials, Cash / MaterialPrice)
        : FMath::Min(Shipment.Units, Trade.Goods);
    if (Units <= 0) return false;
    const int32 Before = Cash;
    if (Shipment.bInbound)
    {
        Trade.Materials += Units;
        Trade.MaterialsImported += Units;
        Cash -= Units * MaterialPrice;
    }
    else
    {
        Trade.Goods -= Units;
        Trade.GoodsExported += Units;
        Cash = FMath::Min(1000000000, Cash + Units * GoodsPrice);
    }
    Trade.FreightCash += Cash - Before;
    Trade.FreightByMode[static_cast<int32>(Shipment.Route.Mode)] += Units;
    FillTradeReport(BudgetForecast);
    return true;
}

void FCityGrid::FillTradeReport(FCityMonthlyReport& Report) const
{
    const FCityUtilityTrade& Power = GetUtilityTrade(ECityTradeUtility::Power);
    const FCityUtilityTrade& Water = GetUtilityTrade(ECityTradeUtility::Water);
    Report.UtilitiesBought = {Power.Imports, Water.Imports};
    Report.UtilitiesSold = {Power.Exports, Water.Exports};
    Report.UtilityTradeCost = Power.Imports * ContractPrice(ECityTradeUtility::Power, ECityTradeMode::Buy)
        + Water.Imports * ContractPrice(ECityTradeUtility::Water, ECityTradeMode::Buy)
        - Power.Exports * ContractPrice(ECityTradeUtility::Power, ECityTradeMode::Sell)
        - Water.Exports * ContractPrice(ECityTradeUtility::Water, ECityTradeMode::Sell);
    Report.FreightCash = Trade.FreightCash;
    Report.MaterialsImported = Trade.MaterialsImported;
    Report.GoodsExported = Trade.GoodsExported;
    Report.FreightByMode = Trade.FreightByMode;
}

bool FCityGrid::ValidateTrade(const FCityTradeState& State)
{
    return State.PowerMode <= uint8(ECityTradeMode::Sell) && State.WaterMode <= uint8(ECityTradeMode::Sell)
        && State.FreightSelection <= uint8(ECityFreightSelection::River)
        && State.Materials >= 0 && State.Materials <= MaterialsStorage + 120 && State.Goods >= 0 && State.Goods <= GoodsStorage + 120
        && State.FreightByMode.GetMin() >= 0 && State.FreightByMode.GetMax() <= 200000
        && State.MaterialsImported >= 0 && State.MaterialsImported <= 100000 && State.GoodsExported >= 0 && State.GoodsExported <= 100000
        && State.FreightCash >= -1000000 && State.FreightCash <= 1000000;
}

