/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.
This program is distributed WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "RainVisual.h"
#include "Renderer.h"
#include "FirstLevel.h"
#include "GameSave.h"
#include "QuestJournal.h"
#include "SceneGraph.h"
#include "TreeCollisionGrid.h"
#include "VillageModels.h"
#include "MonitorState.h"
#include "MonitorServer.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <iostream>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <functional>
#include <iterator>

namespace
{
	const float Pi = 3.14159265f;
	const int MapWidth = 192, MapHeight = 176;

	Point VillagePoint(Point p)
	{
		return {p.x <= 76 ? p.x + 48 : 124 + (p.x - 76) * .18f,
		        p.y <= 66 ? p.y + 40 : 106 + (p.y - 66) * .18f};
	}

	const Color Cream = {.94f, .90f, .76f, 1}, Gold = {.98f, .73f, .36f, 1};
	const Color Teal = {.40f, .89f, .83f, 1}, Panel = {.035f, .075f, .085f, .94f};
	Renderer* renderer = nullptr;
	VillageModels villageModels;
	GLFWwindow* gameWindow = nullptr;
	SceneGraph tutorialScene;
	Actor& groundActors = tutorialScene.World().AddChild("Ground");
	Actor& houseActors = tutorialScene.World().AddChild("Houses");
	Actor& treeActors = tutorialScene.World().AddChild("Trees");
	Actor& peopleActors = tutorialScene.World().AddChild("People");
	Actor& playerActor = tutorialScene.World().AddChild("Player", VillagePoint({18, 50}));
	Actor& relicActors = tutorialScene.World().AddChild("Relics");
	Actor& animalActors = tutorialScene.World().AddChild("Animals");
	Actor& decorationActors = tutorialScene.World().AddChild("Decorations");
	Actor& effectActors = tutorialScene.World().AddChild("Effects");
	constexpr int TreeChunkSize = 16;
	constexpr int TreeChunkColumns = (MapWidth + TreeChunkSize - 1) / TreeChunkSize;
	constexpr int TreeChunkRows = (MapHeight + TreeChunkSize - 1) / TreeChunkSize;
	std::array<Actor*, TreeChunkColumns * TreeChunkRows> treeChunks = {};

	struct TreeChunkBounds
	{
		Point minimum = {}, maximum = {};
		bool populated = false;

		void Add(Point position)
		{
			Point diagonal = {position.x - position.y, position.x + position.y};
			if (!populated)
			{
				minimum = maximum = diagonal;
				populated = true;
			}
			else
			{
				minimum.x = std::min(minimum.x, diagonal.x);
				minimum.y = std::min(minimum.y, diagonal.y);
				maximum.x = std::max(maximum.x, diagonal.x);
				maximum.y = std::max(maximum.y, diagonal.y);
			}
		}
	};

	std::array<TreeChunkBounds, TreeChunkColumns * TreeChunkRows> treeChunkBounds;

	int TreeChunkIndex(Point position)
	{
		int x = std::max(
		    0, std::min(TreeChunkColumns - 1, static_cast<int>(position.x / TreeChunkSize)));
		int y =
		    std::max(0, std::min(TreeChunkRows - 1, static_cast<int>(position.y / TreeChunkSize)));
		return y * TreeChunkColumns + x;
	}

	Actor& PlacedActor(Actor& group, Point position)
	{
		if (&group == &treeActors)
		{
			int index = TreeChunkIndex(position);
			Actor*& chunk = treeChunks[index];
			Point origin = {static_cast<float>(index % TreeChunkColumns * TreeChunkSize),
			                static_cast<float>(index / TreeChunkColumns * TreeChunkSize)};
			if (!chunk)
				chunk = &group.AddChild("Trees/Chunk/" + std::to_string(index), origin);
			return chunk->AddChild(chunk->Name() + "/" + std::to_string(chunk->Children().size()),
			                       {position.x - origin.x, position.y - origin.y});
		}
		return group.AddChild(group.Name() + "/" + std::to_string(group.Children().size()),
		                      position);
	}

	QuestJournal questJournal;
	FirstLevel firstLevel(questJournal);
	MonitorServer monitorServer;
	bool inFirstLevel = false;
	GameSave::RegionSeeds regionSeeds = {};
	constexpr int ViewWidth = 16, ViewHeight = 9, DefaultViewUnits = 100;
	int width = ViewWidth * DefaultViewUnits, height = ViewHeight * DefaultViewUnits;
	int outputX = 0, outputY = 0;
	bool keys[256] = {}, showMap = false, paused = false;
	bool marketOpen = false;
	std::wstring marketNotice;
	float elapsed = 0, completedAt = 0;
	using FrameClock = std::chrono::steady_clock;
	FrameClock::time_point lastFrame;
	Point& player = playerActor.Position();
	Point camera = player;
	bool walking = false, postprocess = true;
	int playerFacing = 1;

	void ClearGameplayInput()
	{
		std::fill(std::begin(keys), std::end(keys), false);
		firstLevel.ClearInput();
	}

	using Stage = QuestJournal::Stage;
	constexpr Stage Elder = Stage::Elder, Scout = Stage::Scout, Rune = Stage::Rune;
	constexpr Stage Fragment = Stage::Fragment, Fisher = Stage::Fisher, Shrine = Stage::Shrine;
	constexpr Stage Return = Stage::Return, Complete = Stage::Complete;
	// Read-only village aliases refer to the shared session record.
	const Stage& stage = questJournal.TutorialStage();
	const int& choice = questJournal.LakeChoice();
	bool choosing = false;
	std::vector<std::wstring> dialogue;
	size_t page = 0;
	std::wstring speaker;
	std::function<void()> afterDialogue;
	std::wstring pauseNotice;

	enum class PersonRoutine
	{
		Contact,
		Work,
		Patrol,
		Delivery,
		Walk
	};

	enum class PersonPhase
	{
		Rest,
		Outbound,
		AtDestination,
		Returning
	};

	enum class PersonAction
	{
		None,
		Chat,
		Delivery,
		Help,
		Defend,
		Recover
	};

	struct Person
	{
		Actor& actor;
		Point& p;
		const wchar_t* name;
		Color coat;
		Point home;
		PersonRoutine routine;
		Point destination;
		std::vector<Point> path;
		size_t waypoint = 0;
		float timer = 0;
		PersonPhase phase = PersonPhase::Rest;
		PersonAction action = PersonAction::None;
		float actionTime = 0, socialCooldown = 0;
		int supplies = 0;
		std::wstring lastActivity;
		int facing = 1;
		bool moving = false, blocked = false, meetingLead = false;

		Person(Point position,
		       const wchar_t* label,
		       Color color,
		       PersonRoutine role = PersonRoutine::Contact,
		       Point goal = {})
		    : actor(PlacedActor(peopleActors, position)), p(actor.Position()), name(label),
		      coat(color), home(position), routine(role), destination(goal)
		{
		}
	};

	Person people[] = {
	    {{20, 45}, L"촌장 엘린", {.56f, .37f, .24f, 1}},
	    {{12, 29}, L"숲지기 로안", {.28f, .45f, .27f, 1}},
	    {{45, 43}, L"어부 미라", {.28f, .48f, .57f, 1}},
	    {{16, 51}, L"약초사 세나", {.53f, .54f, .30f, 1}, PersonRoutine::Work, {20, 49}},
	    {{25, 49}, L"대장장이 오렌", {.43f, .30f, .24f, 1}, PersonRoutine::Work, {38, 51}},
	    {{25, 57}, L"행상인 린", {.65f, .38f, .25f, 1}, PersonRoutine::Delivery, {20, 49}},
	    {{9, 51}, L"빵집 주인 노아", {.70f, .58f, .41f, 1}, PersonRoutine::Work, {20, 49}},
	    {{30, 50}, L"아이 유리", {.65f, .44f, .51f, 1}, PersonRoutine::Walk, {43, 58}},
	    {{32, 41}, L"여행자 테오", {.41f, .39f, .60f, 1}, PersonRoutine::Walk, {45, 43}},
	    {{19, 55}, L"직조공 아린", {.62f, .39f, .45f, 1}, PersonRoutine::Work, {25, 52}},
	    {{8, 43}, L"목수 베른", {.45f, .49f, .32f, 1}, PersonRoutine::Work, {18, 45}},
	    {{34, 49}, L"도공 루카", {.71f, .42f, .29f, 1}, PersonRoutine::Work, {26, 50}},
	    {{24, 40}, L"경비병 에다", {.37f, .43f, .50f, 1}, PersonRoutine::Patrol, {53, 62}},
	    {{40, 55}, L"양봉가 리오", {.70f, .60f, .27f, 1}, PersonRoutine::Work, {55, 66}},
	    {{63, 69}, L"농부 하나", {.46f, .55f, .30f, 1}, PersonRoutine::Work, {68, 82}},
	    {{76, 83}, L"순례자 이온", {.52f, .43f, .58f, 1}, PersonRoutine::Walk, {62, 64}},
	    {{98, 92}, L"숯장이 오스", {.39f, .34f, .29f, 1}, PersonRoutine::Work, {124, 102}},
	    {{123, 37}, L"길잡이 레아", {.29f, .54f, .47f, 1}, PersonRoutine::Patrol, {61, 40}},
	    {{17, 60}, L"수습 목수 다온", {0.30f, 0.35f, 0.25f, 1}, PersonRoutine::Work, {23, 48}},
	    {{27, 37}, L"경비병 루엔", {0.40f, 0.44f, 0.32f, 1}, PersonRoutine::Patrol, {16, 35}},
	    {{35, 63}, L"재봉사 모아", {0.50f, 0.53f, 0.39f, 1}, PersonRoutine::Work, {42, 62}},
	    {{46, 56}, L"우편부 세온", {0.60f, 0.35f, 0.46f, 1}, PersonRoutine::Delivery, {69, 78}},
	    {{61, 66}, L"채집가 나린", {0.30f, 0.44f, 0.53f, 1}, PersonRoutine::Work, {47, 69}},
	    {{74, 84}, L"순례자 세아", {0.40f, 0.53f, 0.25f, 1}, PersonRoutine::Walk, {108, 96}},
	    {{108, 91}, L"상인 도윤", {0.50f, 0.35f, 0.32f, 1}, PersonRoutine::Delivery, {62, 64}},
	    {{126, 39}, L"정찰병 라온", {0.60f, 0.44f, 0.39f, 1}, PersonRoutine::Patrol, {81, 48}},
	    {{159, 120}, L"여관 주인 벨라", {0.30f, 0.53f, 0.46f, 1}, PersonRoutine::Work, {135, 111}},
	    {{167, 122}, L"요리사 토마", {0.40f, 0.35f, 0.53f, 1}, PersonRoutine::Work, {135, 111}},
	    {{181, 140}, L"경비대장 카일", {0.50f, 0.44f, 0.25f, 1}, PersonRoutine::Patrol, {143, 120}},
	    {{194, 145}, L"수도사 루멘", {0.60f, 0.53f, 0.32f, 1}, PersonRoutine::Walk, {144, 113}},
	    {{215, 158}, L"약초상 이레", {0.30f, 0.35f, 0.39f, 1}, PersonRoutine::Delivery, {144, 116}},
	    {{229, 172}, L"양치기 노엘", {0.40f, 0.44f, 0.46f, 1}, PersonRoutine::Work, {161, 145}},
	    {{244, 192}, L"농부 마리", {0.50f, 0.53f, 0.53f, 1}, PersonRoutine::Work, {164, 158}},
	    {{257, 205}, L"석공 브란", {0.60f, 0.35f, 0.25f, 1}, PersonRoutine::Work, {205, 148}},
	    {{274, 222},
	     L"지도 제작자 루나",
	     {0.30f, 0.44f, 0.32f, 1},
	     PersonRoutine::Walk,
	     {216, 190}},
	    {{281, 229}, L"순례자 아벨", {0.40f, 0.53f, 0.39f, 1}, PersonRoutine::Walk, {222, 202}},
	    {{181, 66}, L"행상인 소라", {0.50f, 0.35f, 0.46f, 1}, PersonRoutine::Delivery, {144, 120}},
	    {{237, 84}, L"숲지기 렌", {0.60f, 0.44f, 0.53f, 1}, PersonRoutine::Patrol, {141, 74}}};
	const int PersonCount = (int)(sizeof(people) / sizeof(people[0]));

	struct PatrolFight
	{
		int guard;
		Actor* wolf = nullptr;
		Point approach = {};
		float delay = 0;
		float guardHp = 0, wolfHp = 0;
		float guardAttack = 0, wolfAttack = 0;
		float guardFlash = 0, wolfFlash = 0;
	};

	PatrolFight patrolFights[] = {{12}, {19}};
	constexpr float PatrolGuardHealth = 24.f, PatrolWolfHealth = 21.f;
	float socialCheckDelay = 0;

	struct House
	{
		Actor& actor;
		Point& p;
		float w, d;
		Color roof;
		mutable const VillageModels::Parts* model = nullptr;

		House(Point position, float width, float depth, Color color)
		    : actor(PlacedActor(houseActors, position)), p(actor.Position()), w(width), d(depth),
		      roof(color)
		{
		}
	};

	const House houses[] = {{{12, 46}, 3, 2.4f, {.57f, .26f, .18f, 1}},
	                        {{23, 54}, 3.5f, 2.5f, {.62f, .32f, .20f, 1}},
	                        {{29, 45}, 3, 2.4f, {.42f, .27f, .23f, 1}},
	                        {{12, 57}, 3, 2.2f, {.64f, .39f, .22f, 1}},
	                        {{32, 56}, 2.8f, 2.2f, {.45f, .30f, .25f, 1}},
	                        {{39, 59}, 3.1f, 2.5f, {.58f, .35f, .22f, 1}},
	                        {{38, 50}, 2.8f, 2.4f, {.47f, .28f, .23f, 1}},
	                        {{68, 73}, 4, 3, {.54f, .34f, .20f, 1}},
	                        {{102, 96}, 3.2f, 2.6f, {.42f, .29f, .21f, 1}},
	                        {{163, 115}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}},
	                        {{173, 126}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}},
	                        {{198, 139}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}},
	                        {{224, 167}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}},
	                        {{249, 187}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}},
	                        {{278, 216}, 3.5f, 2.8f, {.5f, .3f, .2f, 1}}};
	const int HouseCount = (int)(sizeof(houses) / sizeof(houses[0]));

	struct Tree
	{
		Actor& actor;
		Point& p;
		float size;
		int kind, chunk;
		mutable const VillageModels::Parts* models = nullptr;
		Point modelSeed;
		mutable float cachedSize = 0;
		mutable int cachedKind = -1;

		Tree(Point position, float scale, int type)
		    : actor(PlacedActor(treeActors, position)), p(actor.Position()), size(scale),
		      kind(type), chunk(TreeChunkIndex(position)), modelSeed(position)
		{
		}
	};

	std::vector<Tree> trees;
	TreeCollisionGrid treeCollision(MapWidth, MapHeight);
	std::vector<Point> treeSpatialPositions;
	Point route[] = {
	    {18, 50}, {20, 45}, {12, 29}, {21, 11}, {34, 13}, {38, 38}, {45, 43}, {43, 24}};
	Point outerRoute[] = {{20, 49}, {40, 55}, {62, 64}, {76, 85}, {106, 96}, {132, 108}};
	Point ridgeRoute[] = {{62, 64}, {94, 48}, {124, 36}};
	Point frontierRoute[] = {
	    {132, 108}, {164, 122}, {192, 145}, {224, 168}, {252, 198}, {280, 226}};
	Point northRoute[] = {{124, 36}, {180, 64}, {238, 84}, {252, 198}};
	Point ruins[] = {{128, 104}, {131, 103}, {134, 105}, {129, 110}, {135, 111}};
	Point fires[] = {{23, 47}, {37, 52}, {72, 80}, {100, 90}};

	struct Animal
	{
		Actor& actor;
		Point& p;
		Point home;
		int kind;
		float phase, heading, speed;
		bool fleeing;

		Animal(Point position,
		       Point origin,
		       int type,
		       float offset,
		       float angle,
		       float velocity,
		       bool scared)
		    : actor(PlacedActor(animalActors, position)), p(actor.Position()), home(origin),
		      kind(type), phase(offset), heading(angle), speed(velocity), fleeing(scared)
		{
		}
	};

	std::vector<Animal> animals;
	Point animalHomes[] = {{18, 23},
	                       {30, 21},
	                       {40, 36},
	                       {59, 56},
	                       {79, 37},
	                       {92, 67},
	                       {116, 43},
	                       {128, 54},
	                       {134, 91},
	                       {112, 112},
	                       {62, 111},
	                       {35, 94},
	                       {81, 102},
	                       {143, 116},
	                       {99, 23}};
	Actor& runeActor = relicActors.AddChild("Rune", {21, 11});
	Actor& fragmentActor = relicActors.AddChild("Fragment", {34, 13});
	Actor& shrineActor = relicActors.AddChild("Shrine", {43, 24});
	const Point& rune = runeActor.Position();
	const Point& fragment = fragmentActor.Position();
	const Point& shrine = shrineActor.Position();
	std::vector<Actor*> ruinActors;
	Actor* lakeActor = nullptr;
	Actor* dungeonGate = nullptr;
	Actor* marketStall = nullptr;
	constexpr int MarketInteraction = PersonCount + 4;
	WorldTravel::ReturnTrail forestTrail;
	std::wstring travelNotice;
	float travelNoticeTime = 0;

	float Distance(Point a, Point b)
	{
		return std::hypot(a.x - b.x, a.y - b.y);
	}

	float SegmentDistance(Point p, Point a, Point b)
	{
		float x = b.x - a.x, y = b.y - a.y;
		float t = (p.x - a.x) * x + (p.y - a.y) * y;
		t = std::max(0.f, std::min(1.f, t / (x * x + y * y)));
		return Distance(p, {a.x + t * x, a.y + t * y});
	}

	bool OnPath(Point p)
	{
		if (SegmentDistance(p, VillagePoint({40, 55}), WorldTravel::VillageGate) < 2)
			return true;
		for (int i = 1; i < 8; ++i)
			if (SegmentDistance(p, route[i - 1], route[i]) < 2.0f)
				return true;

		for (int i = 1; i < 6; ++i)
			if (SegmentDistance(p, outerRoute[i - 1], outerRoute[i]) < 1.7f)
				return true;

		for (int i = 1; i < 3; ++i)
			if (SegmentDistance(p, ridgeRoute[i - 1], ridgeRoute[i]) < 1.7f)
				return true;
		for (int i = 1; i < 6; ++i)
			if (SegmentDistance(p, frontierRoute[i - 1], frontierRoute[i]) < 2.5f)
				return true;
		for (int i = 1; i < 4; ++i)
			if (SegmentDistance(p, northRoute[i - 1], northRoute[i]) < 2.5f)
				return true;
		return SegmentDistance(p, VillagePoint({20, 45}), VillagePoint({45, 43})) < 2.0f;
	}

	bool InLake(Point p, float margin = 0)
	{
		Point center = lakeActor ? lakeActor->WorldPosition() : VillagePoint({57, 28});
		float x = (p.x - center.x) / (12 + margin), y = (p.y - center.y) / (10 + margin);
		return x * x + y * y < 1;
	}

	Point Project(Point p, float z = 0)
	{
		return {width * .5f + (p.x - p.y - camera.x + camera.y) * 23,
		        height * .53f + (p.x + p.y - camera.x - camera.y) * 11.5f - z * 23};
	}

	RainVisual::Surface VillageRainSurface(Point point)
	{
		for (const auto& house : houses)
		{
			const float across = std::abs(point.x - house.p.x) / (house.w * .6f);
			if (across < 1.f && std::abs(point.y - house.p.y) < house.d * .6f)
				return {4.2f - 1.5f * across, false};
		}
		return {0, InLake(point)};
	}

	Color Shade(Color c, float factor)
	{
		return {c.r * factor, c.g * factor, c.b * factor, c.a};
	}

	void GroundQuad(float x,
	                float y,
	                float w,
	                float d,
	                Color c,
	                float z = 0,
	                Material material = Material::Plain)
	{
		renderer->Polygon({Project({x, y}, z),
		                   Project({x + w, y}, z),
		                   Project({x + w, y + d}, z),
		                   Project({x, y + d}, z)},
		                  c,
		                  material);
	}

	float ShorelineScale(float angle)
	{
		return 1.f + .034f * std::sin(angle * 3.f + .8f) + .025f * std::cos(angle * 5.f - .5f) +
		       .015f * std::sin(angle * 8.f);
	}

	void GroundEllipse(Point p,
	                   float rx,
	                   float ry,
	                   Color c,
	                   float z = 0,
	                   Material material = Material::Plain,
	                   bool shoreline = false)
	{
		std::vector<Point> points;
		std::vector<Point> uv;
		int segments = shoreline ? 96 : 64;
		points.reserve(segments);
		if (material == Material::Water || material == Material::Trail)
			uv.reserve(segments);

		for (int i = 0; i < segments; ++i)
		{
			float a = i * 2 * Pi / segments;
			float radius = shoreline ? ShorelineScale(a) : 1.f;
			points.push_back(
			    Project({p.x + rx * radius * std::cos(a), p.y + ry * radius * std::sin(a)}, z));
			if (material == Material::Water || material == Material::Trail)
				uv.push_back({std::cos(a), std::sin(a)});
		}
		renderer->Polygon(points, c, material, uv);
	}

	void Box(Point p, float w, float d, float h, Color c, Material material = Material::Plain)
	{
		Point a = {p.x - w / 2, p.y - d / 2}, b = {p.x + w / 2, p.y - d / 2},
		      e = {p.x + w / 2, p.y + d / 2}, f = {p.x - w / 2, p.y + d / 2};
		renderer->Polygon({Project(b), Project(e), Project(e, h), Project(b, h)},
		                  Shade(c, .65f),
		                  material,
		                  {{0, 0}, {d, 0}, {d, h}, {0, h}});
		renderer->Polygon({Project(e), Project(f), Project(f, h), Project(e, h)},
		                  Shade(c, .84f),
		                  material,
		                  {{0, 0}, {w, 0}, {w, h}, {0, h}});
		renderer->Polygon({Project(a, h), Project(b, h), Project(e, h), Project(f, h)},
		                  c,
		                  material,
		                  {{0, 0}, {w, 0}, {w, d}, {0, d}});
	}

	void Stroke(Point a, Point b, float width, Color color)
	{
		float length = std::hypot(b.x - a.x, b.y - a.y);

		if (length < .001f)
			return;
		Point n = {-(b.y - a.y) * width / (2 * length), (b.x - a.x) * width / (2 * length)};
		renderer->Polygon({{a.x + n.x, a.y + n.y},
		                   {b.x + n.x, b.y + n.y},
		                   {b.x - n.x, b.y - n.y},
		                   {a.x - n.x, a.y - n.y}},
		                  color);
	}

	void Talk(const wchar_t* name,
	          std::initializer_list<std::wstring> pages,
	          std::function<void()> done = {})
	{
		speaker = name;
		dialogue = pages;
		page = 0;
		afterDialogue = done;
		ClearGameplayInput();
	}

	void EnterRegion(FirstLevel::Region region,
	                 FirstLevel::Region from = FirstLevel::Region::Village)
	{
		uint32_t& seed = regionSeeds[static_cast<size_t>(region)];
		if (seed == 0)
			seed =
			    std::max(1u, static_cast<uint32_t>(FrameClock::now().time_since_epoch().count()));
		firstLevel.Begin(seed, false, region, from);
		questJournal.RecordTravel(from, region);
		inFirstLevel = true;
		walking = false;
		ClearGameplayInput();
		lastFrame = FrameClock::now();
	}

	Point Target()
	{
		switch (stage)
		{
		case Elder:
		case Return:
			return people[0].p;
		case Scout:
			return people[1].p;
		case Rune:
			return rune;
		case Fragment:
			return fragment;
		case Fisher:
			return people[2].p;
		case Shrine:
			return shrine;
		case Complete:
			if (questJournal.NextDestination() == WorldTravel::Region::None)
				return player;
			return dungeonGate ? dungeonGate->WorldPosition() : WorldTravel::VillageGate;
		default:
			return player;
		}
	}

	const wchar_t* Objective()
	{
		return questJournal.Objective();
	}

	std::string PersonMonitorState(int index)
	{
		const Person& person = people[index];
		if (!person.actor.IsEnabled())
			return "disabled";
		if (inFirstLevel && person.routine == PersonRoutine::Contact)
			return "inactive_area";
		if (paused)
			return "paused";
		if (!inFirstLevel && !dialogue.empty() && speaker == person.name)
			return "talking";
		if (questJournal.IsOpen() || (inFirstLevel && firstLevel.IsSimulationPaused()) ||
		    (!inFirstLevel && (choosing || showMap ||
		                       (!dialogue.empty() && person.routine == PersonRoutine::Contact))))
			return "waiting";
		if (person.routine == PersonRoutine::Contact)
			return "standing";
		switch (person.action)
		{
		case PersonAction::Chat:
			return "socializing";
		case PersonAction::Delivery:
			return "delivering";
		case PersonAction::Help:
			return "helping";
		case PersonAction::Defend:
			return "defending";
		case PersonAction::Recover:
			return "recovering";
		default:
			break;
		}
		if (person.blocked)
			return "blocked";
		if (person.moving)
			return person.phase == PersonPhase::Returning ? "returning" : "walking";
		if (person.phase == PersonPhase::AtDestination && person.routine == PersonRoutine::Work)
			return "working";
		return "idle";
	}

	MonitorSnapshot CaptureMonitorState()
	{
		MonitorSnapshot snapshot;
		snapshot.sampledAt = std::chrono::duration_cast<std::chrono::milliseconds>(
		                         std::chrono::system_clock::now().time_since_epoch())
		                         .count();
		snapshot.scene = inFirstLevel ? WorldTravel::Key(firstLevel.CurrentRegion()) : "tutorial";
		snapshot.paused =
		    paused || questJournal.IsOpen() || (inFirstLevel && firstLevel.IsSimulationPaused());
		MonitorVillage village;
		village.id = "reedmere";
		village.name = "갈대여울과 주변";
		village.population = PersonCount;
		const auto& world = firstLevel.World();
		const auto& market = world.market;
		const auto weather = WorldDetails::WeatherAt(WorldTravel::Region::Village, world.seconds);
		village.weather = MonitorUtf8(WorldDetails::WeatherName(weather));
		village.meals = market.meals;
		village.funds = market.funds;
		village.mealPrice = market.MealPrice();
		village.mood = market.meals <= 3 ? "보급 부족" : market.meals >= 9 ? "보급 넉넉" : "평온";
		village.rumorsImplemented = true;
		if (market.meals <= 3)
			village.rumors.push_back("장터에 남은 식사가 적습니다.");
		if (weather == WorldDetails::Weather::Rain)
			village.rumors.push_back("빗길에 보급 수레가 늦을 수 있습니다.");
		village.lakeChoice = choice == 1 ? "listen" : choice == 2 ? "close" : "";
		snapshot.villages.push_back(std::move(village));
		const char* routines[] = {
		    "퀘스트 고정 배치", "작업터 왕복", "길목 순찰", "배달 왕복", "산책"};
		snapshot.npcs.reserve(PersonCount);
		for (int i = 0; i < PersonCount; ++i)
		{
			const Person& person = people[i];
			MonitorNpc npc;
			npc.id = person.actor.Name();
			npc.name = MonitorUtf8(person.name);
			npc.villageId = "reedmere";
			npc.routine = routines[static_cast<size_t>(person.routine)];
			npc.state = PersonMonitorState(i);
			npc.lastActivity = MonitorUtf8(person.lastActivity.c_str());
			Point position = person.actor.WorldPosition();
			npc.x = position.x;
			npc.y = position.y;
			npc.facing = person.facing;
			npc.visible = person.actor.IsVisible();
			npc.enabled = person.actor.IsEnabled();
			snapshot.npcs.push_back(std::move(npc));
		}
		firstLevel.CaptureMonitorState(snapshot);
		return snapshot;
	}

	void PublishMonitorState()
	{
		static FrameClock::time_point lastPublished;
		auto now = FrameClock::now();
		if (!monitorServer.IsRunning() || now - lastPublished < std::chrono::seconds(1))
			return;
		lastPublished = now;
		monitorServer.Publish(SerializeMonitorSnapshot(CaptureMonitorState()));
	}

	int Nearby()
	{
		int result = -1;
		float best = 2.5f;

		for (int i = 0; i < PersonCount; ++i)
		{
			if (people[i].action == PersonAction::Defend)
				continue;
			float d = Distance(player, people[i].p);

			if (d < best)
			{
				best = d;
				result = i;
			}
		}
		const Point objects[] = {rune,
		                         fragment,
		                         shrine,
		                         dungeonGate ? dungeonGate->WorldPosition()
		                                     : WorldTravel::VillageGate};

		for (int i = 0; i < 4; ++i)
		{
			float d = Distance(player, objects[i]);

			if (d < best)
			{
				best = d;
				result = PersonCount + i;
			}
		}
		if (marketStall && Distance(player, marketStall->WorldPosition()) < best)
			result = MarketInteraction;
		return result;
	}

	void Interact()
	{
		int id = Nearby();

		if (id < 0)
			return;
		if (id == MarketInteraction)
		{
			marketOpen = true;
			marketNotice.clear();
			ClearGameplayInput();
			return;
		}
		if (id == PersonCount + 3)
		{
			EnterRegion(FirstLevel::Region::Passage);
			return;
		}

		if (id == 0 && stage == Elder)
			Talk(
			    L"촌장 엘린",
			    {L"갈대여울에 온 걸 환영하네. 목적지가 정해지지 않은 여행도 좋지. 길을 걷다 보면 이유는 생기니까.",
			     L"네가 여행하며 지도를 고친다고 들었네. 이 젖은 지도도 봐 주겠나? 지금의 호수에 없는 길이 그려져 있어.",
			     L"북쪽 숲지기 로안이라면 그 표식을 알지도 모르네. 숲의 표석과 호숫가를 살펴봐 주겠나?",
			     L"서두르지 않아도 돼. 주민들의 이야기도 들어 보게. WASD로 걷고, 가까이 다가가 E로 말을 걸면 되네."},
			    []
			    {
				    questJournal.CompleteStep(Elder);
			    });
		else if (id == 1 && stage == Scout)
			Talk(
			    L"숲지기 로안",
			    {L"그 지도에 새겨진 모양… 숲 안쪽 표석에서도 봤어. 오래된 길을 따라 북쪽으로 가 봐.",
			     L"동쪽 옛 교역로도 같은 돌로 쌓였어. 드워프의 교역 통로였다지만 지금은 도적들이 지름길로 써. 흔적부터 살펴봐.",
			     L"표석 옆에는 버려진 야영지도 있어. 나무 사이의 불빛을 따라가면 길을 잃지 않을 거야. M으로 지도를 볼 수도 있어."},
			    []
			    {
				    questJournal.CompleteStep(Scout);
			    });
		else if (id == PersonCount && stage == Rune)
			Talk(
			    L"오래된 표석",
			    {L"이끼 아래에 세 개의 물결과 문처럼 생긴 무늬가 있다. 정교한 홈은 자연적으로 생긴 것이 아니다.",
			     L"문 아래에 '건너온 이에게 길을, 돌아가는 이에게 표식을'이라 새겨져 있다. 작은 홈들은 동쪽 교역로를 가리킨다.",
			     L"동쪽 공터의 천 조각에도 같은 무늬가 보인다. 그곳을 살펴보자."},
			    []
			    {
				    questJournal.CompleteStep(Rune);
			    });
		else if (id == PersonCount + 1 && stage == Fragment)
			Talk(
			    L"젖은 지도 조각",
			    {L"버려진 야영지에서 지도의 나머지 조각을 찾았다. 선을 맞추자 길은 호수 한가운데까지 이어진다.",
			     L"뒷면에는 '교역로 건너 솔바람 분지, 세 갈래 길'과 수정 가루가 묻어 있다. 누군가는 이 길을 실제로 걸었다.",
			     L"이곳에 온 사람은 보물을 찾았던 걸까, 누군가를 만나려 했던 걸까? 남쪽 호숫가의 어부에게 물어보자."},
			    []
			    {
				    questJournal.CompleteStep(Fragment);
			    });
		else if (id == 2 && stage == Fisher)
			Talk(
			    L"어부 미라",
			    {L"나도 그 꿈을 꿨어. 낯선 해안에 서 있는데 누군가 내 말을 기다리고 있었지. 무섭지만 외로운 느낌이었어.",
			     L"서쪽 돌 제단의 종이 바람 없이 울릴 때가 있어. 소리를 되돌려 주면 뭔가 일어날지도 몰라.",
			     L"응답할지, 종을 잠재울지는 네가 정해. 우린 아직 저 존재가 누군지 모르니까. 네 선택을 마을에도 알려 줘."},
			    []
			    {
				    questJournal.CompleteStep(Fisher);
			    });
		else if (id == PersonCount + 2 && stage == Shrine)
			Talk(
			    L"호숫가의 제단",
			    {L"물속에서 별빛 같은 점들이 모인다. 소리는 말이 아니라 질문처럼 느껴진다. '거기… 누가 있니?'",
			     L"제단에는 작은 종과 종을 감쌀 천이 놓여 있다. 응답하면 연결이 열리고, 감싸면 지금의 고요를 지킬 수 있을 듯하다.",
			     L"정답은 아직 모른다. 다만 이곳에서의 선택은 호수와 마을에 흔적을 남길 것이다."},
			    []
			    {
				    choosing = true;
			    });
		else if (id == 0 && stage == Return)
			Talk(
			    L"촌장 엘린",
			    {choice == 1
			         ? L"호수에 불빛이 돌아왔군. 미라도 꿈속의 소리가 한결 가까워졌다고 하더군. 네가 문을 두드린 모양이야."
			         : L"호수가 조용해졌군. 미라는 오늘 오랜만에 푹 잘 수 있을 것 같다고 하더군. 네가 잠시 거리를 두기로 했구나.",
			     L"우리가 아는 전설과 실제 모습은 다를 수 있겠지. 네가 본 것과 선택한 일은 이 마을이 기억하겠네.",
			     L"지도는 가지고 가게. 동쪽 옛 교역로를 지나면 솔바람 분지야. 도적을 조심하고, 돌에 새긴 다음 이정표를 찾아보게."},
			    []
			    {
				    questJournal.CompleteStep(Return);
				    completedAt = elapsed;
			    });
		else if (id == 0)
			Talk(
			    people[id].name,
			    {choice
			         ? L"네가 호수에 내린 선택을 이웃들과 나누고 있네. 옛 교역로의 길은 어느 선택을 했든 열려 있으니 여행은 계속해도 좋네."
			         : L"숲길은 마을 북쪽에 있네. 지도에 표시된 길을 따라가 보게. 서두를 필요는 없어."});
		else if (id == 1)
			Talk(
			    people[id].name,
			    {L"표석과 교역로의 표식을 기억해. 깊은 숲에서 같은 나무만 보이면 길을 잃은 거야. 헤매다 아는 길로 돌아오기도 하지."});
		else if (id == 2)
			Talk(
			    people[id].name,
			    {choice == 1 ? L"불빛이 내 노를 따라오네. 저쪽에서도 우리를 궁금해하는 걸까?"
			     : choice == 2
			         ? L"오늘은 물결 소리만 들려. 당분간은 이 고요를 즐기고 싶어."
			         : L"호수 한가운데에 길이 있었다는 옛이야기를 들어 봤니? 숲에서 내려온 돌들이 물속에도 있대."});
		else if (id == 3)
			Talk(
			    people[id].name,
			    {L"여행자는 돌아올 힘도 남겨 두어야 해. 이 세계에서 회복과 부활에는 대가가 따르니까.",
			     L"교역길에서는 I로 가방을 열고 동전을 써서 치료할 수 있어. 쓰러졌다면 대가를 치르고 가까운 야영지로 돌아오게 돼."});
		else if (id == 4)
			Talk(
			    people[id].name,
			    {L"저 표석을 쪼갠 도구는 여기 것과 달라. 드워프의 솜씨라고들 하지만, 나는 아직 그들을 만나 본 적 없어."});
		else if (id == 5)
			Talk(
			    people[id].name,
			    {L"고원에서는 용 그림자를 봤다는 이야기도 들려. 어디까지 믿어야 할까? 언젠가 직접 가 보고 싶네."});
		else if (id == 6)
			Talk(people[id].name,
			     {L"새벽에 구운 빵 냄새가 숲까지 닿는다던데. 길을 잃으면 냄새를 따라 돌아오렴."});
		else if (id == 7)
			Talk(
			    people[id].name,
			    {choice == 1 ? L"봤어? 호수에 별이 내려왔어! 네가 불렀다며?"
			     : choice == 2
			         ? L"호수가 잠든 것 같아. 오늘은 꿈속에서 누가 부르지 않을까?"
			         : L"호수에서 돌이 노래하는 걸 들었어. 어른들은 개구리라는데, 개구리가 내 이름도 알까?"});
		else if (id == 8)
			Talk(
			    people[id].name,
			    {L"난 솔바람 분지를 지나 산맥으로 갈 거야. 옛 교역로는 마을과 분지를 잇는 길이지. 너도 통로 안의 두 출구를 잘 살펴봐."});
		else if (id >= 18 && id < PersonCount)
		{
			const wchar_t* lines[] = {
			    L"옛 교역로의 도적은 교역길을 장악하려는 자들이야. 통로 반대편은 솔바람 분지로 이어져.",
			    L"일손을 놓고 잠시 주변을 둘러보는 중이야.",
			    L"숲의 빈터를 벗어나면 길이 자꾸 꼬여. 표석을 따라가야 다른 지역으로 넘어갈 수 있어.",
			    L"교역로의 사제들은 수정의 목소리를 좇다 도적과 손잡았어. 마을의 순례자와는 달라. 그들의 치유 주문을 조심해."};
			Talk(people[id].name, {lines[(id - 18) % 4]});
		}
		else if (id >= 9 && id < 18)
		{
			const wchar_t* stories[] = {
			    L"여행용 망토를 짜고 있어. 오래된 돌길에서도 신발과 옷은 닳기 마련이지.",
			    L"마을 집들은 돌 기초 위에 참나무 골조를 세워 지었어. 숲의 목재도 함부로 쓰지 않아.",
			    L"호수 진흙으로 빚은 그릇에는 가끔 이상한 무늬가 떠올라. 물 아래에 무엇이 있는 걸까?",
			    L"동쪽 길이 다시 열렸어. 숲의 짐승은 먼저 거리를 두면 대개 제 갈 길로 가더군.",
			    L"동쪽 초원에는 사슴과 토끼가 많아. 가까이 달려들면 놀라서 숨으니 천천히 지켜봐.",
			    L"이 밭 너머로 순례자의 쉼터가 있어. 마을에서 오는 오래된 길을 따라가면 돼.",
			    L"여정은 멀리 가는 것만으로 깊어지지 않지. 오늘 본 것에 어떤 답을 했는지가 남는 법이야.",
			    L"모닥불은 자리를 떠나기 전에 돌봐야 해. 동쪽 폐허에는 멧돼지들이 드나들어.",
			    L"여기서 서쪽을 보면 거울 호수가 보여. 숲의 짐승들도 그 물빛에 반응하는 걸까?"};
			Talk(people[id].name, {stories[id - 9]});
		}
		else
			Talk(L"조사",
			     {L"낯선 표식이 남아 있다. 먼저 사람들에게 이야기를 듣고 단서를 연결해 보자."});
	}

	void MakeChoice(int value)
	{
		if (!questJournal.ChooseLake(value))
			return;
		choosing = false;
		Talk(
		    L"세계에 남긴 흔적",
		    {value == 1
		         ? L"종을 울렸다. 물 아래에서 불빛이 피어나고, 먼 곳의 소리가 한 번 더 응답한다. 호수와의 연결이 열렸다."
		         : L"종을 천으로 감쌌다. 물 위의 빛이 천천히 가라앉는다. 호수와의 연결을 잠재웠다.",
		     L"마을로 돌아가 촌장 엘린에게 발견과 선택을 전하자."});
	}

	bool CanWalk(Point p)
	{
		if (p.x < 2 || p.y < 2 || p.x > MapWidth - 2 || p.y > MapHeight - 2 || InLake(p, .5f))
			return false;

		for (const auto& h : houses)
			if (std::abs(p.x - h.p.x) < h.w / 2 + .4f && std::abs(p.y - h.p.y) < h.d / 2 + .4f)
				return false;

		if (treeCollision.Blocks(p))
			return false;

		for (Actor* ruin : ruinActors)
			if (Distance(p, ruin->WorldPosition()) < .85f)
				return false;
		return true;
	}

	void CompactVillageLayout()
	{
		static bool compacted = false;
		if (compacted)
			return;
		auto remap = [](auto& points)
		{
			for (Point& point : points)
				point = VillagePoint(point);
		};
		remap(route);
		remap(outerRoute);
		remap(ridgeRoute);
		remap(frontierRoute);
		remap(northRoute);
		remap(ruins);
		remap(fires);
		remap(animalHomes);
		for (int i = 0; i < HouseCount; ++i)
		{
			Point position = VillagePoint(houses[i].p);
			bool overlap = true;
			while (overlap)
			{
				overlap = false;
				for (int j = 0; j < i; ++j)
					if (std::abs(position.x - houses[j].p.x) <
					        (houses[i].w + houses[j].w) * .5f + .8f &&
					    std::abs(position.y - houses[j].p.y) <
					        (houses[i].d + houses[j].d) * .5f + .8f)
					{
						position.x += std::max(houses[i].w, houses[j].w) + 1;
						overlap = true;
						break;
					}
			}
			houses[i].actor.SetWorldPosition(position);
		}
		for (Actor* relic : {&runeActor, &fragmentActor, &shrineActor})
			relic->SetWorldPosition(VillagePoint(relic->WorldPosition()));
		for (int i = 0; i < PersonCount; ++i)
		{
			Point home = VillagePoint(people[i].home);
			bool placed = false;
			for (int ring = 0; ring <= 16 && !placed; ++ring)
				for (int x = -ring; x <= ring && !placed; ++x)
					for (int y = -ring; y <= ring; ++y)
					{
						if (std::max(std::abs(x), std::abs(y)) != ring)
							continue;
						Point candidate = {home.x + x * .5f, home.y + y * .5f};
						if (!CanWalk(candidate))
							continue;
						bool clear = true;
						for (Point ruin : ruins)
							clear = clear && Distance(candidate, ruin) >= 1.4f;
						for (int j = 0; j < i; ++j)
							clear = clear && Distance(candidate, people[j].home) >= 1.5f;
						if (!clear)
							continue;
						home = candidate;
						placed = true;
						break;
					}
			people[i].home = home;
			people[i].actor.SetWorldPosition(home);
		}
		compacted = true;
	}

	bool PersonPathClear(Point from, Point to)
	{
		const int samples = std::max(1, static_cast<int>(std::ceil(Distance(from, to) * 5.f)));
		for (int i = 0; i <= samples; ++i)
		{
			const float t = static_cast<float>(i) / samples;
			if (!CanWalk({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t}))
				return false;
		}
		return true;
	}

	void BuildPersonPaths()
	{
		constexpr int CellCount = MapWidth * MapHeight;
		const auto center = [](int cell)
		{
			return Point{static_cast<float>(cell % MapWidth), static_cast<float>(cell / MapWidth)};
		};
		const int jumps[] = {-1, 1, -MapWidth, MapWidth};
		std::vector<std::array<int, 4>> links(CellCount, {-1, -1, -1, -1});
		for (int cell = 0; cell < CellCount; ++cell)
			for (int dir : {1, 3})
			{
				const int next = cell + jumps[dir];
				if (next >= CellCount || (dir == 1 && next % MapWidth == 0) ||
				    !PersonPathClear(center(cell), center(next)))
					continue;
				links[cell][dir] = next;
				links[next][dir - 1] = cell;
			}

		std::vector<int> parent(CellCount);
		std::vector<int> frontier;
		frontier.reserve(CellCount);
		for (auto& person : people)
			person.path.clear();
		for (auto& person : people)
		{
			if (person.routine == PersonRoutine::Contact)
				continue;
			const int homeX = static_cast<int>(std::round(person.home.x));
			const int homeY = static_cast<int>(std::round(person.home.y));
			int start = -1;
			float closestHome = 3.f;
			for (int y = homeY - 2; y <= homeY + 2; ++y)
				for (int x = homeX - 2; x <= homeX + 2; ++x)
				{
					if (x < 0 || x >= MapWidth || y < 0 || y >= MapHeight)
						continue;
					const int cell = y * MapWidth + x;
					const float distance = Distance(person.home, center(cell));
					if (distance < closestHome && PersonPathClear(person.home, center(cell)))
					{
						start = cell;
						closestHome = distance;
					}
				}
			if (start < 0)
				continue;

			const Point requested = VillagePoint(person.destination);
			int best = -1;
			float bestDistance = static_cast<float>(MapWidth + MapHeight);
			std::fill(parent.begin(), parent.end(), -1);
			parent[start] = start;
			frontier.clear();
			frontier.push_back(start);
			for (size_t head = 0; head < frontier.size(); ++head)
			{
				const int cell = frontier[head];
				const Point p = center(cell);
				const float distance = Distance(p, requested);
				if (distance < bestDistance && Distance(p, person.home) >= 4.f &&
				    Distance(p, WorldTravel::VillageGate) > 1.6f &&
				    Distance(p, people[0].home) > 1.6f && Distance(p, people[1].home) > 1.6f &&
				    Distance(p, people[2].home) > 1.6f && Distance(p, rune) > 1.6f &&
				    Distance(p, fragment) > 1.6f && Distance(p, shrine) > 1.6f &&
				    std::none_of(std::begin(people),
				                 std::end(people),
				                 [p](const Person& resident)
				                 {
					                 return !resident.path.empty() &&
					                        Distance(p, resident.path.back()) < 1.2f;
				                 }))
				{
					best = cell;
					bestDistance = distance;
				}
				for (int next : links[cell])
					if (next >= 0 && parent[next] < 0)
					{
						parent[next] = cell;
						frontier.push_back(next);
					}
			}
			if (best < 0)
				continue;

			for (int cell = best; cell != start; cell = parent[cell])
				person.path.push_back(center(cell));
			if (closestHome > .01f)
				person.path.push_back(center(start));
			person.path.push_back(person.home);
			std::reverse(person.path.begin(), person.path.end());
		}
	}

	int PersonFacing(Point from, Point target)
	{
		const float x = target.x - from.x, y = target.y - from.y;
		return std::abs(x - y) > std::abs(x + y) ? (x > y ? 0 : 2) : (x + y > 0 ? 1 : 3);
	}

	void UpdatePerson(int index, float dt)
	{
		Person& person = people[index];
		person.moving = person.blocked = false;
		if (person.path.size() < 2 || person.action != PersonAction::None || paused ||
		    questJournal.IsOpen() ||
		    (!inFirstLevel &&
		     (choosing || showMap || (!dialogue.empty() && speaker == person.name))))
			return;

		if (person.phase == PersonPhase::Rest || person.phase == PersonPhase::AtDestination)
		{
			person.timer -= dt;
			if (person.timer > 0)
				return;
			if (person.phase == PersonPhase::Rest)
			{
				if (person.routine == PersonRoutine::Delivery)
					person.supplies = 1;
				person.phase = PersonPhase::Outbound;
				person.waypoint = 1;
			}
			else
			{
				if (person.routine == PersonRoutine::Work && person.supplies > 0)
				{
					--person.supplies;
					firstLevel.World().market.Restock();
				}
				person.phase = PersonPhase::Returning;
				person.waypoint = person.path.size() - 2;
			}
		}

		const bool outbound = person.phase == PersonPhase::Outbound;
		const size_t end = outbound ? person.path.size() - 1 : 0;
		Point target = person.path[person.waypoint];
		float distance = Distance(person.p, target);

		if (distance < .08f)
		{
			if (person.waypoint == end)
			{
				person.phase = outbound ? PersonPhase::AtDestination : PersonPhase::Rest;
				person.timer = outbound && person.routine != PersonRoutine::Walk ? 5.f : 2.f;
				return;
			}
			person.waypoint = outbound ? person.waypoint + 1 : person.waypoint - 1;
			target = person.path[person.waypoint];
			distance = Distance(person.p, target);
		}

		if (!inFirstLevel && person.waypoint != end && distance < 1.65f &&
		    Distance(target, player) < 1.15f)
		{
			const size_t nextWaypoint = outbound ? person.waypoint + 1 : person.waypoint - 1;
			if (PersonPathClear(person.p, person.path[nextWaypoint]))
			{
				person.waypoint = nextWaypoint;
				target = person.path[nextWaypoint];
				distance = Distance(person.p, target);
			}
		}

		const float speed = person.routine == PersonRoutine::Delivery ? 1.55f
		                    : person.routine == PersonRoutine::Patrol ? 1.25f
		                                                              : .95f;
		const float step = std::min(distance, speed * dt);
		const float angle = std::atan2(target.y - person.p.y, target.x - person.p.x);
		const float playerDistance = inFirstLevel ? 2.f : Distance(person.p, player);
		for (float turn : {0.f, .9f, -.9f, 1.6f, -1.6f})
		{
			const Point delta = {std::cos(angle + turn) * step, std::sin(angle + turn) * step};
			const Point next = {person.p.x + delta.x, person.p.y + delta.y};
			if (!CanWalk(next) ||
			    (!inFirstLevel && Distance(next, player) < std::min(1.15f, playerDistance)))
				continue;
			person.p = next;
			person.moving = true;
			person.facing = PersonFacing({}, delta);
			return;
		}
		person.blocked = true;
	}

	void StartResidentMeeting(Person& first, Person& second, PersonAction action)
	{
		first.action = second.action = action;
		first.actionTime = second.actionTime = action == PersonAction::Chat ? 2.2f : 2.8f;
		first.socialCooldown = second.socialCooldown = 15.f;
		first.moving = second.moving = false;
		first.meetingLead = true;
		second.meetingLead = false;
		first.facing = PersonFacing(first.p, second.p);
		second.facing = PersonFacing(second.p, first.p);
		if (action == PersonAction::Delivery)
		{
			Person& courier = first.routine == PersonRoutine::Delivery ? first : second;
			Person& worker = first.routine == PersonRoutine::Work ? first : second;
			--courier.supplies;
			++worker.supplies;
			courier.lastActivity = std::wstring(worker.name) + L"에게 물품 전달";
			worker.lastActivity = std::wstring(courier.name) + L"에게서 물품 받음";
		}
		else if (action == PersonAction::Help)
		{
			first.timer = std::min(first.timer, 1.5f);
			second.timer = std::min(second.timer, 1.5f);
			first.lastActivity = std::wstring(second.name) + L"와 함께 작업";
			second.lastActivity = std::wstring(first.name) + L"와 함께 작업";
		}
		else
		{
			first.lastActivity = std::wstring(second.name) + L"와 인사";
			second.lastActivity = std::wstring(first.name) + L"와 인사";
		}
	}

	bool AvailableResident(const Person& person)
	{
		return person.routine != PersonRoutine::Contact && person.actor.IsEnabled() &&
		       person.action == PersonAction::None && person.socialCooldown <= 0.f &&
		       (person.phase == PersonPhase::Rest || person.phase == PersonPhase::AtDestination) &&
		       (inFirstLevel || dialogue.empty() || speaker != person.name);
	}

	void FindResidentMeeting()
	{
		int priority = 0, first = 0, second = 0;
		for (int i = 0; i < PersonCount; ++i)
		{
			const Person& a = people[i];
			if (!AvailableResident(a))
				continue;
			for (int j = i + 1; j < PersonCount; ++j)
			{
				const Person& b = people[j];
				if (!AvailableResident(b))
					continue;
				const bool atWork =
				    a.phase == PersonPhase::AtDestination && b.phase == PersonPhase::AtDestination;
				const bool delivery =
				    atWork && ((a.routine == PersonRoutine::Delivery && a.supplies > 0 &&
				                b.routine == PersonRoutine::Work && b.supplies < 3) ||
				               (b.routine == PersonRoutine::Delivery && b.supplies > 0 &&
				                a.routine == PersonRoutine::Work && a.supplies < 3));
				const bool helping =
				    atWork && a.routine == PersonRoutine::Work && b.routine == PersonRoutine::Work;
				const int rank = delivery ? 3 : helping ? 2 : 1;
				if (rank > priority && Distance(a.p, b.p) <= 2.6f && PersonPathClear(a.p, b.p))
				{
					priority = rank;
					first = i;
					second = j;
				}
			}
		}
		if (priority > 0)
		{
			const PersonAction actions[] = {
			    PersonAction::None, PersonAction::Chat, PersonAction::Help, PersonAction::Delivery};
			StartResidentMeeting(people[first], people[second], actions[priority]);
		}
	}

	void FinishPatrolFight(PatrolFight& fight)
	{
		Person& guard = people[fight.guard];
		guard.action = PersonAction::Recover;
		guard.actionTime = 2.5f;
		guard.meetingLead = false;
		guard.socialCooldown = 7.f;
		guard.timer = 0.f;
		guard.lastActivity =
		    fight.wolfHp <= 0.f ? L"늑대를 몰아내고 경계 정비" : L"교전을 멈추고 초소로 복귀";
		fight.wolf->SetVisible(false);
		fight.delay = 32.f;
	}

	void UpdatePatrolFight(PatrolFight& fight, float dt)
	{
		if (!fight.wolf)
			return;
		Person& guard = people[fight.guard];
		if (guard.action != PersonAction::Defend)
		{
			fight.delay = std::max(0.f, fight.delay - dt);
			if (fight.delay > 0.f || guard.action != PersonAction::None ||
			    guard.phase != PersonPhase::AtDestination || !guard.actor.IsEnabled() ||
			    (!inFirstLevel && !dialogue.empty() && speaker == guard.name))
				return;
			guard.action = PersonAction::Defend;
			guard.meetingLead = false;
			guard.lastActivity = L"순찰 길목에 나타난 늑대와 교전";
			fight.guardHp = PatrolGuardHealth;
			fight.wolfHp = PatrolWolfHealth;
			fight.guardAttack = .45f;
			fight.wolfAttack = .65f;
			fight.guardFlash = fight.wolfFlash = 0.f;
			fight.wolf->SetWorldPosition(fight.approach);
			fight.wolf->SetVisible(true);
		}

		const Point wolf = fight.wolf->WorldPosition();
		const float distance = Distance(wolf, guard.p);
		guard.facing = PersonFacing(guard.p, wolf);
		fight.guardFlash = std::max(0.f, fight.guardFlash - dt);
		fight.wolfFlash = std::max(0.f, fight.wolfFlash - dt);
		if (distance > 1.25f)
		{
			const float step = std::min(2.8f * dt, distance - 1.25f) / distance;
			const Point next = {wolf.x + (guard.p.x - wolf.x) * step,
			                    wolf.y + (guard.p.y - wolf.y) * step};
			if (!CanWalk(next))
			{
				FinishPatrolFight(fight);
				return;
			}
			fight.wolf->SetWorldPosition(next);
		}
		if (distance <= 1.8f && (fight.guardAttack -= dt) <= 0.f)
		{
			fight.wolfHp = std::max(0.f, fight.wolfHp - 7.f);
			fight.wolfFlash = .20f;
			fight.guardAttack = .84f;
		}
		if (distance <= 1.38f && fight.wolfHp > 0.f && (fight.wolfAttack -= dt) <= 0.f)
		{
			fight.guardHp = std::max(0.f, fight.guardHp - 5.f);
			fight.guardFlash = .18f;
			fight.wolfAttack = .70f;
		}
		if (fight.guardHp <= 0.f || fight.wolfHp <= 0.f)
			FinishPatrolFight(fight);
	}

	void UpdateVillageLife(float dt)
	{
		if (paused || questJournal.IsOpen() || (!inFirstLevel && (choosing || showMap)))
			return;
		for (auto& person : people)
		{
			person.socialCooldown = std::max(0.f, person.socialCooldown - dt);
			if (person.actionTime > 0.f && (person.actionTime -= dt) <= 0.f)
				person.action = PersonAction::None;
		}
		for (auto& fight : patrolFights)
			UpdatePatrolFight(fight, dt);
		if ((socialCheckDelay -= dt) <= 0.f)
		{
			socialCheckDelay = .45f;
			FindResidentMeeting();
		}
	}

	void UpdateAnimal(Animal& a, float dt)
	{
		Point desired = {a.home.x + std::cos(elapsed * .17f + a.phase) * 5,
		                 a.home.y + std::sin(elapsed * .13f + a.phase) * 4};
		a.fleeing = Distance(a.p, player) < (a.kind == 1 ? 5.f : 7.f);

		if (a.fleeing)
			desired = {a.p.x + (a.p.x - player.x) * 3, a.p.y + (a.p.y - player.y) * 3};

		if (Distance(a.p, a.home) > 15)
			desired = a.home;
		float angle = std::atan2(desired.y - a.p.y, desired.x - a.p.x);
		float speed = a.fleeing ? 4.3f : 1.0f;

		if (!a.fleeing && std::sin(elapsed * .7f + a.phase) > .45f)
			speed = 0;
		a.speed = 0;

		if (speed == 0)
			return;

		// Try alternate headings instead of walking through trunks or into the lake.
		const float turns[] = {0, .65f, -.65f, 1.3f, -1.3f, 2.1f, -2.1f};

		for (float turn : turns)
		{
			float heading = angle + turn;
			Point step = {std::cos(heading) * speed * dt, std::sin(heading) * speed * dt};
			Point next = {a.p.x + step.x, a.p.y + step.y};

			if (CanWalk(next) && Distance(next, player) > .8f)
			{
				a.p = next;
				a.heading = heading;
				a.speed = speed;
				break;
			}
		}
	}

	bool Visible(Point p, float margin = 180)
	{
		Point s = Project(p);
		return s.x > -margin && s.x < width + margin && s.y > -margin && s.y < height + margin;
	}

	void RebuildTreeSpatialData()
	{
		bool changed = treeSpatialPositions.size() != trees.size();
		if (changed)
			treeSpatialPositions.resize(trees.size(), {0, 0});
		for (size_t i = 0; i < trees.size(); ++i)
		{
			Point position = trees[i].actor.WorldPosition();
			Point& cached = treeSpatialPositions[i];
			changed = changed || position.x != cached.x || position.y != cached.y;
			cached = position;
		}
		if (!changed)
			return;
		treeCollision.Clear();
		for (auto& bounds : treeChunkBounds)
			bounds.populated = false;
		for (size_t i = 0; i < trees.size(); ++i)
		{
			treeCollision.Add(treeSpatialPositions[i]);
			treeChunkBounds[trees[i].chunk].Add(treeSpatialPositions[i]);
		}
	}

	bool TreeChunkVisible(int index)
	{
		const auto& bounds = treeChunkBounds[index];
		if (!bounds.populated)
			return false;
		float left = width * .5f + (bounds.minimum.x - camera.x + camera.y) * 23;
		float right = width * .5f + (bounds.maximum.x - camera.x + camera.y) * 23;
		float top = height * .53f + (bounds.minimum.y - camera.x - camera.y) * 11.5f;
		float bottom = height * .53f + (bounds.maximum.y - camera.x - camera.y) * 11.5f;
		return right > -180 && left < width + 180 && bottom > -180 && top < height + 180;
	}

	bool ForestClearing(Point p)
	{
		if (InLake(p, 2) || OnPath(p) || Distance(p, VillagePoint({20, 49})) < 16 ||
		    Distance(p, shrine) < 4 || Distance(p, WorldTravel::VillageGate) < 7 ||
		    Distance(p, VillagePoint({67, 79})) < 12 || Distance(p, VillagePoint({132, 107})) < 10)
			return true;
		for (const auto& house : houses)
			if (Distance(p, house.p) < 5)
				return true;
		for (const auto& person : people)
			if (Distance(p, person.home) < 5)
				return true;
		for (Point home : animalHomes)
			if (Distance(p, home) < 2.5f)
				return true;
		for (Point fire : fires)
			if (Distance(p, fire) < 3)
				return true;
		return false;
	}

	void BuildTutorialForest()
	{
		CompactVillageLayout();
		for (int y = -WorldTravel::VisualMargin; y < MapHeight + WorldTravel::VisualMargin; y += 5)
			for (int x = -WorldTravel::VisualMargin; x < MapWidth + WorldTravel::VisualMargin;
			     x += 5)
			{
				using WorldTravel::SceneryVariation;
				const float density = SceneryVariation((x + 100) / 18, (y + 100) / 18, 0);
				if (SceneryVariation(x, y, 1) < .06f + .37f * density * density)
					continue;
				Point p = {x + 5.f * SceneryVariation(x, y, 2),
				           y + 5.f * SceneryVariation(x, y, 3)};
				if (ForestClearing(p) || treeCollision.Blocks(p))
					continue;
				const float scale = .74f + .54f * SceneryVariation(x, y, 4);
				trees.emplace_back(p, scale, SceneryVariation(x, y, 5) < .28f ? 1 : 0);
				treeCollision.Add(p);
			}
		RebuildTreeSpatialData();
	}

	void CastShadow(Point p, float radius, float objectHeight)
	{
		if (!Visible(p))
			return;

		for (int i = 3; i >= 1; --i)
		{
			float t = i / 3.f;
			Point s = Project({p.x + objectHeight * .55f * t, p.y + objectHeight * .18f * t});
			renderer->SoftEllipse(
			    s.x, s.y, radius * 25 * (1 - .18f * t), radius * 12, {.025f, .045f, .045f, .207f});
		}
		Point s = Project(p);
		renderer->SoftEllipse(s.x, s.y, radius * 20, radius * 9, {.02f, .025f, .025f, .30f});
	}

	void DrawAnimal(const Animal& a)
	{
		Point p = Project(a.p);
		float sign = std::cos(a.heading) - std::sin(a.heading) >= 0 ? 1.f : -1.f;
		float size = a.kind == 1 ? .65f : 1.f,
		      gait = a.speed > 0 ? std::sin(elapsed * (a.fleeing ? 16 : 8) + a.phase) : 0;
		float bob = a.kind == 1 ? std::abs(gait) * 4 : std::abs(gait);
		Color fur = a.kind == 0   ? Color{.59f, .40f, .23f, 1}
		            : a.kind == 1 ? Color{.66f, .61f, .48f, 1}
		                          : Color{.31f, .28f, .23f, 1};

		for (int leg = 0; leg < 4; ++leg)
		{
			float x = p.x + ((leg % 2) * 20 - 10) * size + (leg / 2) * 4;
			float move = gait * (leg % 2 == leg / 2 ? 1 : -1) * 5 * size;
			renderer->Polygon({{x, p.y - 17 * size},
			                   {x + 4 * size, p.y - 17 * size},
			                   {x + move + 3 * size, p.y},
			                   {x + move, p.y}},
			                  Shade(fur, .62f));
		}
		renderer->Ellipse(p.x, p.y - 21 * size - bob, 20 * size, 11 * size, fur);
		renderer->Ellipse(p.x - 4, p.y - 25 * size - bob, 12 * size, 6 * size, Shade(fur, 1.17f));
		float hx = p.x + sign * 20 * size, hy = p.y - (a.kind == 0 ? 38 : 26) * size - bob;
		renderer->Polygon({{p.x + sign * 10 * size, p.y - 18 * size},
		                   {hx + sign * 5 * size, hy},
		                   {hx - sign * 6 * size, hy - 4},
		                   {p.x + sign * 5 * size, p.y - 28 * size}},
		                  fur);
		renderer->Ellipse(hx, hy, 9 * size, 7 * size, fur);
		renderer->Ellipse(
		    hx + sign * 7 * size, hy + 2 * size, 4 * size, 3 * size, Shade(fur, .63f));
		renderer->Ellipse(hx + sign * 3 * size, hy - 2 * size, 1.5f, 1.5f, {.05f, .055f, .04f, 1});

		if (a.kind == 0)
		{
			for (int i = 0; i < 2; ++i)
			{
				float x = hx - 4 + i * 7;
				renderer->Polygon(
				    {{x, hy - 5}, {x - 3, hy - 22}, {x - 1, hy - 22}, {x + 2, hy - 5}}, Cream);
				renderer->Polygon(
				    {{x - 1, hy - 14}, {x - 7, hy - 20}, {x - 6, hy - 16}, {x, hy - 11}}, Cream);
			}
		}
		else if (a.kind == 1)
		{
			renderer->Ellipse(hx - 3, hy - 11, 3, 10, fur);
			renderer->Ellipse(hx + 3, hy - 12, 3, 11, fur);
			renderer->Ellipse(p.x - sign * 18 * size, p.y - 20 * size, 5, 5, Cream);
		}
		else
		{
			renderer->Polygon(
			    {{hx + sign * 6, hy + 4}, {hx + sign * 12, hy - 3}, {hx + sign * 10, hy + 7}},
			    Cream);
			renderer->Polygon({{p.x - 13, p.y - 30}, {p.x - 8, p.y - 36}, {p.x + 12, p.y - 30}},
			                  Shade(fur, .7f));
		}
	}

	void DrawSmoke(Point base, float radius, float height, Color color)
	{
		renderer->Polygon({{base.x - radius, base.y},
		                   {base.x + radius, base.y},
		                   {base.x + radius * 1.8f, base.y - height},
		                   {base.x - radius * 1.4f, base.y - height}},
		                  color,
		                  Material::Smoke,
		                  {{-1, 0}, {1, 0}, {1, 1}, {-1, 1}});
	}

	void DrawFire(Point p)
	{
		Point s = Project(p);
		const float flicker = std::sin(elapsed * 6.5f + p.x) * .16f;
		renderer->SoftEllipse(s.x, s.y + 5, 72, 31, {1.20f, .48f, .15f, .26f + flicker * .20f});
		GroundEllipse(p, 1.28f, 1.f, {.22f, .20f, .16f, 1}, 0, Material::Stone);
		Box(p, 1.22f, .28f, .19f, {.28f, .17f, .10f, 1}, Material::Wood);
		Box(p, .25f, 1.02f, .29f, {.36f, .21f, .12f, 1}, Material::Wood);
		renderer->SoftEllipse(s.x, s.y - 5, 32, 14, {1.67f, .48f, .10f, .26f});
		DrawSmoke({s.x, s.y - 12}, 31, 146, {.43f, .42f, .37f, .43f});

		renderer->Polygon(
		    {{s.x - 25, s.y}, {s.x + 25, s.y}, {s.x + 25, s.y - 58}, {s.x - 25, s.y - 58}},
		    {1, 1, 1, 1},
		    Material::Flame,
		    {{-1, 0}, {1, 0}, {1, 1}, {-1, 1}});

		for (int i = 0; i < 8; ++i)
		{
			float age = std::fmod(elapsed * (.53f + .07f * (i % 3)) + i * .137f, 1.f);
			renderer->Ellipse(s.x + std::sin(i * 3.f + elapsed) * age * 20,
			                  s.y - 20 - age * 64,
			                  .85f - age * .34f,
			                  1.35f - age * .55f,
			                  {1.52f, .69f, .19f, (1 - age) * .75f});
		}
	}

	void DrawHouseGeometry(const House& h)
	{
		Color timber = {.27f, .17f, .09f, 1}, plaster = {.80f, .73f, .56f, 1};
		Box(h.p, h.w, h.d, 2.7f, plaster, Material::Plaster);
		Box(h.p, h.w + .12f, h.d + .12f, .38f, {.45f, .44f, .34f, 1}, Material::Stone);

		// Facade coordinates are in the wall plane, including doors and shutters.
		auto front = [&](float x, float z)
		{
			return Project({h.p.x + x, h.p.y + h.d * .5f}, z);
		};
		auto panel = [&](float x, float z, float w, float height, Color color, Material material)
		{
			renderer->Polygon(
			    {front(x, z), front(x + w, z), front(x + w, z + height), front(x, z + height)},
			    color,
			    material,
			    {{0, 0}, {w, 0}, {w, height}, {0, height}});
		};

		for (int i = -1; i <= 1; ++i)
			Stroke(front(i * h.w * .48f, .35f), front(i * h.w * .48f, 2.7f), 4, timber);

		for (float z : {.48f, 2.5f})
			Stroke(front(-h.w * .5f, z), front(h.w * .5f, z), 4, timber);
		Stroke(front(-h.w * .47f, 1.7f), front(-h.w * .28f, 2.5f), 3, timber);
		Stroke(front(h.w * .47f, 1.7f), front(h.w * .28f, 2.5f), 3, timber);

		for (int i = 0; i < 3; ++i)
		{
			Point post = {h.p.x + h.w * .5f, h.p.y + h.d * (i * .5f - .5f)};
			Stroke(Project(post, .35f), Project(post, 2.7f), 4, timber);
		}
		Stroke(Project({h.p.x + h.w * .5f, h.p.y - h.d * .5f}, 2.5f),
		       Project({h.p.x + h.w * .5f, h.p.y + h.d * .5f}, 2.5f),
		       4,
		       timber);
		panel(-.54f, .38f, 1.08f, 1.85f, timber, Material::Wood);
		panel(-.42f, .4f, .84f, 1.65f, {.40f, .27f, .13f, 1}, Material::Wood);
		Point handle = front(.27f, 1.15f);
		renderer->Ellipse(handle.x, handle.y, 2, 2, {.72f, .56f, .25f, 1});
		GroundQuad(h.p.x - .62f,
		           h.p.y + h.d * .5f,
		           1.24f,
		           .55f,
		           {.51f, .49f, .40f, 1},
		           .14f,
		           Material::Stone);

		for (int side : {-1, 1})
		{
			float x = side * (h.w * .25f + .27f) - .22f;
			panel(x - .06f, 1.1f, .56f, 1.05f, timber, Material::Wood);
			panel(x, 1.2f, .44f, .83f, {1.25f, .82f, .32f, 1}, Material::Plain);
			panel(x - .20f, 1.17f, .14f, .88f, {.33f, .39f, .25f, 1}, Material::Wood);
			panel(x + .50f, 1.17f, .14f, .88f, {.33f, .39f, .25f, 1}, Material::Wood);
			Stroke(front(x + .22f, 1.2f), front(x + .22f, 2.03f), 2, timber);
			Stroke(front(x, 1.61f), front(x + .44f, 1.61f), 2, timber);
			Stroke(front(x - .08f, 1.08f), front(x + .52f, 1.08f), 5, timber);
		}
		Point a = {h.p.x - h.w * .6f, h.p.y - h.d * .6f},
		      b = {h.p.x + h.w * .6f, h.p.y - h.d * .6f};
		Point c = {h.p.x + h.w * .6f, h.p.y + h.d * .6f},
		      d = {h.p.x - h.w * .6f, h.p.y + h.d * .6f};
		Point r1 = {h.p.x, h.p.y - h.d * .6f}, r2 = {h.p.x, h.p.y + h.d * .6f};
		float slope = std::hypot(h.w * .6f, 1.5f), length = h.d * 1.2f;
		renderer->Polygon(
		    {Project(a, 2.7f), Project(r1, 4.2f), Project(r2, 4.2f), Project(d, 2.7f)},
		    h.roof,
		    Material::Roof,
		    {{0, 0}, {0, slope}, {length, slope}, {length, 0}});
		renderer->Polygon(
		    {Project(r1, 4.2f), Project(b, 2.7f), Project(c, 2.7f), Project(r2, 4.2f)},
		    Shade(h.roof, .72f),
		    Material::Roof,
		    {{0, slope}, {0, 0}, {length, 0}, {length, slope}});
		renderer->Polygon({Project(d, 2.7f), Project(c, 2.7f), Project(r2, 4.2f)},
		                  plaster,
		                  Material::Plaster,
		                  {{0, 0}, {h.w * 1.2f, 0}, {h.w * .6f, 1.5f}});
		Stroke(Project(d, 2.7f), Project(c, 2.7f), 5, timber);
		Stroke(Project(d, 2.7f), Project(r2, 4.2f), 5, timber);
		Stroke(Project(c, 2.7f), Project(r2, 4.2f), 5, timber);
		Stroke(Project(r2, 2.7f), Project(r2, 4.2f), 3, timber);
		Stroke(Project(r1, 4.2f), Project(r2, 4.2f), 5, Shade(h.roof, 1.2f));
		Stroke(Project(b, 2.7f), Project(c, 2.7f), 5, timber);

		// Only the chimney section above the roof is visible.
		Point chimney = {h.p.x + h.w * .25f, h.p.y - h.d * .15f};
		float baseLeft = 4.2f - 1.5f * .25f / .6f,
		      baseRight = 4.2f - 1.5f * (h.w * .25f + .55f) / (h.w * .6f);
		Point ca = Project({chimney.x, chimney.y + .55f}, baseLeft),
		      cb = Project({chimney.x + .55f, chimney.y}, baseRight);
		Point cc = Project({chimney.x + .55f, chimney.y + .55f}, baseRight);
		Point ct = Project({chimney.x + .55f, chimney.y + .55f}, 4.75f);
		renderer->Polygon({cb, cc, ct, Project({chimney.x + .55f, chimney.y}, 4.75f)},
		                  {.40f, .38f, .30f, 1},
		                  Material::Stone,
		                  {{0, 0}, {.55f, 0}, {.55f, 1.1f}, {0, 1.1f}});
		renderer->Polygon({ca, cc, ct, Project({chimney.x, chimney.y + .55f}, 4.75f)},
		                  {.53f, .50f, .39f, 1},
		                  Material::Stone,
		                  {{0, 0}, {.55f, 0}, {.55f, 1.1f}, {0, 1.1f}});
		GroundQuad(chimney.x - .08f,
		           chimney.y - .08f,
		           .71f,
		           .71f,
		           {.32f, .30f, .25f, 1},
		           4.75f,
		           Material::Stone);
	}

	void DrawHouse(const House& h)
	{
		Point origin = Project(h.p);
		if (!h.model)
		{
			uint64_t key = VillageModels::Key({0, h.w, h.d, h.roof.r, h.roof.g, h.roof.b});
			h.model = villageModels.Find(key);
			if (!h.model)
			{
				VillageModels::Parts parts;
				parts[0] = renderer->CaptureModel(origin,
				                                  [&]()
				                                  {
					                                  DrawHouseGeometry(h);
				                                  });
				h.model = &villageModels.Store(key, std::move(parts));
			}
		}
		renderer->Model(origin, (*h.model)[0]);
		Point chimney = {h.p.x + h.w * .25f, h.p.y - h.d * .15f};
		Point smoke = Project({chimney.x + .27f, chimney.y + .27f}, 4.85f);
		DrawSmoke(smoke, 11, 81, {.59f, .60f, .56f, .39f});
	}

	void BuildTreeModels(const Tree& t)
	{
		uint64_t key = VillageModels::Key(
		    {1, t.modelSeed.x, t.modelSeed.y, t.size, static_cast<float>(t.kind)});
		t.models = villageModels.Find(key);
		t.cachedSize = t.size;
		t.cachedKind = t.kind;
		if (t.models)
			return;
		VillageModels::Parts parts;
		Point origin = Project(t.p);
		Color bark = {.30f, .23f, .14f, 1};
		parts[0] =
		    renderer->CaptureModel(origin,
		                           [&]()
		                           {
			                           Box(t.p, .34f, .34f, 2.5f * t.size, bark, Material::Wood);
			                           for (int i = -1; i <= 1; ++i)
				                           Stroke({origin.x, origin.y - 15 * t.size},
				                                  {origin.x + i * 9 * t.size, origin.y + 2},
				                                  3 * t.size,
				                                  bark);
			                           if (t.kind != 0)
				                           for (int i = -1; i <= 1; ++i)
					                           Stroke({origin.x, origin.y - 26 * t.size},
					                                  {origin.x + i * 24 * t.size,
					                                   origin.y - (70 - std::abs(i) * 10) * t.size},
					                                  5 * t.size,
					                                  bark);
		                           });

		if (t.kind == 0)
		{
			for (int i = 0; i < 5; ++i)
				parts[i + 1] = renderer->CaptureModel(
				    origin,
				    [&]()
				    {
					    float y = origin.y - (30 + i * 17) * t.size;
					    float w = (36 - i * 5.5f) * t.size;
					    float x = origin.x;
					    Color needles = {.105f + i * .015f, .235f + i * .023f, .16f + i * .012f, 1};
					    for (int j = -2; j <= 2; ++j)
					    {
						    float bx = x + j * w * .32f, by = y - std::abs(j) * 5 * t.size;
						    renderer->Polygon({{bx - w * .4f, by + 7 * t.size},
						                       {x, y - 43 * t.size},
						                       {bx + w * .4f, by + 4 * t.size}},
						                      needles,
						                      Material::Foliage,
						                      {{-w, 0}, {0, 43 * t.size}, {w, 0}});
					    }
					    renderer->Polygon({{x - w * .72f, y - 4 * t.size},
					                       {x, y - 43 * t.size},
					                       {x + w * .05f, y - 9 * t.size}},
					                      Shade(needles, 1.18f),
					                      Material::Foliage,
					                      {{-w, 0}, {0, 43 * t.size}, {0, 0}});
				    });
		}
		else
		{
			parts[1] = renderer->CaptureModel(
			    origin,
			    [&]()
			    {
				    std::vector<Point> outline, uv;
				    outline.reserve(16);
				    uv.reserve(16);
				    for (int i = 0; i < 13; ++i)
				    {
					    float angle = i * 2.4f + t.modelSeed.x, ring = i < 9 ? 1.f : .48f;
					    float x = origin.x + std::cos(angle) * 25 * t.size * ring;
					    float y = origin.y - 76 * t.size + std::sin(angle) * 26 * t.size * ring;
					    float radius = (17 + 3 * std::sin(i * 7.f + t.modelSeed.y)) * t.size;
					    float light = .88f - .12f * std::cos(angle) - .14f * std::sin(angle);
					    outline.clear();
					    uv.clear();
					    for (int j = 0; j < 16; ++j)
					    {
						    float a = j * 2 * Pi / 16;
						    Point v = {std::cos(a) * radius, std::sin(a) * radius * .85f};
						    outline.push_back({x + v.x, y + v.y});
						    uv.push_back({v.x + i * 13, v.y});
					    }
					    renderer->Polygon(
					        outline, Shade({.32f, .43f, .22f, 1}, light), Material::Foliage, uv);
				    }
			    });
		}
		t.models = &villageModels.Store(key, std::move(parts));
		t.cachedSize = t.size;
		t.cachedKind = t.kind;
	}

	void DrawTree(const Tree& t)
	{
		if (!t.models || t.cachedSize != t.size || t.cachedKind != t.kind)
			BuildTreeModels(t);
		Point p = Project(t.p), hero = Project(player);
		auto smooth = [](float value)
		{
			value = std::max(0.f, std::min(1.f, value));
			return value * value * (3 - 2 * value);
		};
		float dy = p.y - hero.y;
		float overlap = smooth((55 * t.size - std::abs(p.x - hero.x)) / (20 * t.size)) *
		                smooth(dy / (20 * t.size)) * smooth((145 * t.size - dy) / (30 * t.size));
		Color tint = {1, 1, 1, 1 - .9f * overlap};
		renderer->Model(p, (*t.models)[0], tint);
		float sway = std::sin(elapsed * .8f + t.p.x) * 1.5f * t.size;
		int count = t.kind == 0 ? 5 : 1;
		for (int i = 0; i < count; ++i)
			renderer->Model(
			    {p.x + sway * (t.kind == 0 ? (i + 1) * .2f : 1), p.y}, (*t.models)[i + 1], tint);
	}

	void DrawPatrolHealth(Renderer& r, Point p, float ratio, Color fill)
	{
		r.Rect(p.x - 19, p.y - 5, 38, 5, {.08f, .06f, .06f, .94f});
		r.Rect(p.x - 18, p.y - 4, 36 * ratio, 3, fill);
	}

	void DrawPatrolWolf(const PatrolFight& fight, Renderer& r)
	{
		const Point position = fight.wolf->WorldPosition();
		if (!Visible(position))
			return;
		const Point p = Project(position);
		const Point guard = Project(people[fight.guard].p);
		const float sign = guard.x < p.x ? -1.f : 1.f;
		const Color fur =
		    fight.wolfFlash > 0.f ? Color{.66f, .33f, .30f, 1} : Color{.29f, .31f, .34f, 1};
		r.SoftEllipse(p.x, p.y + 2, 30, 11, {.04f, .04f, .05f, .43f});
		const float gait = std::sin(elapsed * 15.f) * 3.5f;
		for (float x : {-14.f, -6.f, 8.f, 16.f})
			r.Rect(p.x + x + (x < 0.f ? gait : -gait), p.y - 11, 4, 11, Shade(fur, .68f));
		r.Polygon(
		    {{p.x - sign * 14, p.y - 21}, {p.x - sign * 33, p.y - 13}, {p.x - sign * 18, p.y - 7}},
		    fur);
		r.Ellipse(p.x, p.y - 15, 22, 9, fur);
		const Point head = {p.x + sign * 17, p.y - 21};
		r.Polygon({{head.x - sign * 6, head.y},
		           {head.x - sign * 5, head.y - 13},
		           {head.x + sign * 3, head.y - 6},
		           {head.x + sign * 12, head.y + 3},
		           {head.x + sign * 3, head.y + 7},
		           {head.x - sign * 7, head.y + 4}},
		          Shade(fur, 1.22f));
		r.Rect(head.x + sign * 4, head.y - 1, 2, 2, Gold);
		DrawPatrolHealth(
		    r, {p.x, p.y - 39}, fight.wolfHp / PatrolWolfHealth, {.89f, .34f, .26f, 1});
		if (fight.wolfFlash > 0.f)
			r.SoftEllipse(p.x, p.y - 16, 16, 8, {1.45f, .78f, .38f, fight.wolfFlash * 2.f});
	}

	void BuildVillageLife()
	{
		Actor& activity = tutorialScene.World().AddChild("VillageActivity");
		activity.SetUpdate(
		    [](Actor&, float dt)
		    {
			    UpdateVillageLife(dt);
		    });
		for (size_t i = 0; i < std::size(patrolFights); ++i)
		{
			PatrolFight& fight = patrolFights[i];
			const Person& guard = people[fight.guard];
			if (guard.path.empty())
				continue;
			const Point checkpoint = guard.path.back();
			for (Point offset : {Point{3.2f, 0},
			                     Point{0, 3.2f},
			                     Point{-3.2f, 0},
			                     Point{0, -3.2f},
			                     Point{2.4f, 2.4f},
			                     Point{-2.4f, -2.4f}})
			{
				const Point approach = {checkpoint.x + offset.x, checkpoint.y + offset.y};
				if (!PersonPathClear(approach, checkpoint) ||
				    Distance(approach, WorldTravel::VillageGate) < 2.5f)
					continue;
				fight.approach = approach;
				fight.wolf = &activity.AddChild("PatrolWolf/" + std::to_string(i), approach);
				fight.wolf->SetVisible(false);
				fight.wolf->SetDraw(
				    [i](Actor&, Renderer& r)
				    {
					    DrawPatrolWolf(patrolFights[i], r);
				    });
				break;
			}
		}
	}

	void DrawPerson(Point location, Color coat, bool hero, int index)
	{
		Point p = Project(location);

		if (hero)
			renderer->SoftEllipse(p.x, p.y, 17, 8, {.75f, .88f, .67f, .36f});
		bool moving = hero ? walking : people[index].moving;
		float breath = moving ? 0 : std::sin(elapsed * 1.8f + index) * .65f;
		float cadence = hero && keys[GameInput::Sprint] ? 20.f : 10.f;
		int frame = moving ? (int)(elapsed * cadence) % 8 : 8;
		const PatrolFight* combat = nullptr;
		if (!hero && people[index].action == PersonAction::Defend)
			for (const auto& fight : patrolFights)
				if (fight.guard == index)
				{
					combat = &fight;
					if (fight.guardFlash > 0.f)
						coat = {.79f, .29f, .26f, 1};
					break;
				}
		renderer->Character(
		    p.x, p.y + breath, hero ? playerFacing : people[index].facing, frame, coat);
		if (combat)
		{
			DrawPatrolHealth(*renderer, {p.x, p.y - 58}, combat->guardHp / PatrolGuardHealth, Teal);
			if (combat->wolfFlash > 0.f)
			{
				const Point wolf = Project(combat->wolf->WorldPosition());
				renderer->Polygon({{p.x, p.y - 26}, {wolf.x, wolf.y - 23}, {wolf.x, wolf.y - 17}},
				                  Shade(Gold, 1.34f));
			}
		}
		else if (!hero && people[index].meetingLead && people[index].action != PersonAction::None)
		{
			const wchar_t* line =
			    people[index].action == PersonAction::Delivery ? L"물품 가져왔어요."
			    : people[index].action == PersonAction::Help   ? L"같이 마무리해요."
			                                                   : L"길이 조용하네요.";
			renderer->Rect(p.x - 74, p.y - 76, 148, 26, Panel);
			renderer->Text(p.x - 67, p.y - 73, line, Cream);
		}
		else if (!hero && people[index].routine == PersonRoutine::Work &&
		         people[index].phase == PersonPhase::AtDestination &&
		         (dialogue.empty() || speaker != people[index].name))
		{
			float lift = std::sin(elapsed * (2 + index % 3)) * 3;
			renderer->Rect(p.x + 10, p.y - 28 + lift, 9, 5, {.65f, .48f, .25f, 1});
		}
	}

	void DrawRelic(int id)
	{
		Point p = id == 0 ? rune : id == 1 ? fragment : shrine;

		if (id == 1)
		{
			Box(p, 1.5f, 1, .35f, {.39f, .29f, .18f, 1});
			GroundQuad(p.x - .5f, p.y - .35f, 1, .7f, Cream, .4f);
			return;
		}
		const Point base = Project(p);
		renderer->SoftEllipse(base.x + 6, base.y + 4, 66, 28, {.08f, .11f, .08f, .52f});
		GroundEllipse(p, 1.12f, .92f, {.32f, .35f, .28f, 1}, 0, Material::Dirt);
		Box(p, 1.47f, 1.12f, .22f, {.36f, .40f, .34f, 1}, Material::Stone);
		Box(p, 1.2f, .9f, id == 0 ? 2.3f : 1.25f, {.46f, .54f, .47f, 1}, Material::Stone);
		const Point top = Project(p, 1.6f);
		Color light = choice == 2 && id == 2 ? Shade(Cream, .6f) : Teal;
		renderer->SoftEllipse(top.x, top.y, 25, 31, {light.r, light.g, light.b, .22f});
		renderer->Polygon(
		    {{top.x, top.y - 10}, {top.x + 5, top.y}, {top.x, top.y + 10}, {top.x - 5, top.y}},
		    light);
		renderer->Polygon({{top.x, top.y - 10}, {top.x, top.y + 10}, {top.x - 5, top.y}},
		                  Shade(light, .73f));

		if (id == 2 && choice == 2)
			renderer->Rect(top.x - 9, top.y - 5, 18, 10, {.45f, .35f, .27f, 1});
	}

	void DrawPath(const Point* points, int count, float radius)
	{
		Color earth = {.48f, .39f, .25f, 1};
		radius *= 1.24f;

		for (int i = 1; i < count; ++i)
		{
			Point a = points[i - 1], b = points[i];
			float length = Distance(a, b);
			Point n = {-(b.y - a.y) / length * radius, (b.x - a.x) / length * radius};
			renderer->Polygon({Project({a.x + n.x, a.y + n.y}),
			                   Project({b.x + n.x, b.y + n.y}),
			                   Project({b.x - n.x, b.y - n.y}),
			                   Project({a.x - n.x, a.y - n.y})},
			                  earth,
			                  Material::Trail,
			                  {{-1, 0}, {-1, 0}, {1, 0}, {1, 0}});
			GroundEllipse(b, radius, radius, earth, 0, Material::Trail);
		}
	}

	void Hud();

	void UpdatePlayer(float dt)
	{
		if (dialogue.empty() && !choosing && !showMap && !marketOpen)
		{
			float sx = (keys['d'] ? 1.f : 0) - (keys['a'] ? 1.f : 0),
			      sy = (keys['s'] ? 1.f : 0) - (keys['w'] ? 1.f : 0);

			// Invert the isometric projection: W/S follow screen vertical.
			float len = std::hypot(sx, sy);

			if (len > 0)
			{
				Point previousPosition = player;
				playerFacing = std::abs(sx) > std::abs(sy) ? (sx > 0 ? 0 : 2) : (sy > 0 ? 1 : 3);

				// Normalize screen input before inverse projection; Shift doubles travel speed.
				float speed = keys[GameInput::Sprint] ? 168.f : 84.f;
				float vx = sx / len * speed * dt, vy = sy / len * speed * dt;
				float dx = (vx / 23.f + vy / 11.5f) * .5f, dy = (vy / 11.5f - vx / 23.f) * .5f;

				if (CanWalk({player.x + dx, player.y}))
				{
					player.x += dx;
				}

				if (CanWalk({player.x, player.y + dy}))
				{
					player.y += dy;
				}
				walking = walking || Distance(previousPosition, player) > .0001f;
				if (forestTrail.ReturnIfLost(player, MapWidth, MapHeight))
				{
					walking = false;
					camera = player;
					travelNotice = L"숲에서 길을 잃고 한참 헤매다 익숙한 길로 돌아왔습니다.";
					travelNoticeTime = 5;
					ClearGameplayInput();
				}
			}
		}
	}

	void ShadowActor(Actor& owner, float radius, float objectHeight)
	{
		Actor& shadow = owner.AddChild("Shadow");
		shadow.SetLayer(ActorLayer::Shadow);
		auto model = std::make_shared<std::vector<ModelVertex>>();
		shadow.SetDraw(
		    [radius, objectHeight, model](Actor& actor, Renderer& r)
		    {
			    Point position = actor.WorldPosition();
			    if (!Visible(position))
				    return;
			    Point origin = Project(position);
			    if (model->empty())
				    *model = r.CaptureModel(origin,
				                            [&]()
				                            {
					                            CastShadow(position, radius, objectHeight);
				                            });
			    r.Model(origin, *model);
		    });
	}

	void ConfigureAnimals()
	{
		for (size_t i = 0; i < animals.size(); ++i)
		{
			animals[i].actor.SetUpdate(
			    [i](Actor&, float dt)
			    {
				    if (dialogue.empty() && !choosing && !showMap)
					    UpdateAnimal(animals[i], dt);
				    else
					    animals[i].speed = 0;
			    });
			animals[i].actor.SetDraw(
			    [i](Actor& actor, Renderer&)
			    {
				    if (Visible(actor.WorldPosition()))
					    DrawAnimal(animals[i]);
			    });
			ShadowActor(animals[i].actor, animals[i].kind == 1 ? .4f : .8f, 1.2f);
		}
	}

	void BuildTutorialScene()
	{
		CompactVillageLayout();
		groundActors.SetLayer(ActorLayer::Ground);
		effectActors.SetLayer(ActorLayer::Effect);
		effectActors.AddChild("Rain").SetDraw(
		    [](Actor&, Renderer& r)
		    {
			    RainVisual::Draw(r, camera, width, height, Project, VillageRainSurface);
		    });
		for (int y = -WorldTravel::VisualMargin; y < MapHeight + WorldTravel::VisualMargin; y += 8)
			for (int x = -WorldTravel::VisualMargin; x < MapWidth + WorldTravel::VisualMargin;
			     x += 8)
			{
				PlacedActor(groundActors, {(float)x, (float)y})
				    .SetDraw(
				        [](Actor& actor, Renderer&)
				        {
					        Point p = actor.WorldPosition();
					        if (Visible({p.x + 4, p.y + 4}, 260))
						        GroundQuad(
						            p.x, p.y, 8, 8, {.28f, .38f, .23f, 1}, 0, Material::Grass);
				        });
			}
		auto path = [](const Point* points, int count, float radius)
		{
			for (int i = 1; i < count; ++i)
			{
				Point delta = {points[i].x - points[i - 1].x, points[i].y - points[i - 1].y};
				PlacedActor(groundActors, points[i - 1])
				    .SetDraw(
				        [delta, radius](Actor& actor, Renderer&)
				        {
					        Point p = actor.WorldPosition();
					        Point line[] = {p, {p.x + delta.x, p.y + delta.y}};
					        DrawPath(line, 2, radius);
				        });
			}
		};
		path(route, 8, 1.65f);
		path(outerRoute, 6, 1.4f);
		path(ridgeRoute, 3, 1.4f);
		path(frontierRoute, 6, 2.f);
		path(northRoute, 4, 2.f);
		const Point gatePath[] = {VillagePoint({40, 55}), WorldTravel::VillageGate};
		path(gatePath, 2, 1.5f);
		dungeonGate = &decorationActors.AddChild("DungeonEntrance", WorldTravel::VillageGate);
		dungeonGate->SetDraw(
		    [](Actor& actor, Renderer& r)
		    {
			    if (Visible(actor.WorldPosition()))
				    WorldTravel::DrawGate(r, Project(actor.WorldPosition()), true);
		    });
		const Point returnPath[] = {VillagePoint({20, 45}), VillagePoint({45, 43})};
		path(returnPath, 2, 1.6f);
		marketStall = &decorationActors.AddChild("MarketStall", VillagePoint({25, 46}));
		marketStall->SetDraw(
		    [](Actor& actor, Renderer& r)
		    {
			    const Point p = actor.WorldPosition();
			    if (!Visible(p))
				    return;

			    Box(p, 1.5f, .9f, .7f, {.59f, .36f, .22f, 1}, Material::Wood);
			    Box({p.x - .62f, p.y - .28f},
			        .12f,
			        .12f,
			        1.55f,
			        {.52f, .33f, .18f, 1},
			        Material::Wood);
			    Box({p.x + .62f, p.y - .28f},
			        .12f,
			        .12f,
			        1.55f,
			        {.52f, .33f, .18f, 1},
			        Material::Wood);
			    r.Polygon({Project({p.x - .83f, p.y - .48f}, 1.58f),
			               Project({p.x + .83f, p.y - .48f}, 1.58f),
			               Project({p.x + .83f, p.y + .52f}, 1.22f),
			               Project({p.x - .83f, p.y + .52f}, 1.22f)},
			              {.75f, .31f, .19f, 1});
		    });
		PlacedActor(groundActors, VillagePoint({20, 49}))
		    .SetDraw(
		        [](Actor& a, Renderer&)
		        {
			        GroundEllipse(
			            a.WorldPosition(), 10, 8, {.53f, .49f, .39f, 1}, 0, Material::Stone);
		        });
		PlacedActor(groundActors, VillagePoint({132, 107}))
		    .SetDraw(
		        [](Actor& a, Renderer&)
		        {
			        GroundEllipse(
			            a.WorldPosition(), 8, 7, {.40f, .43f, .34f, 1}, 0, Material::Stone);
		        });
		PlacedActor(groundActors, VillagePoint({100, 91}))
		    .SetDraw(
		        [](Actor& a, Renderer&)
		        {
			        GroundEllipse(
			            a.WorldPosition(), 5, 4, {.46f, .38f, .26f, 1}, 0, Material::Dirt);
		        });
		for (int row = 0; row < 8; ++row)
		{
			Actor& field = PlacedActor(groundActors, VillagePoint({63 + row * .75f, 77}));
			field.SetDraw(
			    [](Actor& a, Renderer&)
			    {
				    Point p = a.WorldPosition();
				    GroundQuad(p.x, p.y, .55f, 8, {.28f, .22f, .14f, 1}, 0, Material::Dirt);
			    });
			for (int k = 0; k < 10; ++k)
				field.AddChild("Crop/" + std::to_string(k), {.2f, .4f + k * .7f})
				    .SetDraw(
				        [](Actor& a, Renderer&)
				        {
					        Point p = Project(a.WorldPosition());
					        renderer->Polygon({{p.x - 3, p.y}, {p.x, p.y - 9}, {p.x + 3, p.y}},
					                          {.52f, .56f, .25f, 1});
				        });
		}
		Actor& lake = groundActors.AddChild("Lake", VillagePoint({57, 28}));
		lakeActor = &lake;
		lake.SetDraw(
		    [](Actor& a, Renderer&)
		    {
			    const Point p = a.WorldPosition();
			    GroundEllipse(p, 13.1f, 11.1f, {.46f, .42f, .30f, 1}, 0, Material::Dirt, true);
			    GroundEllipse(p, 12.55f, 10.55f, {.29f, .32f, .24f, 1}, 0, Material::Dirt, true);
			    GroundEllipse(p, 12, 10, {.22f, .43f, .39f, 1}, 0, Material::Water, true);
		    });
		for (int i = 0; i < 23; ++i)
		{
			const float angle = i * 2 * Pi / 23 + .10f * std::sin(i * 9.f);
			const float edge = ShorelineScale(angle) * (1.f + .014f * std::cos(i * 5.f));
			lake.AddChild("Reeds/" + std::to_string(i),
			              {std::cos(angle) * 12.56f * edge, std::sin(angle) * 10.56f * edge})
			    .SetDraw(
			        [i](Actor& a, Renderer&)
			        {
				        Point p = a.WorldPosition();
				        if (!Visible(p))
					        return;
				        GroundEllipse(p,
				                      .35f + .18f * (i % 3),
				                      .24f,
				                      {.35f, .40f, .30f, 1},
				                      0,
				                      Material::Stone);
				        Point s = Project(p);
				        for (int j = 0; j < 4; ++j)
				        {
					        float x = s.x + (j - 1.5f) * 4, y = s.y + std::sin(j * 3.f + i) * 3;
					        float sway = std::sin(elapsed * 1.3f + i + j * .4f) * 2,
					              tip = 12 + (i + j) % 4 * 4.f;
					        Stroke({x, y}, {x + sway, y - tip}, 1.4f, {.33f, .39f, .19f, 1});
					        renderer->Polygon(
					            {{x, y - 3}, {x - 5 + sway, y - tip * .8f}, {x + 1, y - 6}},
					            {.41f, .46f, .23f, 1});
					        if (j % 2 == 0)
						        Stroke({x + sway, y - tip},
						               {x + sway, y - tip + 5},
						               3,
						               {.36f, .27f, .14f, 1});
				        }
			        });
		}
		for (int i = 0; i < 36; ++i)
		{
			Actor& glow = lake.AddChild("Glow/" + std::to_string(i),
			                            {-2 + std::sin(i * 2.4f) * 7, std::cos(i * 1.7f) * 6});
			glow.SetUpdate(
			    [i](Actor& a, float)
			    {
				    a.SetVisible(choice != 2 && i < (choice == 1 ? 36 : 8));
			    });
			glow.SetVisible(i < 8);
			glow.SetDraw(
			    [i](Actor& a, Renderer&)
			    {
				    Point s = Project(a.WorldPosition(), .12f + std::sin(elapsed + i) * .1f);
				    renderer->SoftEllipse(s.x, s.y, 25, 12, {.3f, 1.5f, 1.35f, .20f});
				    renderer->Ellipse(s.x, s.y, 2, 2, {.8f, 2.2f, 1.9f, .85f});
			    });
		}
		for (int i = 0; i < 7; ++i)
			PlacedActor(groundActors, {44 + i * .25f, 39})
			    .SetDraw(
			        [](Actor& a, Renderer&)
			        {
				        Point p = a.WorldPosition();
				        GroundQuad(p.x, p.y, .22f, 2, {.48f, .33f, .19f, 1}, .08f, Material::Wood);
			        });
		for (int i = 0; i < 700; ++i)
		{
			Point p = {3 + (float)((i * 29) % (MapWidth - 6)),
			           3 + (float)((i * 43) % (MapHeight - 6))};
			if (InLake(p, 1) || OnPath(p) || Distance(p, VillagePoint({20, 49})) < 10)
				continue;
			PlacedActor(groundActors, p)
			    .SetDraw(
			        [i](Actor& a, Renderer&)
			        {
				        if (!Visible(a.WorldPosition()))
					        return;
				        Point s = Project(a.WorldPosition());
				        renderer->Ellipse(s.x,
				                          s.y,
				                          2,
				                          2,
				                          i % 3 ? Color{.64f, .62f, .32f, .7f}
				                                : Color{.76f, .62f, .57f, .8f});
			        });
		}
		for (size_t i = 0; i < treeChunks.size(); ++i)
			if (treeChunks[i])
				treeChunks[i]->SetDrawCull(
				    [i](const Actor&)
				    {
					    return TreeChunkVisible(static_cast<int>(i));
				    });
		RebuildTreeSpatialData();
		for (int i = 0; i < HouseCount; ++i)
		{
			houses[i].actor.SetDrawCull(
			    [](const Actor& actor)
			    {
				    return Visible(actor.WorldPosition());
			    });
			houses[i].actor.SetDraw(
			    [i](Actor& a, Renderer&)
			    {
				    if (Visible(a.WorldPosition()))
					    DrawHouse(houses[i]);
			    });
			ShadowActor(houses[i].actor, houses[i].w * .7f, 4.2f);
		}
		for (size_t i = 0; i < trees.size(); ++i)
		{
			trees[i].actor.SetDrawCull(
			    [](const Actor& actor)
			    {
				    return Visible(actor.WorldPosition());
			    });
			trees[i].actor.SetDraw(
			    [i](Actor& a, Renderer&)
			    {
				    if (Visible(a.WorldPosition()))
					    DrawTree(trees[i]);
			    });
			ShadowActor(trees[i].actor, 1.3f * trees[i].size, 4.5f * trees[i].size);
		}
		for (int i = 0; i < PersonCount; ++i)
		{
			people[i].actor.SetUpdate(
			    [i](Actor&, float dt)
			    {
				    UpdatePerson(i, dt);
			    });
			people[i].actor.SetDraw(
			    [i](Actor& a, Renderer&)
			    {
				    if (Visible(a.WorldPosition()))
					    DrawPerson(a.WorldPosition(), people[i].coat, false, i);
			    });
			ShadowActor(people[i].actor, .5f, 1.5f);
		}
		playerActor.SetUpdate(
		    [](Actor&, float dt)
		    {
			    UpdatePlayer(dt);
		    });
		playerActor.SetDraw(
		    [](Actor& a, Renderer&)
		    {
			    DrawPerson(a.WorldPosition(), {.25f, .47f, .51f, 1}, true, 0);
		    });
		ShadowActor(playerActor, .55f, 1.7f);
		Actor* relics[] = {&runeActor, &fragmentActor, &shrineActor};
		for (int i = 0; i < 3; ++i)
			relics[i]->SetDraw(
			    [i](Actor&, Renderer&)
			    {
				    DrawRelic(i);
			    });
		for (Point p : fires)
			PlacedActor(decorationActors, p)
			    .SetDraw(
			        [](Actor& a, Renderer&)
			        {
				        if (Visible(a.WorldPosition()))
					        DrawFire(a.WorldPosition());
			        });
		for (int i = 0; i < 5; ++i)
		{
			Actor& ruin = PlacedActor(decorationActors, ruins[i]);
			ruinActors.push_back(&ruin);
			ruin.SetDraw(
			    [i](Actor& a, Renderer&)
			    {
				    if (Visible(a.WorldPosition()))
					    Box(a.WorldPosition(),
					        1.2f,
					        1.2f,
					        2.3f + i * .4f,
					        {.49f, .51f, .40f, 1},
					        Material::Stone);
			    });
		}
		for (int i = 0; i < 40; ++i)
			PlacedActor(
			    effectActors,
			    {10 + (float)((i * 7) % MapWidth), 10 + (float)((i * 11) % (MapHeight - 10))})
			    .SetDraw(
			        [i](Actor& a, Renderer&)
			        {
				        Point s = Project(a.WorldPosition(), 1.8f + std::sin(elapsed * .5f + i));
				        renderer->SoftEllipse(s.x, s.y, 5, 5, {1.6f, 1.25f, .50f, .55f});
			        });
		Actor& marker = effectActors.AddChild("QuestMarker");
		marker.SetUpdate(
		    [](Actor& a, float)
		    {
			    a.SetVisible(stage != Complete ||
			                 questJournal.NextDestination() != WorldTravel::Region::None);
			    a.SetWorldPosition(Target());
		    });
		marker.SetDraw(
		    [](Actor& a, Renderer&)
		    {
			    Point target = Project(a.WorldPosition(), 3.1f);
			    if (target.x > 30 && target.x < width - 30 && target.y > 150 &&
			        target.y < height - 100)
			    {
				    target.y += std::sin(elapsed * 2) * 4;
				    renderer->Polygon({{target.x, target.y + 8},
				                       {target.x - 7, target.y - 4},
				                       {target.x + 7, target.y - 4}},
				                      Gold);
			    }
		    });
		BuildPersonPaths();
		BuildVillageLife();
		tutorialScene.UI().AddChild("HUD").SetDraw(
		    [](Actor&, Renderer&)
		    {
			    Hud();
		    });
	}

	void MiniMap(bool expanded)
	{
		float scale = expanded ? std::min((width - 160.f) / MapWidth, (height - 200.f) / MapHeight)
		                       : std::min(165.f / MapWidth, 150.f / MapHeight);
		float left = expanded ? (width - MapWidth * scale) * .5f : width - 200.f;
		float top = expanded ? (height - MapHeight * scale) * .5f : 155;
		renderer->Rect(left - 12, top - 32, MapWidth * scale + 24, MapHeight * scale + 52, Panel);
		renderer->Rect(left, top, MapWidth * scale, MapHeight * scale, {.18f, .27f, .22f, 1});
		auto road = [&](const Point* points, int count)
		{
			const Color color = {.58f, .53f, .35f, 1};
			const float radius = scale * .65f;
			Point a = {left + points[0].x * scale, top + points[0].y * scale};
			renderer->Ellipse(a.x, a.y, radius, radius, color);
			for (int i = 1; i < count; ++i)
			{
				const Point b = {left + points[i].x * scale, top + points[i].y * scale};
				const float inverseLength = radius / Distance(a, b);
				const Point normal = {(a.y - b.y) * inverseLength, (b.x - a.x) * inverseLength};
				renderer->Polygon({{a.x + normal.x, a.y + normal.y},
				                   {b.x + normal.x, b.y + normal.y},
				                   {b.x - normal.x, b.y - normal.y},
				                   {a.x - normal.x, a.y - normal.y}},
				                  color);
				renderer->Ellipse(b.x, b.y, radius, radius, color);
				a = b;
			}
		};
		road(route, 8);
		road(outerRoute, 6);
		road(ridgeRoute, 3);
		road(frontierRoute, 6);
		road(northRoute, 4);
		renderer->Ellipse(left + VillagePoint({57, 28}).x * scale,
		                  top + VillagePoint({57, 28}).y * scale,
		                  12 * scale,
		                  10 * scale,
		                  {.15f, .52f, .55f, 1});

		for (const auto& h : houses)
			renderer->Rect(
			    left + h.p.x * scale - 3, top + h.p.y * scale - 3, 6, 6, {.8f, .48f, .3f, 1});

		if (expanded)
		{
			for (const auto& person : people)
				renderer->Ellipse(left + person.p.x * scale, top + person.p.y * scale, 2, 2, Teal);

			for (const auto& a : animals)
				renderer->Ellipse(
				    left + a.p.x * scale, top + a.p.y * scale, 2, 2, {.65f, .72f, .42f, 1});
		}

		if (stage != Complete || questJournal.NextDestination() != WorldTravel::Region::None)
			renderer->Ellipse(left + Target().x * scale, top + Target().y * scale, 5, 5, Gold);
		Point gate = dungeonGate ? dungeonGate->WorldPosition() : WorldTravel::VillageGate;
		renderer->Rect(left + gate.x * scale - 4, top + gate.y * scale - 4, 8, 8, Teal);
		if (marketStall)
		{
			const Point stall = marketStall->WorldPosition();
			const float x = left + stall.x * scale, y = top + stall.y * scale;
			const Color marker = {.95f, .48f, .29f, 1};
			renderer->Rect(x - 3, y - 3, 6, 6, marker);
			if (expanded)
				renderer->Text(x + 8, y - 13, L"장터", marker);
		}
		renderer->Ellipse(left + player.x * scale, top + player.y * scale, 4, 4, Cream);
		renderer->Text(left,
		               top - 26,
		               expanded ? L"갈대여울 · 노랑: 목표 / 흰색: 나 · [M] 닫기"
		                        : L"여행 지도  [M]",
		               Cream);

		if (expanded)
		{
			renderer->Text(left + VillagePoint({5, 6}).x * scale,
			               top + VillagePoint({5, 6}).y * scale,
			               L"속삭임의 숲",
			               Cream);
			renderer->Text(left + VillagePoint({49, 27}).x * scale,
			               top + VillagePoint({49, 27}).y * scale,
			               L"거울 호수",
			               Cream);
			renderer->Text(left + VillagePoint({15, 59}).x * scale - 112,
			               top + VillagePoint({15, 59}).y * scale - 14,
			               L"갈대여울 마을",
			               Cream);
			renderer->Text(left + VillagePoint({62, 89}).x * scale,
			               top + VillagePoint({62, 89}).y * scale - 24,
			               L"동쪽 농가",
			               Cream);
			renderer->Text(left + VillagePoint({104, 114}).x * scale + 8,
			               top + VillagePoint({104, 114}).y * scale + 4,
			               L"옛 성터",
			               Cream);
			const float legendY = top + MapHeight * scale - 58;
			renderer->Rect(left + 12, legendY + 8, 8, 8, Teal);
			renderer->Text(left + 28, legendY, L"옛 교역로 → 솔바람 분지", Teal);
			renderer->Text(
			    left + 12, legendY + 26, L"깊은 숲 · 길을 잃으면 익숙한 길로 돌아옵니다", Cream);
		}
	}

	void WrappedText(float x, float y, const std::wstring& text)
	{
		// Korean glyphs are roughly 18px; 46 characters fit the minimum window.
		for (size_t start = 0; start < text.size(); start += 46)
			renderer->Text(x, y + 26 * (float)(start / 46), text.substr(start, 46), Cream);
	}

	void Hud()
	{
		if (showMap)
		{
			MiniMap(true);
			renderer->Flush();
			return;
		}

		renderer->Rect(22, 20, 590, 116, Panel);
		renderer->Rect(22, 20, 4, 116, Gold);
		renderer->Text(42, 31, L"갈대여울  /  지도 밖의 첫 걸음", Gold);
		renderer->Text(42, 62, Objective(), Cream);
		int seconds = (int)(stage == Complete ? completedAt : elapsed);
		std::wstring time = L"첫 여정  ·  " + std::to_wstring(seconds / 60) + L"분 " +
		                    std::to_wstring(seconds % 60) + L"초  /  목표 약 5분";
		renderer->Text(42, 94, time, {.61f, .70f, .64f, 1});
		MiniMap(false);
		renderer->Text(
		    width - 210.f, 92, postprocess ? L"[P] 후처리 켜짐" : L"[P] 후처리 꺼짐", Teal);
		const auto& world = firstLevel.World();
		const auto weather = WorldDetails::WeatherAt(WorldTravel::Region::Village, world.seconds);
		renderer->Text(width - 330.f, 92, WorldDetails::WeatherName(weather), Gold);
		renderer->Rect(22, height - 54.f, width - 44.f, 34, Panel);
		renderer->Text(
		    38,
		    height - 49.f,
		    L"WASD 이동 · Shift 달리기 · E 상호작용 · J 일지 · M 지도 · P 후처리 · Esc 일시정지",
		    Cream);
		int nearbyId = Nearby();

		if (nearbyId >= 0 && dialogue.empty() && !choosing && !paused && !marketOpen)
		{
			std::wstring name = nearbyId < PersonCount          ? people[nearbyId].name
			                    : nearbyId == PersonCount       ? L"오래된 표석"
			                    : nearbyId == PersonCount + 1   ? L"지도 조각"
			                    : nearbyId == PersonCount + 2   ? L"호숫가의 제단"
			                    : nearbyId == MarketInteraction ? L"갈대여울 장터"
			                                                    : L"옛 교역로로 들어가기";
			renderer->Rect(width * .5f - 180, height - 105.f, 360, 38, Panel);
			renderer->Text(width * .5f - 160, height - 99.f, L"[E] " + name, Gold);
		}

		if (travelNoticeTime > 0 && dialogue.empty() && !paused)
		{
			renderer->Rect(22, height - 158.f, width - 44.f, 42, Panel);
			renderer->Text(38, height - 150.f, travelNotice, Gold);
		}
		if (choice)
		{
			renderer->Rect(22, 147, 430, 38, Panel);
			renderer->Text(38,
			               153,
			               choice == 1 ? L"선택 이력 · 호수의 목소리에 응답함"
			                           : L"선택 이력 · 호수의 연결을 잠재움",
			               Teal);
		}

		if (!dialogue.empty())
		{
			renderer->Rect(40, height - 247.f, width - 80.f, 180, Panel);
			renderer->Text(64, height - 233.f, speaker, Gold);
			WrappedText(64, height - 198.f, dialogue[page]);
			renderer->Text(64,
			               height - 103.f,
			               L"[E / Space] 다음  " + std::to_wstring(page + 1) + L" / " +
			                   std::to_wstring(dialogue.size()),
			               Teal);
		}

		if (choosing)
		{
			renderer->Rect(40, height - 250.f, width - 80.f, 185, Panel);
			renderer->Text(64, height - 235.f, L"낯선 존재에게 어떻게 답할까요?", Gold);
			renderer->Text(64,
			               height - 196.f,
			               L"[1] 종을 울려 응답한다 — 호수에 빛과 목소리가 돌아옵니다.",
			               Cream);
			renderer->Text(
			    64, height - 160.f, L"[2] 종을 감싸 잠재운다 — 호수는 조용해집니다.", Cream);
			renderer->Text(64, height - 115.f, L"선택 후에는 마을로 돌아가 발견을 전하세요.", Teal);
		}

		if (marketOpen)
		{
			const float left = width * .5f - 265, top = height * .5f - 102;
			const auto& market = world.market;
			const auto progress = firstLevel.CaptureProgress();
			renderer->Rect(left, top, 530, 204, Panel);
			renderer->Text(left + 18, top + 12, L"갈대여울 장터   [E / Esc] 닫기", Gold);
			renderer->Text(left + 18,
			               top + 45,
			               L"동전 " + std::to_wstring(progress.coins) + L" · 탐험 결정 " +
			                   std::to_wstring(progress.shards) + L" · 마을 금고 " +
			                   std::to_wstring(market.funds),
			               Cream);
			renderer->Text(left + 18,
			               top + 77,
			               L"[1] 식사 " + std::to_wstring(market.MealPrice()) + L"닢 · 재고 " +
			                   std::to_wstring(market.meals) + L" · 최대 체력의 25% 회복",
			               Cream);
			renderer->Text(left + 18,
			               top + 109,
			               L"[2] 탐험 결정 1개 팔기 · 동전 " +
			                   std::to_wstring(WorldDetails::Market::ShardPrice) + L"닢",
			               Cream);
			if (weather == WorldDetails::Weather::Rain)
				renderer->Text(left + 18, top + 140, L"빗길에 보급 수레가 늦습니다.", Teal);
			renderer->Text(left + 18, top + 171, marketNotice, Teal);
		}

		questJournal.Draw(*renderer, width, height, WorldTravel::Region::Village);
		renderer->Flush();
	}

	void AddPauseMenu(SceneGraph& scene)
	{
		scene.UI()
		    .AddChild("PauseMenu")
		    .SetDraw(
		        [](Actor&, Renderer& r)
		        {
			        if (!paused)
				        return;
			        const float left = width * .5f - 240, top = height * .5f - 72;
			        r.Rect(0,
			               0,
			               static_cast<float>(width),
			               static_cast<float>(height),
			               {.02f, .04f, .05f, .85f});
			        r.Text(left, top, L"여행을 잠시 멈췄습니다", Gold);
			        r.Text(left, top + 43, L"S 저장   L 불러오기   Esc 계속", Cream);
			        r.Text(left, top + 76, inFirstLevel ? L"Q 종료" : L"R 새 게임   Q 종료", Cream);
			        if (!pauseNotice.empty())
				        r.Text(left, top + 118, pauseNotice, Teal);
			        r.Flush();
		        });
	}

	void UpdateFrame();

	void RenderScene()
	{
		auto start = FrameClock::now();
		UpdateFrame();
		PublishMonitorState();
		auto updated = FrameClock::now();
		if (inFirstLevel)
		{
			firstLevel.Draw(*renderer, width, height, postprocess, paused);
		}
		else
		{
			const double time = firstLevel.World().seconds;
			renderer->Begin(width,
			                height,
			                elapsed,
			                Project({0, 0}),
			                WorldDetails::WeatherVisual(WorldTravel::Region::Village, time));
			tutorialScene.DrawWorld(*renderer);
			renderer->FinishWorld(postprocess);
			tutorialScene.DrawUI(*renderer);
		}
		auto submitted = FrameClock::now();
		glfwSwapBuffers(gameWindow);
		auto end = FrameClock::now();
		static auto previous = start;
		static double window = 0, updateMs = 0, drawMs = 0, presentMs = 0, worstMs = 0;
		static int frames = 0;
		auto milliseconds = [](FrameClock::duration duration)
		{
			return std::chrono::duration<double, std::milli>(duration).count();
		};
		double frameMs = milliseconds(end - previous);
		previous = end;
		window += frameMs;
		worstMs = std::max(worstMs, frameMs);
		updateMs += milliseconds(updated - start);
		drawMs += milliseconds(submitted - updated);
		presentMs += milliseconds(end - submitted);
		++frames;
		if (window >= 1000)
		{
			char title[256];
			snprintf(
			    title,
			    sizeof(title),
			    "SimpleGame | %.1f FPS | frame %.1f ms (max %.1f) | update %.1f | draw %.1f | present %.1f ms",
			    frames * 1000 / window,
			    window / frames,
			    worstMs,
			    updateMs / frames,
			    drawMs / frames,
			    presentMs / frames);
			glfwSetWindowTitle(gameWindow, title);
			window = updateMs = drawMs = presentMs = worstMs = 0;
			frames = 0;
		}
	}

	void Reset(bool introduction = true)
	{
		firstLevel.Reset();
		inFirstLevel = false;
		regionSeeds.fill(0);
		player = VillagePoint({18, 50});
		camera = player;
		forestTrail.lastSafe = player;
		travelNotice.clear();
		travelNoticeTime = 0;
		playerFacing = 1;
		questJournal.Reset();
		elapsed = 0;
		completedAt = 0;
		paused = false;
		pauseNotice.clear();
		showMap = false;
		marketOpen = false;
		marketNotice.clear();
		choosing = false;
		walking = false;
		dialogue.clear();
		afterDialogue = {};
		socialCheckDelay = 0.f;
		for (int i = 0; i < PersonCount; ++i)
		{
			people[i].actor.SetWorldPosition(people[i].home);
			people[i].timer = 1.f + (i % 5);
			people[i].phase = PersonPhase::Rest;
			people[i].waypoint = 0;
			people[i].facing = 1;
			people[i].blocked = false;
			people[i].moving = false;
			people[i].meetingLead = false;
			people[i].action = PersonAction::None;
			people[i].actionTime = people[i].socialCooldown = 0.f;
			people[i].supplies = 0;
			people[i].lastActivity.clear();
		}
		for (auto& fight : patrolFights)
		{
			fight.delay = 0.f;
			if (fight.wolf)
				fight.wolf->SetVisible(false);
		}
		animals.clear();
		animalActors.ClearChildren();

		for (int i = 0; i < (int)(sizeof(animalHomes) / sizeof(animalHomes[0])); ++i)
			animals.push_back({animalHomes[i], animalHomes[i], i % 3, i * 1.73f, 0, 0, false});
		ConfigureAnimals();
		ClearGameplayInput();
		if (introduction)
			Talk(
			    L"지도 밖의 첫 걸음",
			    {L"작은 마을 갈대여울. 숲 너머 호수에서 낯선 소리가 들려온다. 오늘은 그 목소리의 흔적을 찾아 떠나 보자.",
			     L"WASD로 화면 방향에 맞춰 이동합니다. 주민이나 단서 가까이에서 E를 누르세요. 먼저 광장의 촌장 엘린을 찾아보세요.",
			     L"J로 여행 일지를 열어 목표와 단서·선택을 확인하세요. 동쪽 돌문은 E로 들어갑니다. 기록은 지역을 오가도 유지됩니다."});
	}

	GameSave::State CaptureGame()
	{
		return {inFirstLevel ? firstLevel.CurrentRegion() : WorldTravel::Region::Village,
		        inFirstLevel ? firstLevel.PlayerPosition() : player,
		        elapsed,
		        completedAt,
		        regionSeeds,
		        firstLevel.CaptureProgress(),
		        questJournal,
		        firstLevel.World(),
		        inFirstLevel ? firstLevel.CaptureGroundLoot()
		                     : std::vector<GameSave::GroundLoot>{}};
	}

	void RestoreGame(const GameSave::State& state)
	{
		Reset(false);
		questJournal = state.journal;
		regionSeeds = state.seeds;
		firstLevel.World() = state.world;
		elapsed = state.elapsed;
		completedAt = state.completedAt;
		inFirstLevel = state.region != WorldTravel::Region::Village;
		bool exactPosition = false;
		if (inFirstLevel)
		{
			firstLevel.Begin(regionSeeds[static_cast<size_t>(state.region)],
			                 false,
			                 state.region,
			                 WorldTravel::Region::None);
			exactPosition = firstLevel.RestorePosition(state.position);
			firstLevel.RestoreGroundLoot(state.groundLoot);
		}
		else
		{
			exactPosition = !WorldTravel::OuterEdge(state.position, MapWidth, MapHeight, 4) &&
			                CanWalk(state.position);
			if (exactPosition)
				player = state.position;
			camera = player;
			if (!WorldTravel::OuterEdge(player, MapWidth, MapHeight, 12))
				forestTrail.lastSafe = player;
		}
		firstLevel.RestoreProgress(state.progress);
		lastFrame = FrameClock::now();
		paused = true;
		pauseNotice = exactPosition ? L"여행 기록을 불러왔습니다."
		                            : L"기록을 불러와 안전한 지점으로 이동했습니다.";
	}

	void SavePausedGame(const std::filesystem::path& path)
	{
		const bool canSave = inFirstLevel ? firstLevel.CanSave() : dialogue.empty() && !choosing;
		if (!canSave)
		{
			pauseNotice = L"대화·선택·시험이나 부활을 마친 뒤 저장하세요.";
			return;
		}
		pauseNotice = GameSave::Save(path, CaptureGame())
		                  ? L"여행 기록을 저장했습니다."
		                  : L"저장하지 못했습니다. 기존 기록은 유지됩니다.";
	}

	void LoadPausedGame(const std::filesystem::path& path)
	{
		GameSave::State state;
		switch (GameSave::Load(path, state))
		{
		case GameSave::LoadResult::Loaded:
			RestoreGame(state);
			break;
		case GameSave::LoadResult::Missing:
			pauseNotice = L"저장된 여행 기록이 없습니다.";
			break;
		case GameSave::LoadResult::Failed:
			pauseNotice = L"저장 기록을 읽을 수 없어 현재 여행을 유지합니다.";
			break;
		}
	}

	void KeyDown(unsigned char input, int, int)
	{
		unsigned char key = (unsigned char)std::towlower(input);
		if (questJournal.IsOpen())
		{
			questJournal.HandleKey(key);
			ClearGameplayInput();
			return;
		}
		if (marketOpen)
		{
			const auto& market = firstLevel.World().market;
			const auto progress = firstLevel.CaptureProgress();
			if (key == 'e' || key == 27)
				marketOpen = false;
			else if (key == '1')
				marketNotice = firstLevel.BuyVillageMeal() ? L"식사를 하고 체력을 회복했습니다."
				               : market.meals == 0         ? L"식사가 품절됐습니다."
				               : progress.coins < market.MealPrice() ? L"동전이 부족합니다."
				                                                     : L"이미 체력이 가득합니다.";
			else if (key == '2')
				marketNotice =
				    firstLevel.SellVillageShard()
				        ? (progress.revivalDebt > 0 ? L"판매액에서 부활 빚을 먼저 갚았습니다."
				                                    : L"탐험 결정을 팔았습니다.")
				    : progress.shards == 0 ? L"팔 수 있는 탐험 결정이 없습니다."
				                           : L"마을 금고에 동전이 부족합니다.";
			return;
		}
		if (key == 27)
		{
			paused = !paused;
			pauseNotice.clear();
			ClearGameplayInput();
			return;
		}
		if (paused)
		{
			if (key == 's')
				SavePausedGame(GameSave::SlotPath());
			else if (key == 'l')
				LoadPausedGame(GameSave::SlotPath());
			else if (key == 'r' && !inFirstLevel)
				Reset();
			else if (key == 'q')
				glfwSetWindowShouldClose(gameWindow, GLFW_TRUE);
			return;
		}
		if (key == 'j')
		{
			if (dialogue.empty() && !choosing && !showMap &&
			    (!inFirstLevel || firstLevel.CanOpenJournal()))
			{
				questJournal.Open();
				ClearGameplayInput();
			}
			return;
		}
		if (inFirstLevel)
		{
			if (key == 'p')
				postprocess = !postprocess;
			bool storyWasOpen = firstLevel.IsStoryOpen();
			bool leave = firstLevel.Key(key);
			if (key == 'i' || key == 'm' || key == 'r' || storyWasOpen ||
			    firstLevel.IsStoryOpen() || leave)
				ClearGameplayInput();
			else
				keys[key] = true;
			if (leave)
			{
				FirstLevel::Exit exit = firstLevel.RequestedExit();
				if (exit == FirstLevel::Exit::Village)
				{
					questJournal.RecordTravel(firstLevel.CurrentRegion(),
					                          WorldTravel::Region::Village);
					inFirstLevel = false;
					playerActor.SetWorldPosition(WorldTravel::VillageLanding);
					camera = player;
					forestTrail.lastSafe = player;
					walking = false;
					travelNotice = L"옛 교역로를 나와 갈대여울의 동쪽 길로 돌아왔습니다.";
					travelNoticeTime = 5;
				}
				else
					EnterRegion(exit, firstLevel.CurrentRegion());
			}
			return;
		}

		if (key == 'p')
		{
			postprocess = !postprocess;
			return;
		}

		if (key == 'm' && dialogue.empty() && !choosing)
		{
			showMap = !showMap;
			return;
		}

		if (showMap)
			return;

		if (choosing)
		{
			if (key == '1' || key == '2')
				MakeChoice(key - '0');
			return;
		}

		if (!dialogue.empty())
		{
			if (key == 'e' || key == ' ')
			{
				if (++page == dialogue.size())
				{
					dialogue.clear();
					auto done = afterDialogue;
					afterDialogue = {};

					if (done)
						done();
				}
			}
			return;
		}

		if (key == 'e')
			Interact();
		else
			keys[key] = true;
	}

	void KeyUp(unsigned char key, int, int)
	{
		keys[(unsigned char)std::towlower(key)] = false;
	}

	void SpecialKeyDown(int key, int, int)
	{
		if (key == GLFW_KEY_F9)
		{
			ClearGameplayInput();
			monitorServer.OpenBrowser();
		}
	}

	void UpdateFrame()
	{
		auto now = FrameClock::now();
		float realDelta = std::chrono::duration<float>(now - lastFrame).count();
		lastFrame = now;

		// Focus loss clears held keys so alt-tab cannot leave the player walking.
		if (gameWindow && !glfwGetWindowAttrib(gameWindow, GLFW_FOCUSED))
			ClearGameplayInput();
		else if (gameWindow)
			keys[GameInput::Sprint] = glfwGetKey(gameWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
			                          glfwGetKey(gameWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
		walking = false;

		if (paused || questJournal.IsOpen())
			return;
		if (inFirstLevel)
		{
			if (!firstLevel.IsSimulationPaused())
			{
				const float townStep = std::min(realDelta, .10f);
				for (int i = 0; i < PersonCount; ++i)
					if (people[i].actor.IsEnabled())
						UpdatePerson(i, townStep);
				UpdateVillageLife(townStep);
			}
			if (firstLevel.Update(realDelta, keys))
				ClearGameplayInput();
			return;
		}

		elapsed += realDelta;
		travelNoticeTime = std::max(0.f, travelNoticeTime - realDelta);
		RebuildTreeSpatialData();
		// Preserve ordinary slow frames, but discard long stalls such as a debugger stop.
		float remaining = std::min(realDelta, .25f);

		while (remaining > 0)
		{
			// Small collision steps prevent a slow frame from jumping through obstacles.
			float dt = std::min(remaining, 1.f / 120.f);
			remaining -= dt;

			firstLevel.World().Advance(dt);
			tutorialScene.Update(dt);

			camera = player;
		}
	}

	void WindowKey(GLFWwindow*, int key, int, int action, int)
	{
		if (action == GLFW_REPEAT)
			return;
		if (key == GLFW_KEY_F9)
		{
			if (action == GLFW_PRESS)
				SpecialKeyDown(key, 0, 0);
			return;
		}
		int mapped = key == GLFW_KEY_ESCAPE ? 27 : key;
		if (mapped < GLFW_KEY_SPACE || mapped > GLFW_KEY_GRAVE_ACCENT)
		{
			if (mapped != 27)
				return;
		}
		if (action == GLFW_PRESS)
			KeyDown(static_cast<unsigned char>(mapped), 0, 0);
		else if (action == GLFW_RELEASE)
			KeyUp(static_cast<unsigned char>(mapped), 0, 0);
	}

	void FocusChanged(GLFWwindow*, int focused)
	{
		if (!focused)
		{
			ClearGameplayInput();
			walking = false;
		}
	}

	void Resize(int w, int h)
	{
		const int units = std::min(w / ViewWidth, h / ViewHeight);
		if (units > 0)
		{
			width = units * ViewWidth;
			height = units * ViewHeight;
			outputX = (w - width) / 2;
			outputY = (h - height) / 2;
			if (renderer)
				renderer->SetOutputOrigin(outputX, outputY);
		}
	}

	void Close()
	{
		monitorServer.Stop();
		villageModels.Save();
		delete renderer;
		renderer = nullptr;
	}
}

int main()
{
	glfwSetErrorCallback(
	    [](int code, const char* message)
	    {
		    std::cerr << "GLFW " << code << ": " << message << '\n';
	    });
	if (!glfwInit())
		return 1;
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
#ifdef __APPLE__
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#else
	// Preserve the original FreeGLUT compatibility profile on existing platforms.
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_COMPAT_PROFILE);
#endif
	glfwWindowHint(GLFW_SAMPLES, 0);
	// Keep the original pixel budget instead of multiplying GPU work on Retina displays.
	glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_FALSE);
	glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
	glfwWindowHint(GLFW_DEPTH_BITS, 0);
	glfwWindowHint(GLFW_STENCIL_BITS, 0);
	glfwWindowHint(GLFW_ALPHA_BITS, 0);
	int workX = 0, workY = 0, workWidth = 0, workHeight = 0;
	if (GLFWmonitor* monitor = glfwGetPrimaryMonitor())
	{
		glfwGetMonitorWorkarea(monitor, &workX, &workY, &workWidth, &workHeight);
		const int units = std::min(
		    {DefaultViewUnits, (workWidth - 32) / ViewWidth, (workHeight - 80) / ViewHeight});
		if (units > 0)
		{
			width = units * ViewWidth;
			height = units * ViewHeight;
		}
	}
	gameWindow =
	    glfwCreateWindow(width, height, "Reedmere - The First Uncharted Step", nullptr, nullptr);
	if (!gameWindow)
	{
		glfwTerminate();
		return 1;
	}
	glfwMakeContextCurrent(gameWindow);
	glfwSwapInterval(1);
	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3)
	{
		std::cerr << "OpenGL 3.3 is required.\n";
		glfwDestroyWindow(gameWindow);
		gameWindow = nullptr;
		glfwTerminate();
		return 1;
	}
	// Some drivers expose a benign core-profile error during loader initialization.
	glGetError();
	glfwSetWindowAspectRatio(gameWindow, ViewWidth, ViewHeight);
	glfwSetWindowSizeLimits(
	    gameWindow, std::min(width, 1024), std::min(height, 576), GLFW_DONT_CARE, GLFW_DONT_CARE);
	if (workWidth > 0 && workHeight > 0)
		glfwSetWindowPos(
		    gameWindow, workX + (workWidth - width) / 2, workY + (workHeight - height) / 2);
	glfwSetFramebufferSizeCallback(gameWindow,
	                               [](GLFWwindow*, int w, int h)
	                               {
		                               Resize(w, h);
	                               });
	glfwSetKeyCallback(gameWindow, WindowKey);
	glfwSetWindowFocusCallback(gameWindow, FocusChanged);
	int pixelWidth = 0, pixelHeight = 0;
	glfwGetFramebufferSize(gameWindow, &pixelWidth, &pixelHeight);
	Resize(pixelWidth, pixelHeight);

	renderer = new Renderer(width, height);
	renderer->SetOutputOrigin(outputX, outputY);
	if (!renderer->IsInitialized())
	{
		std::cerr << "Shader or font initialization failed. Check Shaders/ and Fonts/.\n";
		Close();
		glfwDestroyWindow(gameWindow);
		gameWindow = nullptr;
		glfwTerminate();
		return 1;
	}
	BuildTutorialForest();
	BuildTutorialScene();
	AddPauseMenu(tutorialScene);
	AddPauseMenu(firstLevel.Scene());
	Reset();
	monitorServer.Start();
	PublishMonitorState();
	lastFrame = FrameClock::now();
	while (!glfwWindowShouldClose(gameWindow))
	{
		glfwPollEvents();
		int framebufferWidth = 0, framebufferHeight = 0;
		glfwGetFramebufferSize(gameWindow, &framebufferWidth, &framebufferHeight);
		if (framebufferWidth == 0 || framebufferHeight == 0)
		{
			glfwWaitEventsTimeout(.05);
			lastFrame = FrameClock::now();
			continue;
		}
		RenderScene();
	}
	// Destroy GPU resources while the GLFW context is still current.
	Close();
	glfwDestroyWindow(gameWindow);
	gameWindow = nullptr;
	glfwTerminate();
	return 0;
}
