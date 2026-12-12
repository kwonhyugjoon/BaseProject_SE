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
		constexpr uint32_t SaveVersion = 3;
		constexpr size_t MaximumSaveBytes = 65536;
		constexpr size_t MaximumRespawns = static_cast<size_t>(Region::Count) * 48;

		bool ReadWorld(std::istream& input, State& state)
		{
			auto& world = state.world;
			auto& market = world.market;
			size_t count = 0;
			std::string section;
			if (!(input >> section >> world.seconds >> market.meals >> market.funds >>
			      market.nextSupply >> count) ||
			    section != "WORLD" || !std::isfinite(world.seconds) ||
			    !std::isfinite(market.nextSupply) || world.seconds < 0 ||
			    world.seconds >= std::numeric_limits<int>::max() || market.meals < 0 ||
			    market.meals > WorldDetails::Market::Capacity || market.funds < 0 ||
			    market.nextSupply < world.seconds || market.nextSupply > world.seconds + 60 ||
			    count > MaximumRespawns)
				return false;

			for (size_t i = 0; i < count; ++i)
			{
				int region;
				WorldDetails::Respawn entry{};
				if (!(input >> region >> entry.cell >> entry.kind >> entry.readyAt) ||
				    region <= static_cast<int>(Region::Village) ||
				    region >= static_cast<int>(Region::Count) || state.seeds[region] == 0 ||
				    entry.cell < 0 || entry.cell >= WorldTravel::Columns * WorldTravel::Rows ||
				    entry.kind < 0 || entry.kind >= 13 || !std::isfinite(entry.readyAt) ||
				    entry.readyAt < 0 || entry.readyAt > world.seconds + 24)
					return false;

				entry.region = static_cast<Region>(region);
				if (WorldTravel::IsPeaceful(entry.region) ||
				    world.FindRespawn(entry.region, entry.cell, entry.kind) != world.respawns.end())
					return false;
				world.respawns.push_back(entry);
			}
			return true;
		}

		bool ReadGroundLoot(std::istream& input, State& state)
		{
			size_t count = 0;
			std::string section;
			if (!(input >> section >> count) || section != "LOOT" || count > MaximumGroundLoot ||
			    (count > 0 &&
			     (state.region == Region::Village || WorldTravel::IsPeaceful(state.region))))
				return false;

			for (size_t i = 0; i < count; ++i)
			{
				GroundLoot drop{};
				if (!(input >> drop.position.x >> drop.position.y >> drop.coins >> drop.shards >>
				      drop.material) ||
				    !std::isfinite(drop.position.x) || !std::isfinite(drop.position.y) ||
				    drop.position.x < 0 || drop.position.x >= WorldTravel::Columns * 2 ||
				    drop.position.y < 0 || drop.position.y >= WorldTravel::Rows * 2 ||
				    drop.coins < 0 || drop.coins > 8 || drop.shards != 1 || drop.material < 0 ||
				    drop.material >= static_cast<int>(state.progress.materials.size()))
					return false;
				state.groundLoot.push_back(drop);
			}
			return true;
		}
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
		output << std::setprecision(std::numeric_limits<double>::max_digits10);
		const auto& world = state.world;
		output << "WORLD " << world.seconds << ' ' << world.market.meals << ' '
		       << world.market.funds << ' ' << world.market.nextSupply << ' '
		       << world.respawns.size() << '\n';
		for (const auto& entry : world.respawns)
			output << static_cast<int>(entry.region) << ' ' << entry.cell << ' ' << entry.kind
			       << ' ' << entry.readyAt << '\n';
		output << "LOOT " << state.groundLoot.size() << '\n';
		for (const auto& drop : state.groundLoot)
			output << drop.position.x << ' ' << drop.position.y << ' ' << drop.coins << ' '
			       << drop.shards << ' ' << drop.material << '\n';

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
		const bool hasLoot = ReadCheckedFile(path, SaveVersion, MaximumSaveBytes, payload);
		const bool hasWorld = hasLoot || ReadCheckedFile(path, 2, MaximumSaveBytes, payload);
		if (!hasWorld && !ReadCheckedFile(path, 1, MaximumSaveBytes, payload))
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
		    (hasWorld && !ReadWorld(input, loaded)) ||
		    (hasLoot && !ReadGroundLoot(input, loaded)) ||
		    (input >> std::ws).peek() != std::char_traits<char>::eof())
			return LoadResult::Failed;
		state = std::move(loaded);
		return LoadResult::Loaded;
	}
}
