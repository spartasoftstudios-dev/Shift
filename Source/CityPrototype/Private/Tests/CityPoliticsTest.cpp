#if WITH_DEV_AUTOMATION_TESTS

#include "CityGrid.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityPoliticsTest, "CityPrototype.Grid.CouncilAndElections",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCityPoliticsTest::RunTest(const FString& Parameters)
{
    FCityGrid Grid;
    const FIntPoint Home(10, 21), Industry(15, 21);
    Grid.Apply({7, 20}, ECityTool::Plant);
    Grid.Apply({17, 20}, ECityTool::Pump);
    for (int32 X = 8; X <= 16; ++X)
    {
        Grid.Apply({X, 20}, ECityTool::Road);
        Grid.Apply({X, 20}, ECityTool::Line);
        Grid.Apply({X, 20}, ECityTool::Pipe);
    }
    Grid.Apply(Home, ECityTool::Residential);
    Grid.Apply({11, 21}, ECityTool::Residential);
    Grid.Apply({12, 21}, ECityTool::Commercial);
    Grid.Apply(Industry, ECityTool::Industrial);
    Grid.RefreshNetworks();
    Grid.AdvanceConstruction(15.0f);
    Grid.AdvanceConstruction(15.0f);
    TestEqual(TEXT("A new term has an election on the calendar"), Grid.GetPolitics().NextElection, Grid.GetMonth() + 3);
    TestEqual(TEXT("The law catalog has thirty ordinances"), CityOrdinanceCount, 30);
    TestEqual(TEXT("The promise catalog has twelve campaign pledges"), CityPromiseCount, 12);
    const auto Catalog = CityAgendaCatalog();
    if (!TestEqual(TEXT("The agenda retains the original thirty-six entries and adds two Industrial decisions"), Catalog.Num(), 38)) return false;
    TestTrue(TEXT("The two Industrial petitions follow the original save-compatible card IDs"),
        Catalog[36].bIndustrialOnly && Catalog[37].bIndustrialOnly);

    const int32 Income = Grid.GetIncome();
    TestTrue(TEXT("Draft changes are allowed before a vote"), Grid.EditDraftTax(0, 9)
        && Grid.EditDraftFunding(ECityDepartment::Health, 110));
    TestTrue(TEXT("Drafting shows a forecast while enacted tax and services stay in force"),
        Grid.GetIncome() == Income && Grid.GetDraftForecast().TaxIncome() > Income
        && Grid.GetFunding(ECityDepartment::Health) == 100);
    TestTrue(TEXT("A moderate budget passes and commits all its provisions"), Grid.VoteBudget()
        && FCityGrid::CouncilYesCount(Grid.GetPolitics().LastBudgetVote.YesMask) >= 3
        && Grid.GetTaxRates().X == 9 && Grid.GetFunding(ECityDepartment::Health) == 110 && !Grid.GetPolitics().bBudgetDraft);
    for (int32 Zone = 0; Zone < 3; ++Zone) Grid.EditDraftTax(Zone, 20);
    for (int32 Department = 0; Department < CityDepartmentCount; ++Department)
    {
        Grid.EditDraftFunding(ECityDepartment(Department), 50);
    }
    TestTrue(TEXT("The council can decline an extreme budget and retain the enacted budget"), Grid.VoteBudget()
        && FCityGrid::CouncilYesCount(Grid.GetPolitics().LastBudgetVote.YesMask) < 3
        && Grid.GetTaxRates().X == 9 && Grid.GetFunding(ECityDepartment::Health) == 110 && Grid.GetPolitics().bBudgetDraft);
    TestTrue(TEXT("A declined draft can be discarded"), Grid.DiscardBudgetDraft() && !Grid.GetPolitics().bBudgetDraft);

    const float BeforePollution = Grid.Find(Industry)->Pollution;
    TestTrue(TEXT("Council approval enacts a law and applies its effects"), Grid.VoteLaw(ECityOrdinance::CleanIndustry)
        && Grid.IsOrdinanceActive(ECityOrdinance::CleanIndustry) && Grid.Find(Industry)->Pollution < BeforePollution);
    TestTrue(TEXT("A later catalog entry can pass and post a fee"), Grid.VoteLaw(ECityOrdinance::HeavyTruckFees)
        && Grid.IsOrdinanceActive(ECityOrdinance::HeavyTruckFees) && Grid.GetBudgetForecast().OrdinanceCosts == -2);
    TestTrue(TEXT("The council can repeal an active ordinance"), Grid.VoteLaw(ECityOrdinance::HeavyTruckFees)
        && !Grid.IsOrdinanceActive(ECityOrdinance::HeavyTruckFees)
        && Grid.GetPolitics().LastLawVote.Kind == uint8(ECityVoteKind::Repeal));

    FCitySnapshot Legacy = Grid.Snapshot();
    Legacy.Policies.Ordinances = 1;
    Legacy.Policies.ActiveLaws = 0;
    Legacy.Politics = {};
    Legacy.Politics.RandomSeed = 654321;
    FCityGrid Match;
    if (!TestTrue(TEXT("Legacy saves migrate previously enacted laws and initialize the civic agenda"), Grid.Restore(Legacy)
        && Match.Restore(Legacy) && Grid.IsOrdinanceActive(ECityOrdinance::RecyclingPickup)
        && !Grid.GetPolitics().Agenda.IsEmpty() && !Match.GetPolitics().Agenda.IsEmpty()))
    {
        return false;
    }
    TestEqual(TEXT("The agenda is reproducible from its saved seed"), Grid.GetPolitics().Agenda[0].Card, Match.GetPolitics().Agenda[0].Card);
    TestTrue(TEXT("A new random request produces an inbox notification"), !Grid.GetPolitics().News.IsEmpty()
        && Grid.GetPolitics().News.Last().Kind == uint8(ECityNewsKind::Agenda));

    const int32 Welcome = CityAgendaCatalog().IndexOfByPredicate([](const FCityAgendaSpec& Card)
    {
        return FCString::Strcmp(Card.Title, TEXT("Neighborhood welcome day")) == 0;
    });
    FCitySnapshot Scenario = Grid.Snapshot();
    Scenario.Politics.Agenda = {FCityAgendaItem()};
    Scenario.Politics.Agenda[0].Card = Welcome;
    Scenario.Politics.Agenda[0].Deadline = Grid.GetMonth() + 2;
    Scenario.Politics.Agenda[0].Lot = Home;
    if (!TestTrue(TEXT("Restore a request with known program effects"), Grid.Restore(Scenario)))
    {
        return false;
    }
    const float Happiness = Grid.GetResidentHappinessAverage().Get(0.0f);
    const int32 Cash = Grid.GetCash();
    TestTrue(TEXT("A selected event option debits cash, changes happiness, and removes the event"),
        Grid.DecideAgenda(Welcome, 0) && Grid.GetCash() == Cash - 12
        && Grid.GetResidentHappinessAverage().Get(0.0f) > Happiness && Grid.GetPolitics().Agenda.IsEmpty());
    TestFalse(TEXT("An event can only be answered once"), Grid.DecideAgenda(Welcome, 0));
    TestTrue(TEXT("An event produces an auditable resolution and next-close ledger entry"), Grid.GetBudgetForecast().EventCash == -12
        && Grid.GetPolitics().News.Last().Kind == uint8(ECityNewsKind::Resolution));

    const FCityElectionPoll BaselinePoll = Grid.GetElectionPoll();
    TestTrue(TEXT("An occupied city has eligible voters and its service quality affects support"),
        BaselinePoll.Electorate > 0 && BaselinePoll.Services > 0.0f);
    Grid.SetTaxRate(0, 20);
    const FCityElectionPoll HighTaxPoll = Grid.GetElectionPoll();
    TestTrue(TEXT("High tax pressure and reduced happiness lower expected support"),
        HighTaxPoll.Tax < BaselinePoll.Tax && HighTaxPoll.Happiness < BaselinePoll.Happiness && HighTaxPoll.Support < BaselinePoll.Support);
    Grid.SetTaxRate(0, 9);
    TestTrue(TEXT("A kept promise improves polling"), Grid.TogglePledge(ECityPromise::HomeTax)
        && Grid.GetElectionPoll().Promises > BaselinePoll.Promises);
    TestTrue(TEXT("An unmet promise lowers polling"), Grid.TogglePledge(ECityPromise::Education)
        && Grid.GetElectionPoll().Promises < BaselinePoll.Promises);
    TestFalse(TEXT("A term is limited to two promises"), Grid.TogglePledge(ECityPromise::Roads));
    Grid.EditDraftTax(1, 7);

    UCityWorkshopSave* Save = NewObject<UCityWorkshopSave>();
    Save->City = Grid.Snapshot();
    TArray<uint8> Bytes;
    TestTrue(TEXT("Serialize the unfinished budget, election and event program"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
    const UCityWorkshopSave* Reloaded = Cast<UCityWorkshopSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    FCityGrid Restored;
    if (!TestNotNull(TEXT("Read the civic-state save"), Reloaded)
        || !TestTrue(TEXT("Restore draft, promises, notifications and programs"), Restored.Restore(Reloaded->City)))
    {
        return false;
    }
    TestTrue(TEXT("Unenacted tax changes survive without affecting current rates"), Restored.GetPolitics().bBudgetDraft
        && Restored.GetBudgetDraft().TaxRates.Y == 7 && Restored.GetTaxRates().Y == 8);
    TestTrue(TEXT("Two commitments and the temporary program survive reload"),
        Restored.GetPolitics().Pledges.Num() == 2 && Restored.GetPolitics().Programs.Num() == 1);
    Restored.AdvanceBudget(FCityGrid::MonthDuration);
    TestEqual(TEXT("The last budget itemizes the event's one-time spending"), Restored.GetLastBudget().EventCash, -12);
    TestFalse(TEXT("A commitment locks after its first review"), Restored.TogglePledge(ECityPromise::HomeTax));
    Restored.AdvanceBudget(2 * FCityGrid::MonthDuration);
    const FCityElectionResult& Ballots = Restored.GetPolitics().LastElection;
    TestTrue(TEXT("The election counts residential ballots and judges campaign performance"),
        Ballots.Voters > 0 && Ballots.Voters <= BaselinePoll.Electorate && Ballots.ForMayor <= Ballots.Voters
        && Ballots.Kept == 1 && Ballots.Broken == 1);
    TestTrue(TEXT("The election schedules a new term and temporary programs expire"), Restored.GetPolitics().NextElection == Restored.GetMonth() + 6
        && Restored.GetPolitics().Pledges.IsEmpty() && Restored.GetPolitics().Programs.IsEmpty());
    TestTrue(TEXT("Election results are published to the inbox"), Restored.GetPolitics().News.ContainsByPredicate([](const FCityNewsItem& Item)
    {
        return Item.Kind == uint8(ECityNewsKind::Election);
    }));
    return true;
}

#endif
