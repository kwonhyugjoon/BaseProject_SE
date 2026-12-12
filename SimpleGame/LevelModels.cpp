#include "stdafx.h"
#include "LevelModels.h"
#include "AssetCache.h"
#include <cmath>
#include <cstring>
#include <iostream>

namespace
{
	static_assert(sizeof(ModelVertex) == 9 * sizeof(float),
	              "Update the model cache format when vertex layout changes.");
	constexpr wchar_t CacheName[] = L"level-models-v6.mesh";
	constexpr uint32_t CacheVersion = 6;

	void Polygon(std::vector<ModelVertex>& model,
	             const std::vector<Point>& points,
	             Color color,
	             Material material = Material::Plain)
	{
		for (size_t i = 1; i + 1 < points.size(); ++i)
			for (Point p : {points[0], points[i], points[i + 1]})
				model.push_back({p.x,
				                 p.y,
				                 color.r,
				                 color.g,
				                 color.b,
				                 color.a,
				                 -static_cast<float>(material) - 1,
				                 p.x,
				                 -p.y});
	}

	void Oval(std::vector<ModelVertex>& model,
	          float x,
	          float y,
	          float rx,
	          float ry,
	          Color c,
	          Material material = Material::Plain)
	{
		std::vector<Point> points;
		for (int i = 0; i < 24; ++i)
		{
			float angle = i * 6.2831853f / 24;
			points.push_back({x + std::cos(angle) * rx, y + std::sin(angle) * ry});
		}
		Polygon(model, points, c, material);
	}
}

const std::vector<ModelVertex>& LevelModels::Get(LevelModel model) const
{
	return m_Models[static_cast<size_t>(model)];
}

void LevelModels::Load()
{
	if (!m_Models[0].empty())
		return;
	std::vector<unsigned char> data;
	bool valid = LoadAssetCache(CacheName, CacheVersion, 4 * 1024 * 1024, data);
	size_t offset = 0;
	for (auto& model : m_Models)
	{
		uint32_t count = 0;
		if (!valid || offset + sizeof(count) > data.size())
		{
			valid = false;
			break;
		}
		std::memcpy(&count, data.data() + offset, sizeof(count));
		offset += sizeof(count);
		if (!count || count > 30000 || count % 3 ||
		    offset + count * sizeof(ModelVertex) > data.size())
		{
			valid = false;
			break;
		}
		model.resize(count);
		std::memcpy(model.data(), data.data() + offset, count * sizeof(ModelVertex));
		offset += count * sizeof(ModelVertex);
		for (const auto& vertex : model)
		{
			for (float value : {vertex.x,
			                    vertex.y,
			                    vertex.r,
			                    vertex.g,
			                    vertex.b,
			                    vertex.a,
			                    vertex.material,
			                    vertex.u,
			                    vertex.v})
				if (!std::isfinite(value) || std::abs(value) > 512)
					valid = false;
			if (vertex.material > -1 ||
			    vertex.material < -static_cast<float>(Material::Boulder) - 1 ||
			    vertex.material != std::floor(vertex.material))
				valid = false;
		}
	}
	if (valid && offset == data.size())
	{
		std::cout << "Level models loaded from cache.\n";
		return;
	}
	for (auto& model : m_Models)
		model.clear();
	auto& tree = m_Models[0];
	Polygon(tree, {{-5, 0}, {5, 0}, {4, -76}, {-3, -76}}, {.29f, .20f, .12f, 1});
	for (int i = 0; i < 12; ++i)
	{
		float a = i * 2.4f;
		Oval(tree,
		     std::cos(a) * 25,
		     -73 + std::sin(a) * 25,
		     20,
		     24,
		     {.22f + (i % 3) * .03f, .36f + (i % 3) * .025f, .18f, 1},
		     Material::Foliage);
	}
	auto& rock = m_Models[1];
	Polygon(rock,
	        {{-28, -5}, {-20, -28}, {9, -36}, {29, -17}, {24, 3}, {0, 10}},
	        {.32f, .35f, .34f, 1},
	        Material::Boulder);
	Polygon(rock,
	        {{-20, -28}, {9, -36}, {18, -21}, {3, -13}, {-14, -14}, {-28, -5}},
	        {.51f, .53f, .48f, 1},
	        Material::Boulder);
	Polygon(
	    rock, {{-28, -5}, {-14, -14}, {3, -13}, {0, 10}}, {.38f, .40f, .38f, 1}, Material::Boulder);
	Polygon(rock,
	        {{3, -13}, {18, -21}, {29, -17}, {24, 3}, {0, 10}},
	        {.27f, .31f, .31f, 1},
	        Material::Boulder);
	auto& slime = m_Models[2];
	Oval(slime, 0, -12, 22, 15, {.22f, .49f, .31f, 1});
	Oval(slime, -4, -20, 14, 13, {.39f, .66f, .38f, 1});
	Oval(slime, -8, -25, 5, 3, {.66f, .82f, .46f, 1});
	for (int side : {-1, 1})
		Oval(slime, side * 7.f, -17, 2.5f, 4, {.035f, .08f, .05f, 1});
	auto& loot = m_Models[3];
	Oval(loot, 0, -4, 9, 6, {.50f, .31f, .13f, 1});
	Polygon(loot, {{-4, -9}, {0, -21}, {6, -12}, {0, -5}}, {.55f, 1.25f, 1.12f, 1});
	Oval(loot, -7, -4, 4, 2, {.96f, .70f, .22f, 1});
	auto& camp = m_Models[4];
	Oval(camp, 0, 0, 25, 12, {.35f, .34f, .27f, 1});
	Polygon(camp, {{-20, 0}, {-17, -6}, {18, -1}, {20, 6}}, {.35f, .20f, .09f, 1});
	// Flame geometry stays fixed; the fragment shader owns its silhouette and motion.
	size_t flame = camp.size();
	Polygon(camp, {{-24, 4}, {24, 4}, {24, -68}, {-24, -68}}, {1, 1, 1, 1}, Material::Flame);
	for (size_t i = flame; i < camp.size(); ++i)
	{
		camp[i].u = camp[i].x / 24;
		camp[i].v = (4 - camp[i].y) / 72;
	}

	auto& wolf = m_Models[static_cast<size_t>(LevelModel::Wolf)];
	Oval(wolf, -2, -20, 25, 12, {.38f, .40f, .36f, 1});
	Polygon(wolf,
	        {{13, -24}, {24, -38}, {32, -27}, {43, -21}, {30, -13}, {13, -14}},
	        {.49f, .51f, .45f, 1});
	Polygon(wolf, {{20, -34}, {19, -47}, {28, -36}}, {.29f, .31f, .28f, 1});
	Polygon(wolf, {{-23, -23}, {-42, -35}, {-34, -19}, {-21, -13}}, {.32f, .34f, .30f, 1});
	for (int side : {-1, 1})
		Polygon(wolf,
		        {{side * 17.f - 3, -17},
		         {side * 17.f + 4, -17},
		         {side * 17.f + 5, 0},
		         {side * 17.f - 2, 0}},
		        {.25f, .27f, .24f, 1});
	Oval(wolf, 30, -28, 2, 2, {1.2f, .78f, .22f, 1});

	auto& beetle = m_Models[static_cast<size_t>(LevelModel::Beetle)];
	for (int side : {-1, 1})
		for (int leg = 0; leg < 3; ++leg)
			Polygon(beetle,
			        {{side * 12.f, -26.f + leg * 9},
			         {side * 30.f, -17.f + leg * 7},
			         {side * 28.f, -12.f + leg * 7},
			         {side * 10.f, -21.f + leg * 9}},
			        {.30f, .23f, .14f, 1});
	Oval(beetle, 0, -19, 20, 21, {.34f, .30f, .21f, 1}, Material::Stone);
	Oval(beetle, -5, -25, 11, 14, {.59f, .48f, .27f, 1}, Material::Stone);
	Polygon(beetle, {{-2, -38}, {2, -38}, {2, -3}, {-2, -3}}, {.17f, .17f, .13f, 1});
	Oval(beetle, 0, -4, 12, 7, {.22f, .20f, .13f, 1});

	auto& guardian = m_Models[static_cast<size_t>(LevelModel::Guardian)];
	const Color stone = {.45f, .48f, .46f, 1};
	for (int side : {-1, 1})
	{
		Polygon(guardian,
		        {{side * 9.f - 7, -18},
		         {side * 9.f + 6, -18},
		         {side * 9.f + 6, 1},
		         {side * 9.f - 7, 1}},
		        stone,
		        Material::Stone);
		Polygon(guardian,
		        {{side * 27.f - 8, -57},
		         {side * 27.f + 8, -57},
		         {side * 27.f + 9, -20},
		         {side * 27.f - 9, -20}},
		        stone,
		        Material::Stone);
	}
	Polygon(guardian,
	        {{-20, -60}, {20, -60}, {17, -20}, {-17, -20}},
	        {.36f, .40f, .39f, 1},
	        Material::Stone);
	Polygon(guardian, {{-13, -79}, {13, -79}, {13, -58}, {-13, -58}}, stone, Material::Stone);
	Polygon(guardian, {{-7, -47}, {0, -56}, {7, -47}, {0, -35}}, {.45f, 1.15f, 1.2f, 1});
	for (int side : {-1, 1})
		Oval(guardian, side * 6.f, -68, 3, 2, {.5f, 1.4f, 1.5f, 1});

	auto& dwarf = m_Models[static_cast<size_t>(LevelModel::Dwarf)];
	for (int side : {-1, 1})
		Oval(dwarf, side * 10.f, -3, 8, 6, {.24f, .18f, .12f, 1});
	Oval(dwarf, 0, -24, 20, 21, {.34f, .42f, .46f, 1});
	Oval(dwarf, 0, -48, 14, 13, {.77f, .58f, .36f, 1});
	Polygon(dwarf, {{-14, -45}, {14, -45}, {9, -20}, {0, -15}, {-10, -24}}, {.64f, .43f, .22f, 1});
	Oval(dwarf, 0, -58, 18, 7, {.43f, .48f, .48f, 1}, Material::Stone);
	Polygon(dwarf, {{-21, -31}, {-16, -31}, {-16, 0}, {-21, 0}}, {.40f, .27f, .13f, 1});
	Polygon(dwarf, {{-30, -35}, {-9, -35}, {-6, -28}, {-27, -28}}, {.65f, .67f, .60f, 1});

	auto& archive = m_Models[static_cast<size_t>(LevelModel::Archive)];
	Polygon(archive,
	        {{-23, 0}, {23, 0}, {23, -35}, {-23, -35}},
	        {.44f, .43f, .35f, 1},
	        Material::Stone);
	Polygon(archive, {{-20, -36}, {12, -45}, {27, -33}, {-7, -24}}, {.80f, .73f, .53f, 1});
	for (int line = 0; line < 4; ++line)
		Polygon(archive,
		        {{-12.f + line * 3, -35},
		         {9.f + line * 3, -40},
		         {10.f + line * 3, -38},
		         {-11.f + line * 3, -33}},
		        {.34f, .35f, .29f, 1});

	auto& hall = m_Models[static_cast<size_t>(LevelModel::DwarfHall)];
	for (int side : {-1, 1})
		Polygon(hall,
		        {{side * 35.f - 10, 0},
		         {side * 35.f + 10, 0},
		         {side * 35.f + 10, -95},
		         {side * 35.f - 10, -95}},
		        stone,
		        Material::Stone);
	Polygon(hall,
	        {{-52, -97}, {-27, -120}, {29, -120}, {52, -97}},
	        {.52f, .54f, .47f, 1},
	        Material::Stone);
	Polygon(hall, {{-10, -106}, {0, -117}, {10, -106}, {0, -97}}, {.55f, 1.18f, 1.1f, 1});

	auto& trailLoot = m_Models[static_cast<size_t>(LevelModel::TrailLoot)];
	Oval(trailLoot, 0, -7, 13, 9, {.55f, .33f, .16f, 1});
	Polygon(trailLoot, {{-7, -17}, {7, -17}, {4, -10}, {-4, -10}}, {.69f, .55f, .31f, 1});
	auto& oreLoot = m_Models[static_cast<size_t>(LevelModel::OreLoot)];
	Polygon(oreLoot,
	        {{-13, 0}, {-8, -18}, {4, -26}, {15, -10}, {9, 3}},
	        {.55f, .46f, .28f, 1},
	        Material::Stone);
	Polygon(oreLoot, {{-8, -18}, {4, -26}, {6, -9}, {-3, -2}}, {.91f, .71f, .35f, 1});
	auto& partsLoot = m_Models[static_cast<size_t>(LevelModel::PartsLoot)];
	Oval(partsLoot, 0, -8, 14, 10, {.42f, .50f, .51f, 1});
	Oval(partsLoot, 0, -8, 6, 5, {.18f, .23f, .23f, 1});
	for (int side : {-1, 1})
		Polygon(partsLoot,
		        {{side * 12.f - 4, -18},
		         {side * 12.f + 4, -18},
		         {side * 12.f + 4, -1},
		         {side * 12.f - 4, -1}},
		        {.57f, .62f, .59f, 1});

	auto& lizard = m_Models[static_cast<size_t>(LevelModel::ScaleLizard)];
	Polygon(lizard, {{-18, -18}, {-48, -8}, {-29, -5}, {3, -13}}, {.23f, .37f, .38f, 1});
	Oval(lizard, 0, -19, 25, 13, {.29f, .46f, .48f, 1});
	Polygon(lizard, {{14, -20}, {25, -34}, {40, -27}, {45, -17}, {20, -10}}, {.43f, .60f, .58f, 1});
	for (int i = 0; i < 5; ++i)
		Polygon(lizard,
		        {{-20.f + i * 9, -24}, {-16.f + i * 9, -38}, {-10.f + i * 9, -24}},
		        {.65f, .76f, .64f, 1});
	for (int side : {-1, 1})
		for (int leg : {-1, 1})
			Oval(lizard, side * 15.f, -10.f + leg * 7, 9, 5, {.22f, .34f, .35f, 1});
	Oval(lizard, 33, -25, 2, 2, {1.3f, .87f, .25f, 1});

	auto& wind = m_Models[static_cast<size_t>(LevelModel::WindSprite)];
	for (int i = 0; i < 4; ++i)
		Polygon(wind,
		        {{-30.f + i * 5, -12.f - i * 10},
		         {15.f + i * 4, -18.f - i * 10},
		         {31.f - i * 4, -27.f - i * 10},
		         {-6.f, -20.f - i * 10}},
		        {.49f + i * .08f, .76f + i * .05f, .82f + i * .04f, .85f});
	Oval(wind, 1, -32, 9, 13, {.77f, 1.03f, 1.12f, 1});

	auto& ember = m_Models[static_cast<size_t>(LevelModel::Emberling)];
	Oval(ember, 0, -7, 21, 10, {.27f, .24f, .21f, 1}, Material::Stone);
	Polygon(ember,
	        {{-16, -9}, {-20, -31}, {0, -43}, {21, -28}, {14, -8}},
	        {.39f, .29f, .23f, 1},
	        Material::Stone);
	Polygon(ember, {{-10, -28}, {0, -35}, {8, -25}, {0, -13}}, {1.6f, .52f, .13f, 1});
	size_t emberFlame = ember.size();
	Polygon(ember, {{-18, -12}, {18, -12}, {18, -64}, {-18, -64}}, {1, 1, 1, 1}, Material::Flame);
	for (size_t i = emberFlame; i < ember.size(); ++i)
	{
		ember[i].u = ember[i].x / 18;
		ember[i].v = (-12 - ember[i].y) / 52;
	}

	auto& dragon = m_Models[static_cast<size_t>(LevelModel::Dragon)];
	for (int side : {-1, 1})
	{
		Polygon(dragon,
		        {{side * 16.f, -60},
		         {side * 76.f, -133},
		         {side * 121.f, -50},
		         {side * 70.f, -65},
		         {side * 42.f, -28}},
		        {.30f, .36f, .39f, 1});
		Polygon(dragon,
		        {{side * 22.f, -61}, {side * 76.f, -121}, {side * 106.f, -58}, {side * 67.f, -73}},
		        {.48f, .46f, .40f, 1});
		Oval(dragon, side * 28.f, -8, 21, 10, {.28f, .33f, .35f, 1});
	}
	Oval(dragon, 0, -39, 42, 35, {.35f, .42f, .43f, 1});
	Polygon(dragon,
	        {{-8, -47}, {9, -86}, {43, -103}, {64, -79}, {44, -58}, {20, -29}},
	        {.47f, .53f, .51f, 1});
	Polygon(dragon, {{32, -95}, {30, -125}, {45, -100}}, {.84f, .78f, .58f, 1});
	Polygon(dragon, {{47, -94}, {59, -118}, {58, -83}}, {.73f, .69f, .53f, 1});
	Oval(dragon, 46, -84, 4, 3, {1.5f, .94f, .32f, 1});
	Polygon(
	    dragon, {{-26, -23}, {-85, -2}, {-105, -20}, {-80, 9}, {-3, -7}}, {.28f, .36f, .37f, 1});

	auto& scaleLoot = m_Models[static_cast<size_t>(LevelModel::ScaleLoot)];
	Polygon(scaleLoot, {{-15, -5}, {-10, -23}, {5, -31}, {17, -12}, {5, 0}}, {.43f, .65f, .64f, 1});
	Polygon(scaleLoot, {{-10, -23}, {5, -31}, {5, 0}}, {.72f, .84f, .73f, 1});
	auto& windLoot = m_Models[static_cast<size_t>(LevelModel::WindLoot)];
	Polygon(windLoot, {{-10, -9}, {0, -31}, {12, -12}, {0, 1}}, {.58f, .95f, 1.2f, 1});
	Oval(windLoot, 0, -9, 16, 3, {.72f, .91f, .92f, .6f});
	auto& emberLoot = m_Models[static_cast<size_t>(LevelModel::EmberLoot)];
	Polygon(emberLoot, {{-13, -2}, {-9, -22}, {7, -25}, {15, -5}, {0, 2}}, {.39f, .25f, .17f, 1});
	Polygon(emberLoot, {{-6, -13}, {2, -20}, {7, -8}, {0, -3}}, {1.5f, .55f, .13f, 1});

	auto& crab = m_Models[static_cast<size_t>(LevelModel::TidalCrab)];
	for (int side : {-1, 1})
	{
		for (int leg = 0; leg < 3; ++leg)
		{
			float y = -7.f - leg * 5;
			Polygon(crab,
			        {{side * 11.f, y - 4},
			         {side * 33.f, y - 1},
			         {side * 30.f, y + 3},
			         {side * 13.f, y + 1}},
			        {.36f, .48f, .41f, 1});
		}
	}
	Oval(crab, 0, -16, 23, 13, {.36f, .50f, .42f, 1}, Material::Stone);
	Oval(crab, 0, -21, 18, 7, {.57f, .69f, .54f, 1});
	for (int side : {-1, 1})
	{
		Polygon(crab,
		        {{side * 13.f, -13},
		         {side * 31.f, -28},
		         {side * 39.f, -23},
		         {side * 30.f, -20},
		         {side * 36.f, -16},
		         {side * 26.f, -13}},
		        {.76f, .47f, .29f, 1});
		Oval(crab, side * 7.f, -16, 2, 2, {.93f, .87f, .43f, 1});
	}

	auto& jelly = m_Models[static_cast<size_t>(LevelModel::EchoJelly)];
	for (int strand = -2; strand <= 2; ++strand)
	{
		float x = strand * 7.f;
		Polygon(jelly,
		        {{x - 2, -26}, {x + 3, -26}, {x + 4, -13}, {x + 1, -3}},
		        {.52f, .73f, 1.02f, .65f});
	}
	Oval(jelly, 0, -34, 24, 15, {.37f, .68f, .85f, .9f});
	Oval(jelly, 0, -29, 22, 6, {.58f, .88f, 1.05f, .85f});
	Oval(jelly, 0, -37, 9, 8, {.76f, .99f, 1.15f, .9f});

	auto& shell = m_Models[static_cast<size_t>(LevelModel::ShellLoot)];
	Polygon(shell,
	        {{-15, -4}, {-11, -20}, {0, -27}, {14, -17}, {11, -4}, {0, 1}},
	        {.84f, .62f, .42f, 1});
	Polygon(shell, {{-5, -4}, {0, -24}, {6, -4}}, {.99f, .83f, .63f, 1});
	auto& tide = m_Models[static_cast<size_t>(LevelModel::TideLoot)];
	Polygon(tide, {{-12, -6}, {0, -30}, {12, -7}, {0, 1}}, {.41f, .81f, 1.05f, 1});
	Oval(tide, 0, -9, 5, 4, {.75f, 1.05f, 1.2f, 1});

	auto& shrine = m_Models[static_cast<size_t>(LevelModel::TidalShrine)];
	Oval(shrine, 0, 0, 48, 18, {.29f, .46f, .45f, 1}, Material::Stone);
	for (int side : {-1, 1})
		Polygon(shrine,
		        {{side * 26.f, -4}, {side * 43.f, -6}, {side * 39.f, -62}, {side * 28.f, -68}},
		        {.46f, .57f, .51f, 1},
		        Material::Stone);
	Polygon(shrine,
	        {{-18, -7}, {-14, -25}, {13, -25}, {18, -7}},
	        {.49f, .64f, .59f, 1},
	        Material::Stone);
	Polygon(shrine, {{-15, -24}, {-6, -30}, {11, -28}, {16, -23}}, {.72f, .83f, .75f, 1});

	auto& beacon = m_Models[static_cast<size_t>(LevelModel::CoastBeacon)];
	Polygon(
	    beacon, {{-20, 0}, {-14, -69}, {14, -69}, {20, 0}}, {.52f, .59f, .53f, 1}, Material::Stone);
	Polygon(beacon,
	        {{-18, -66}, {-14, -91}, {14, -91}, {18, -66}},
	        {.26f, .33f, .30f, 1},
	        Material::Wood);
	Oval(beacon, 0, -78, 9, 7, {1.05f, .85f, .49f, 1});
	Polygon(beacon, {{-22, -91}, {0, -108}, {22, -91}}, {.31f, .47f, .43f, 1});

	auto& watcher = m_Models[static_cast<size_t>(LevelModel::BoundaryWatcher)];
	for (float side : {-1.f, 1.f})
		Polygon(watcher,
		        {{side * 10, -38}, {side * 29, -31}, {side * 31, -7}, {side * 17, -11}},
		        {.37f, .33f, .48f, 1},
		        Material::Stone);
	Polygon(watcher,
	        {{0, -57}, {20, -38}, {14, -18}, {0, -8}, {-14, -18}, {-20, -38}},
	        {.33f, .31f, .45f, 1},
	        Material::Stone);
	Polygon(watcher, {{0, -49}, {11, -34}, {0, -19}, {-11, -34}}, {1.25f, .75f, 1.45f, 1});
	Oval(watcher, 0, -34, 4, 4, {1.3f, 1.15f, 1.55f, 1});

	auto& boundaryLoot = m_Models[static_cast<size_t>(LevelModel::BoundaryLoot)];
	Polygon(
	    boundaryLoot, {{-10, -5}, {-6, -19}, {5, -24}, {13, -10}, {7, 0}}, {.76f, .52f, 1.05f, 1});
	Polygon(boundaryLoot, {{-4, -11}, {4, -20}, {3, -4}}, {1.22f, .91f, 1.32f, 1});

	data.clear();
	for (const auto& model : m_Models)
	{
		uint32_t count = static_cast<uint32_t>(model.size());
		size_t start = data.size();
		data.resize(start + sizeof(count) + count * sizeof(ModelVertex));
		std::memcpy(data.data() + start, &count, sizeof(count));
		std::memcpy(data.data() + start + sizeof(count), model.data(), count * sizeof(ModelVertex));
	}
	SaveAssetCache(CacheName, CacheVersion, data);
	std::cout << "Level models generated and cache save attempted.\n";
}
