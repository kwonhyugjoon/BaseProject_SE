#include "stdafx.h"
#include "GameSave.h"
#include "AssetCache.h"
#include "PlatformPaths.h"
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace GameSave
{
	namespace
	{
		constexpr uint32_t SaveVersion = 1;
		constexpr size_t MaximumSaveBytes = 8192;
	}

	std::filesystem::path SlotPath()
	{
		const auto directory = SaveDirectory();
		return directory.empty() ? directory : directory / "journey.sav";
	}

	bool Save(const std::filesystem::path& path, const State& state)
	{
		std::ostringstream output;
		output.imbue(std::locale::classic());
		output << std::setprecision(std::numeric_limits<float>::max_digits10);
		output << static_cast<int>(state.region) << ' ' << state.position.x << ' '
		       << state.position.y << ' ' << state.elapsed << ' ' << state.completedAt << '\n';
		for (uint32_t seed : state.seeds)
			output << seed << ' ';
		const Progress& progress = state.progress;
		output << '\n'
		       << progress.experience << ' ' << progress.health << ' ' << progress.coins << ' '
		       << progress.shards << ' ' << progress.kills << ' ' << progress.revivalDebt << '\n';
		for (int amount : progress.materials)
			output << amount << ' ';
		for (int gear : progress.gear)
			output << gear << ' ';
		output << '\n';
		state.journal.WriteProgress(output);

		const std::string payload = output.str();
		return payload.size() <= MaximumSaveBytes &&
		       WriteCheckedFile(path, SaveVersion, {payload.begin(), payload.end()});
	}

	LoadResult Load(const std::filesystem::path& path, State& state)
	{
		if (path.empty())
			return LoadResult::Failed;
		std::error_code error;
		if (!std::filesystem::exists(path, error))
			return error ? LoadResult::Failed : LoadResult::Missing;
		std::vector<unsigned char> payload;
		if (!ReadCheckedFile(path, SaveVersion, MaximumSaveBytes, payload))
			return LoadResult::Failed;

		State loaded;
		std::istringstream input(std::string(payload.begin(), payload.end()));
		input.imbue(std::locale::classic());
		int region = 0;
		if (!(input >> region >> loaded.position.x >> loaded.position.y >> loaded.elapsed >>
		      loaded.completedAt) ||
		    region <= static_cast<int>(Region::None) || region >= static_cast<int>(Region::Count) ||
		    !std::isfinite(loaded.position.x) || !std::isfinite(loaded.position.y) ||
		    !std::isfinite(loaded.elapsed) || !std::isfinite(loaded.completedAt) ||
		    loaded.elapsed < 0 || loaded.elapsed >= std::numeric_limits<int>::max() ||
		    loaded.completedAt < 0 || loaded.completedAt > loaded.elapsed)
			return LoadResult::Failed;
		loaded.region = static_cast<Region>(region);
		for (uint32_t& seed : loaded.seeds)
			if (!(input >> seed))
				return LoadResult::Failed;
		if (loaded.region != Region::Village && loaded.seeds[region] == 0)
			return LoadResult::Failed;

		Progress& progress = loaded.progress;
		if (!(input >> progress.experience >> progress.health >> progress.coins >>
		      progress.shards >> progress.kills >> progress.revivalDebt) ||
		    progress.experience < 0 || progress.experience > 1000000 || progress.health <= 0 ||
		    progress.health > 235 || progress.coins < 0 || progress.shards < 0 ||
		    progress.kills < 0 || progress.revivalDebt < 0)
			return LoadResult::Failed;
		for (int& amount : progress.materials)
			if (!(input >> amount) || amount < 0)
				return LoadResult::Failed;
		for (int& gear : progress.gear)
			if (!(input >> gear) || gear < 0 || gear > 2)
				return LoadResult::Failed;
		if (!loaded.journal.ReadProgress(input) || !loaded.journal.Visited(loaded.region) ||
		    (input >> std::ws).peek() != std::char_traits<char>::eof())
			return LoadResult::Failed;
		state = std::move(loaded);
		return LoadResult::Loaded;
	}
}
