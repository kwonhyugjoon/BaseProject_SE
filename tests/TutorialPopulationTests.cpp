// Exercise the tutorial's internal data without opening its GLFW application.
#define main TutorialApplicationMain
#include "../SimpleGame/SimpleGame.cpp"
#undef main
#include <cassert>
#include <cstdio>

int main()
{
	assert(PersonCount == 38 && MapWidth == 192 && MapHeight == 176);
	BuildTutorialForest();
	BuildTutorialScene();
	Reset();
	MonitorSnapshot snapshot = CaptureMonitorState();
	assert(snapshot.npcs.size() == 45 && snapshot.villages.size() == 5);
	assert(snapshot.villages[0].population == 38 && !snapshot.villages[0].mood.empty());
	assert(snapshot.villages[0].meals == 6 && snapshot.villages[0].funds == 18 &&
	       snapshot.villages[0].mealPrice == 5);
	assert(!snapshot.villages[0].weather.empty() && snapshot.villages[1].mealPrice == 0);
	const auto json = SerializeMonitorSnapshot(snapshot);
	assert(json.find("\"market\":{\"meals\":6,\"funds\":18,\"mealPrice\":5}") !=
	           std::string::npos &&
	       json.find("\"market\":null") != std::string::npos);
	assert(snapshot.villages[1].population == 3 && snapshot.npcs[38].state == "inactive_area");
	assert(!snapshot.huntingLoaded && snapshot.npcs[0].state == "waiting");
	dialogue.clear();
	assert(CaptureMonitorState().npcs[0].state == "standing");
	inFirstLevel = true;
	assert(CaptureMonitorState().npcs[0].state == "inactive_area");
	inFirstLevel = false;
	paused = true;
	assert(CaptureMonitorState().npcs[0].state == "paused");
	paused = false;
	for (Stage expected : {Elder, Scout, Rune, Fragment, Fisher})
		assert(questJournal.CompleteStep(expected));
	assert(questJournal.ChooseLake(2));
	assert(CaptureMonitorState().villages[0].lakeChoice == "close");
	questJournal.Reset();
	dialogue.clear();
	const Point restingPlayer = player;
	std::array<bool, PersonCount> moved = {};
	for (int i = 3; i < PersonCount; ++i)
	{
		const Person& person = people[i];
		assert(person.path.size() >= 2 && Distance(person.path.back(), person.home) >= 4.f);
		for (size_t point = 1; point < person.path.size(); ++point)
			assert(PersonPathClear(person.path[point - 1], person.path[point]));
	}
	for (int step = 0; step < 360; ++step)
	{
		elapsed += 1.f / 30;
		tutorialScene.Update(1.f / 30);
		for (int i = 3; i < PersonCount; ++i)
		{
			assert(CanWalk(people[i].p));
			moved[i] = moved[i] || Distance(people[i].p, people[i].home) > .2f;
		}
	}
	assert(Distance(player, restingPlayer) == 0);
	int distant = 0;
	for (int i = 3; i < PersonCount; ++i)
		if (Distance(people[i].home, restingPlayer) > 60.f)
		{
			++distant;
			assert(moved[i]);
		}
	assert(distant > 0 && std::count(moved.begin() + 3, moved.end(), true) >= 32);
	for (int i = 0; i < 3; ++i)
		assert(Distance(people[i].p, people[i].home) == 0);

	Reset(false);
	player = people[1].home;
	Person& worker = people[3];
	worker.supplies = 1;
	bool worked = false, returned = false;
	for (int step = 0; step < 1800 && !returned; ++step)
	{
		UpdatePerson(3, 1.f / 30);
		if (worker.phase == PersonPhase::AtDestination)
		{
			assert(Distance(worker.p, worker.path.back()) < .1f &&
			       PersonMonitorState(3) == "working");
			worked = true;
		}
		returned = worked && worker.phase == PersonPhase::Rest;
	}
	assert(worked && returned && Distance(worker.p, worker.home) < .1f);
	assert(worker.supplies == 0 && firstLevel.World().market.meals == 7);

	Reset(false);
	regionSeeds[static_cast<size_t>(WorldTravel::Region::Passage)] = 42;
	EnterRegion(WorldTravel::Region::Passage);
	for (int step = 0; step < 180; ++step)
	{
		lastFrame = FrameClock::now() - std::chrono::milliseconds(33);
		UpdateFrame();
	}
	assert(Distance(worker.p, worker.home) > .2f && PersonMonitorState(3) != "inactive_area");
	const Point beforePause = worker.p;
	paused = true;
	lastFrame = FrameClock::now() - std::chrono::milliseconds(105);
	UpdateFrame();
	assert(Distance(worker.p, beforePause) == 0);
	Reset(false);

	regionSeeds[static_cast<size_t>(WorldTravel::Region::Passage)] = 42;
	EnterRegion(WorldTravel::Region::Passage);
	const auto progressBefore = firstLevel.CaptureProgress();
	bool chatted = false, delivered = false, helped = false;
	bool bothTookDamage = false, patrolRecovered = false;
	for (const auto& fight : patrolFights)
		assert(fight.wolf && !fight.wolf->IsVisible());
	for (int step = 0; step < 3200; ++step)
	{
		lastFrame = FrameClock::now() - std::chrono::milliseconds(66);
		UpdateFrame();
		for (const auto& person : people)
		{
			chatted = chatted || person.action == PersonAction::Chat;
			delivered = delivered || (person.action == PersonAction::Delivery &&
			                          person.routine == PersonRoutine::Work && person.supplies > 0);
			helped = helped || (person.action == PersonAction::Help && person.timer <= 1.5f);
		}
		for (const auto& fight : patrolFights)
		{
			if (fight.wolf->IsVisible())
			{
				assert(CanWalk(fight.wolf->WorldPosition()));
				bothTookDamage = bothTookDamage || (fight.guardHp < PatrolGuardHealth &&
				                                    fight.wolfHp < PatrolWolfHealth);
			}
			patrolRecovered =
			    patrolRecovered || (people[fight.guard].action == PersonAction::Recover &&
			                        fight.wolfHp <= 0.f && !fight.wolf->IsVisible());
		}
		if (chatted && delivered && helped && bothTookDamage && patrolRecovered)
			break;
	}
	printf("Absent player: chat=%d delivery=%d help=%d mutual_damage=%d recovery=%d\n",
	       chatted,
	       delivered,
	       helped,
	       bothTookDamage,
	       patrolRecovered);
	fflush(stdout);
	assert(chatted && delivered && helped && bothTookDamage && patrolRecovered);
	const auto progressAfter = firstLevel.CaptureProgress();
	assert(progressAfter.experience == progressBefore.experience &&
	       progressAfter.coins == progressBefore.coins &&
	       progressAfter.kills == progressBefore.kills);
	const auto villageState = CaptureMonitorState();
	assert(std::any_of(villageState.npcs.begin(),
	                   villageState.npcs.end(),
	                   [](const MonitorNpc& npc)
	                   {
		                   return !npc.lastActivity.empty();
	                   }));
	Reset(false);

	// All twenty new dialogue indices must stay inside their own dialogue table.
	for (int i = 18; i < PersonCount; ++i)
	{
		player = people[i].p;
		Interact();
		assert(!dialogue.empty());
		dialogue.clear();
	}
	Reset();
	for (const auto& person : people)
		assert(Distance(person.p, person.home) == 0 && !person.moving &&
		       person.action == PersonAction::None && person.lastActivity.empty());
	puts(
	    "38 NPCs, 35 routes, distant and cross-region routines, work and return, dialogue and reset passed.");
}
