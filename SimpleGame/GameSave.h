#pragma once
#include "QuestJournal.h"
#include <filesystem>
#include <cstdint>

namespace GameSave
{
	using Region = WorldTravel::Region;
	using RegionSeeds = std::array<uint32_t, static_cast<size_t>(Region::Count)>;

	struct Progress
	{
		int experience = 0, health = 100, coins = 0, shards = 0, kills = 0, revivalDebt = 0;
		std::array<int, 9> materials = {};
		std::array<int, 2> gear = {};
	};

	struct State
	{
		Region region = Region::Village;
		Point position = {};
		float elapsed = 0, completedAt = 0;
		RegionSeeds seeds = {};
		Progress progress;
		QuestJournal journal;
	};

	enum class LoadResult
	{
		Loaded,
		Missing,
		Failed
	};

	std::filesystem::path SlotPath();
	bool Save(const std::filesystem::path& path, const State& state);
	LoadResult Load(const std::filesystem::path& path, State& state);
}
