#include "../SimpleGame/stdafx.h"
#include "../SimpleGame/SceneGraph.h"
#include "../SimpleGame/LevelModels.h"
#include "../SimpleGame/WorldTravel.h"
#include "../SimpleGame/QuestJournal.h"
#include "../SimpleGame/MonitorState.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include <queue>
#define private public
#include "../SimpleGame/FirstLevel.h"
#undef private
#include "../SimpleGame/FirstLevel.cpp"
#include "../SimpleGame/FirstLevelDragon.cpp"
#include <cassert>

namespace
{
	using Region = WorldTravel::Region;
	using Stage = QuestJournal::BoundaryStage;
	using EnemyKind = FirstLevel::EnemyKind;

	void ReadAt(FirstLevel& level, Point position)
	{
		level.m_Player = position;
		assert(!level.Key('e') && level.IsStoryOpen());
		while (level.IsStoryOpen())
			level.Key('e');
	}

	void CompleteTwoStories(QuestJournal& journal, bool cooperate, int dragonChoice)
	{
		for (auto stage : {QuestJournal::Stage::Elder,
		                   QuestJournal::Stage::Scout,
		                   QuestJournal::Stage::Rune,
		                   QuestJournal::Stage::Fragment,
		                   QuestJournal::Stage::Fisher})
			assert(journal.CompleteStep(stage));
		assert(journal.ChooseLake(2) && journal.CompleteStep(QuestJournal::Stage::Return));
		journal.Visit(Region::StoneRidge);
		assert(journal.Investigate(Region::StoneRidge) && journal.StartDwarfStory());
		journal.Visit(Region::DwarfMine);
		assert(journal.ReadDwarfRecord());
		journal.Visit(Region::DwarfCity);
		assert(journal.HearDwarfCouncil() && journal.ChooseDwarf(cooperate ? 1 : 2));
		journal.Visit(Region::Highlands);
		assert(journal.StartDragonStory() && journal.ReadDragonTrace());
		journal.Visit(Region::DragonRoost);
		assert(journal.HearDragon() && journal.ChooseDragon(dragonChoice));
		if (dragonChoice == 2)
			assert(journal.CompleteDragonTrial());
		assert(journal.ReadDragonMemory());
	}
}

int main()
{
	for (Ending ending : {Ending::Preserve, Ending::Open, Ending::Exchange})
	{
		const bool cooperate = ending != Ending::Open;
		QuestJournal journal;
		FirstLevel level(journal);
		assert(journal.BoundaryProgress() == Stage::Locked && !journal.ReadBoundaryRecords());
		assert(!journal.ChooseEnding(Ending::Preserve) && !journal.ReportEnding());
		CompleteTwoStories(journal, cooperate, ending == Ending::Exchange ? 2 : cooperate ? 1 : 3);
		level.Begin(41, true, Region::Confluence, Region::Basin);
		level.m_Player = {49, 23};
		assert(!level.Key('e'));
		assert(journal.HearConfluenceBriefing() && journal.ReadConfluenceChart());
		assert(!journal.ReadBoundaryRecords() && !journal.ExamineBoundarySeal());
		assert((journal.RouteToNext(Region::Confluence) ==
		        std::vector<Region>{Region::Confluence, Region::Boundary}));
		assert(level.Key('e') && level.RequestedExit() == Region::Boundary);

		level.Begin(42, false, Region::Boundary, Region::Confluence);
		for (int count = 0; count <= 20; ++count)
		{
			const float t = count / 20.f;
			const Point gate = WorldTravel::NearGate;
			const Point seal = WorldTravel::SurveyStone;
			Point onRoad = {gate.x + (seal.x - gate.x) * t, gate.y + (seal.y - gate.y) * t};
			assert(level.Walkable(onRoad) && level.SafeExit(onRoad));
		}
		MonitorSnapshot snapshot;
		level.CaptureMonitorState(snapshot);
		assert(snapshot.mobs[12].total == 16 && snapshot.mobs[12].kind == "boundary_watcher");
		assert(snapshot.mobs[6].total == (cooperate ? 0 : 12));
		assert(snapshot.mobs[8].total == (cooperate ? 0 : 10));
		assert(snapshot.mobs[11].total == 10);

		ReadAt(level, level.m_SurveyStone->WorldPosition());
		assert(journal.BoundaryProgress() == Stage::Records && level.m_Experience == 0);
		ReadAt(level, level.m_StoryContact->WorldPosition());
		assert(journal.BoundaryProgress() == Stage::Seal);
		level.m_Hp = 37;
		ReadAt(level, level.m_SurveyStone->WorldPosition());
		assert(journal.BoundaryProgress() == Stage::Complete);
		assert(journal.CompletedRegionalStories() == 2 && level.m_Experience == 90 &&
		       level.m_Hp == 37 && level.m_Kills == 0);
		const auto clues = journal.Lines(1, Region::Boundary);
		assert(clues.back().find(L"봉인의 대가") != std::wstring::npos);
		assert(journal.NextDestination() == Region::Boundary);
		assert(Distance(level.StoryTarget(), level.m_SurveyStone->WorldPosition()) < .1f);
		assert(!level.Key('e') && level.m_ChoosingSeal && !level.CanOpenJournal());
		level.Key('3');
		assert(level.m_ChoosingSeal && journal.SealDecision() == Ending::None);
		level.Key('e');
		assert(!level.IsStoryOpen() && journal.SealDecision() == Ending::None);
		if (ending != Ending::Exchange)
		{
			level.Key('e');
			level.Key(ending == Ending::Preserve ? '1' : '2');
			while (level.IsStoryOpen())
				level.Key('e');
			assert(journal.SealDecision() == ending && journal.CompletedRegionalStories() == 2);
		}
		level.m_Player = WorldTravel::NearGate;
		assert(level.Key('e') && level.RequestedExit() == Region::Confluence);

		journal.Visit(Region::MistShore);
		assert(journal.HearCoastDream());
		journal.Visit(Region::TidalRuins);
		assert(journal.ReadTidalShrine() && journal.ChooseCoast(1));
		level.Begin(42, false, Region::Boundary, Region::Confluence);
		level.CaptureMonitorState(snapshot);
		assert(snapshot.mobs[11].total == 0 && journal.BoundaryProgress() == Stage::Complete);
		assert(journal.CanArrangeExchange() == cooperate);
		if (ending == Ending::Exchange)
		{
			level.m_Player = level.m_SurveyStone->WorldPosition();
			level.Key('e');
			level.Key('3');
			while (level.IsStoryOpen())
				level.Key('e');
		}
		assert(journal.SealDecision() == ending && !journal.ChooseEnding(Ending::Preserve));
		assert(journal.NextDestination() == Region::Confluence && !journal.EndingReported());
		level.CaptureMonitorState(snapshot);
		assert(snapshot.villages.back().rumors[1].find(ending == Ending::Preserve ? "기존 길"
		                                               : ending == Ending::Open
		                                                   ? "추격"
		                                                   : "정해진 시각") != std::string::npos);

		auto watcher = std::find_if(level.m_Enemies.begin(),
		                            level.m_Enemies.end(),
		                            [](const FirstLevel::Enemy& foe)
		                            {
			                            return foe.kind == EnemyKind::BoundaryWatcher;
		                            });
		assert(watcher != level.m_Enemies.end());
		level.m_Tiles.fill(FirstLevel::Tile::Ground);
		watcher->home = {64, 41};
		for (float distance : {6.f, 12.f, 16.f})
		{
			watcher->position = {67, 41};
			level.m_Player = {67 + distance, 41};
			level.RebuildFlow();
			level.UpdateEnemy(*watcher, .2f);
			const bool chases = distance == 6.f || ending == Ending::Open ||
			                    (ending == Ending::Preserve && distance == 12.f);
			assert((watcher->position.x > 67) == chases);
		}
		watcher->position = {65, 41};
		for (float distance : {1.f, 3.f, 4.5f})
		{
			level.m_Player = {65 + distance, 41};
			level.m_Hp = 100;
			level.m_HitCooldown = 0;
			watcher->windup = .1f;
			level.UpdateEnemy(*watcher, .2f);
			assert(level.m_Hp == (distance == 3.f ? 100 - 13 + level.Defense() : 100));
		}
		watcher->hp = 1;
		level.m_Player = {63, 41};
		level.m_Aim = {1, 0};
		level.Attack();
		level.m_Player = watcher->position;
		assert(!level.Key('e') && level.m_Materials[8] == 1);

		level.m_Player = WorldTravel::NearGate;
		assert(level.Key('e') && level.RequestedExit() == Region::Confluence);
		level.Begin(43, false, Region::Confluence, Region::Boundary);
		ReadAt(level, level.m_StoryContact->WorldPosition());
		assert(journal.EndingReported() && level.m_Experience == 90 + 42);
		assert(journal.NextDestination() != Region::Confluence &&
		       journal.NextDestination() != Region::Boundary);
		assert((journal.RouteToNext(Region::Confluence) ==
		        std::vector<Region>{Region::Confluence, Region::Basin}));
		ReadAt(level, level.m_StoryContact->WorldPosition());
		assert(level.m_Experience == 90 + 42 && !journal.ReportEnding());
		level.m_Player = {49, 23};
		assert(level.Key('e') && level.RequestedExit() == Region::Boundary);
		level.Begin(42, false, Region::Boundary, Region::Confluence);
		assert(journal.EndingReported() && journal.SealDecision() == ending);
		journal.Reset();
		assert(journal.BoundaryProgress() == Stage::Locked &&
		       journal.SealDecision() == Ending::None && !journal.EndingReported());
	}
}
