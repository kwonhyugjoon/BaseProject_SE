#pragma once
#include "Renderer.h"
#include <cstdint>

namespace WorldTravel
{
	constexpr Point VillageGate = {97, 99};
	constexpr Point VillageLanding = {95.5f, 99};
	constexpr int Columns = 48, Rows = 40;
	constexpr int VisualMargin = 96;
	constexpr Point NearGate = {23, 23};
	constexpr Point FarGate = {73, 57};
	constexpr Point SurveyStone = {49, 41};

	inline float SceneryVariation(int x, int y, uint32_t channel)
	{
		uint32_t value = static_cast<uint32_t>(x) * 374761393u +
		                 static_cast<uint32_t>(y) * 668265263u + channel * 2246822519u;
		value = (value ^ (value >> 13)) * 1274126177u;
		return static_cast<float>((value ^ (value >> 16)) & 0xffffu) / 65536.f;
	}

	enum class Region
	{
		None,
		Village,
		Passage,
		Basin,
		EchoHall,
		StoneRidge,
		MistShore,
		DwarfMine,
		DwarfCity,
		Highlands,
		DragonRoost,
		TidalRuins,
		Confluence,
		Boundary,
		Count
	};

	struct ExitLink
	{
		Point position;
		Region destination;
	};

	inline const std::vector<ExitLink>& Exits(Region region)
	{
		static const std::vector<ExitLink> links[] = {
		    {},
		    {{VillageGate, Region::Passage}},
		    {{NearGate, Region::Village}, {FarGate, Region::Basin}},
		    {{NearGate, Region::Passage},
		     {FarGate, Region::EchoHall},
		     {{73, 23}, Region::DwarfMine},
		     {{49, 57}, Region::Highlands},
		     {{25, 57}, Region::Confluence}},
		    {{NearGate, Region::Basin},
		     {{73, 41}, Region::StoneRidge},
		     {{49, 57}, Region::MistShore}},
		    {{NearGate, Region::EchoHall},
		     {FarGate, Region::DwarfMine},
		     {{73, 23}, Region::DragonRoost}},
		    {{NearGate, Region::EchoHall},
		     {FarGate, Region::TidalRuins},
		     {{49, 57}, Region::Confluence}},
		    {{NearGate, Region::StoneRidge},
		     {FarGate, Region::DwarfCity},
		     {{73, 23}, Region::Basin}},
		    {{NearGate, Region::DwarfMine}, {FarGate, Region::Confluence}},
		    {{NearGate, Region::Basin},
		     {FarGate, Region::DragonRoost},
		     {{73, 23}, Region::Confluence}},
		    {{NearGate, Region::Highlands}, {FarGate, Region::StoneRidge}},
		    {{NearGate, Region::MistShore}},
		    {{NearGate, Region::Basin},
		     {{73, 23}, Region::DwarfCity},
		     {FarGate, Region::Highlands},
		     {{23, 57}, Region::MistShore},
		     {{49, 23}, Region::Boundary}},
		    {{NearGate, Region::Confluence}}};
		return links[static_cast<int>(region)];
	}

	inline bool IsPassage(Region region)
	{
		return region == Region::Passage || region == Region::EchoHall;
	}

	inline bool IsPeaceful(Region region)
	{
		return region == Region::DwarfCity || region == Region::DragonRoost ||
		       region == Region::Confluence;
	}

	inline const wchar_t* Name(Region region)
	{
		static const wchar_t* names[] = {L"",
		                                 L"갈대여울",
		                                 L"옛 드워프 교역로",
		                                 L"솔바람 분지",
		                                 L"메아리 숲길",
		                                 L"돌등성이 전초지",
		                                 L"안개 호숫가",
		                                 L"깊은돌 폐광길",
		                                 L"깊은돌 도시 앞마당",
		                                 L"바람등 고원",
		                                 L"잿빛 날개 쉼터",
		                                 L"침수 신전",
		                                 L"갈림물 서고",
		                                 L"세계의 경계"};
		return names[static_cast<int>(region)];
	}

	inline const char* Key(Region region)
	{
		static const char* keys[] = {"",
		                             "tutorial",
		                             "first_level",
		                             "basin",
		                             "echo_hall",
		                             "stone_ridge",
		                             "mist_shore",
		                             "dwarf_mine",
		                             "dwarf_city",
		                             "highlands",
		                             "dragon_roost",
		                             "tidal_ruins",
		                             "confluence",
		                             "boundary"};
		return keys[static_cast<int>(region)];
	}

	inline bool OuterEdge(Point p, float width, float height, float margin)
	{
		return p.x < margin || p.y < margin || p.x > width - margin || p.y > height - margin;
	}

	struct ReturnTrail
	{
		Point lastSafe = {18, 50};

		bool ReturnIfLost(Point& position, float width, float height)
		{
			if (OuterEdge(position, width, height, 4))
			{
				position = lastSafe;
				return true;
			}
			if (!OuterEdge(position, width, height, 12))
				lastSafe = position;
			return false;
		}
	};

	inline void DrawGate(Renderer& r, Point p, bool daylight)
	{
		r.SoftEllipse(p.x, p.y + 4, 48, 16, {.02f, .03f, .03f, .5f});
		r.Polygon({{p.x - 43, p.y},
		           {p.x - 42, p.y - 61},
		           {p.x - 19, p.y - 88},
		           {p.x + 24, p.y - 88},
		           {p.x + 47, p.y - 59},
		           {p.x + 47, p.y}},
		          {.35f, .38f, .34f, 1},
		          Material::Stone);
		r.Polygon({{p.x - 27, p.y},
		           {p.x - 27, p.y - 54},
		           {p.x - 14, p.y - 72},
		           {p.x + 16, p.y - 72},
		           {p.x + 31, p.y - 53},
		           {p.x + 31, p.y}},
		          {.45f, .45f, .38f, 1},
		          Material::Stone);
		r.Polygon({{p.x - 22, p.y},
		           {p.x - 22, p.y - 51},
		           {p.x - 11, p.y - 66},
		           {p.x + 13, p.y - 66},
		           {p.x + 25, p.y - 50},
		           {p.x + 25, p.y}},
		          daylight ? Color{.27f, .28f, .21f, 1} : Color{.062f, .10f, .11f, 1},
		          Material::GateDepth,
		          {{-1, 0}, {-1, .76f}, {-.52f, 1}, {.52f, 1}, {1, .76f}, {1, 0}});
		r.SoftEllipse(p.x + 1, p.y - 79, 17, 12, {.37f, .81f, .69f, .28f});
		r.Polygon(
		    {{p.x + 1, p.y - 86}, {p.x + 7, p.y - 79}, {p.x + 1, p.y - 74}, {p.x - 5, p.y - 79}},
		    {.48f, .82f, .68f, 1});
		r.Rect(p.x - 59, p.y - 31, 4, 34, {.34f, .24f, .14f, 1});
		r.SoftEllipse(p.x - 55, p.y - 36, 21, 25, {1.42f, .55f, .15f, .24f});
		r.Polygon({{p.x - 65, p.y - 54},
		           {p.x - 48, p.y - 54},
		           {p.x - 50, p.y - 25},
		           {p.x - 63, p.y - 25}},
		          {.98f, .48f, .12f, .95f},
		          Material::Flame,
		          {{-1, 1}, {1, 1}, {1, 0}, {-1, 0}});
	}
}
