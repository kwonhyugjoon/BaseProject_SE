#include "../SimpleGame/stdafx.h"
#include "../SimpleGame/GameSave.h"
#include "../SimpleGame/SceneGraph.h"
#include "../SimpleGame/LevelModels.h"
#define private public
#include "../SimpleGame/FirstLevel.h"
#undef private
#define main GameApplicationMain
#include "../SimpleGame/SimpleGame.cpp"
#undef main
#include <cassert>
#include <fstream>

namespace
{
	using Region = WorldTravel::Region;

	void FinishRegionalStories()
	{
		for (auto step : {Elder, Scout, Rune, Fragment, Fisher})
			assert(questJournal.CompleteStep(step));
		assert(questJournal.ChooseLake(2) && questJournal.CompleteStep(Return));
		EnterRegion(Region::Passage);
		EnterRegion(Region::Basin, Region::Passage);
		assert(questJournal.Investigate(Region::Basin));
		EnterRegion(Region::EchoHall, Region::Basin);
		EnterRegion(Region::StoneRidge, Region::EchoHall);
		assert(questJournal.Investigate(Region::StoneRidge) && questJournal.StartDwarfStory());
		EnterRegion(Region::DwarfMine, Region::StoneRidge);
		assert(questJournal.ReadDwarfRecord());
		EnterRegion(Region::DwarfCity, Region::DwarfMine);
		assert(questJournal.HearDwarfCouncil() && questJournal.ChooseDwarf(1));
		EnterRegion(Region::Highlands, Region::Basin);
		assert(questJournal.StartDragonStory() && questJournal.ReadDragonTrace());
		EnterRegion(Region::DragonRoost, Region::Highlands);
		assert(questJournal.HearDragon() && questJournal.ChooseDragon(1) &&
		       questJournal.ReadDragonMemory());
		EnterRegion(Region::MistShore, Region::EchoHall);
		assert(questJournal.Investigate(Region::MistShore) && questJournal.HearCoastDream());
		EnterRegion(Region::TidalRuins, Region::MistShore);
		assert(questJournal.ReadTidalShrine() && questJournal.ChooseCoast(1));
		EnterRegion(Region::Confluence, Region::Basin);
		assert(questJournal.HearConfluenceBriefing() && questJournal.ReadConfluenceChart());
		EnterRegion(Region::Boundary, Region::Confluence);
		assert(questJournal.ReadBoundaryRecords() && questJournal.ExamineBoundarySeal() &&
		       questJournal.ChooseEnding(QuestJournal::Ending::Exchange));
		EnterRegion(Region::Confluence, Region::Boundary);
		assert(questJournal.ReportEnding());
		EnterRegion(Region::Boundary, Region::Confluence);
	}
}

int main()
{
	const auto nonce = FrameClock::now().time_since_epoch().count();
	const auto directory =
	    std::filesystem::temp_directory_path() / ("BaseProjectSaveTest-" + std::to_string(nonce));
	assert(std::filesystem::create_directory(directory));
	const auto slot = directory / "journey.sav";
	GameSave::State loaded;
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Missing);

	BuildTutorialForest();
	BuildTutorialScene();
	Reset();
	KeyDown(27, 0, 0);
	SavePausedGame(slot);
	assert(!std::filesystem::exists(slot));
	dialogue.clear();
	player = WorldTravel::VillageLanding;
	elapsed = 41.25f;
	SavePausedGame(slot);
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Loaded);
	Reset();
	KeyDown(27, 0, 0);
	LoadPausedGame(slot);
	assert(!inFirstLevel && paused && dialogue.empty() && elapsed == 41.25f &&
	       Distance(player, WorldTravel::VillageLanding) == 0);
	KeyDown(27, 0, 0);
	assert(!paused);

	FinishRegionalStories();
	firstLevel.RestoreProgress({305, 79, 27, 6, 8, 10, {3, 0, 1, 0, 0, 0, 2, 0, 7}, {2, 1}});
	assert(firstLevel.RestorePosition(WorldTravel::SurveyStone));
	const auto savedTiles = firstLevel.m_Tiles;
	const auto savedRoutes = questJournal.Lines(2, Region::Boundary);
	const auto savedSeeds = regionSeeds;
	const auto savedProgress = firstLevel.CaptureProgress();
	KeyDown(27, 0, 0);
	SavePausedGame(slot);
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Loaded);
	Reset();
	LoadPausedGame(slot);
	assert(inFirstLevel && paused && firstLevel.CurrentRegion() == Region::Boundary &&
	       firstLevel.m_Tiles == savedTiles && regionSeeds == savedSeeds);
	assert(Distance(firstLevel.PlayerPosition(), WorldTravel::SurveyStone) == 0 &&
	       firstLevel.m_Level == 5 && firstLevel.m_Hp == 79 && firstLevel.m_RevivalDebt == 10);
	const auto restored = firstLevel.CaptureProgress();
	assert(restored.materials == savedProgress.materials && restored.gear == savedProgress.gear &&
	       restored.coins == savedProgress.coins && restored.shards == savedProgress.shards &&
	       restored.kills == savedProgress.kills &&
	       restored.experience == savedProgress.experience);
	assert(questJournal.LakeChoice() == 2 && questJournal.DwarfChoice() == 1 &&
	       questJournal.DragonChoice() == 1 && questJournal.CoastChoice() == 1 &&
	       questJournal.SealDecision() == QuestJournal::Ending::Exchange &&
	       questJournal.EndingReported() && questJournal.Lines(2, Region::Boundary) == savedRoutes);

	auto blocked = loaded;
	for (size_t index = 0; index < savedTiles.size(); ++index)
	{
		if (savedTiles[index] == FirstLevel::Tile::Ground)
			continue;
		Point point = {2.f * (index % WorldTravel::Columns) + 1,
		               2.f * (index / WorldTravel::Columns) + 1};
		if (!WorldTravel::OuterEdge(point, WorldTravel::Columns * 2.f, WorldTravel::Rows * 2.f, 4))
		{
			blocked.position = point;
			break;
		}
	}
	assert(Distance(blocked.position, loaded.position) > 0);
	assert(GameSave::Save(slot, blocked));
	LoadPausedGame(slot);
	assert(Distance(firstLevel.PlayerPosition(), WorldTravel::NearGate) == 0);

	KeyDown(27, 0, 0);
	KeyDown('e', 0, 0);
	assert(firstLevel.CurrentRegion() == Region::Confluence);
	firstLevel.m_Player = {49, 23};
	KeyDown('e', 0, 0);
	assert(firstLevel.CurrentRegion() == Region::Boundary && firstLevel.m_Tiles == savedTiles);
	firstLevel.m_Player = WorldTravel::NearGate;
	KeyDown('e', 0, 0);
	EnterRegion(Region::Passage);
	firstLevel.m_Player = WorldTravel::NearGate;
	KeyDown('e', 0, 0);
	assert(!inFirstLevel);
	KeyDown(27, 0, 0);
	SavePausedGame(slot);
	Reset();
	LoadPausedGame(slot);
	assert(!inFirstLevel && firstLevel.CaptureProgress().experience == savedProgress.experience);
	KeyDown(27, 0, 0);
	player = WorldTravel::VillageLanding;
	KeyDown('e', 0, 0);
	assert(inFirstLevel && firstLevel.CaptureProgress().experience == savedProgress.experience);

	{
		std::ofstream file(slot, std::ios::binary | std::ios::app);
		file << "damaged";
	}
	KeyDown(27, 0, 0);
	LoadPausedGame(slot);
	assert(inFirstLevel && questJournal.EndingReported() &&
	       pauseNotice.find(L"유지") != std::wstring::npos);
	auto invalid = loaded;
	invalid.progress.gear[0] = 3;
	assert(GameSave::Save(slot, invalid));
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Failed &&
	       loaded.progress.gear == savedProgress.gear);
	assert(std::filesystem::remove(slot));
	assert(std::filesystem::remove(directory));
}
