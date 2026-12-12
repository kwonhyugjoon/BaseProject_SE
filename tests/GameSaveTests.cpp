#include "../SimpleGame/stdafx.h"
#include "../SimpleGame/AssetCache.h"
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
	constexpr Point RestartBattlePosition{27, 27};

	void WriteRestartSlots(const std::filesystem::path& directory)
	{
		Reset(false);
		player = WorldTravel::VillageLanding;
		elapsed = 35.f;
		firstLevel.World().Advance(40.f);
		KeyDown(27, 0, 0);
		SavePausedGame(directory / "village.sav");
		assert(pauseNotice == L"여행 기록을 저장했습니다.");
		KeyDown(27, 0, 0);

		regionSeeds[static_cast<size_t>(Region::Passage)] = 42;
		EnterRegion(Region::Passage);
		assert(firstLevel.RestorePosition(RestartBattlePosition));
		firstLevel.RestoreProgress({75, 40, 20, 3, 2, 3, {3}, {2, 1}});
		auto& target = firstLevel.m_Enemies.front();
		target.position = {27.5f, 27.5f};
		target.hp = 1;
		WindowKey(nullptr, GLFW_KEY_SPACE, 0, GLFW_PRESS, 0);
		WindowKey(nullptr, GLFW_KEY_SPACE, 0, GLFW_RELEASE, 0);
		firstLevel.Update(1.f / 60, keys);
		assert(target.hp == 0 && firstLevel.m_Drops.size() == 1);
		assert(firstLevel.CaptureProgress().experience == 97);
		KeyDown(27, 0, 0);
		SavePausedGame(directory / "battle.sav");
		assert(pauseNotice == L"여행 기록을 저장했습니다.");
	}

	void ReadRestartSlots(const std::filesystem::path& directory)
	{
		Reset();
		KeyDown(27, 0, 0);
		LoadPausedGame(directory / "village.sav");
		assert(paused && !inFirstLevel && dialogue.empty());
		assert(Distance(player, WorldTravel::VillageLanding) == 0 && elapsed == 35.f);
		assert(firstLevel.World().seconds == 40 && firstLevel.World().market.meals == 7);

		LoadPausedGame(directory / "battle.sav");
		assert(paused && inFirstLevel && firstLevel.CurrentRegion() == Region::Passage);
		assert(firstLevel.m_Seed == 42 &&
		       Distance(firstLevel.PlayerPosition(), RestartBattlePosition) == 0);
		const auto before = firstLevel.CaptureProgress();
		assert(before.experience == 97 && before.health == 40 && before.coins == 20 &&
		       before.shards == 3 && before.kills == 3 && before.revivalDebt == 3);
		assert(before.materials[0] == 3 && before.gear[0] == 2 && before.gear[1] == 1);
		assert(firstLevel.m_Enemies.front().hp == 0 && firstLevel.World().respawns.size() == 1);
		assert(firstLevel.m_Drops.size() == 1);
		KeyDown(27, 0, 0);
		KeyDown('e', 0, 0);
		KeyDown('e', 0, 0);
		const auto after = firstLevel.CaptureProgress();
		assert(firstLevel.m_Drops.empty() && after.coins == 22 && after.shards == 4 &&
		       after.materials[0] == 4 && after.experience == 97 && after.revivalDebt == 0);
		assert(std::filesystem::remove(directory / "village.sav"));
		assert(std::filesystem::remove(directory / "battle.sav"));
	}

	void CheckVillageMarket()
	{
		Reset(false);
		player = marketStall->WorldPosition();
		assert(CanWalk(player) && Nearby() == MarketInteraction);
		firstLevel.RestoreProgress({0, 30, 20, 1, 0, 1});
		KeyDown('e', 0, 0);
		assert(marketOpen);
		const auto& market = firstLevel.World().market;
		for (int i = 0; i < 3; ++i)
			KeyDown('1', 0, 0);
		assert(market.meals == 3 && market.MealPrice() == 6 && market.funds == 33);
		KeyDown('1', 0, 0);
		assert(market.meals == 3 && market.funds == 33);
		KeyDown('2', 0, 0);
		const auto progress = firstLevel.CaptureProgress();
		assert(progress.health == 100 && progress.coins == 6 && progress.shards == 0 &&
		       progress.revivalDebt == 0 && market.funds == 31);
		KeyDown(27, 0, 0);
		assert(!marketOpen && !paused);

		auto& world = firstLevel.World();
		world.Advance(40.f);
		assert(market.meals == 4 && market.funds == 28 && market.nextSupply == 80);
		world.Advance(40.f);
		assert(WorldDetails::WeatherAt(Region::Village, world.seconds) ==
		           WorldDetails::Weather::Rain &&
		       market.nextSupply == 140 && market.meals == 5 && market.funds == 25);
		assert(WorldDetails::WeatherAt(Region::TidalRuins, world.seconds) ==
		       WorldDetails::Weather::Sheltered);
		assert(WorldDetails::WeatherAt(Region::Village, 115) == WorldDetails::Weather::Fog);
	}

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

int main(int argc, char** argv)
{
	if (argc == 2)
	{
		BuildTutorialForest();
		BuildTutorialScene();
		const std::string command = argv[1];
		const auto path = std::filesystem::current_path();
		if (command == "--write-restart-slots")
			WriteRestartSlots(path);
		else if (command == "--read-restart-slots")
			ReadRestartSlots(path);
		else
			return 1;
		return 0;
	}

	const auto nonce = FrameClock::now().time_since_epoch().count();
	const auto directory =
	    std::filesystem::temp_directory_path() / ("BaseProjectSaveTest-" + std::to_string(nonce));
	assert(std::filesystem::create_directory(directory));
	const auto slot = directory / "journey.sav";
	GameSave::State loaded;
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Missing);

	BuildTutorialForest();
	BuildTutorialScene();
	CheckVillageMarket();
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
	auto& world = firstLevel.World();
	world.Advance(40);
	const auto& enemy = firstLevel.m_Enemies.front();
	const int cell = static_cast<int>(enemy.home.y / FirstLevel::TileSize) * WorldTravel::Columns +
	                 static_cast<int>(enemy.home.x / FirstLevel::TileSize);
	const auto respawn =
	    WorldDetails::Respawn{Region::Boundary, cell, static_cast<int>(enemy.kind), 64};
	world.respawns.push_back(respawn);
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
	assert(firstLevel.World().seconds == 40 && firstLevel.World().market.meals == 7 &&
	       firstLevel.World().market.funds == 15 && firstLevel.World().market.nextSupply == 80);
	assert(firstLevel.World().respawns.size() == 1 && firstLevel.m_Enemies.front().hp == 0 &&
	       !firstLevel.m_Enemies.front().actor.IsVisible());

	// Both earlier formats still restore the data they originally stored.
	std::vector<unsigned char> versionThree;
	assert(ReadCheckedFile(slot, 3, 65536, versionThree));
	const std::string payload(versionThree.begin(), versionThree.end());
	const size_t lootSection = payload.find("LOOT ");
	const size_t worldSection = payload.find("WORLD ");
	assert(lootSection != std::string::npos && worldSection != std::string::npos);
	const auto legacy = directory / "legacy.sav";
	GameSave::State legacyState;
	assert(WriteCheckedFile(legacy, 2, {versionThree.begin(), versionThree.begin() + lootSection}));
	assert(GameSave::Load(legacy, legacyState) == GameSave::LoadResult::Loaded);
	assert(legacyState.world.seconds == 40 && legacyState.world.respawns.size() == 1 &&
	       legacyState.groundLoot.empty());
	assert(
	    WriteCheckedFile(legacy, 1, {versionThree.begin(), versionThree.begin() + worldSection}));
	assert(GameSave::Load(legacy, legacyState) == GameSave::LoadResult::Loaded);
	assert(legacyState.region == Region::Boundary && legacyState.journal.EndingReported() &&
	       legacyState.world.seconds == 0 && legacyState.world.market.meals == 6 &&
	       legacyState.world.respawns.empty());
	assert(std::filesystem::remove(legacy));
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
	invalid = loaded;
	invalid.groundLoot.push_back({WorldTravel::SurveyStone, 5, 1, -1});
	assert(GameSave::Save(slot, invalid));
	assert(GameSave::Load(slot, loaded) == GameSave::LoadResult::Failed &&
	       loaded.progress.gear == savedProgress.gear);
	assert(std::filesystem::remove(slot));
	assert(std::filesystem::remove(directory));
}
