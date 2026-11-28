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

	void CompleteTwoStories(QuestJournal& journal, bool cooperate)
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
		assert(journal.HearDragon() && journal.ChooseDragon(cooperate ? 1 : 3) &&
		       journal.ReadDragonMemory());
	}
}

int main()
{
	for (bool cooperate : {false, true})
	{
		QuestJournal journal;
		FirstLevel level(journal);
		assert(journal.BoundaryProgress() == Stage::Locked && !journal.ReadBoundaryRecords());
		CompleteTwoStories(journal, cooperate);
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
		ReadAt(level, level.m_SurveyStone->WorldPosition());
		assert(journal.CompletedRegionalStories() == 2 && level.m_Experience == 90 &&
		       level.m_Hp == 37 && level.m_Kills == 0);
		const auto clues = journal.Lines(1, Region::Boundary);
		assert(clues.back().find(L"봉인의 대가") != std::wstring::npos);
		level.m_Player = WorldTravel::NearGate;
		assert(level.Key('e') && level.RequestedExit() == Region::Confluence);

		journal.Visit(Region::MistShore);
		assert(journal.HearCoastDream());
		journal.Visit(Region::TidalRuins);
		assert(journal.ReadTidalShrine() && journal.ChooseCoast(1));
		level.Begin(42, false, Region::Boundary, Region::Confluence);
		level.CaptureMonitorState(snapshot);
		assert(snapshot.mobs[11].total == 0 && journal.BoundaryProgress() == Stage::Complete);

		auto watcher = std::find_if(level.m_Enemies.begin(),
		                            level.m_Enemies.end(),
		                            [](const FirstLevel::Enemy& foe)
		                            {
			                            return foe.kind == EnemyKind::BoundaryWatcher;
		                            });
		assert(watcher != level.m_Enemies.end());
		level.m_Tiles.fill(FirstLevel::Tile::Ground);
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
		journal.Reset();
		assert(journal.BoundaryProgress() == Stage::Locked);
	}
}
