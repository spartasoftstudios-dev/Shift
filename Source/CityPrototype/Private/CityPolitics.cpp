#include "CityPolitics.h"

#include "CityGrid.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"

namespace
{
constexpr FCityOrdinanceSpec Laws[] = {
    {TEXT("Recycling pickup"), TEXT("Sorts one more unit per lot into recycling."), 8, {ECityModifier::RecyclingSort, 1}, {}},
    {TEXT("Clean industry"), TEXT("Cuts industrial air pollution by 25%."), 10, {ECityModifier::IndustryPollution, -25}, {}},
    {TEXT("Clinic access"), TEXT("Improves health services by 20%."), 6, {ECityModifier::Health, 20}, {}},
    {TEXT("Efficient routes"), TEXT("Raises local waste capacity by 12%."), 8, {ECityModifier::WasteCapacity, 12}, {}},
    {TEXT("Street maintenance"), TEXT("Raises driving speed by 8%."), 10, {ECityModifier::StreetSpeed, 8}, {}},
    {TEXT("Waterworks training"), TEXT("Speeds up utility construction by 12%."), 7, {ECityModifier::UtilityBuild, 12}, {}},
    {TEXT("Grid modernization"), TEXT("Builds utilities faster and helps industry develop."), 13, {ECityModifier::UtilityBuild, 16}, {ECityModifier::IndustryGrowth, 5}},
    {TEXT("Waste prevention"), TEXT("Prevents one unit of mixed waste per occupied lot."), 8, {ECityModifier::WasteReduction, 1}, {}},
    {TEXT("Yard waste pickup"), TEXT("Adds recovery capacity and improves neighborhood satisfaction."), 9, {ECityModifier::WasteCapacity, 7}, {ECityModifier::Happiness, 1}},
    {TEXT("Material recovery"), TEXT("Sorts more waste for recycling and adds processing capacity."), 14, {ECityModifier::RecyclingSort, 1}, {ECityModifier::WasteCapacity, 10}},
    {TEXT("Neighborhood watch"), TEXT("Improves police and fire service benefits by 10%."), 5, {ECityModifier::Safety, 10}, {}},
    {TEXT("Fire prevention visits"), TEXT("Strengthens safety services and adds one happiness point."), 9, {ECityModifier::Safety, 16}, {ECityModifier::Happiness, 1}},
    {TEXT("After-school tutoring"), TEXT("Raises education benefits by 15%."), 7, {ECityModifier::Education, 15}, {}},
    {TEXT("College partnerships"), TEXT("Improves education and speeds up shop development."), 13, {ECityModifier::Education, 12}, {ECityModifier::ShopGrowth, 7}},
    {TEXT("Library evenings"), TEXT("Improves culture services by 15%."), 6, {ECityModifier::Culture, 15}, {}},
    {TEXT("Park stewardship"), TEXT("Improves culture and residential development."), 8, {ECityModifier::Culture, 10}, {ECityModifier::HomeGrowth, 7}},
    {TEXT("Museum access passes"), TEXT("Boosts cultural services and increases resident happiness."), 11, {ECityModifier::Culture, 15}, {ECityModifier::Happiness, 2}},
    {TEXT("Shopfront grants"), TEXT("Speeds up shop construction by 15%."), 12, {ECityModifier::ShopGrowth, 15}, {}},
    {TEXT("Starter home incentives"), TEXT("Speeds up housing development by 14%."), 10, {ECityModifier::HomeGrowth, 14}, {}},
    {TEXT("Local suppliers"), TEXT("Raises industry development and industrial tax receipts."), 9, {ECityModifier::IndustryGrowth, 8}, {ECityModifier::IndustryRevenue, 6}},
    {TEXT("Heavy truck levy"), TEXT("Raises $12/month. Industry develops slower and pollutes less."), -12, {ECityModifier::IndustryGrowth, -10}, {ECityModifier::IndustryPollution, -5}},
    {TEXT("Parking meters"), TEXT("Raise $9/month and improve traffic speeds. Shops grow slower."), -9, {ECityModifier::StreetSpeed, 5}, {ECityModifier::ShopGrowth, -8}},
    {TEXT("Industrial inspections"), TEXT("Cut pollution but slow industrial development."), 9, {ECityModifier::IndustryPollution, -16}, {ECityModifier::IndustryGrowth, -7}},
    {TEXT("Cleaner freight"), TEXT("Cuts industrial pollution and helps road traffic."), 12, {ECityModifier::IndustryPollution, -10}, {ECityModifier::StreetSpeed, 6}},
    {TEXT("Energy retrofit grants"), TEXT("Speed utility construction and reduce industrial pollution."), 11, {ECityModifier::UtilityBuild, 10}, {ECityModifier::IndustryPollution, -8}},
    {TEXT("Water repair crews"), TEXT("Speed utility construction and improve public confidence."), 9, {ECityModifier::UtilityBuild, 18}, {ECityModifier::Happiness, 1}},
    {TEXT("Safer crossings"), TEXT("Increase safety benefits and reduce driving speed slightly."), 8, {ECityModifier::Safety, 12}, {ECityModifier::StreetSpeed, -4}},
    {TEXT("Quiet hours"), TEXT("Improve residential satisfaction and dampen factory growth."), 4, {ECityModifier::Happiness, 2}, {ECityModifier::IndustryGrowth, -6}},
    {TEXT("Health screening"), TEXT("Improves health benefits and resident happiness."), 10, {ECityModifier::Health, 12}, {ECityModifier::Happiness, 1}},
    {TEXT("Weekend trading permits"), TEXT("Add $7/month and lift retail tax receipts. Traffic slows."), -7, {ECityModifier::ShopRevenue, 5}, {ECityModifier::StreetSpeed, -4}}
};

const FCityAgendaSpec AgendaCards[] = {
    {TEXT("Overflowing bins"),
        TEXT("Residents want relief from uncollected garbage before the next pickup."), ECityAgendaTrigger::Waste, true,
        {
            {TEXT("Fund extra routes"), TEXT("$32 · +35% local waste capacity for 2 months"), 32, {ECityModifier::WasteCapacity, 35}, 2, 2},
            {TEXT("Run a sorting drive"), TEXT("$9 · sort an extra unit per lot for 2 months"), 9, {ECityModifier::RecyclingSort, 1}, 2, 1}
        }},
    {TEXT("Transfer station petition"),
        TEXT("A neighborhood delegation wants the council to make collection more reliable."), ECityAgendaTrigger::Waste, true,
        {
            {TEXT("Put efficient routes to a vote"), TEXT("Council vote · proposed law costs $8/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::EfficientRoutes},
            {TEXT("Fund weekend pickup"), TEXT("$22 · +22% local waste capacity for 2 months"), 22, {ECityModifier::WasteCapacity, 22}, 2, 1}
        }},
    {TEXT("Packaging take-back"),
        TEXT("Local shops offer to collect containers before they reach household bins."), ECityAgendaTrigger::Waste, false,
        {
            {TEXT("Sponsor take-back"), TEXT("$20 · prevent 1 unit of waste per lot for 3 months"), 20, {ECityModifier::WasteReduction, 1}, 3, 2},
            {TEXT("Try a smaller pilot"), TEXT("$6 · prevent 1 unit per lot for 1 month"), 6, {ECityModifier::WasteReduction, 1}, 1, 1}
        }},
    {TEXT("Community cleanup"),
        TEXT("Volunteers are ready to clear waste and beautify their neighborhood."), ECityAgendaTrigger::Waste, false,
        {
            {TEXT("Supply crews and tools"), TEXT("$20 · +28% collection capacity for 2 months"), 20, {ECityModifier::WasteCapacity, 28}, 2, 2},
            {TEXT("Support the volunteer day"), TEXT("$5 · +2 happiness for 1 month"), 5, {ECityModifier::Happiness, 2}, 1, 1}
        }},
    {TEXT("Blocked collection routes"),
        TEXT("A contractor offers extra local capacity while pickups are running behind."), ECityAgendaTrigger::Waste, false,
        {
            {TEXT("Bring in relief crews"), TEXT("$34 · +40% local waste capacity for 2 months"), 34, {ECityModifier::WasteCapacity, 40}, 2, 1},
            {TEXT("Run route planning"), TEXT("$12 · +12% local waste capacity for 3 months"), 12, {ECityModifier::WasteCapacity, 12}, 3, 1}
        }},
    {TEXT("Household connection petition"),
        TEXT("Residents are asking the city for better road access to their homes."), ECityAgendaTrigger::Roads, true,
        {
            {TEXT("Sponsor road surveys"), TEXT("$14 · +2 happiness for 2 months"), 14, {ECityModifier::Happiness, 2}, 2, 1},
            {TEXT("Loan out maintenance crews"), TEXT("$26 · +12% driving speed for 2 months"), 26, {ECityModifier::StreetSpeed, 12}, 2, 2}
        }},
    {TEXT("School crossing petition"),
        TEXT("Parents want safer streets on their route to school."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Put safer crossings to a vote"), TEXT("Council vote · proposed law costs $8/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::SaferCrossings},
            {TEXT("Fund temporary patrols"), TEXT("$18 · +20% safety benefit for 2 months"), 18, {ECityModifier::Safety, 20}, 2, 2}
        }},
    {TEXT("Bridge maintenance window"),
        TEXT("A neighboring contractor can supply a road crew for a short maintenance window."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Book the full crew"), TEXT("$25 · +14% driving speed for 3 months"), 25, {ECityModifier::StreetSpeed, 14}, 3, 1},
            {TEXT("Request road markings"), TEXT("$9 · +5% driving speed for 2 months"), 9, {ECityModifier::StreetSpeed, 5}, 2, 0}
        }},
    {TEXT("Detour through town"),
        TEXT("A regional detour will bring through-traffic past the local shops."), ECityAgendaTrigger::Shops, false,
        {
            {TEXT("Host a signed detour"), TEXT("+$24 · driving speeds −10% for 2 months"), -24, {ECityModifier::StreetSpeed, -10}, 2, -1},
            {TEXT("Set up traffic marshals"), TEXT("$15 · +8% driving speed for 2 months"), 15, {ECityModifier::StreetSpeed, 8}, 2, 1}
        }},
    {TEXT("Utility mutual aid"),
        TEXT("A neighboring utility can loan crews if the city covers deployment."), ECityAgendaTrigger::Power, true,
        {
            {TEXT("Book two crews"), TEXT("$35 · utility builds 35% faster for 3 months"), 35, {ECityModifier::UtilityBuild, 35}, 3, 2},
            {TEXT("Book weekend shifts"), TEXT("$12 · utility builds 14% faster for 2 months"), 12, {ECityModifier::UtilityBuild, 14}, 2, 1}
        }},
    {TEXT("Grid upgrade grant"),
        TEXT("A regional grant would help speed up power and waterworks construction."), ECityAgendaTrigger::Power, false,
        {
            {TEXT("Sponsor the grant bid"), TEXT("$16 · utility builds 28% faster for 3 months"), 16, {ECityModifier::UtilityBuild, 28}, 3, 2},
            {TEXT("Put grid modernization to a vote"), TEXT("Council vote · proposed law costs $13/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::GridModernization}
        }},
    {TEXT("Workshop generator lease"),
        TEXT("Local builders offer a short-term utility equipment lease."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Lease the equipment"), TEXT("$23 · utility builds 20% faster for 3 months"), 23, {ECityModifier::UtilityBuild, 20}, 3, 1},
            {TEXT("Take the sponsorship"), TEXT("+$19 · +3% industry tax revenue for 2 months"), -19, {ECityModifier::IndustryRevenue, 3}, 2, 0}
        }},
    {TEXT("Low pressure petition"),
        TEXT("Water users ask the city to act on unreliable supply."), ECityAgendaTrigger::Water, true,
        {
            {TEXT("Fund supervised repairs"), TEXT("$29 · utility builds 32% faster for 2 months"), 29, {ECityModifier::UtilityBuild, 32}, 2, 2},
            {TEXT("Put repair crews to a vote"), TEXT("Council vote · proposed law costs $9/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::WaterRepairCrews}
        }},
    {TEXT("Pump training exchange"),
        TEXT("A nearby town proposes a staff training exchange for waterworks."), ECityAgendaTrigger::Water, false,
        {
            {TEXT("Host the workshop"), TEXT("$15 · utility builds 18% faster for 3 months"), 15, {ECityModifier::UtilityBuild, 18}, 3, 1},
            {TEXT("Join a single session"), TEXT("$5 · utility builds 12% faster for 1 month"), 5, {ECityModifier::UtilityBuild, 12}, 1, 0}
        }},
    {TEXT("Mobile clinic visit"),
        TEXT("A clinic team could extend care in neighborhoods served by local facilities."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Fund a full visit"), TEXT("$27 · +32% health benefit for 2 months"), 27, {ECityModifier::Health, 32}, 2, 2},
            {TEXT("Sponsor home check-ins"), TEXT("$10 · +2 happiness for 2 months"), 10, {ECityModifier::Happiness, 2}, 2, 1}
        }},
    {TEXT("Health screening weekend"),
        TEXT("A volunteer team asks for supplies for a weekend of health screening."), ECityAgendaTrigger::Civic, false,
        {
            {TEXT("Fund screening supplies"), TEXT("$13 · +20% health benefit for 2 months"), 13, {ECityModifier::Health, 20}, 2, 1},
            {TEXT("Put screenings to a vote"), TEXT("Council vote · proposed law costs $10/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::HealthScreening}
        }},
    {TEXT("Fire safety open day"),
        TEXT("Local crews want funding for home visits and a public open day."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Fund home visits"), TEXT("$20 · +25% safety benefit for 2 months"), 20, {ECityModifier::Safety, 25}, 2, 2},
            {TEXT("Hold an open day"), TEXT("$8 · +2 happiness for 1 month"), 8, {ECityModifier::Happiness, 2}, 1, 1}
        }},
    {TEXT("Preparedness drill"),
        TEXT("Regional safety crews can help run a drill with local staff."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Run the full drill"), TEXT("$20 · +20% safety benefit for 3 months"), 20, {ECityModifier::Safety, 20}, 3, 1},
            {TEXT("Share equipment instead"), TEXT("+$12 · safety benefit −8% for 1 month"), -12, {ECityModifier::Safety, -8}, 1, -1}
        }},
    {TEXT("Tutoring petition"),
        TEXT("Families ask for support for students after the school day."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Hire extra tutors"), TEXT("$21 · +27% education benefit for 2 months"), 21, {ECityModifier::Education, 27}, 2, 2},
            {TEXT("Put tutoring to a vote"), TEXT("Council vote · proposed law costs $7/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::SchoolTutoring}
        }},
    {TEXT("College workshop exchange"),
        TEXT("Visiting instructors offer classes and training places."), ECityAgendaTrigger::Civic, false,
        {
            {TEXT("Fund visiting classes"), TEXT("$28 · +22% education benefit for 3 months"), 28, {ECityModifier::Education, 22}, 3, 1},
            {TEXT("Offer business placements"), TEXT("$12 · +10% shop development for 3 months"), 12, {ECityModifier::ShopGrowth, 10}, 3, 1}
        }},
    {TEXT("Library evening petition"),
        TEXT("Shift workers want evening access to the library."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Run evening sessions"), TEXT("$16 · +28% culture benefit for 2 months"), 16, {ECityModifier::Culture, 28}, 2, 2},
            {TEXT("Put library evenings to a vote"), TEXT("Council vote · proposed law costs $6/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::LibraryEvenings}
        }},
    {TEXT("Riverside arts weekend"),
        TEXT("Artists propose a small exhibition and outdoor performances."), ECityAgendaTrigger::Civic, false,
        {
            {TEXT("Sponsor the exhibition"), TEXT("$32 · +4 happiness for 2 months"), 32, {ECityModifier::Happiness, 4}, 2, 2},
            {TEXT("Run a smaller show"), TEXT("$11 · +14% culture benefit for 2 months"), 11, {ECityModifier::Culture, 14}, 2, 1}
        }},
    {TEXT("Park stewardship petition"),
        TEXT("A residents' group wants tools and funding to care for public spaces."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Provide equipment"), TEXT("$18 · +20% culture benefit for 3 months"), 18, {ECityModifier::Culture, 20}, 3, 2},
            {TEXT("Put stewardship to a vote"), TEXT("Council vote · proposed law costs $8/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::ParkStewardship}
        }},
    {TEXT("Visiting exhibition"),
        TEXT("A regional museum offers a traveling collection with shared running costs."), ECityAgendaTrigger::Civic, false,
        {
            {TEXT("Host the exhibition"), TEXT("$26 · +22% culture benefit for 3 months"), 26, {ECityModifier::Culture, 22}, 3, 1},
            {TEXT("Accept a sponsored display"), TEXT("+$14 · shop tax receipts +5% for 2 months"), -14, {ECityModifier::ShopRevenue, 5}, 2, 0}
        }},
    {TEXT("Main street vacancies"),
        TEXT("Shopkeepers ask for help attracting new tenants."), ECityAgendaTrigger::Shops, true,
        {
            {TEXT("Fund storefront improvements"), TEXT("$28 · +20% shop development for 3 months"), 28, {ECityModifier::ShopGrowth, 20}, 3, 2},
            {TEXT("Put shopfront grants to a vote"), TEXT("Council vote · proposed law costs $12/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::ShopfrontGrants}
        }},
    {TEXT("Weekend market offer"),
        TEXT("Traders ask the town to host a seasonal market."), ECityAgendaTrigger::Shops, false,
        {
            {TEXT("Sponsor local traders"), TEXT("$18 · +4 happiness for 2 months"), 18, {ECityModifier::Happiness, 4}, 2, 2},
            {TEXT("Lease the venue"), TEXT("+$29 · +8% shop tax receipts for 2 months"), -29, {ECityModifier::ShopRevenue, 8}, 2, 0}
        }},
    {TEXT("Starter housing petition"),
        TEXT("Local families ask for help getting new homes built."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Offer a construction rebate"), TEXT("$30 · +24% housing development for 3 months"), 30, {ECityModifier::HomeGrowth, 24}, 3, 2},
            {TEXT("Put starter incentives to a vote"), TEXT("Council vote · proposed law costs $10/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::StarterHomes}
        }},
    {TEXT("Neighborhood welcome day"),
        TEXT("Volunteers want help welcoming households moving into town."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Fund the welcome day"), TEXT("$12 · +3 happiness for 2 months"), 12, {ECityModifier::Happiness, 3}, 2, 2},
            {TEXT("Print a housing guide"), TEXT("$5 · +8% housing development for 2 months"), 5, {ECityModifier::HomeGrowth, 8}, 2, 1}
        }},
    {TEXT("Factory emissions petition"),
        TEXT("Residents near industry ask the city to respond to dirty air."), ECityAgendaTrigger::Industry, true,
        {
            {TEXT("Fund filter retrofits"), TEXT("$30 · industrial pollution −30% for 3 months"), 30, {ECityModifier::IndustryPollution, -30}, 3, 2},
            {TEXT("Put inspections to a vote"), TEXT("Council vote · proposed law costs $9/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::IndustrialInspection}
        }},
    {TEXT("Supplier contract offer"),
        TEXT("A manufacturer offers temporary benefits for hosting its distribution work."), ECityAgendaTrigger::Industry, false,
        {
            {TEXT("Accept the service fee"), TEXT("+$48 · industrial pollution +18% for 2 months"), -48, {ECityModifier::IndustryPollution, 18}, 2, -2},
            {TEXT("Negotiate a cleaner deal"), TEXT("+$24 · industrial pollution +6% for 2 months"), -24, {ECityModifier::IndustryPollution, 6}, 2, 0}
        }},
    {TEXT("Factory expansion talks"),
        TEXT("Regional firms would expand if the city helps train new workers."), ECityAgendaTrigger::Industry, false,
        {
            {TEXT("Co-fund the training"), TEXT("$24 · +20% industry development for 3 months"), 24, {ECityModifier::IndustryGrowth, 20}, 3, 1},
            {TEXT("Negotiate shared fees"), TEXT("+$19 · +7% industry tax receipts for 3 months"), -19, {ECityModifier::IndustryRevenue, 7}, 3, 0}
        }},
    {TEXT("Freight noise petition"),
        TEXT("Residents want relief from late-night delivery noise."), ECityAgendaTrigger::Industry, true,
        {
            {TEXT("Put quiet hours to a vote"), TEXT("Council vote · proposed law costs $4/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::QuietHours},
            {TEXT("Fund a daytime pilot"), TEXT("$14 · +3 happiness for 2 months"), 14, {ECityModifier::Happiness, 3}, 2, 1}
        }},
    {TEXT("Bulk recycling buyer"),
        TEXT("A regional buyer offers to take more sorted material from town."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Reserve handling capacity"), TEXT("$21 · +24% local waste capacity for 3 months"), 21, {ECityModifier::WasteCapacity, 24}, 3, 1},
            {TEXT("Sell sorting rights"), TEXT("+$22 · sort an extra unit per lot for 2 months"), -22, {ECityModifier::RecyclingSort, 1}, 2, 0}
        }},
    {TEXT("Public budget workshop"),
        TEXT("Residents want an opportunity to discuss the city's spending priorities."), ECityAgendaTrigger::Homes, true,
        {
            {TEXT("Host a public workshop"), TEXT("$12 · +2 happiness for 2 months; builds trust"), 12, {ECityModifier::Happiness, 2}, 2, 3},
            {TEXT("Publish the minutes"), TEXT("Free · modest increase in public trust"), 0, {ECityModifier::None, 0}, 0, 1}
        }},
    {TEXT("Regional small-town grant"),
        TEXT("The region offers a choice of help with community services or business growth."), ECityAgendaTrigger::Open, false,
        {
            {TEXT("Request a service grant"), TEXT("+$30 · +10% culture benefit for 2 months"), -30, {ECityModifier::Culture, 10}, 2, 1},
            {TEXT("Request a business grant"), TEXT("+$30 · +10% shop development for 2 months"), -30, {ECityModifier::ShopGrowth, 10}, 2, 1}
        }},
    {TEXT("Clean streets pledge"),
        TEXT("A civic group wants the city to reduce waste before it reaches the curb."), ECityAgendaTrigger::Waste, true,
        {
            {TEXT("Put waste prevention to a vote"), TEXT("Council vote · proposed law costs $8/month"), 0, {ECityModifier::None, 0}, 0, 0, ECityOrdinance::WastePrevention},
            {TEXT("Run a short campaign"), TEXT("$12 · prevent 1 unit per lot for 2 months"), 12, {ECityModifier::WasteReduction, 1}, 2, 1}
        }},
    {TEXT("Factory night school"), TEXT("Mill workers ask for evening classes after the shift."), ECityAgendaTrigger::Open, true,
        {{TEXT("Hire a schoolmaster"), TEXT("$24, education improves for three months"), 24, {ECityModifier::Education, 15}, 3, 2},
         {TEXT("Open the reading room"), TEXT("$8, happiness rises for one month"), 8, {ECityModifier::Happiness, 2}, 1, 1}}, true},
    {TEXT("Railway goods fair"), TEXT("Merchants want a fair beside the goods yard."), ECityAgendaTrigger::Open, true,
        {{TEXT("Fund the fair"), TEXT("$22, higher shop receipts for three months"), 22, {ECityModifier::ShopRevenue, 10}, 3, 2},
         {TEXT("Lease the stalls"), TEXT("+$14, modest shop growth for one month"), -14, {ECityModifier::ShopGrowth, 3}, 1, 1}}, true}
};

constexpr FCityPromiseSpec Promises[] = {
    {TEXT("Affordable home taxes"), TEXT("Keep home tax at 9% or below.")},
    {TEXT("Support local shops"), TEXT("Keep commercial tax at 8% or below.")},
    {TEXT("Connect our roads"), TEXT("Keep at least 9 in 10 tracked lots road-connected.")},
    {TEXT("Reliable power"), TEXT("Keep at least 9 in 10 tracked lots powered.")},
    {TEXT("Running water"), TEXT("Keep at least 9 in 10 tracked lots watered.")},
    {TEXT("Clear the garbage"), TEXT("Finish the month with no garbage warnings.")},
    {TEXT("Fund community health"), TEXT("Fund Health at 110% or more with a clinic or hospital online.")},
    {TEXT("Invest in education"), TEXT("Fund Education at 110% or more with a school or college online.")},
    {TEXT("Keep neighborhoods safe"), TEXT("Fund Safety at 110% or more with a police or fire station online.")},
    {TEXT("Back local culture"), TEXT("Fund Culture at 110% or more with a park, library or museum.")},
    {TEXT("Balance the budget"), TEXT("Finish with a nonnegative monthly operating balance.")},
    {TEXT("Expand recycling"), TEXT("Have an active recycling pickup law and an online recycling centre.")}
};
static_assert(UE_ARRAY_COUNT(Laws) == CityOrdinanceCount && CityOrdinanceCount < 64);
static_assert(UE_ARRAY_COUNT(AgendaCards) < 64);
static_assert(UE_ARRAY_COUNT(Promises) == CityPromiseCount);

constexpr int32 MaxAgenda = 4;
constexpr int32 MaxPrograms = 24;
constexpr int32 MaxNews = 18;
constexpr int32 MaxPledges = 2;
constexpr int32 VotersPerHome = 5;
constexpr int32 ElectionTermMonths = 6;

int32 FutureMonth(int32 Month, int32 Offset)
{
    return int32(FMath::Min<int64>(int64(Month) + Offset, MAX_int32));
}

bool HasMajority(uint8 Mask)
{
    return FCityGrid::CouncilYesCount(Mask) > CityCouncilSeats / 2;
}
}

const TCHAR* CityCouncilSeatName(int32 Seat)
{
    static constexpr const TCHAR* Seats[] = {
        TEXT("Finance"), TEXT("Neighborhoods"), TEXT("Public Works"), TEXT("Environment"), TEXT("Local Business")
    };
    static_assert(UE_ARRAY_COUNT(Seats) == CityCouncilSeats);
    return Seats[Seat];
}

TConstArrayView<FCityAgendaSpec> CityAgendaCatalog()
{
    return AgendaCards;
}

const FCityPromiseSpec& CityPromiseSpec(ECityPromise Promise)
{
    return Promises[static_cast<int32>(Promise)];
}

const FCityOrdinanceSpec& FCityGrid::OrdinanceSpec(ECityOrdinance Ordinance)
{
    return Laws[static_cast<int32>(Ordinance)];
}

int32 FCityGrid::CouncilYesCount(uint8 Mask)
{
    int32 Count = 0;
    for (int32 Seat = 0; Seat < CityCouncilSeats; ++Seat)
    {
        Count += (Mask >> Seat) & 1u;
    }
    return Count;
}

float FCityGrid::ModifierScale(ECityModifier Kind) const
{
    return FMath::Clamp(1.0f + Modifier(Kind) * 0.01f, 0.25f, 2.50f);
}

void FCityGrid::RefreshModifiers()
{
    FMemory::Memzero(LawAndProgramEffects);
    const auto Add = [this](FCityPolicyEffect Effect)
    {
        LawAndProgramEffects[static_cast<int32>(Effect.Kind)] += Effect.Amount;
    };
    for (int32 Index = 0; Index < CityOrdinanceCount; ++Index)
    {
        if (IsOrdinanceActive(ECityOrdinance(Index)))
        {
            Add(Laws[Index].Primary);
            Add(Laws[Index].Secondary);
        }
    }
    for (const FCityProgram& Program : Politics.Programs)
    {
        if (Program.EndMonth >= Month)
        {
            Add({ECityModifier(Program.Modifier), Program.Amount});
        }
    }
}

int32 FCityGrid::TaxRevenue(int32 TaxBase, int32 Rate)
{
    return (TaxBase * Rate + CityStartingTaxRate / 2) / CityStartingTaxRate;
}

FCityMonthlyReport FCityGrid::GetDraftForecast() const
{
    FCityMonthlyReport Report = BudgetForecast;
    if (Politics.bBudgetDraft)
    {
        Report.DepartmentCosts = 0;
        for (int32 Department = 0; Department < CityDepartmentCount; ++Department)
        {
            Report.DepartmentCosts += GetDraftDepartmentCost(ECityDepartment(Department));
        }
        for (int32 Zone = 0; Zone < 3; ++Zone)
        {
            Report.Taxes[Zone] = TaxRevenue(CurrentTaxBases[Zone], Politics.Draft.TaxRates[Zone]);
        }
    }
    return Report;
}

int32 FCityGrid::GetDraftDepartmentCost(ECityDepartment Department) const
{
    const int32 Index = static_cast<int32>(Department);
    return (UnfundedDepartmentCosts[Index] * GetBudgetDraft().Funding[Index] + 50) / 100;
}

bool FCityGrid::EditDraftTax(int32 Zone, int32 Rate)
{
    if (Zone < 0 || Zone >= 3 || Rate < MinTaxRate || Rate > MaxTaxRate || Rate == GetBudgetDraft().TaxRates[Zone])
    {
        return false;
    }
    if (!Politics.bBudgetDraft) Politics.Draft = Policies;
    Politics.Draft.TaxRates[Zone] = Rate;
    Politics.bBudgetDraft = Politics.Draft.TaxRates != Policies.TaxRates || Politics.Draft.Funding != Policies.Funding;
    return true;
}

bool FCityGrid::EditDraftFunding(ECityDepartment Department, int32 Funding)
{
    const int32 Index = static_cast<int32>(Department);
    if (Index >= CityDepartmentCount || Funding < MinFunding || Funding > MaxFunding || Funding == GetBudgetDraft().Funding[Index])
    {
        return false;
    }
    if (!Politics.bBudgetDraft) Politics.Draft = Policies;
    Politics.Draft.Funding[Index] = Funding;
    Politics.bBudgetDraft = Politics.Draft.TaxRates != Policies.TaxRates || Politics.Draft.Funding != Policies.Funding;
    return true;
}

bool FCityGrid::DiscardBudgetDraft()
{
    const bool bWasDrafting = Politics.bBudgetDraft;
    Politics.bBudgetDraft = false;
    return bWasDrafting;
}

bool FCityGrid::VoteBudget()
{
    if (!Politics.bBudgetDraft)
    {
        return false;
    }
    const FCityMonthlyReport Forecast = GetDraftForecast();
    const FIntVector Taxes = Politics.Draft.TaxRates - Policies.TaxRates;
    const auto FundingDelta = [this](ECityDepartment Department)
    {
        const int32 Index = static_cast<int32>(Department);
        return Politics.Draft.Funding[Index] - Policies.Funding[Index];
    };
    const int32 BalanceDelta = Forecast.OperatingBalance() - BudgetForecast.OperatingBalance();
    const int32 ServiceDelta = FundingDelta(ECityDepartment::Utilities) + FundingDelta(ECityDepartment::Sanitation)
        + FundingDelta(ECityDepartment::Streets);
    const int32 CivicDelta = FundingDelta(ECityDepartment::Health) + FundingDelta(ECityDepartment::Education)
        + FundingDelta(ECityDepartment::Safety) + FundingDelta(ECityDepartment::Culture);
    const float CouncilConfidence = 0.12f * Politics.Trust
        + (Politics.LastElection.Voters > 0 ? (Politics.LastElection.Won() ? 1.0f : -2.0f) : 0.0f);
    const float Scores[CityCouncilSeats] = {
        5.0f + BalanceDelta * .19f + FMath::Min(Forecast.OperatingBalance(), 0) * .14f,
        6.0f - 1.9f * Taxes.X + CivicDelta * .10f + ServiceDelta * .035f,
        5.0f + ServiceDelta * .15f + CivicDelta * .045f + FMath::Min(Forecast.OperatingBalance(), 0) * .05f,
        5.0f + FundingDelta(ECityDepartment::Sanitation) * .18f + FundingDelta(ECityDepartment::Culture) * .12f
            + FundingDelta(ECityDepartment::Utilities) * .08f + .55f * Taxes.Z,
        6.0f - 1.8f * Taxes.Y - 1.4f * Taxes.Z + FundingDelta(ECityDepartment::Streets) * .06f
    };
    FCityVoteRecord Vote;
    Vote.Kind = uint8(ECityVoteKind::Budget);
    Vote.Month = Month;
    for (int32 Seat = 0; Seat < CityCouncilSeats; ++Seat)
    {
        if (Scores[Seat] + CouncilConfidence >= 0.0f) Vote.YesMask |= 1u << Seat;
    }
    Politics.LastBudgetVote = Vote;
    if (HasMajority(Vote.YesMask))
    {
        Policies.Funding = Politics.Draft.Funding;
        Policies.TaxRates = Politics.Draft.TaxRates;
        Politics.bBudgetDraft = false;
        RefreshEnvironment();
        RefreshDemandAndBudget();
    }
    PublishCouncilVote(Vote);
    return true;
}

bool FCityGrid::VoteLaw(ECityOrdinance Law)
{
    const int32 Index = static_cast<int32>(Law);
    if (Index >= CityOrdinanceCount)
    {
        return false;
    }
    const bool bRepeal = IsOrdinanceActive(Law);
    const FCityOrdinanceSpec& Spec = Laws[Index];
    const int32 Direction = bRepeal ? -1 : 1;
    const int32 Cost = Direction * Spec.MonthlyCost;
    const auto Change = [&](ECityModifier Kind)
    {
        return Direction * ((Spec.Primary.Kind == Kind ? Spec.Primary.Amount : 0)
            + (Spec.Secondary.Kind == Kind ? Spec.Secondary.Amount : 0));
    };
    const float CouncilConfidence = 0.12f * Politics.Trust
        + (Politics.LastElection.Voters > 0 ? (Politics.LastElection.Won() ? 1.0f : -2.0f) : 0.0f);
    const int32 ForecastBalance = BudgetForecast.OperatingBalance() - Cost;
    const float Scores[CityCouncilSeats] = {
        5.0f - .25f * Cost + .15f * FMath::Min(ForecastBalance, 0),
        5.0f + 1.50f * Change(ECityModifier::Happiness) + .20f * Change(ECityModifier::Health)
            + .14f * (Change(ECityModifier::Safety) + Change(ECityModifier::Education) + Change(ECityModifier::Culture)),
        5.0f + .20f * Change(ECityModifier::WasteCapacity) + .16f * Change(ECityModifier::UtilityBuild)
            + .20f * Change(ECityModifier::StreetSpeed) + 2.0f * Change(ECityModifier::WasteReduction),
        4.0f - .24f * Change(ECityModifier::IndustryPollution) + 2.5f * Change(ECityModifier::RecyclingSort)
            + 2.5f * Change(ECityModifier::WasteReduction) + .18f * Change(ECityModifier::Culture),
        5.0f + .42f * (Change(ECityModifier::ShopGrowth) + Change(ECityModifier::IndustryGrowth))
            + .22f * (Change(ECityModifier::ShopRevenue) + Change(ECityModifier::IndustryRevenue)) - .08f * Cost
    };
    FCityVoteRecord Vote;
    Vote.Kind = uint8(bRepeal ? ECityVoteKind::Repeal : ECityVoteKind::Enact);
    Vote.Law = uint8(Law);
    Vote.Month = Month;
    for (int32 Seat = 0; Seat < CityCouncilSeats; ++Seat)
    {
        if (Scores[Seat] + CouncilConfidence >= 0.0f) Vote.YesMask |= 1u << Seat;
    }
    Politics.LastLawVote = Vote;
    if (HasMajority(Vote.YesMask)) ToggleOrdinance(Law);
    PublishCouncilVote(Vote);
    return true;
}

void FCityGrid::PublishCouncilVote(const FCityVoteRecord& Vote)
{
    const bool bBudget = Vote.Kind == uint8(ECityVoteKind::Budget);
    const FString Subject = bBudget ? FString(TEXT("Budget")) : FString(Laws[Vote.Law].Name);
    const int32 Yes = CouncilYesCount(Vote.YesMask);
    const bool bPassed = HasMajority(Vote.YesMask);
    const TCHAR* Outcome = !bPassed ? TEXT("declined") : bBudget ? TEXT("approved")
        : Vote.Kind == uint8(ECityVoteKind::Repeal) ? TEXT("repealed") : TEXT("enacted");
    PublishNews(ECityNewsKind::Council, FString::Printf(TEXT("%s %s"), *Subject, Outcome),
        FString::Printf(TEXT("Council voted %d–%d. %s"), Yes, CityCouncilSeats - Yes,
            bPassed ? TEXT("The changes take effect immediately.") : TEXT("The existing policy stays in force.")));
}

bool FCityGrid::TogglePledge(ECityPromise Promise)
{
    StartPolitics();
    if (static_cast<int32>(Promise) >= CityPromiseCount || int64(Month) + 1 >= Politics.NextElection)
    {
        return false;
    }
    const int32 Existing = Politics.Pledges.IndexOfByPredicate([Promise](const FCityPledge& Pledge) { return Pledge.Promise == uint8(Promise); });
    if (Existing != INDEX_NONE)
    {
        if (Politics.Pledges[Existing].ClosesReviewed > 0)
        {
            return false;
        }
        Politics.Pledges.RemoveAt(Existing);
        return true;
    }
    if (Politics.Pledges.Num() >= MaxPledges)
    {
        return false;
    }
    FCityPledge& Pledge = Politics.Pledges.AddDefaulted_GetRef();
    Pledge.Promise = uint8(Promise);
    return true;
}

bool FCityGrid::IsPromiseMet(ECityPromise Promise) const
{
    const auto Reliable = [this](int32 Missing) { return ServiceNeeds.TrackedLots > 0 && Missing * 10 <= ServiceNeeds.TrackedLots; };
    switch (Promise)
    {
    case ECityPromise::HomeTax: return Policies.TaxRates.X <= 9;
    case ECityPromise::ShopTax: return Policies.TaxRates.Y <= 8;
    case ECityPromise::Roads: return Reliable(ServiceNeeds.MissingRoad);
    case ECityPromise::Power: return Reliable(ServiceNeeds.MissingPower);
    case ECityPromise::Water: return Reliable(ServiceNeeds.MissingWater);
    case ECityPromise::Waste: return ServiceNeeds.TrackedLots > 0 && ServiceNeeds.GarbageLots == 0;
    case ECityPromise::Health: return GetFunding(ECityDepartment::Health) >= 110
        && (HasOnlineCivic(ECityUse::Clinic) || HasOnlineCivic(ECityUse::Hospital));
    case ECityPromise::Education: return GetFunding(ECityDepartment::Education) >= 110
        && (HasOnlineCivic(ECityUse::School) || HasOnlineCivic(ECityUse::College));
    case ECityPromise::Safety: return GetFunding(ECityDepartment::Safety) >= 110
        && (HasOnlineCivic(ECityUse::Police) || HasOnlineCivic(ECityUse::Fire));
    case ECityPromise::Culture: return GetFunding(ECityDepartment::Culture) >= 110
        && (HasOnlineCivic(ECityUse::Library) || HasOnlineCivic(ECityUse::Museum)
            || Cells.ContainsByPredicate([](const FCityCell& Cell) { return Cell.Use == ECityUse::Park; }));
    case ECityPromise::Balanced: return LastBudget.Month > 0 && LastBudget.OperatingBalance() >= 0;
    case ECityPromise::Recycling: return IsOrdinanceActive(ECityOrdinance::RecyclingPickup) && HasOnlineCivic(ECityUse::Recycling);
    default: return false;
    }
}

FCityElectionPoll FCityGrid::GetElectionPoll() const
{
    FCityElectionPoll Poll;
    const bool bHistoricHomes = HasEraCampaign() && !IsVillage();
    Poll.Electorate = (bHistoricHomes ? IndustrialHouseholds() : OccupiedHomes) * VotersPerHome;
    if (Poll.Electorate == 0) return Poll;
    Poll.Happiness = ((bHistoricHomes ? float(IndustrialHappiness()) : ResidentHappiness.Get(60.0f)) - 60.0f) * .68f;
    const float WeightedTax = .66f * Policies.TaxRates.X + .22f * Policies.TaxRates.Y + .12f * Policies.TaxRates.Z;
    const float Excess = WeightedTax - GetSupportedTaxRate();
    Poll.Tax = Excess > 0.0f ? -1.6f * Excess : FMath::Min(3.0f, -.5f * Excess);
    const float Tracked = FMath::Max(1, ServiceNeeds.TrackedLots + (bHistoricHomes ? Village.Report.Households : 0));
    const int32 Unserved = ServiceNeeds.MissingServices + (bHistoricHomes ? Village.Report.Households - Village.Report.Watered : 0);
    Poll.Services = 8.0f - 16.0f * (Unserved / Tracked) - 6.0f * (ServiceNeeds.GarbageLots / Tracked);
    for (const FCityPledge& Pledge : Politics.Pledges)
    {
        const bool bOnTrack = IsPromiseMet(ECityPromise(Pledge.Promise)) && Pledge.ClosesKept * 3 >= Pledge.ClosesReviewed * 2;
        Poll.Promises += bOnTrack ? 5.5f : -7.5f;
    }
    Poll.Trust = Politics.Trust * .45f;
    Poll.Support = FMath::Clamp(50.0f + Poll.Happiness + Poll.Tax + Poll.Services + Poll.Promises + Poll.Trust, 5.0f, 95.0f);
    return Poll;
}

void FCityGrid::RunElection()
{
    const FCityElectionPoll Poll = GetElectionPoll();
    if (Poll.Electorate == 0)
    {
        Politics.NextElection = FutureMonth(Month, 1);
        return;
    }
    FRandomStream Random(Politics.RandomSeed);
    FCityElectionResult Result;
    Result.Month = Month;
    const float CityMood = HasEraCampaign() ? float(IndustrialHappiness()) : ResidentHappiness.Get(60.0f);
    for (const FCityCell& Cell : Cells)
    {
        if ((Cell.Use != ECityUse::Residential && Cell.Use != ECityUse::VillageCottage) || !Cell.bOccupied) continue;
        const float Mood = .32f * (Cell.Happiness - CityMood);
        const float LocalSupport = FMath::Clamp(Poll.Support + Mood, 2.0f, 98.0f);
        for (int32 Voter = 0; Voter < VotersPerHome; ++Voter)
        {
            if (Random.FRand() < .84f)
            {
                ++Result.Voters;
                Result.ForMayor += Random.FRand() * 100.0f < LocalSupport;
            }
        }
    }
    if (Result.Voters == 0)
    {
        Result.Voters = 1;
        Result.ForMayor = Random.FRand() * 100.0f < Poll.Support;
    }
    for (const FCityPledge& Pledge : Politics.Pledges)
    {
        if (Pledge.ClosesReviewed > 0 && Pledge.ClosesKept * 3 >= Pledge.ClosesReviewed * 2
            && IsPromiseMet(ECityPromise(Pledge.Promise))) ++Result.Kept;
        else ++Result.Broken;
    }
    Politics.RandomSeed = Random.GetCurrentSeed();
    Politics.LastElection = Result;
    Politics.NextElection = FutureMonth(Month, ElectionTermMonths);
    Politics.Pledges.Reset();
    PublishNews(ECityNewsKind::Election, Result.Won() ? TEXT("Mayor re-elected") : TEXT("New council majority"),
        FString::Printf(TEXT("%d of %d ballots backed the mayor. %d promises kept, %d broken. %s"),
            Result.ForMayor, Result.Voters, Result.Kept, Result.Broken,
            Result.Won() ? TEXT("The council gives you a stronger mandate.") : TEXT("You stay in charge of the city with a tougher council.")));
}

void FCityGrid::PublishNews(ECityNewsKind Kind, FString Title, FString Detail)
{
    if (Politics.News.Num() >= MaxNews) Politics.News.RemoveAt(0, 1, EAllowShrinking::No);
    FCityNewsItem& Item = Politics.News.AddDefaulted_GetRef();
    Politics.NewsSequence = FutureMonth(Politics.NewsSequence, 1);
    Item.Sequence = Politics.NewsSequence;
    Item.Kind = uint8(Kind);
    Item.Month = Month;
    Item.Title = MoveTemp(Title);
    Item.Detail = MoveTemp(Detail);
}

bool FCityGrid::IsAgendaEligible(ECityAgendaTrigger Trigger) const
{
    switch (Trigger)
    {
    case ECityAgendaTrigger::Waste: return ServiceNeeds.GarbageLots > 0;
    case ECityAgendaTrigger::Roads: return ServiceNeeds.MissingRoad > 0;
    case ECityAgendaTrigger::Power: return ServiceNeeds.MissingPower > 0;
    case ECityAgendaTrigger::Water: return ServiceNeeds.MissingWater > 0;
    case ECityAgendaTrigger::Homes: return IndustrialHouseholds() > 0;
    case ECityAgendaTrigger::Shops: return CurrentTaxBases.Y > 0;
    case ECityAgendaTrigger::Industry: return CurrentTaxBases.Z > 0;
    case ECityAgendaTrigger::Civic: return OnlineCivic != 0;
    default: return true;
    }
}

FIntPoint FCityGrid::AgendaLot(ECityAgendaTrigger Trigger) const
{
    if (Trigger >= ECityAgendaTrigger::Waste && Trigger <= ECityAgendaTrigger::Water)
    {
        constexpr ECityService Services[] = {ECityService::Garbage, ECityService::Road, ECityService::Power, ECityService::Water};
        const TConstArrayView<FIntPoint> Lots = GetServiceGaps(Services[static_cast<int32>(Trigger) - 1]);
        return Lots.IsEmpty() ? FIntPoint(-1, -1) : Lots[0];
    }
    const int32 Tile = Cells.IndexOfByPredicate([Trigger](const FCityCell& Cell)
    {
        switch (Trigger)
        {
        case ECityAgendaTrigger::Homes: return (Cell.Use == ECityUse::Residential || Cell.Use == ECityUse::VillageCottage) && Cell.bOccupied;
        case ECityAgendaTrigger::Shops: return Cell.Use == ECityUse::Commercial && Cell.bOccupied;
        case ECityAgendaTrigger::Industry: return Cell.Use == ECityUse::Industrial && Cell.bOccupied;
        case ECityAgendaTrigger::Civic: return Cell.IsCivicOnline();
        default: return false;
        }
    });
    return Tile == INDEX_NONE ? FIntPoint(-1, -1) : PositionAt(Tile);
}

void FCityGrid::StartPolitics()
{
    if (Politics.NextElection != 0)
    {
        return;
    }
    Politics.NextElection = FutureMonth(Month, 3);
    Politics.NextAgenda = Month;
    if (Politics.RandomSeed == 0) Politics.RandomSeed = int32(FPlatformTime::Cycles());
    DrawAgenda();
}

void FCityGrid::DrawAgenda()
{
    if (Politics.Agenda.Num() >= MaxAgenda)
    {
        Politics.NextAgenda = FutureMonth(Month, 1);
        return;
    }
    TArray<int32, TInlineAllocator<UE_ARRAY_COUNT(AgendaCards)>> Eligible;
    TArray<int32, TInlineAllocator<UE_ARRAY_COUNT(AgendaCards)>> Fresh;
    for (int32 Card = 0; Card < UE_ARRAY_COUNT(AgendaCards); ++Card)
    {
        if ((AgendaCards[Card].bIndustrialOnly && GetEra() != ECityEra::Industrial) || !IsAgendaEligible(AgendaCards[Card].Trigger) ||
            Politics.Agenda.ContainsByPredicate([Card](const FCityAgendaItem& Item) { return Card == Item.Card; }))
        {
            continue;
        }
        Eligible.Add(Card);
        if ((Politics.AgendaSeen & (uint64(1) << Card)) == 0) Fresh.Add(Card);
    }
    if (Eligible.IsEmpty())
    {
        Politics.NextAgenda = FutureMonth(Month, 1);
        return;
    }
    if (Fresh.IsEmpty())
    {
        Politics.AgendaSeen = 0;
        Fresh = MoveTemp(Eligible);
    }
    FRandomStream Random(Politics.RandomSeed);
    const int32 Card = Fresh[Random.RandHelper(Fresh.Num())];
    const FCityAgendaSpec& Spec = AgendaCards[Card];
    FCityAgendaItem& Item = Politics.Agenda.AddDefaulted_GetRef();
    Item.Card = Card;
    Item.Deadline = FutureMonth(Month, 2);
    Item.Lot = AgendaLot(Spec.Trigger);
    Politics.AgendaSeen |= uint64(1) << Card;
    Politics.NextAgenda = FutureMonth(Month, Random.RandRange(1, 2));
    Politics.RandomSeed = Random.GetCurrentSeed();
    PublishNews(ECityNewsKind::Agenda, Spec.Title, Spec.Detail);
}

bool FCityGrid::CanChooseAgenda(int32 Card, int32 Choice) const
{
    if (Card < 0 || Card >= UE_ARRAY_COUNT(AgendaCards) || Choice < 0 || Choice > 2
        || !Politics.Agenda.ContainsByPredicate([Card](const FCityAgendaItem& Entry) { return Entry.Card == Card; }))
    {
        return false;
    }
    if (Choice == 2) return true;
    const FCityAgendaChoice& Option = AgendaCards[Card].Choices[Choice];
    return (Option.Cost <= 0 || Cash >= Option.Cost)
        && (Option.Duration == 0 || Politics.Programs.Num() < MaxPrograms)
        && (Option.Law == ECityOrdinance::Count || !IsOrdinanceActive(Option.Law));
}

bool FCityGrid::DecideAgenda(int32 Card, int32 Choice)
{
    if (!CanChooseAgenda(Card, Choice))
    {
        return false;
    }
    const FCityAgendaSpec& Spec = AgendaCards[Card];
    Politics.Agenda.RemoveAll([Card](const FCityAgendaItem& Entry) { return Entry.Card == Card; });
    if (Choice == 2)
    {
        if (Spec.bPetition) Politics.Trust = FMath::Max(-20, Politics.Trust - 1);
        PublishNews(ECityNewsKind::Resolution, Spec.Title, TEXT("The mayor declined the request."));
        return true;
    }
    const FCityAgendaChoice& Option = Spec.Choices[Choice];
    if (Option.Law != ECityOrdinance::Count)
    {
        return VoteLaw(Option.Law);
    }
    const int32 BeforeCash = Cash;
    Cash = FMath::Clamp(Cash - Option.Cost, -1000000000, 1000000000);
    Politics.EventCash += Cash - BeforeCash;
    BudgetForecast.EventCash = Politics.EventCash;
    Politics.Trust = FMath::Clamp(Politics.Trust + Option.Trust, -20, 20);
    if (Option.Duration > 0)
    {
        FCityProgram& Program = Politics.Programs.AddDefaulted_GetRef();
        Program.Modifier = uint8(Option.Effect.Kind);
        Program.Amount = Option.Effect.Amount;
        Program.EndMonth = FutureMonth(Month, Option.Duration - 1);
        RefreshModifiers();
        RefreshEnvironment();
        RefreshDemandAndBudget();
    }
    PublishNews(ECityNewsKind::Resolution, Spec.Title, FString::Printf(TEXT("%s. %s"), Option.Label, Option.Summary));
    return true;
}

void FCityGrid::AdvancePolitics()
{
    for (FCityPledge& Pledge : Politics.Pledges)
    {
        ++Pledge.ClosesReviewed;
        Pledge.ClosesKept += IsPromiseMet(ECityPromise(Pledge.Promise));
    }
    if (Month >= Politics.NextElection)
    {
        RunElection();
    }
    Politics.Agenda.RemoveAll([this](const FCityAgendaItem& Item)
    {
        if (Item.Deadline >= Month) return false;
        if (AgendaCards[Item.Card].bPetition) Politics.Trust = FMath::Max(-20, Politics.Trust - 1);
        PublishNews(ECityNewsKind::Resolution, AgendaCards[Item.Card].Title, TEXT("The deadline passed without a decision."));
        return true;
    });
    if (Month >= Politics.NextAgenda) DrawAgenda();
}

bool FCityGrid::ValidatePolicies(const FCityPolicies& Settings)
{
    constexpr uint64 LawMask = (uint64(1) << CityOrdinanceCount) - 1;
    return Settings.TaxRates.GetMin() >= MinTaxRate && Settings.TaxRates.GetMax() <= MaxTaxRate
        && Settings.Funding.Num() == CityDepartmentCount
        && !Settings.Funding.ContainsByPredicate([](int32 Funding) { return Funding < MinFunding || Funding > MaxFunding; })
        && Settings.Ordinances <= 7 && (Settings.ActiveLaws & ~LawMask) == 0;
}

bool FCityGrid::ValidatePolitics(const FCityPoliticsState& State, int32 Month)
{
    if (State.Pledges.Num() > MaxPledges || State.Agenda.Num() > MaxAgenda || State.Programs.Num() > MaxPrograms
        || State.News.Num() > MaxNews || State.Trust < -20 || State.Trust > 20 || State.NewsSequence < 0
        || State.EventCash < -1000000 || State.EventCash > 1000000
        || (State.bBudgetDraft && !ValidatePolicies(State.Draft))
        || (State.NextElection != 0 && State.NextElection < Month) || (State.NextAgenda != 0 && State.NextAgenda < Month))
    {
        return false;
    }
    const auto ValidVote = [Month](const FCityVoteRecord& Vote)
    {
        return Vote.Kind <= uint8(ECityVoteKind::Repeal) && Vote.Law < CityOrdinanceCount
            && Vote.YesMask < (1u << CityCouncilSeats) && Vote.Month >= 0 && Vote.Month <= Month;
    };
    const FCityElectionResult& Election = State.LastElection;
    if (!ValidVote(State.LastBudgetVote) || !ValidVote(State.LastLawVote) || Election.Month < 0 || Election.Month > Month
        || Election.Voters < 0 || Election.Voters > Size * Size * VotersPerHome || Election.ForMayor < 0 || Election.ForMayor > Election.Voters
        || Election.Kept < 0 || Election.Broken < 0 || Election.Kept > MaxPledges || Election.Broken > MaxPledges - Election.Kept)
    {
        return false;
    }
    uint64 Cards = 0;
    for (const FCityAgendaItem& Item : State.Agenda)
    {
        if (Item.Card < 0 || Item.Card >= UE_ARRAY_COUNT(AgendaCards) || Item.Deadline < Month
            || (!Contains(Item.Lot) && Item.Lot != FIntPoint(-1, -1)) || (Cards & (uint64(1) << Item.Card))) return false;
        Cards |= uint64(1) << Item.Card;
    }
    uint64 Commitments = 0;
    for (const FCityPledge& Pledge : State.Pledges)
    {
        if (Pledge.Promise >= CityPromiseCount || Pledge.ClosesReviewed < 0 || Pledge.ClosesReviewed > ElectionTermMonths + 1
            || Pledge.ClosesKept < 0 || Pledge.ClosesKept > Pledge.ClosesReviewed || (Commitments & (uint64(1) << Pledge.Promise))) return false;
        Commitments |= uint64(1) << Pledge.Promise;
    }
    for (const FCityProgram& Program : State.Programs)
    {
        if (Program.Modifier == 0 || Program.Modifier >= uint8(ECityModifier::Count) || Program.Amount < -100 || Program.Amount > 100
            || Program.EndMonth < Month) return false;
    }
    return !State.News.ContainsByPredicate([&](const FCityNewsItem& Item)
    {
        return Item.Sequence <= 0 || Item.Sequence > State.NewsSequence || Item.Month < 1 || Item.Month > Month
            || Item.Kind > uint8(ECityNewsKind::Resolution) || Item.Title.Len() > 128 || Item.Detail.Len() > 512;
    });
}
