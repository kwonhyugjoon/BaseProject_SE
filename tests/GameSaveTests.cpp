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

	void FinishDialogue()
	{
		while (!dialogue.empty() || !firstLevel.m_Dialogue.empty())
			KeyDown('e', 0, 0);
	}

	void UseAt(Point position)
	{
		(inFirstLevel ? firstLevel.m_Player : player) = position;
		KeyDown('e', 0, 0);
		FinishDialogue();
	}

	void TravelTo(Region destination)
	{
		const Region current = inFirstLevel ? firstLevel.CurrentRegion() : Region::Village;
		const auto& exits = WorldTravel::Exits(current);
		const auto gate = std::find_if(exits.begin(),
		                               exits.end(),
		                               [destination](const WorldTravel::ExitLink& link)
		                               {
			                               return link.destination == destination;
		                               });
		assert(gate != exits.end());
		UseAt(gate->position);
		assert((inFirstLevel ? firstLevel.CurrentRegion() : Region::Village) == destination);
	}

	void FinishJourney()
	{
		for (Point target : {people[0].p, people[1].p, rune, fragment, people[2].p, shrine})
			UseAt(target);
		assert(choosing);
		KeyDown('2', 0, 0);
		FinishDialogue();
		UseAt(people[0].p);
		assert(questJournal.TutorialStage() == Complete);
		TravelTo(Region::Passage);
		TravelTo(Region::Basin);
		UseAt(WorldTravel::SurveyStone);

		TravelTo(Region::Highlands);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		UseAt(firstLevel.m_DragonTrace->WorldPosition());
		TravelTo(Region::DragonRoost);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		KeyDown('1', 0, 0);
		FinishDialogue();
		assert(questJournal.DragonChoice() == 1);
		TravelTo(Region::Highlands);
		TravelTo(Region::Basin);
		TravelTo(Region::EchoHall);
		TravelTo(Region::MistShore);
		UseAt(WorldTravel::SurveyStone);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		TravelTo(Region::TidalRuins);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		KeyDown('1', 0, 0);
		FinishDialogue();
		assert(questJournal.CoastChoice() == 1);
		TravelTo(Region::MistShore);
		TravelTo(Region::EchoHall);
		TravelTo(Region::Basin);
		TravelTo(Region::Confluence);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		UseAt(WorldTravel::SurveyStone);
		TravelTo(Region::Boundary);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		UseAt(WorldTravel::SurveyStone);
		UseAt(WorldTravel::SurveyStone);
		KeyDown('3', 0, 0);
		assert(firstLevel.m_ChoosingSeal &&
		       questJournal.SealDecision() == QuestJournal::Ending::None);
		KeyDown('e', 0, 0);
		TravelTo(Region::Confluence);

		TravelTo(Region::Highlands);
		TravelTo(Region::DragonRoost);
		TravelTo(Region::StoneRidge);
		UseAt(WorldTravel::SurveyStone);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		TravelTo(Region::DwarfMine);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		TravelTo(Region::DwarfCity);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		KeyDown('1', 0, 0);
		assert(questJournal.CanArrangeExchange());
		TravelTo(Region::Confluence);
		TravelTo(Region::Boundary);
		UseAt(WorldTravel::SurveyStone);
		KeyDown('3', 0, 0);
		FinishDialogue();
		assert(questJournal.SealDecision() == QuestJournal::Ending::Exchange);
		TravelTo(Region::Confluence);
		UseAt(firstLevel.m_StoryContact->WorldPosition());
		assert(questJournal.EndingReported());
		TravelTo(Region::Boundary);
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

	FinishJourney();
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
