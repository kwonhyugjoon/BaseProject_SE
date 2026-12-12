#pragma once
#include "WorldTravel.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace WorldDetails
{
	using Region = WorldTravel::Region;

	enum class Weather
	{
		Clear,
		Rain,
		Fog,
		Sheltered
	};

	constexpr float RainStart = 55, FogStart = 105, ClearStart = 145;

	inline float WeatherPhase(Region region, double seconds)
	{
		const double offset = region == Region::MistShore   ? 110
		                      : region == Region::Highlands ? 40
		                                                    : 0;
		return static_cast<float>(std::fmod(seconds + offset, 180.0));
	}

	inline Weather WeatherAt(Region region, double seconds)
	{
		switch (region)
		{
		case Region::Village:
		case Region::Passage:
		case Region::Basin:
		case Region::EchoHall:
		case Region::StoneRidge:
		case Region::MistShore:
		case Region::DwarfMine:
		case Region::DwarfCity:
		case Region::Highlands:
		case Region::DragonRoost:
			break;
		default:
			return Weather::Sheltered;
		}

		const float phase = WeatherPhase(region, seconds);
		if (phase >= RainStart && phase < FogStart)
			return Weather::Rain;
		if (phase >= FogStart && phase < ClearStart)
			return Weather::Fog;
		return Weather::Clear;
	}

	inline const wchar_t* WeatherName(Weather weather)
	{
		switch (weather)
		{
		case Weather::Rain:
			return L"비";
		case Weather::Fog:
			return L"안개";
		case Weather::Sheltered:
			return L"비바람 없음";
		default:
			return L"맑음";
		}
	}

	inline SceneWeather WeatherVisual(Region region, double seconds)
	{
		if (WeatherAt(region, seconds) == Weather::Sheltered)
			return {};

		const float phase = WeatherPhase(region, seconds);
		auto intensity = [phase](float start, float end)
		{
			constexpr float FadeSeconds = 4.f;
			return std::clamp((phase - start) / FadeSeconds, 0.f, 1.f) *
			       std::clamp((end + FadeSeconds - phase) / FadeSeconds, 0.f, 1.f);
		};
		return {intensity(RainStart, FogStart),
		        intensity(FogStart, ClearStart),
		        static_cast<float>(std::fmod(seconds, 2880.0))};
	}

	struct Market
	{
		static constexpr int Capacity = 12;
		static constexpr int SupplyCost = 3;
		static constexpr int ShardPrice = 2;
		static constexpr double SupplyInterval = 40;

		int meals = 6;
		int funds = 18;
		double nextSupply = SupplyInterval;

		int MealPrice() const
		{
			return meals <= 3 ? 6 : meals >= 9 ? 4 : 5;
		}

		void Restock()
		{
			meals = std::min(Capacity, meals + 1);
		}
	};

	struct Respawn
	{
		Region region;
		int cell;
		int kind;
		double readyAt;
	};

	struct State
	{
		double seconds = 0;
		Market market;
		std::vector<Respawn> respawns;

		void Advance(float dt)
		{
			seconds += dt;
			if (seconds < market.nextSupply)
				return;

			const bool wet = WeatherAt(Region::Village, seconds) == Weather::Rain;
			market.nextSupply = seconds + Market::SupplyInterval * (wet ? 1.5 : 1.0);
			if (market.meals < Market::Capacity && market.funds >= Market::SupplyCost)
			{
				market.funds -= Market::SupplyCost;
				market.Restock();
			}
		}

		auto FindRespawn(Region region, int cell, int kind) const
		{
			return std::find_if(respawns.begin(),
			                    respawns.end(),
			                    [=](const Respawn& entry)
			                    {
				                    return entry.region == region && entry.cell == cell &&
				                           entry.kind == kind;
			                    });
		}

		void ClearRespawn(Region region, int cell, int kind)
		{
			const auto entry = FindRespawn(region, cell, kind);
			if (entry != respawns.end())
				respawns.erase(entry);
		}
	};
}
