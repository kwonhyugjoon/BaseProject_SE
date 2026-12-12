#pragma once
#include "WorldTravel.h"
#include <algorithm>
#include <cmath>

namespace RainVisual
{
	struct Surface
	{
		float height = 0;
		bool water = false;
	};

	inline void Splash(Renderer& r, Point point, float age, float opacity, bool water, float spread)
	{
		constexpr Point circle[] = {{1, 0},
		                            {.7071f, .7071f},
		                            {0, 1},
		                            {-.7071f, .7071f},
		                            {-1, 0},
		                            {-.7071f, -.7071f},
		                            {0, -1},
		                            {.7071f, -.7071f}};
		const float fade = (1.f - age) * opacity;
		const float radius = 1.2f + age * (water ? 10.f : 5.2f) * spread;
		const Color ring = {.63f, .81f, .89f, fade * (water ? .58f : .39f)};
		auto ringPoint = [point](Point direction, float radius)
		{
			return Point{point.x + direction.x * radius, point.y + direction.y * radius * .48f};
		};
		for (int i = 0; i < 8; ++i)
		{
			const Point a = circle[i], b = circle[(i + 1) % 8];
			r.Polygon({ringPoint(a, radius),
			           ringPoint(b, radius),
			           ringPoint(b, radius - .8f),
			           ringPoint(a, radius - .8f)},
			          ring);
		}

		const float rise = 4.f * age * (1.f - age);
		for (int side : {-1, 1})
		{
			const float drift = (1.1f + age * 6.1f) * side * spread;
			const Point spray = {point.x + drift, point.y + drift * .24f - rise * 5.f};
			r.Polygon({{spray.x - .9f, spray.y + 1},
			           {spray.x + .9f, spray.y + .6f},
			           {spray.x + side, spray.y - 2.f * rise}},
			          {.76f, .87f, .93f, fade * .85f});
		}
	}

	template <typename Project, typename FindSurface>
	void Draw(
	    Renderer& r, Point camera, int width, int height, Project project, FindSurface findSurface)
	{
		const SceneWeather& weather = r.Weather();
		if (weather.rain <= 0)
			return;

		constexpr float CellSize = 3.1f;
		const float reach = (width / 23.f + height / 11.5f) * .25f + 16.f;
		const int left = static_cast<int>(std::floor((camera.x - reach) / CellSize));
		const int right = static_cast<int>(std::floor((camera.x + reach) / CellSize));
		const int top = static_cast<int>(std::floor((camera.y - reach) / CellSize));
		const int bottom = static_cast<int>(std::floor((camera.y + reach) / CellSize));
		using WorldTravel::SceneryVariation;

		for (int y = top; y <= bottom; ++y)
			for (int x = left; x <= right; ++x)
			{
				const float seed = SceneryVariation(x, y, 7u);
				const float rate = 1.25f + SceneryVariation(x, y, 9u) * .72f;
				const float step = weather.time * rate + seed * 5.f;
				const auto cycle = static_cast<uint32_t>(step);
				const float phase = step - cycle;
				const Point impact = {(x + SceneryVariation(x, y, cycle * 3 + 19u)) * CellSize,
				                      (y + SceneryVariation(x, y, cycle * 3 + 20u)) * CellSize};
				const Point floor = project(impact, 0.f);
				if (floor.x < -145 || floor.x > width + 145 || floor.y < 0 ||
				    floor.y > height + 435)
					continue;

				const Surface surface = findSurface(impact);
				constexpr float ImpactTime = .81f;
				const float fallHeight = 8.8f + seed * 7.2f;
				const float drop = fallHeight * (1.f - phase / ImpactTime);
				const float tail = drop + .63f + 1.12f * seed;
				const float opacity = weather.rain * (.39f + seed * .50f);
				const float wind = .045f + .091f * seed;

				if (tail > 0.f)
				{
					auto fallingPoint = [&](float z)
					{
						z = std::max(0.f, z);
						return project({impact.x - wind * z, impact.y + wind * .45f * z},
						               surface.height + z);
					};
					const Point head = fallingPoint(drop), end = fallingPoint(tail);
					const float halfWidth = .32f + seed * .48f;
					const float arrival = std::clamp(phase * 27.f, 0.f, 1.f);
					r.Polygon({{head.x - halfWidth, head.y},
					           {head.x + halfWidth, head.y},
					           {end.x + halfWidth * .28f, end.y},
					           {end.x - halfWidth * .28f, end.y}},
					          {.57f, .72f, .79f, opacity * arrival * .59f});
				}
				if (phase >= ImpactTime)
				{
					const float age = (phase - ImpactTime) / (1.f - ImpactTime);
					Splash(r,
					       project(impact, surface.height),
					       age,
					       opacity,
					       surface.water,
					       .72f + seed * .52f);
				}
			}
	}
}
