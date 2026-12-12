#include "stdafx.h"
#include "FirstLevel.h"
#include "RainVisual.h"
#include "GameSave.h"
#include "QuestJournal.h"
#include "MonitorState.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <iostream>
#include <iterator>

namespace
{
	using Ending = QuestJournal::Ending;

	float Distance(Point a, Point b)
	{
		return std::hypot(a.x - b.x, a.y - b.y);
	}

	const Point Camp = WorldTravel::NearGate;
	const Color Cream = {.94f, .90f, .76f, 1};
	const Color Gold = {.98f, .73f, .36f, 1};
	constexpr int RecoveryCost = 6;
	constexpr int RevivalCost = 15;
	constexpr int SwordAttack = 4;
	constexpr int CoatDefense = 2;
	constexpr int GearCosts[] = {3, 4};
	constexpr float WatchInnerRange = 1.35f, WatchOuterRange = 4.2f;
	constexpr int PondOffsets[][2] = {
	    {-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}};
	const wchar_t* const GearNames[] = {L"여행 검", L"보강 외투"};
}

FirstLevel::FirstLevel(QuestJournal& journal)
    : m_Journal(journal), m_PlayerActor(m_Scene.World().AddChild("Player", Camp)),
      m_StaticActors(m_Scene.World().AddChild("Terrain")),
      m_EnemyActors(m_Scene.World().AddChild("Enemies")),
      m_DropActors(m_Scene.World().AddChild("Drops")), m_Player(m_PlayerActor.Position())
{
	Actor& rain = m_Scene.World().AddChild("Rain");
	rain.SetLayer(ActorLayer::Effect);
	rain.SetDraw(
	    [this](Actor&, Renderer& r)
	    {
		    RainVisual::Draw(
		        r,
		        m_Camera,
		        m_Width,
		        m_Height,
		        [this](Point point, float z)
		        {
			        Point pixel = Project(point, m_Width, m_Height);
			        pixel.y -= z * 23.f;
			        return pixel;
		        },
		        [this](Point point)
		        {
			        const int cell = Cell(point);
			        return RainVisual::Surface{0, cell >= 0 && m_Tiles[cell] == Tile::Water};
		        });
	    });
	m_Scene.UI().AddChild("HUD").SetDraw(
	    [this](Actor&, Renderer& renderer)
	    {
		    DrawHud(renderer, m_Width, m_Height, m_Paused);
	    });
}

const FirstLevel::EnemyStats& FirstLevel::Stats(EnemyKind kind)
{
	static const EnemyStats stats[] = {
	    {24, 5, 15, 3, 1.65f, 1.5f, .5f, 1.2f, {.3f, .6f, .3f, 1}},
	    {36, 7, 22, 5, 2.2f, 1.7f, .65f, 1.4f, {.62f, .25f, .18f, 1}},
	    {28, 6, 20, 5, 1.9f, 8.f, .9f, 2.f, {.35f, .48f, .22f, 1}},
	    {32, 6, 26, 7, 1.5f, 7.f, 1.15f, 2.4f, {.56f, .3f, .70f, 1}},
	    {28, 7, 20, 3, 2.6f, 4.f, .7f, 2.1f, {.44f, .47f, .42f, 1}},
	    {38, 6, 24, 4, 1.35f, 1.5f, .85f, 1.8f, {.57f, .46f, .25f, 1}},
	    {56, 10, 36, 6, 1.1f, 3.6f, 1.3f, 2.8f, {.46f, .52f, .50f, 1}},
	    {46, 8, 30, 6, 1.8f, 5.f, 1.f, 2.6f, {.30f, .48f, .51f, 1}},
	    {30, 6, 28, 5, 2.3f, 7.f, 1.1f, 2.5f, {.58f, .85f, .89f, 1}},
	    {34, 8, 32, 6, 1.4f, 6.f, 1.4f, 4.5f, {.94f, .38f, .13f, 1}},
	    {44, 9, 31, 5, 1.5f, 2.1f, .95f, 2.3f, {.47f, .62f, .49f, 1}},
	    {30, 7, 29, 5, 1.8f, 6.f, 1.25f, 4.1f, {.47f, .78f, .94f, 1}},
	    {58, 13, 42, 8, 1.35f, WatchOuterRange, 1.25f, 3.2f, {.63f, .47f, .73f, 1}}};
	return stats[static_cast<int>(kind)];
}

void FirstLevel::CaptureMonitorState(MonitorSnapshot& snapshot) const
{
	snapshot.huntingLoaded = m_Initialized;
	const char* kinds[] = {"slime",
	                       "bandit",
	                       "archer",
	                       "priest",
	                       "wolf",
	                       "beetle",
	                       "guardian",
	                       "scale_lizard",
	                       "wind_sprite",
	                       "emberling",
	                       "tidal_crab",
	                       "echo_jelly",
	                       "boundary_watcher"};
	const char* names[] = {"슬라임",
	                       "도적",
	                       "궁수",
	                       "타락한 사제",
	                       "숲 늑대",
	                       "광맥 갑충",
	                       "고장 난 석재 수호체",
	                       "능선 비늘도마뱀",
	                       "바람 정령",
	                       "열맥 불씨",
	                       "조수 집게",
	                       "메아리 해파리",
	                       "경계 파수체"};
	for (size_t i = 0; i < snapshot.mobs.size(); ++i)
	{
		snapshot.mobs[i] = {};
		snapshot.mobs[i].kind = kinds[i];
		snapshot.mobs[i].name = names[i];
	}
	for (const auto& enemy : m_Enemies)
	{
		auto& count = snapshot.mobs[static_cast<size_t>(enemy.kind)];
		++count.total;
		if (enemy.hp > 0)
			++count.alive;
	}

	const Region areas[] = {Region::StoneRidge,
	                        Region::DwarfCity,
	                        Region::DwarfCity,
	                        Region::Highlands,
	                        Region::DragonRoost,
	                        Region::MistShore,
	                        Region::Confluence};
	const Point positions[] = {{55, 41},
	                           WorldTravel::SurveyStone,
	                           {57, 43},
	                           {55, 41},
	                           WorldTravel::SurveyStone,
	                           {55, 41},
	                           {55, 41}};
	const char* ids[] = {"Dwarf/Torvik",
	                     "Dwarf/Bryn",
	                     "Dwarf/Dorna",
	                     "Highlands/Sera",
	                     "Dragon/Arken",
	                     "Coast/Naru",
	                     "Confluence/Isol"};
	const char* labels[] = {"파수꾼 토르빅",
	                        "기록관 브린",
	                        "대장장이 도르나",
	                        "길잡이 세라",
	                        "고룡 아르켄",
	                        "등대지기 나루",
	                        "기록지기 이솔"};
	for (size_t i = 0; i < std::size(areas); ++i)
	{
		bool active =
		    m_Initialized && m_Region == areas[i] && snapshot.scene == WorldTravel::Key(areas[i]);
		Actor* node = active ? m_StaticActors.Find(ids[i]) : nullptr;
		MonitorNpc npc;
		npc.id = ids[i];
		npc.name = labels[i];
		npc.villageId = i < 3    ? "deepstone"
		                : i < 5  ? "highlands"
		                : i == 5 ? "mist_shore"
		                         : "confluence";
		npc.routine = i == 2 ? "대장간 안내" : "기록과 길 안내";
		npc.state = !active ? "inactive_area"
		            : IsStoryOpen() &&
		                    Distance(m_Player, node ? node->WorldPosition() : positions[i]) < 2.5f
		                ? "talking"
		            : snapshot.paused ? "paused"
		                              : "standing";
		Point position = node ? node->WorldPosition() : positions[i];
		npc.x = position.x;
		npc.y = position.y;
		npc.visible = node && node->IsVisible();
		npc.enabled = node && node->IsEnabled();
		if (node && !node->IsEnabled())
			npc.state = "disabled";
		snapshot.npcs.push_back(npc);
	}
	MonitorVillage city;
	city.id = "deepstone";
	city.name = "깊은돌 도시와 전초지";
	city.population = 3;
	city.weather = MonitorUtf8(
	    WorldDetails::WeatherName(WorldDetails::WeatherAt(Region::DwarfCity, m_World.seconds)));
	city.mood = m_Journal.DwarfChoice() == 1   ? "교역 재개를 준비함"
	            : m_Journal.DwarfChoice() == 2 ? "안전 점검에 집중함"
	                                           : "신중한 환대";
	city.disposition = m_Journal.DwarfChoice() == 1   ? "감시 아래 교류"
	                   : m_Journal.DwarfChoice() == 2 ? "봉인 유지와 기록 보존"
	                                                  : "기록을 통해 판단";
	city.rumorsImplemented = true;
	city.rumors = {m_Journal.DwarfChoice() == 1   ? "분지 지름길의 감시 등불이 다시 켜졌다."
	               : m_Journal.DwarfChoice() == 2 ? "지름길 봉인은 유지되고 산길 교역은 계속된다."
	                                              : "폐광 수호체가 광부의 귀환 신호를 기다린다."};
	snapshot.villages.push_back(city);
	MonitorVillage highlands;
	highlands.id = "highlands";
	highlands.name = "바람등 고원과 쉼터";
	highlands.population = 2;
	highlands.weather = MonitorUtf8(
	    WorldDetails::WeatherName(WorldDetails::WeatherAt(Region::Highlands, m_World.seconds)));
	highlands.mood = m_Journal.DragonChoice() == 3 ? "서로 거리를 지킴"
	                 : m_Journal.DragonChoice()    ? "경계의 기억을 나눔"
	                                               : "낯선 발걸음을 관찰함";
	highlands.disposition = m_Journal.DragonChoice() == 1   ? "서식지 보존 협약"
	                        : m_Journal.DragonChoice() == 2 ? "관찰자 인정"
	                        : m_Journal.DragonChoice() == 3 ? "바람길 통행 거부"
	                                                        : "아직 판단하지 않음";
	highlands.rumorsImplemented = true;
	highlands.rumors = {
	    m_Journal.DragonChoice() == 3 ? "바람길은 닫혀 있지만 고원으로 돌아갈 수 있다."
	    : m_Journal.DragonChoice()    ? "고룡이 돌등성이 바람길을 열었다."
	                                  : "비늘은 전쟁이 아니라 탈피의 흔적이라는 이야기가 돈다."};
	snapshot.villages.push_back(highlands);

	MonitorVillage coast;
	coast.id = "mist_shore";
	coast.name = "안개 호숫가";
	coast.population = 1;
	coast.weather = MonitorUtf8(
	    WorldDetails::WeatherName(WorldDetails::WeatherAt(Region::MistShore, m_World.seconds)));
	const int coastChoice = m_Journal.CoastChoice();
	coast.mood = coastChoice == 1   ? "응답을 기다림"
	             : coastChoice == 2 ? "잔잔함"
	                                : "같은 꿈에 술렁임";
	coast.disposition = coastChoice == 1   ? "조심스러운 접촉"
	                    : coastChoice == 2 ? "연결 중단"
	                                       : "기록을 조사 중";
	coast.rumorsImplemented = true;
	coast.rumors = {coastChoice == 1   ? "썰물의 신전에서 짧은 인사가 돌아왔다."
	                : coastChoice == 2 ? "등대 아래에 닿던 울림이 멎었다."
	                                   : "주민들이 같은 꿈에서 물 아래의 목소리를 들었다."};
	snapshot.villages.push_back(coast);

	using Stage = QuestJournal::ConfluenceStage;
	const Stage progress = m_Journal.ConfluenceProgress();
	MonitorVillage archive;
	archive.id = "confluence";
	archive.name = "갈림물 서고";
	archive.population = 1;
	archive.mood = progress == Stage::Locked     ? "서고 닫힘"
	               : progress == Stage::Complete ? "겹지도 열람"
	                                             : "기록 대조 준비";
	archive.disposition = "지역의 허락을 따른 통행";
	archive.rumorsImplemented = true;
	if (progress == Stage::Locked)
		archive.rumors.push_back("서로 다른 두 지역의 기록이 모여야 서고를 연다.");
	else if (progress != Stage::Complete)
		archive.rumors.push_back("이솔이 분지의 옛 서고를 열고 기록자를 기다린다.");
	else
	{
		archive.rumors.push_back("겹지도에 세 갈래 길과 돌아올 표식이 함께 드러났다.");
		switch (m_Journal.SealDecision())
		{
		case Ending::Preserve:
			archive.rumors.push_back("봉인은 유지된다. 기록은 전령이 기존 길로 나른다.");
			break;
		case Ending::Open:
			archive.rumors.push_back("경계를 열자 낯선 목소리가 들리고 파수체가 더 멀리 추격한다.");
			break;
		case Ending::Exchange:
			archive.rumors.push_back("세 지역이 정해진 시각에 함께 문을 지키기로 했다.");
			break;
		default:
			archive.rumors.push_back(m_Journal.BoundaryProgress() ==
			                                 QuestJournal::BoundaryStage::Complete
			                             ? "원정대가 봉인의 원리와 위험을 기록했다."
			                             : "겹지도가 가리킨 북쪽 길로 경계 원정을 떠날 수 있다.");
			break;
		}
		if (m_Journal.DwarfChoice())
			archive.rumors.push_back(m_Journal.CanTravel(Region::Confluence, Region::DwarfCity)
			                             ? "드워프가 감시 아래 도시 연락문을 열었다."
			                             : "드워프는 도시 연락문의 봉인을 유지한다.");
		if (m_Journal.DragonChoice())
			archive.rumors.push_back(m_Journal.CanTravel(Region::Confluence, Region::Highlands)
			                             ? "고원이 서고의 바람 계단을 안내한다."
			                             : "아르켄의 뜻에 따라 바람 계단은 닫혀 있다.");
		if (m_Journal.CoastChoice())
			archive.rumors.push_back(m_Journal.CanTravel(Region::Confluence, Region::MistShore)
			                             ? "나루가 등불을 걸어 호숫가 연락길을 알렸다."
			                             : "호숫가는 연락길을 닫고 기존 길로 왕래한다.");
	}
	snapshot.villages.push_back(archive);
}

int FirstLevel::AttackPower() const
{
	return 12 + (m_Level - 1) * 4 + (m_Gear[0] == GearState::Equipped ? SwordAttack : 0);
}

int FirstLevel::MaxHp() const
{
	return 100 + (m_Level - 1) * 15;
}

int FirstLevel::Defense() const
{
	return m_Level - 1 + (m_Gear[1] == GearState::Equipped ? CoatDefense : 0);
}

int FirstLevel::ExperienceAt(int level)
{
	return 15 * level * (level - 1);
}

uint32_t FirstLevel::Random()
{
	m_Random ^= m_Random << 13;
	m_Random ^= m_Random >> 17;
	m_Random ^= m_Random << 5;
	return m_Random;
}

int FirstLevel::Cell(Point p) const
{
	int x = static_cast<int>(std::floor(p.x / TileSize));
	int y = static_cast<int>(std::floor(p.y / TileSize));
	return x >= 0 && y >= 0 && x < Columns && y < Rows ? y * Columns + x : -1;
}

Point FirstLevel::Center(int cell) const
{
	return {(cell % Columns + .5f) * TileSize, (cell / Columns + .5f) * TileSize};
}

bool FirstLevel::Connected() const
{
	std::array<bool, Columns * Rows> seen = {};
	std::queue<int> queue;
	int start = Cell(Camp);
	queue.push(start);
	seen[start] = true;
	int count = 0;
	while (!queue.empty())
	{
		int cell = queue.front();
		queue.pop();
		++count;
		for (int next : {cell - 1, cell + 1, cell - Columns, cell + Columns})
		{
			if (next < 0 || next >= Columns * Rows || seen[next] || m_Tiles[next] != Tile::Ground)
				continue;
			if (std::abs(next % Columns - cell % Columns) +
			        std::abs(next / Columns - cell / Columns) !=
			    1)
				continue;
			seen[next] = true;
			queue.push(next);
		}
	}
	return count == std::count(m_Tiles.begin(), m_Tiles.end(), Tile::Ground);
}

bool FirstLevel::NeighborPathsConnected(int cell) const
{
	// Generate removes an interior cell from a connected map with blocked borders.
	// Ring bits run clockwise from north; even bits are the four ground neighbors.
	const Tile* tiles = m_Tiles.data();
	const int ring[] = {
	    -Columns, -Columns + 1, 1, Columns + 1, Columns, Columns - 1, -1, -Columns - 1};
	unsigned ground = 0;
	for (int i = 0; i < 8; ++i)
		if (tiles[cell + ring[i]] == Tile::Ground)
			ground |= 1u << i;

	unsigned targets = ground & 0x55u;
	unsigned reached = targets & (~targets + 1u);
	for (;;)
	{
		unsigned adjacent = (reached << 1) | (reached >> 7) | (reached >> 1) | (reached << 7);
		unsigned expanded = (reached | adjacent) & ground;
		if (expanded == reached)
			break;
		reached = expanded;
	}
	if ((reached & targets) == targets)
		return true;

	// A removed cell can only separate its ground neighbors; stop once they meet.
	int goals[4], goalCount = 0, start = -1, fewestNeighbors = 5;
	const int offsets[] = {-Columns, 1, Columns, -1};
	for (int offset : offsets)
	{
		int neighbor = cell + offset;
		if (tiles[neighbor] != Tile::Ground)
			continue;
		goals[goalCount++] = neighbor;
		int degree = 0;
		for (int next : offsets)
			degree += tiles[neighbor + next] == Tile::Ground;
		if (degree < fewestNeighbors)
		{
			fewestNeighbors = degree;
			start = neighbor;
		}
	}

	bool seen[Columns * Rows] = {};
	int pending[Columns * Rows];
	int read = 0, write = 0, found = 0;
	pending[write++] = start;
	seen[start] = true;
	while (read < write)
	{
		int current = pending[read++];
		for (int i = 0; i < goalCount; ++i)
			found += current == goals[i];
		if (found == goalCount)
			return true;
		for (int offset : offsets)
		{
			int next = current + offset;
			if (next < 0 || next >= Columns * Rows || seen[next] || tiles[next] != Tile::Ground ||
			    std::abs(next % Columns - current % Columns) +
			            std::abs(next / Columns - current / Columns) !=
			        1)
				continue;
			seen[next] = true;
			pending[write++] = next;
		}
	}
	return false;
}

void FirstLevel::Generate()
{
	m_Tiles.fill(Tile::Ground);
	for (int y = 0; y < Rows; ++y)
		for (int x = 0; x < Columns; ++x)
			if (!x || !y || x == Columns - 1 || y == Rows - 1)
				m_Tiles[y * Columns + x] = Tile::Tree;
	// Reject every obstacle that would isolate any traversable cell.
	const bool peaceful = WorldTravel::IsPeaceful(m_Region);
	for (int i = 0; !peaceful && i < 2600 * Columns * Rows / (96 * 80); ++i)
	{
		int x = 1 + Random() % (Columns - 2), y = 1 + Random() % (Rows - 2);
		int cell = y * Columns + x;
		if (SafeExit(Center(cell)) || OnTravelRoad(Center(cell)) || m_Tiles[cell] != Tile::Ground)
			continue;
		m_Tiles[cell] = static_cast<Tile>(1 + Random() % 3);
		if (!NeighborPathsConnected(cell))
			m_Tiles[cell] = Tile::Ground;
	}
	for (auto& tile : m_Tiles)
	{
		if (((m_Region == Region::StoneRidge || m_Region == Region::Highlands) &&
		     tile == Tile::Water) ||
		    ((m_Region == Region::DwarfMine || m_Region == Region::Boundary) &&
		     (tile == Tile::Water || tile == Tile::Tree)))
			tile = Tile::Rock;
		else if ((m_Region == Region::MistShore || m_Region == Region::TidalRuins) &&
		         tile == Tile::Rock)
			tile = Tile::Water;
	}
	m_Enemies.clear();
	m_EnemyActors.ClearChildren();
	if (peaceful)
	{
		m_FlowTarget = -1;
		return;
	}
	std::vector<int> spawnCells;
	for (int i = 0; i < Columns * Rows; ++i)
		if (m_Tiles[i] == Tile::Ground && !SafeExit(Center(i), 12))
			spawnCells.push_back(i);
	// Deterministic shuffle; each spawn is a distinct, reachable cell center.
	for (size_t i = spawnCells.size(); i > 1; --i)
		std::swap(spawnCells[i - 1], spawnCells[Random() % i]);
	// Each 12x10 sector has up to three enemies; regional cooperation quiets boundary echoes.
	std::array<int, (Columns / 12) * (Rows / 10)> counts = {};
	const bool quiet[] = {m_Journal.DwarfChoice() == 1,
	                      m_Journal.DragonChoice() == 1 || m_Journal.DragonChoice() == 2,
	                      m_Journal.CoastChoice() == 1};
	for (int cell : spawnCells)
	{
		int sector = (cell / Columns / 10) * (Columns / 12) + cell % Columns / 12;
		if (counts[sector] >= 3)
			continue;
		++counts[sector];
		Point p = Center(cell);
		static const EnemyKind road[] = {EnemyKind::Bandit, EnemyKind::Archer, EnemyKind::Wolf};
		static const EnemyKind ridge[] = {
		    EnemyKind::Wolf, EnemyKind::Beetle, EnemyKind::Bandit, EnemyKind::Archer};
		static const EnemyKind mine[] = {EnemyKind::Beetle, EnemyKind::Guardian};
		static const EnemyKind highland[] = {
		    EnemyKind::ScaleLizard, EnemyKind::WindSprite, EnemyKind::Emberling};
		static const EnemyKind shore[] = {EnemyKind::TidalCrab, EnemyKind::EchoJelly};
		static const EnemyKind boundary[] = {
		    EnemyKind::Guardian, EnemyKind::WindSprite, EnemyKind::EchoJelly};
		EnemyKind kind;
		if (WorldTravel::IsPassage(m_Region))
			kind = road[m_Enemies.size() % 3];
		else if (m_Region == Region::StoneRidge)
			kind = ridge[m_Enemies.size() % 4];
		else if (m_Region == Region::DwarfMine)
			kind = mine[m_Enemies.size() % 2];
		else if (m_Region == Region::Highlands)
			kind = highland[m_Enemies.size() % 3];
		else if (m_Region == Region::MistShore || m_Region == Region::TidalRuins)
			kind = shore[m_Enemies.size() % 2];
		else if (m_Region == Region::Boundary)
		{
			if (counts[sector] == 1)
				kind = EnemyKind::BoundaryWatcher;
			else if (quiet[sector % 3])
				continue;
			else
				kind = boundary[sector % 3];
		}
		else
		{
			kind = static_cast<EnemyKind>(m_Enemies.size() % 4);
			if (Distance(p, Camp) < 20)
				kind = EnemyKind::Slime;
		}
		const char* names[] = {"Slime/",
		                       "Bandit/",
		                       "Archer/",
		                       "Priest/",
		                       "Wolf/",
		                       "Beetle/",
		                       "Guardian/",
		                       "ScaleLizard/",
		                       "WindSprite/",
		                       "Emberling/",
		                       "TidalCrab/",
		                       "EchoJelly/",
		                       "BoundaryWatcher/"};
		Actor& actor = m_EnemyActors.AddChild(
		    names[static_cast<int>(kind)] + std::to_string(m_Enemies.size()), p);
		m_Enemies.emplace_back(actor, p, kind);
		const auto respawn = m_World.FindRespawn(m_Region, cell, static_cast<int>(kind));
		if (respawn != m_World.respawns.end())
		{
			m_Enemies.back().hp = 0;
			m_Enemies.back().respawn = respawn->readyAt;
			actor.SetVisible(false);
		}
	}
	m_FlowTarget = -1;
}

void FirstLevel::ResetProgress()
{
	m_World = {};
	m_Level = 1;
	m_Experience = 0;
	m_Hp = 100;
	m_Coins = m_Shards = m_Kills = 0;
	m_Materials.fill(0);
	m_Gear.fill(GearState::Unmade);
	m_RevivalDebt = 0;
}

bool FirstLevel::CanSave() const
{
	return !IsStoryOpen() && m_TrialWaves == 0 && m_Hp > 0;
}

Point FirstLevel::PlayerPosition() const
{
	return m_Player;
}

GameSave::Progress FirstLevel::CaptureProgress() const
{
	return {m_Experience,
	        m_Hp,
	        m_Coins,
	        m_Shards,
	        m_Kills,
	        m_RevivalDebt,
	        m_Materials,
	        {static_cast<int>(m_Gear[0]), static_cast<int>(m_Gear[1])}};
}

void FirstLevel::RestoreProgress(const GameSave::Progress& progress)
{
	m_Level = 1;
	m_Experience = progress.experience;
	while (m_Level < 10 && m_Experience >= ExperienceAt(m_Level + 1))
		++m_Level;
	m_Hp = std::min(progress.health, MaxHp());
	m_Coins = progress.coins;
	m_Shards = progress.shards;
	m_Kills = progress.kills;
	m_RevivalDebt = progress.revivalDebt;
	m_Materials = progress.materials;
	for (size_t i = 0; i < m_Gear.size(); ++i)
		m_Gear[i] = static_cast<GearState>(progress.gear[i]);
}

std::vector<GameSave::GroundLoot> FirstLevel::CaptureGroundLoot() const
{
	std::vector<GameSave::GroundLoot> loot;
	loot.reserve(m_Drops.size());
	for (const auto& drop : m_Drops)
		loot.push_back({drop.actor->WorldPosition(), drop.coins, drop.shards, drop.material});
	return loot;
}

void FirstLevel::RestoreGroundLoot(const std::vector<GameSave::GroundLoot>& loot)
{
	m_Drops.clear();
	m_DropActors.ClearChildren();
	for (const auto& drop : loot)
		if (Walkable(drop.position))
			AddDrop(drop, "SavedLoot/" + std::to_string(m_Drops.size()));
}

bool FirstLevel::RestorePosition(Point position)
{
	constexpr float width = Columns * TileSize, height = Rows * TileSize;
	const bool valid = std::isfinite(position.x) && std::isfinite(position.y) &&
	                   !WorldTravel::OuterEdge(position, width, height, 4) && Walkable(position);
	m_Player = m_Camera = valid ? position : Camp;
	m_ReturnTrail.lastSafe = WorldTravel::OuterEdge(m_Player, width, height, 12) ? Camp : m_Player;
	m_FlowTarget = -1;
	return valid;
}

void FirstLevel::ClearInput()
{
	m_AttackQueued = false;
	m_Input = nullptr;
}

bool FirstLevel::IsSimulationPaused() const
{
	return m_Hp <= 0 || m_Map || m_Stats || IsStoryOpen() || m_Journal.IsOpen();
}

void FirstLevel::Reset()
{
	ResetProgress();
	ClearInput();
	m_Initialized = false;
	m_Enemies.clear();
	m_Drops.clear();
	m_Exits.clear();
	m_EnemyActors.ClearChildren();
	m_DropActors.ClearChildren();
	m_StaticActors.ClearChildren();
	m_PlayerActor.ClearChildren();
	m_SurveyStone = m_StoryContact = m_Smith = m_DragonTrace = nullptr;
	m_Dialogue.clear();
	m_DialoguePage = 0;
	m_StoryAction = StoryAction::None;
	m_ChoosingDwarf = m_ChoosingDragon = m_ChoosingCoast = m_ChoosingSeal = false;
	m_Map = m_Stats = m_Walking = false;
	m_TrialWaves = 0;
	m_TrialWindup = 0;
	m_Message.clear();
	m_RequestedExit = Exit::None;
	m_Time = m_Swing = m_AttackCooldown = m_HitCooldown = m_MessageTime = 0;
	m_FlowTarget = -1;
}

void FirstLevel::Begin(uint32_t seed, bool resetProgress, Region region, Region from)
{
	m_Region = region;
	m_RequestedExit = Exit::None;
	m_ReturnedFromEdge = false;
	m_Seed = seed ? seed : 1;
	m_Random = m_Seed;
	if (resetProgress)
		ResetProgress();
	ClearInput();
	m_Models.Load();
	m_Initialized = true;
	m_Player = Camp;
	for (const auto& exit : WorldTravel::Exits(region))
		if (exit.destination == from)
			m_Player = exit.position;
	m_Camera = m_Player;
	m_ReturnTrail.lastSafe = m_Player;
	m_Aim = {.70710678f, .70710678f};
	m_Facing = 1;
	m_Drops.clear();
	m_DropActors.ClearChildren();
	m_Time = 0;
	m_AttackCooldown = 0;
	m_Swing = 0;
	m_HitCooldown = 0;
	m_Map = false;
	m_Stats = false;
	m_Walking = false;
	m_Dialogue.clear();
	m_DialoguePage = 0;
	m_ChoosingDwarf = false;
	m_ChoosingDragon = false;
	m_ChoosingCoast = false;
	m_ChoosingSeal = false;
	m_TrialWaves = 0;
	m_StoryAction = StoryAction::None;
	Generate();
	BuildScene();
	m_Journal.Visit(region);
	std::cout << "First level seed: " << m_Seed << "\n";
	Message(std::wstring(WorldTravel::Name(region)) + L" · M으로 출구와 목적지를 확인하세요.");
}

bool FirstLevel::SafeExit(Point position, float margin) const
{
	if (WorldTravel::IsPeaceful(m_Region))
		return true;
	if (m_Region == Region::Boundary && OnTravelRoad(position))
		return true;
	if ((m_Region == Region::StoneRidge || m_Region == Region::Highlands ||
	     m_Region == Region::MistShore) &&
	    Distance(position, {55, 41}) <= margin)
		return true;
	for (const auto& exit : WorldTravel::Exits(m_Region))
		if (Distance(position, exit.position) <= margin)
			return true;
	return !WorldTravel::IsPassage(m_Region) &&
	       Distance(position, WorldTravel::SurveyStone) <= margin;
}

bool FirstLevel::OnTravelRoad(Point position) const
{
	return TravelRoadDistance(position) < 2.8f;
}

float FirstLevel::TravelRoadDistance(Point position) const
{
	float closest = static_cast<float>((Columns + Rows) * TileSize);
	for (const auto& exit : WorldTravel::Exits(m_Region))
	{
		Point center = WorldTravel::SurveyStone;
		float x = center.x - exit.position.x, y = center.y - exit.position.y;
		float lengthSquared = x * x + y * y;
		float t = lengthSquared > 0
		              ? ((position.x - exit.position.x) * x + (position.y - exit.position.y) * y) /
		                    lengthSquared
		              : 0;
		t = std::max(0.f, std::min(1.f, t));
		closest = std::min(closest,
		                   Distance(position, {exit.position.x + x * t, exit.position.y + y * t}));
	}
	return closest;
}

int FirstLevel::NearbyExit() const
{
	for (size_t i = 0; i < m_Exits.size(); ++i)
		if (m_Exits[i] && Distance(m_Player, m_Exits[i]->WorldPosition()) < 2.5f &&
		    ClearLine(m_Player, m_Exits[i]->WorldPosition()))
			return static_cast<int>(i);
	return -1;
}

bool FirstLevel::Walkable(Point p) const
{
	constexpr float radius = .24f;
	for (float x : {p.x - radius, p.x + radius})
		for (float y : {p.y - radius, p.y + radius})
		{
			int cell = Cell({x, y});
			if (cell < 0 || m_Tiles[cell] != Tile::Ground)
				return false;
		}
	return true;
}

bool FirstLevel::ClearLine(Point from, Point to) const
{
	int steps = std::max(1, static_cast<int>(std::ceil(Distance(from, to) / .2f)));
	for (int i = 1; i <= steps; ++i)
	{
		float t = static_cast<float>(i) / steps;
		if (!Walkable({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t}))
			return false;
	}
	return true;
}

void FirstLevel::Move(Point& p, Point delta)
{
	if (Walkable({p.x + delta.x, p.y}))
		p.x += delta.x;
	if (Walkable({p.x, p.y + delta.y}))
		p.y += delta.y;
}

void FirstLevel::RebuildFlow()
{
	m_FlowTarget = Cell(m_Player);
	m_Distance.fill(-1);
	std::queue<int> queue;
	queue.push(m_FlowTarget);
	m_Distance[m_FlowTarget] = 0;
	while (!queue.empty())
	{
		int cell = queue.front();
		queue.pop();
		for (int next : {cell - 1, cell + 1, cell - Columns, cell + Columns})
		{
			if (next < 0 || next >= Columns * Rows || m_Distance[next] >= 0 ||
			    m_Tiles[next] != Tile::Ground)
				continue;
			if (std::abs(next % Columns - cell % Columns) +
			        std::abs(next / Columns - cell / Columns) !=
			    1)
				continue;
			m_Distance[next] = m_Distance[cell] + 1;
			queue.push(next);
		}
	}
}

void FirstLevel::Message(const std::wstring& text)
{
	m_Message = text;
	m_MessageTime = 4;
}

void FirstLevel::GainExperience(int amount)
{
	m_Experience = std::min(1000000, m_Experience + amount);
	int previous = m_Level;
	while (m_Level < 10 && m_Experience >= ExperienceAt(m_Level + 1))
		++m_Level;
	if (previous != m_Level)
		Message(L"레벨 상승! Lv." + std::to_wstring(m_Level) + L" · 공격력 " +
		        std::to_wstring(AttackPower()) + L" · 최대 체력 " + std::to_wstring(MaxHp()));
	// Raising maximum HP does not grant a free heal.
}

void FirstLevel::Attack()
{
	m_AttackCooldown = .45f;
	m_Swing = .18f;
	for (auto& enemy : m_Enemies)
	{
		float distance = Distance(enemy.position, m_Player);
		float facing =
		    (enemy.position.x - m_Player.x) * m_Aim.x + (enemy.position.y - m_Player.y) * m_Aim.y;
		if (!enemy.actor.IsEnabled() || enemy.hp <= 0 || distance > 2.6f ||
		    facing < -.15f * distance || !ClearLine(m_Player, enemy.position))
			continue;
		int armor = (enemy.kind == EnemyKind::Beetle || enemy.kind == EnemyKind::ScaleLizard ||
		             enemy.kind == EnemyKind::TidalCrab) &&
		                    enemy.windup <= 0
		                ? 3
		                : 0;
		enemy.hp = std::max(0, enemy.hp - std::max(1, AttackPower() - armor));
		enemy.flash = .15f;
		if (!enemy.hp)
		{
			const bool patrol = enemy.kind >= EnemyKind::Bandit && enemy.kind <= EnemyKind::Priest;
			const double delay = patrol ? 18 : enemy.kind <= EnemyKind::Beetle ? 12 : 24;
			const bool raining =
			    WorldDetails::WeatherAt(m_Region, m_World.seconds) == WorldDetails::Weather::Rain;
			enemy.respawn = m_World.seconds + delay + (patrol && raining ? 6 : 0);
			m_World.respawns.push_back(
			    {m_Region, Cell(enemy.home), static_cast<int>(enemy.kind), enemy.respawn});
			enemy.windup = 0;
			enemy.charge = 0;
			enemy.heat = 0;
			enemy.actor.SetVisible(false);
			int material = enemy.kind == EnemyKind::Beetle            ? 1
			               : enemy.kind == EnemyKind::Guardian        ? 2
			               : enemy.kind == EnemyKind::ScaleLizard     ? 3
			               : enemy.kind == EnemyKind::WindSprite      ? 4
			               : enemy.kind == EnemyKind::Emberling       ? 5
			               : enemy.kind == EnemyKind::TidalCrab       ? 6
			               : enemy.kind == EnemyKind::EchoJelly       ? 7
			               : enemy.kind == EnemyKind::BoundaryWatcher ? 8
			                                                          : 0;
			AddDrop({enemy.position, Stats(enemy.kind).coins, 1, material},
			        "Loot/" + std::to_string(m_Kills));
			++m_Kills;
			GainExperience(Stats(enemy.kind).experience);
		}
	}
}

void FirstLevel::AddDrop(const GameSave::GroundLoot& loot, const std::string& name)
{
	if (m_Drops.size() >= GameSave::MaximumGroundLoot)
	{
		Actor* oldest = m_Drops.front().actor;
		m_Drops.erase(m_Drops.begin());
		m_DropActors.RemoveChild(*oldest);
	}

	static constexpr LevelModel models[] = {LevelModel::TrailLoot,
	                                        LevelModel::OreLoot,
	                                        LevelModel::PartsLoot,
	                                        LevelModel::ScaleLoot,
	                                        LevelModel::WindLoot,
	                                        LevelModel::EmberLoot,
	                                        LevelModel::ShellLoot,
	                                        LevelModel::TideLoot,
	                                        LevelModel::BoundaryLoot};
	Actor& actor = m_DropActors.AddChild(name, loot.position);
	ModelActor(actor, models[loot.material]);
	m_Drops.push_back({&actor, loot.coins, loot.shards, loot.material});
}

int FirstLevel::EarnCoins(int coins)
{
	const int payment = std::min(m_RevivalDebt, coins);
	m_RevivalDebt -= payment;
	m_Coins += coins - payment;
	return payment;
}

bool FirstLevel::BuyVillageMeal()
{
	auto& market = m_World.market;
	const int price = market.MealPrice();
	if (market.meals <= 0 || m_Coins < price || m_Hp >= MaxHp())
		return false;

	m_Coins -= price;
	m_Hp = std::min(MaxHp(), m_Hp + MaxHp() / 4);
	--market.meals;
	market.funds += price;
	return true;
}

bool FirstLevel::SellVillageShard()
{
	auto& market = m_World.market;
	if (m_Shards <= 0 || market.funds < WorldDetails::Market::ShardPrice)
		return false;

	--m_Shards;
	market.funds -= WorldDetails::Market::ShardPrice;
	EarnCoins(WorldDetails::Market::ShardPrice);
	return true;
}

void FirstLevel::Pickup()
{
	int picked = 0;
	int repaid = 0;
	for (auto it = m_Drops.begin(); it != m_Drops.end();)
	{
		if (Distance(it->actor->WorldPosition(), m_Player) < 2.5f &&
		    ClearLine(m_Player, it->actor->WorldPosition()))
		{
			repaid += EarnCoins(it->coins);
			m_Shards += it->shards;
			if (it->material >= 0)
				++m_Materials[it->material];
			++picked;
			Actor* actor = it->actor;
			it = m_Drops.erase(it);
			m_DropActors.RemoveChild(*actor);
		}
		else
			++it;
	}
	if (picked)
	{
		std::wstring text = L"전리품 획득 · 동전 " + std::to_wstring(m_Coins) + L" · 탐험 결정 " +
		                    std::to_wstring(m_Shards);
		if (repaid)
			text += L" · 부활 비용 상환 " + std::to_wstring(repaid);
		Message(text);
	}
}

void FirstLevel::UseGear(size_t slot)
{
	auto& state = m_Gear[slot];
	const std::wstring name = GearNames[slot];
	if (state == GearState::Unmade)
	{
		if (m_Materials[0] < GearCosts[slot])
		{
			Message(name + L" 제작에는 야외 재료 " + std::to_wstring(GearCosts[slot]) +
			        L"개가 필요합니다.");
			return;
		}
		m_Materials[0] -= GearCosts[slot];
		state = GearState::Equipped;
		Message(name + L" 제작 및 장착");
	}
	else
	{
		state = state == GearState::Equipped ? GearState::Stored : GearState::Equipped;
		Message(name + (state == GearState::Equipped ? L" 장착" : L" 해제"));
	}
}

void FirstLevel::Recover()
{
	if (m_Hp == MaxHp())
	{
		Message(L"이미 체력이 가득 찼습니다.");
		return;
	}
	if (m_Coins < RecoveryCost)
	{
		Message(L"회복에는 동전 " + std::to_wstring(RecoveryCost) + L"개가 필요합니다.");
		return;
	}
	const int restored = std::min(MaxHp() - m_Hp, MaxHp() * 3 / 10);
	m_Coins -= RecoveryCost;
	m_Hp += restored;
	Message(L"체력 " + std::to_wstring(restored) + L" 회복");
}

void FirstLevel::Revive()
{
	const int paid = std::min(m_Coins, RevivalCost);
	m_Coins -= paid;
	m_RevivalDebt += RevivalCost - paid;
	m_Hp = MaxHp() / 2;

	ClearInput();
	m_Player = m_Camera = m_ReturnTrail.lastSafe = Camp;
	m_FlowTarget = -1;
	m_RequestedExit = Exit::None;
	m_Map = m_Stats = m_Walking = m_ReturnedFromEdge = false;
	m_Swing = m_AttackCooldown = m_TrialWindup = 0;
	m_TrialWaves = 0;
	m_HitCooldown = .6f;

	Message(m_RevivalDebt > 0
	            ? L"야영지에서 부활 · 남은 부활 비용 " + std::to_wstring(m_RevivalDebt) + L"동전"
	            : L"야영지에서 부활 · 동전 " + std::to_wstring(RevivalCost) + L"개 사용");
}

bool FirstLevel::Key(unsigned char key)
{
	if (m_Journal.IsOpen())
		return false;
	if (m_Hp <= 0)
	{
		if (key == 'r')
			Revive();
		return false;
	}
	if (m_ChoosingDwarf)
	{
		if ((key == '1' || key == '2') && m_Journal.ChooseDwarf(key - '0'))
		{
			m_ChoosingDwarf = false;
			GainExperience(75);
			Message(m_Journal.DwarfChoice() == 1
			            ? L"교역 재개 · 분지와 폐광 사이 지름길이 열렸습니다."
			            : L"봉인 유지 · 기존 돌등성이 산길로 계속 왕래할 수 있습니다.");
		}
		return false;
	}
	if (m_ChoosingDragon)
	{
		if (key >= '1' && key <= '3' && m_Journal.ChooseDragon(key - '0'))
		{
			m_ChoosingDragon = false;
			if (key == '2')
				StartDragonTrial();
			else
				InteractDragon();
		}
		return false;
	}
	if (m_ChoosingCoast)
	{
		if ((key == '1' || key == '2') && m_Journal.ChooseCoast(key - '0'))
		{
			m_ChoosingCoast = false;
			GainExperience(75);
			InteractCoast();
		}
		return false;
	}
	if (m_ChoosingSeal)
	{
		if (key == 'e')
			m_ChoosingSeal = false;
		else if (key >= '1' && key <= '3')
		{
			const Ending choices[] = {Ending::Preserve, Ending::Open, Ending::Exchange};
			if (m_Journal.ChooseEnding(choices[key - '1']))
			{
				m_ChoosingSeal = false;
				InteractBoundary(true);
			}
		}
		return false;
	}
	if (!m_Dialogue.empty())
	{
		if ((key == 'e' || key == ' ') && ++m_DialoguePage == m_Dialogue.size())
			FinishStory();
		return false;
	}
	if (key == 'i')
	{
		m_Stats = !m_Stats;
		if (m_Stats)
		{
			m_Map = false;
			m_MessageTime = 0;
		}
		ClearInput();
		return false;
	}
	if (key == 'm')
	{
		m_Map = !m_Map;
		if (m_Map)
			m_Stats = false;
		ClearInput();
		return false;
	}
	if (m_Stats)
	{
		if (key == '1' || key == '2')
			UseGear(key - '1');
		else if (key == 'h')
			Recover();
		return false;
	}
	if (m_Map)
		return false;
	if (key == ' ')
		m_AttackQueued = true;
	if (key == 'e')
	{
		Pickup();
		int exit = NearbyExit();
		if (exit >= 0)
		{
			Region destination = WorldTravel::Exits(m_Region)[exit].destination;
			if (!m_Journal.CanTravel(m_Region, destination))
			{
				Message(
				    destination == Region::Boundary
				        ? L"경계 원정로가 닫혀 있습니다. 갈림물 서고의 겹지도를 먼저 완성하세요."
				    : destination == Region::Confluence && m_Region == Region::Basin
				        ? L"서고가 닫혀 있습니다. 산맥·고원·해안 중 두 곳의 이야기를 마치세요."
				    : destination == Region::Confluence || m_Region == Region::Confluence
				        ? L"연락길이 닫혀 있습니다. 겹지도를 완성하고 해당 지역의 허락을 확인하세요."
				    : destination == Region::TidalRuins
				        ? L"밀물에 입구가 잠겼습니다. 호숫가의 등대지기 나루에게 먼저 이야기하세요."
				    : destination == Region::DragonRoost && m_Region == Region::Highlands
				        ? L"쉼터의 표식이 흐릿합니다. 길잡이와 대화하고 중앙의 경계문을 먼저 조사하세요."
				    : destination == Region::DragonRoost || m_Region == Region::DragonRoost
				        ? L"고룡의 바람길은 아직 닫혀 있습니다. 협상이나 시험 뒤 기억을 들으면 열립니다."
				    : destination == Region::DwarfCity
				        ? L"도시의 파수꾼: 폐광 작업 기록을 확인한 여행자만 맞이합니다. 기록을 먼저 조사하세요."
				        : L"봉인된 분지 지름길입니다. 도시 기록관에게 교역 재개 여부를 결정하세요.");
				return false;
			}
			m_RequestedExit = destination;
			return true;
		}
		if (m_DragonTrace && Distance(m_Player, m_DragonTrace->WorldPosition()) < 2.5f &&
		    ClearLine(m_Player, m_DragonTrace->WorldPosition()))
		{
			InteractDragon();
			return false;
		}
		if ((m_StoryContact && Distance(m_Player, m_StoryContact->WorldPosition()) < 2.5f &&
		     ClearLine(m_Player, m_StoryContact->WorldPosition())) ||
		    (m_Smith && Distance(m_Player, m_Smith->WorldPosition()) < 2.5f))
		{
			if (m_Region == Region::Highlands || m_Region == Region::DragonRoost)
				InteractDragon();
			else if (m_Region == Region::MistShore || m_Region == Region::TidalRuins)
				InteractCoast();
			else if (m_Region == Region::Confluence)
				InteractConfluence(false);
			else if (m_Region == Region::Boundary)
				InteractBoundary(false);
			else
				InteractStory();
			return false;
		}
		if (m_SurveyStone && Distance(m_Player, m_SurveyStone->WorldPosition()) < 2.5f &&
		    ClearLine(m_Player, m_SurveyStone->WorldPosition()))
		{
			if (m_Region == Region::Confluence)
				InteractConfluence(true);
			else if (m_Region == Region::Boundary)
				InteractBoundary(true);
			else
				Message(
				    m_Journal.Investigate(m_Region)
				        ? L"새 이정표 단서를 여행 일지에 기록했습니다. J로 다음 목적지를 확인하세요."
				        : L"이미 기록한 이정표입니다. J로 단서와 다음 목적지를 확인하세요.");
		}
	}
	return false;
}

void FirstLevel::Step(float dt, const bool* keys)
{
	m_Input = keys;
	m_Scene.Update(dt);

	m_Camera = m_Player;
}

void FirstLevel::UpdatePlayer(float dt)
{
	m_AttackCooldown = std::max(0.f, m_AttackCooldown - dt);
	m_Swing = std::max(0.f, m_Swing - dt);
	m_HitCooldown = std::max(0.f, m_HitCooldown - dt);
	float sx = (m_Input['d'] ? 1.f : 0) - (m_Input['a'] ? 1.f : 0);
	float sy = (m_Input['s'] ? 1.f : 0) - (m_Input['w'] ? 1.f : 0);
	float length = std::hypot(sx, sy);
	if (length > 0)
	{
		float speed = m_Input[GameInput::Sprint] ? 168.f : 84.f;
		float vx = sx / length * speed * dt, vy = sy / length * speed * dt;
		Point delta = {(vx / 23 + vy / 11.5f) * .5f, (vy / 11.5f - vx / 23) * .5f};
		float distance = std::hypot(delta.x, delta.y);
		m_Aim = {delta.x / distance, delta.y / distance};
		m_Facing = std::abs(sx) > std::abs(sy) ? (sx > 0 ? 0 : 2) : (sy > 0 ? 1 : 3);
		Point previous = m_Player;
		Move(m_Player, delta);
		m_Walking = m_Walking || Distance(previous, m_Player) > .0001f;
	}
	if (m_ReturnTrail.ReturnIfLost(m_Player, Columns * TileSize, Rows * TileSize))
	{
		m_ReturnedFromEdge = true;
		m_Walking = false;
		m_FlowTarget = -1;
		m_HitCooldown = std::max(m_HitCooldown, .6f);
		Message(m_Region == Region::TidalRuins
		            ? L"물안개 속에서 길을 놓쳐 익숙한 석판으로 돌아왔습니다."
		        : WorldTravel::IsPassage(m_Region)
		            ? L"표식 없는 샛길에서 방향을 잃고 헤매다 익숙한 갈림길로 돌아왔습니다."
		            : L"숲에서 길을 잃고 한참 헤매다 익숙한 길로 돌아왔습니다.");
		return;
	}
	if ((m_AttackQueued || m_Input[' ']) && m_AttackCooldown <= 0)
	{
		m_AttackQueued = false;
		Attack();
	}
	if (Cell(m_Player) != m_FlowTarget)
		RebuildFlow();
}

void FirstLevel::UpdateEnemy(Enemy& enemy, float dt)
{
	const EnemyStats& stats = Stats(enemy.kind);
	enemy.glow = std::max(0.f, enemy.glow - dt);
	enemy.flash = std::max(0.f, enemy.flash - dt);
	if (enemy.hp <= 0)
	{
		if (m_World.seconds >= enemy.respawn && Distance(m_Player, enemy.home) > 8)
		{
			m_World.ClearRespawn(m_Region, Cell(enemy.home), static_cast<int>(enemy.kind));
			enemy.position = enemy.home;
			enemy.hp = Stats(enemy.kind).hp;
			enemy.supportCooldown = 3;
			enemy.glow = 0;
			enemy.charge = 0;
			enemy.actor.SetVisible(true);
			enemy.cooldown = 1;
		}
		return;
	}
	enemy.cooldown = std::max(0.f, enemy.cooldown - dt);
	float distance = Distance(enemy.position, m_Player);
	bool safe = SafeExit(m_Player);
	if (enemy.heat > 0)
	{
		enemy.heat = std::max(0.f, enemy.heat - dt);
		if (enemy.heat > 0 && !safe && Distance(enemy.attackTarget, m_Player) < 2 &&
		    m_HitCooldown <= 0 && ClearLine(enemy.position, m_Player))
		{
			m_Hp = std::max(0, m_Hp - std::max(1, stats.damage - Defense()));
			m_HitCooldown = .6f;
		}
	}
	if (enemy.charge > 0)
	{
		enemy.charge = std::max(0.f, enemy.charge - dt);
		Point previous = enemy.position;
		float speed = enemy.kind == EnemyKind::ScaleLizard ? 6.f : 8.f;
		Move(enemy.position,
		     {enemy.chargeDirection.x * speed * dt, enemy.chargeDirection.y * speed * dt});
		enemy.moving = enemy.moving || Distance(previous, enemy.position) > .00001f;
		if (!safe && Distance(enemy.position, m_Player) < 1.3f && m_HitCooldown <= 0 &&
		    ClearLine(enemy.position, m_Player))
		{
			m_Hp = std::max(0, m_Hp - std::max(1, stats.damage - Defense()));
			m_HitCooldown = .6f;
			enemy.charge = 0;
		}
		return;
	}
	if (enemy.windup > 0)
	{
		enemy.windup -= dt;
		if (enemy.windup <= 0)
		{
			enemy.cooldown = stats.cooldown;
			if (enemy.kind == EnemyKind::Emberling || enemy.kind == EnemyKind::EchoJelly)
			{
				enemy.heat = enemy.kind == EnemyKind::EchoJelly ? 2.f : 3.f;
				return;
			}
			bool ranged = enemy.kind == EnemyKind::Archer || enemy.kind == EnemyKind::Priest ||
			              enemy.kind == EnemyKind::WindSprite;
			if (enemy.kind == EnemyKind::Wolf || enemy.kind == EnemyKind::ScaleLizard)
			{
				float length = Distance(enemy.position, enemy.attackTarget);
				if (!safe && length > .01f)
				{
					enemy.chargeDirection = {(enemy.attackTarget.x - enemy.position.x) / length,
					                         (enemy.attackTarget.y - enemy.position.y) / length};
					enemy.charge = enemy.kind == EnemyKind::ScaleLizard
					                   ? std::min(.75f, length / 6)
					                   : std::min(.45f, length / 8);
				}
				return;
			}
			bool hit = enemy.kind == EnemyKind::BoundaryWatcher
			               ? distance >= WatchInnerRange && distance < WatchOuterRange
			           : enemy.kind == EnemyKind::Guardian
			               ? Distance(m_Player, enemy.attackTarget) < 2.3f
			           : ranged ? Distance(m_Player, enemy.attackTarget) < 1.1f
			                    : distance < stats.range + .1f;
			if (!safe && hit && distance < stats.range + 1 && m_HitCooldown <= 0 &&
			    ClearLine(enemy.position, m_Player))
			{
				m_Hp = std::max(0, m_Hp - std::max(1, stats.damage - Defense()));
				m_HitCooldown = .6f;
				if (enemy.kind == EnemyKind::WindSprite && distance > .01f)
				{
					float dx = (m_Player.x - enemy.position.x) / distance;
					float dy = (m_Player.y - enemy.position.y) / distance;
					for (int i = 0; i < 10; ++i)
					{
						Point next = {m_Player.x + dx * .15f, m_Player.y + dy * .15f};
						if (SafeExit(next) ||
						    WorldTravel::OuterEdge(next, Columns * TileSize, Rows * TileSize, 4))
							break;
						Move(m_Player, {dx * .15f, dy * .15f});
					}
				}
			}
		}
		return;
	}
	if (safe || distance > 24)
		return;
	// Support work is throttled; distant enemies never scan their allies.
	enemy.supportCooldown -= dt;
	if (enemy.kind == EnemyKind::Priest && enemy.supportCooldown <= 0)
	{
		enemy.supportCooldown = 4;
		Enemy* target = nullptr;
		for (auto& ally : m_Enemies)
			if (ally.hp > 0 && ally.hp < Stats(ally.kind).hp && ally.actor.IsEnabled() &&
			    Distance(ally.position, enemy.position) < 7 &&
			    ClearLine(enemy.position, ally.position) && (!target || ally.hp < target->hp))
				target = &ally;
		if (target)
		{
			target->hp = std::min(Stats(target->kind).hp, target->hp + 8);
			target->glow = .6f;
			enemy.glow = .6f;
			enemy.cooldown = std::max(enemy.cooldown, 1.f);
			return;
		}
	}
	float pursuitRange = 14.f;
	if (enemy.kind == EnemyKind::BoundaryWatcher)
	{
		const Ending decision = m_Journal.SealDecision();
		if (decision == Ending::Open)
			pursuitRange = 20.f;
		else if (decision == Ending::Exchange)
			pursuitRange = 8.f;
	}
	if (distance > pursuitRange)
	{
		Point target = {enemy.home.x + std::sin(m_Time * .3f + enemy.home.x) * 1.5f,
		                enemy.home.y + std::cos(m_Time * .3f + enemy.home.y) * 1.5f};
		float length = Distance(target, enemy.position);
		if (length > .1f && ClearLine(enemy.position, target))
		{
			float step = std::min(stats.speed * .35f * dt, length) / length;
			Point previous = enemy.position;
			Move(enemy.position,
			     {(target.x - enemy.position.x) * step, (target.y - enemy.position.y) * step});
			enemy.moving = enemy.moving || Distance(previous, enemy.position) > .00001f;
		}
		return;
	}
	// Ranged enemies retreat when approached, without crossing blocked cells.
	if ((enemy.kind == EnemyKind::Archer || enemy.kind == EnemyKind::Priest ||
	     enemy.kind == EnemyKind::WindSprite || enemy.kind == EnemyKind::Emberling ||
	     enemy.kind == EnemyKind::EchoJelly) &&
	    distance < 3 && distance > .01f)
	{
		Point previous = enemy.position;
		float step = stats.speed * dt / distance;
		Move(enemy.position,
		     {(enemy.position.x - m_Player.x) * step, (enemy.position.y - m_Player.y) * step});
		enemy.moving = enemy.moving || Distance(previous, enemy.position) > .00001f;
	}
	if (distance < stats.range && ClearLine(enemy.position, m_Player))
	{
		if (enemy.cooldown <= 0)
		{
			enemy.windup = stats.windup;
			enemy.attackTarget = m_Player;
		}
		return;
	}
	int cell = Cell(enemy.position), next = cell;
	for (int candidate : {cell - 1, cell + 1, cell - Columns, cell + Columns})
	{
		if (candidate < 0 || candidate >= Columns * Rows || m_Distance[candidate] < 0)
			continue;
		if (std::abs(candidate % Columns - cell % Columns) +
		        std::abs(candidate / Columns - cell / Columns) !=
		    1)
			continue;
		if (m_Distance[candidate] < m_Distance[next])
			next = candidate;
	}
	Point target = next == m_FlowTarget ? m_Player : Center(next);
	// Reach the current cell center before turning around a blocked corner.
	if (!ClearLine(enemy.position, target))
		target = Center(cell);
	float toTarget = Distance(target, enemy.position);
	if (toTarget > .001f)
	{
		float step = std::min(stats.speed * dt, toTarget) / toTarget;
		Point previous = enemy.position;
		Move(enemy.position,
		     {(target.x - enemy.position.x) * step, (target.y - enemy.position.y) * step});
		bool moved = Distance(previous, enemy.position) > .00001f;
		enemy.moving = enemy.moving || moved;
		Point delta = {enemy.position.x - previous.x, enemy.position.y - previous.y};
		if (moved)
			enemy.facing = std::abs(delta.x - delta.y) > std::abs(delta.x + delta.y)
			                   ? (delta.x > delta.y ? 0 : 2)
			                   : (delta.x + delta.y > 0 ? 1 : 3);
	}
}

bool FirstLevel::Update(float seconds, const bool* keys)
{
	m_Walking = false;
	for (auto& enemy : m_Enemies)
		enemy.moving = false;
	if (IsSimulationPaused())
		return false;
	float remaining = std::min(seconds, .25f);
	m_MessageTime = std::max(0.f, m_MessageTime - remaining);
	while (remaining > 0 && m_Hp > 0)
	{
		float dt = std::min(remaining, 1.f / 120);
		remaining -= dt;
		m_Time += dt;
		m_World.Advance(dt);
		Step(dt, keys);
		if (m_ReturnedFromEdge)
		{
			m_ReturnedFromEdge = false;
			return true;
		}
	}
	return false;
}

LevelModel FirstLevel::EnemyModel(EnemyKind kind) const
{
	switch (kind)
	{
	case EnemyKind::Wolf:
		return LevelModel::Wolf;
	case EnemyKind::Beetle:
		return LevelModel::Beetle;
	case EnemyKind::Guardian:
		return LevelModel::Guardian;
	case EnemyKind::ScaleLizard:
		return LevelModel::ScaleLizard;
	case EnemyKind::WindSprite:
		return LevelModel::WindSprite;
	case EnemyKind::Emberling:
		return LevelModel::Emberling;
	case EnemyKind::TidalCrab:
		return LevelModel::TidalCrab;
	case EnemyKind::EchoJelly:
		return LevelModel::EchoJelly;
	case EnemyKind::BoundaryWatcher:
		return LevelModel::BoundaryWatcher;
	default:
		return LevelModel::Slime;
	}
}

void FirstLevel::BuildDwarfScene()
{
	if (m_Region == Region::StoneRidge)
	{
		m_StoryContact = &m_StaticActors.AddChild("Dwarf/Torvik", {55, 41});
		ModelActor(*m_StoryContact, LevelModel::Dwarf);
	}
	else if (m_Region == Region::DwarfMine)
	{
		m_StoryContact = &m_StaticActors.AddChild("MineRecord", WorldTravel::SurveyStone);
		ModelActor(*m_StoryContact, LevelModel::Archive);
	}
	else if (m_Region == Region::DwarfCity)
	{
		m_StoryContact = &m_StaticActors.AddChild("Dwarf/Bryn", WorldTravel::SurveyStone);
		m_Smith = &m_StaticActors.AddChild("Dwarf/Dorna", {57, 43});
		ModelActor(*m_StoryContact, LevelModel::Dwarf);
		ModelActor(*m_Smith, LevelModel::Dwarf);
		for (Point p : {Point{37, 31}, Point{63, 47}})
			ModelActor(
			    m_StaticActors.AddChild("CityArch/" + std::to_string(static_cast<int>(p.x)), p),
			    LevelModel::DwarfHall);
		ModelActor(m_StaticActors.AddChild("CityForge", {57, 47}), LevelModel::Camp);
	}
}

Point FirstLevel::StoryTarget() const
{
	if ((m_Region == Region::Confluence &&
	     m_Journal.ConfluenceProgress() == QuestJournal::ConfluenceStage::Chart) ||
	    (m_Region == Region::Boundary &&
	     (m_Journal.BoundaryProgress() == QuestJournal::BoundaryStage::Seal ||
	      m_Journal.BoundaryProgress() == QuestJournal::BoundaryStage::Complete)))
		return WorldTravel::SurveyStone;
	if (m_Region == Region::MistShore && !m_Journal.Investigated(m_Region))
		return WorldTravel::SurveyStone;
	if (m_DragonTrace && m_Journal.DragonProgress() == QuestJournal::DragonStage::Trace)
		return m_DragonTrace->WorldPosition();
	if (m_StoryContact && (m_Region != Region::StoneRidge || m_Journal.Investigated(m_Region)))
		return m_StoryContact->WorldPosition();
	return WorldTravel::SurveyStone;
}

void FirstLevel::BuildBoundaryScene()
{
	if (m_Region != Region::Boundary)
		return;
	m_StoryContact = &m_StaticActors.AddChild("Boundary/Records", {55, 41});
	ModelActor(*m_StoryContact, LevelModel::Archive);
	m_SurveyStone = &m_StaticActors.AddChild("Boundary/Seal", WorldTravel::SurveyStone);
	ModelActor(*m_SurveyStone, LevelModel::TidalShrine);
	m_SurveyStone->AddChild("BoundaryLight")
	    .SetDraw(
	        [this](Actor& actor, Renderer& r)
	        {
		        Point p = Project(actor.WorldPosition(), m_Width, m_Height);
		        const float pulse = std::sin(m_Time * 2.f);
		        Color light = {.72f, .48f, 1.4f, .4f + .16f * pulse};
		        switch (m_Journal.SealDecision())
		        {
		        case Ending::Preserve:
			        light = {.55f, .72f, .86f, .27f};
			        break;
		        case Ending::Open:
			        light = {1.55f, .53f, .27f, .62f + .24f * pulse};
			        break;
		        case Ending::Exchange:
			        light = {.45f, 1.35f, .95f, .39f + .13f * pulse};
			        break;
		        default:
			        break;
		        }
		        r.SoftEllipse(p.x, p.y - 31, 39, 22, light);
	        });
}

void FirstLevel::InteractBoundary(bool atSeal)
{
	using Stage = QuestJournal::BoundaryStage;
	const Stage stage = m_Journal.BoundaryProgress();
	m_DialoguePage = 0;
	m_StoryAction = StoryAction::None;
	if (stage == Stage::Locked)
	{
		m_Dialogue = {L"표식의 순서를 읽을 수 없다. 갈림물 서고에서 겹지도를 먼저 완성하자."};
		return;
	}
	if (!atSeal)
	{
		m_Dialogue = {
		    L"관측 기록: 문이 계속 열려 있던 날, 다른 곳에서 온 발소리와 안쪽에서 들리는 목소리가 겹쳤다. 그 뒤로 여행자들이 귀환 표식을 서로 바꾸어 읽기 시작했다.",
		    L"길잡이들은 돌문이 열리는 폭을 줄이고 바람과 물의 울림 사이에 시간을 두었다. 일행을 놓친 사람도 돌아갈 길을 다시 찾을 수 있었다."};
		if (stage == Stage::Records)
		{
			m_Dialogue.push_back(
			    L"기록 옆의 돌아오는 표식이 중앙의 봉인을 가리킨다. 파수체를 상대하지 않아도 안전한 석판 길을 따라 조사할 수 있다.");
			m_StoryAction = StoryAction::BoundaryRecords;
		}
	}
	else if (stage == Stage::Records)
		m_Dialogue = {
		    L"돌문의 앞뒤에 서로 다른 귀환 표식이 새겨져 있다. 옆의 관측 기록부터 읽어 보자."};
	else if (stage == Stage::Seal)
	{
		m_Dialogue = {
		    L"관측 기록을 대조하니 봉인은 통로를 막는 벽보다 여닫는 시각을 조절하는 장치에 가깝다. 한쪽의 목소리가 건너간 뒤 반대편의 돌아올 표식이 드러난다.",
		    L"유지하면 돌아오는 길을 보호하는 대신 사람과 소식이 오가기 어렵다. 넓게 열면 더 멀리 교류할 수 있지만 울림이 겹쳐 여행자를 잃을 수 있다.",
		    L"시간과 인원을 정해 문을 열려면 양쪽의 동의와 현장 감시가 필요하다. 일지에 옮겨 두고 다음 결정의 근거로 삼자."};
		m_StoryAction = StoryAction::BoundarySeal;
	}
	else
	{
		switch (m_Journal.SealDecision())
		{
		case Ending::Preserve:
			m_Dialogue = {
			    L"돌문 안쪽의 빛이 잦아들고 귀환 표식이 또렷해진다. 문 너머에서 오던 발소리도 멎는다.",
			    L"이곳의 길은 안전하게 남지만 문 너머에 소식을 전할 수는 없다. 서고로 돌아가 이솔에게 결정을 전하자."};
			break;
		case Ending::Open:
			m_Dialogue = {
			    L"돌문이 넓게 열리자 이름 모를 목소리가 어둠 너머에서 대답한다. 울림이 겹칠 때마다 먼 파수체도 발걸음을 돌린다.",
			    L"새로운 소식이 오가더라도 섣불리 건너면 돌아오기 어렵다. 서고로 향하는 석판길을 따라 이솔에게 결정을 전하자."};
			break;
		case Ending::Exchange:
			m_Dialogue = {
			    L"드워프의 돌 표식, 고룡의 바람 신호, 호숫가의 인사가 순서대로 응답한다. 시간과 인원을 정해 문을 열기로 한다.",
			    L"신호가 엇갈리면 지키는 이들이 통행을 멈추기로 약속했다. 서고로 돌아가 이솔에게 교류 규칙을 전하자."};
			break;
		default:
			m_ChoosingSeal = true;
			break;
		}
	}
}

void FirstLevel::BuildConfluenceScene()
{
	if (m_Region != Region::Confluence)
		return;

	m_StoryContact = &m_StaticActors.AddChild("Confluence/Isol", {55, 41});
	m_StoryContact->SetDraw(
	    [this](Actor& actor, Renderer& r)
	    {
		    Point p = Project(actor.WorldPosition(), m_Width, m_Height);
		    r.Character(p.x, p.y, 1, 8, {.48f, .41f, .62f, 1});
	    });
	m_SurveyStone = &m_StaticActors.AddChild("Confluence/Chart", WorldTravel::SurveyStone);
	ModelActor(*m_SurveyStone, LevelModel::Archive);
	ModelActor(m_StaticActors.AddChild("Confluence/Shelves", {51, 36}), LevelModel::DwarfHall);
	m_SurveyStone->AddChild("ChartLight")
	    .SetDraw(
	        [this](Actor& actor, Renderer& r)
	        {
		        if (m_Journal.ConfluenceProgress() != QuestJournal::ConfluenceStage::Complete)
			        return;
		        Point p = Project(actor.WorldPosition(), m_Width, m_Height);
		        r.SoftEllipse(p.x, p.y - 21, 30, 16, {.48f, .85f, 1.25f, .55f});
	        });
}

void FirstLevel::InteractConfluence(bool atChart)
{
	using Stage = QuestJournal::ConfluenceStage;
	const Stage stage = m_Journal.ConfluenceProgress();
	m_DialoguePage = 0;
	m_StoryAction = StoryAction::None;
	if (stage == Stage::Locked)
	{
		m_Dialogue = {L"기록지기 이솔: 서로 다른 두 지역을 기록한 사람에게 서고를 엽니다."};
		return;
	}
	if (atChart)
	{
		if (stage == Stage::Meeting)
			m_Dialogue = {L"세 방향의 표식이 있는 빈 지도다. 먼저 기록지기 이솔과 이야기하자."};
		else if (stage == Stage::Chart)
		{
			m_Dialogue = {
			    L"지역마다 달랐던 기록을 겹치자 산길, 바람길, 물길이 같은 표식에서 이어졌다. 지도의 빈 부분에는 사람을 가두기 위한 벽 대신 여러 겹의 돌아오는 길이 그려져 있다.",
			    L"세 지역은 같은 경계를 서로 다른 이유로 지켰다. 지도 가장자리에는 아직 이름 모를 출발점이 하나 남아 있다. 다음 원정에는 이 표식을 가져가자."};
			m_StoryAction = StoryAction::ConfluenceChart;
		}
		else
			m_Dialogue = {
			    L"겹지도 가장자리의 돌아오는 표식을 일지에 옮겼다. 분지의 문은 열려 있고, 연락길은 각 지역의 허락을 따른다."};
		return;
	}

	switch (m_Journal.SealDecision())
	{
	case Ending::Preserve:
		m_Dialogue.push_back(
		    L"이솔: 귀환 표식을 남겨 줬으니 사람들은 계속 여행할 수 있어요. 닿을 수 없게 된 목소리도 잊히지 않도록 서고에 적어 둘게요.");
		break;
	case Ending::Open:
		m_Dialogue.push_back(
		    L"이솔: 문 너머에서 처음 보는 지도가 도착했어요. 귀환 표식을 놓친 여행자도 있었으니, 다음에 떠나는 사람에겐 등불을 둘씩 챙기라고 전할게요.");
		break;
	case Ending::Exchange:
		m_Dialogue.push_back(
		    L"이솔: 브린은 첫 교대 시간을 확인했고, 고원과 호숫가에서도 응답이 왔어요. 한 곳이라도 신호를 보내지 못하면 그날의 교류는 미룹니다.");
		break;
	default:
		break;
	}
	if (!m_Dialogue.empty() && !m_Journal.EndingReported())
		m_StoryAction = StoryAction::EndingReport;
	m_Dialogue.push_back(
	    stage == Stage::Meeting
	        ? L"기록지기 이솔: 다른 곳에서 가져온 두 기록이라면 빈 지도를 맞춰 볼 수 있어요. 각 지역이 무엇을 지키려 했는지부터 살펴봐요."
	        : L"기록지기 이솔: 여행에서 남긴 약속은 이곳에도 전해집니다. 지도가 길을 보여도, 그 길을 쓸지는 양쪽이 함께 정하니까요.");
	if (int choice = m_Journal.DwarfChoice())
		m_Dialogue.push_back(
		    choice == 1
		        ? L"드워프는 광부가 돌아올 길을 남기려고 돌문을 세웠어요. 브린은 감시하는 연락길도 쓸 수 있게 했어요."
		        : L"드워프는 광부가 돌아올 길을 남기려고 돌문을 세웠어요. 브린의 뜻대로 도시 연락문의 봉인은 지킬 거예요.");
	if (int choice = m_Journal.DragonChoice())
		m_Dialogue.push_back(
		    choice == 3
		        ? L"아르켄은 울림이 겹치지 않게 응답을 늦췄다고 했죠. 이미 거리를 두기로 한 고원 쪽 바람 계단은 닫아 둘게요."
		        : L"아르켄은 울림이 겹치지 않게 응답을 늦췄다고 했죠. 고원이 보내온 표식 덕에 바람 계단을 함께 쓸 수 있어요.");
	if (int choice = m_Journal.CoastChoice())
		m_Dialogue.push_back(
		    choice == 1
		        ? L"나루가 남긴 인사에는 응답을 기다리는 간격이 있었어요. 호숫가로 가는 길에는 등불도 걸어 두었대요."
		        : L"신전에서 고리를 닫자 꿈으로 오던 목소리도 멎었어요. 나루는 연락길 대신 지금의 숲길을 쓰기로 했어요.");
	if (stage == Stage::Meeting)
	{
		m_Dialogue.push_back(
		    L"이솔: 중앙의 겹지도를 살펴봐요. 기록이 더 생기면 그때 가져와도 됩니다.");
		m_StoryAction = StoryAction::ConfluenceBriefing;
	}
}

void FirstLevel::BuildCoastScene()
{
	if (m_Region == Region::MistShore)
	{
		m_StoryContact = &m_StaticActors.AddChild("Coast/Naru", {55, 41});
		m_StoryContact->SetDraw(
		    [this](Actor& actor, Renderer& r)
		    {
			    Point p = Project(actor.WorldPosition(), m_Width, m_Height);
			    r.Character(p.x, p.y, 1, 8, {.31f, .49f, .56f, 1});
		    });
		ModelActor(m_StaticActors.AddChild("Coast/Beacon", {55, 39}), LevelModel::CoastBeacon);
	}
	else if (m_Region == Region::TidalRuins)
	{
		m_StoryContact = &m_StaticActors.AddChild("Coast/Shrine", WorldTravel::SurveyStone);
		ModelActor(*m_StoryContact, LevelModel::TidalShrine);
		m_StoryContact->AddChild("Coast/Reply")
		    .SetDraw(
		        [this](Actor& actor, Renderer& r)
		        {
			        if (m_Journal.CoastChoice() != 1)
				        return;
			        Point p = Project(actor.WorldPosition(), m_Width, m_Height);
			        float light = .58f + .22f * std::sin(m_Time * 2);
			        r.SoftEllipse(p.x, p.y - 37, 26, 20, {.23f, .80f, 1.35f, light});
			        r.Ellipse(p.x, p.y - 37, 5, 6, {.69f, 1.04f, 1.35f, 1});
		        });
	}
}

void FirstLevel::InteractCoast()
{
	using Stage = QuestJournal::CoastStage;
	const auto stage = m_Journal.CoastProgress();
	const int choice = m_Journal.CoastChoice();
	m_DialoguePage = 0;
	m_StoryAction = StoryAction::None;
	if (m_Region == Region::MistShore)
	{
		if (m_Journal.TutorialStage() != QuestJournal::Stage::Complete)
			m_Dialogue = {
			    L"등대지기 나루: 갈대여울에서 맺은 이야기를 마저 전하고 와. 미라의 꿈과 여기의 꿈을 나란히 놓고 보고 싶어."};
		else if (stage == Stage::Dream)
		{
			m_Dialogue = {
			    L"등대지기 나루: 물가의 집마다 같은 꿈을 꿨어. 어둠 속 누군가가 내 이름을 불렀는데, 깨어 보니 이웃도 제 이름을 들었더라고.",
			    m_Journal.LakeChoice() == 1
			        ? L"나루: 갈대여울에서 네가 울린 종소리도 꿈에 섞였어. 우리 쪽 목소리가 물길을 따라 건너가기도 하는 모양이야."
			        : L"나루: 갈대여울의 종을 감싸자 꿈의 소리가 잦아들었대. 그때부터 목소리보다 물을 내어 주는 석문의 모습이 또렷해졌어.",
			    L"나루: 썰물길을 열어 둘게. 호숫가 동쪽 석문을 따라가면 침수 신전이야. 중앙 기록대에서 그 목소리를 적어 와 줘."};
			m_StoryAction = StoryAction::CoastDream;
		}
		else
			m_Dialogue = {
			    choice == 1
			        ? L"나루: 이제 꿈에서 이름을 부르는 대신 짧게 인사하고 기다려. 듣고 싶을 때만 귀를 기울일 수 있어."
			    : choice == 2
			        ? L"나루: 꿈은 조용해졌어. 남은 기록은 등대에서 함께 살펴볼게. 신전에서 오는 길은 열어 두었어."
			        : L"나루: 조수 집게가 두 집게를 들면 뒤로 물러서. 해파리의 파란 원도 자리를 옮기면 피할 수 있어."};
		return;
	}
	if (stage == Stage::Shrine)
	{
		m_Dialogue = {
		    L"신전의 석판: 우리는 물 위에서 잠들고 아래에서 깨어났다. 밀물에 말을 건네고, 썰물에 돌아올 길을 남겼다.",
		    L"기록대의 두 홈이 물을 밀어 올린다. 한쪽이 너의 이름을 흉내 내다 멈춘다. 다른 쪽은 그 소리의 간격을 고르고 있다.",
		    L"누가 응답하는지는 알 수 없다. 이름을 주지 않고 짧은 인사를 남기거나, 전달 고리를 닫아 소리가 더 건너오지 않게 할 수 있다."};
		m_StoryAction = StoryAction::TidalShrine;
	}
	else if (stage == Stage::Choice)
		m_ChoosingCoast = true;
	else if (stage == Stage::Complete)
		m_Dialogue = {
		    choice == 1
		        ? L"이름 없는 인사를 전했다. 한 박자 뒤에 또 한 번의 울림이 돌아온다. 네 목소리를 되풀이한 소리와는 결이 달랐다."
		        : L"전달 고리를 돌리자 목소리가 멀어진다. 입구의 썰물 표식은 그대로 남아 익숙한 길을 가리킨다."};
}

void FirstLevel::InteractStory()
{
	using DwarfStage = QuestJournal::DwarfStage;
	m_DialoguePage = 0;
	m_StoryAction = StoryAction::None;
	if (m_Smith && Distance(m_Player, m_Smith->WorldPosition()) < 2.5f)
	{
		m_Dialogue = {
		    L"대장장이 도르나: 갑충의 껍질에는 광맥이 붙어 있고 수호체에는 길을 안내하던 부품이 남아 있어. 둘을 같은 짐승이라 여기지 마.",
		    m_Journal.DwarfChoice() == 1
		        ? L"교역을 다시 시작하면 수리할 부품을 받을 수 있겠지. 대신 경비 교대도 늘려야 해. 우리가 함께 책임질 일이야."
		    : m_Journal.DwarfChoice() == 2
		        ? L"봉인을 남겨 두었으니 안전 점검부터 하겠어. 돌아갈 산길은 열려 있어. 단절을 영원한 적대로 여기진 말아 줘."
		        : L"갑충은 공격을 준비할 때 껍질의 틈이 벌어져. 수호체의 큰 타격은 바닥에 새겨지는 예고를 보고 피할 수 있어."};
	}
	else if (m_Region == Region::StoneRidge)
	{
		if (m_Journal.TutorialStage() != QuestJournal::Stage::Complete ||
		    !m_Journal.Investigated(Region::StoneRidge))
			m_Dialogue = {
			    L"파수꾼 토르빅: 갈대여울의 부탁을 마치고 옆 이정표를 기록해 줘. 표식을 읽는 여행자에게 우리 도시의 이야기를 맡기고 싶어."};
		else if (m_Journal.DwarfProgress() == DwarfStage::Meeting)
		{
			m_Dialogue = {
			    L"파수꾼 토르빅: 지도 기록자라면 부탁이 있네. 깊은돌 폐광길에서 옛 작업 기록을 찾아 도시의 기록관 브린에게 전해 주게.",
			    L"수호체는 원래 귀환하는 광부의 등불을 따라 길을 열던 장치였어. 고장 나 지금은 낯선 발걸음에 반응하지. 무조건 파괴할 필요는 없네.",
			    L"중앙 기록대까지 길은 남아 있네. 기록에는 닫힌 지름길의 이유가 있을 거야. 마을의 종에 답했든 거리를 두었든 우리는 자네의 기록을 듣겠네."};
			m_StoryAction = StoryAction::Start;
		}
		else
			m_Dialogue = {
			    m_Journal.DwarfChoice() == 1
			        ? L"토르빅: 분지와 폐광 지름길에 감시 등불을 켰네. 여행자가 오가면 소문보다 서로의 모습을 더 잘 알게 되겠지."
			    : m_Journal.DwarfChoice() == 2
			        ? L"토르빅: 봉인은 유지하지만 이 산길로는 계속 오갈 수 있네. 다음 여행에도 도시가 한 선택을 기억해 주게."
			        : L"토르빅: 동쪽 출입구가 깊은돌 폐광길로 이어져. 중앙 작업 기록을 읽은 뒤 도시 앞마당의 브린을 찾아가게."};
	}
	else if (m_Region == Region::DwarfMine)
	{
		if (m_Journal.DwarfProgress() == DwarfStage::Record)
		{
			m_Dialogue = {
			    L"폐광 작업 기록: 이 길은 물자와 사람을 위한 길이었다. 경계를 긁어 얻은 광석을 실어 나른 뒤, 낯선 울림이 귀환 신호를 흉내 내기 시작했다.",
			    L"도시는 채굴과 분지 지름길을 멈췄다. 수호체에는 마지막 귀환 명령이 남았다. 돌아가는 이에게 표식을. 갈대여울에서 본 문구와 닮았다.",
			    L"기록의 인장을 옮겨 그렸다. 도시 문에서 이 기록을 제시할 수 있다. 원래의 기록과 봉인 장치는 그대로 두었다."};
			m_StoryAction = StoryAction::Record;
		}
		else
			m_Dialogue = {
			    m_Journal.DwarfProgress() == DwarfStage::Meeting
			        ? L"작업 기록대: 드워프 인장과 귀환 표식이 있다. 먼저 돌등성이의 토르빅에게 이 표식이 무엇인지 물어보자."
			        : L"작업 기록은 이미 일지에 옮겼다. 도시 문은 기록을 확인한 여행자에게 열려 있다. J로 다음 목적지를 확인하자."};
	}
	else
	{
		if (m_Journal.DwarfProgress() == DwarfStage::Report)
		{
			m_Dialogue = {
			    L"기록관 브린: 우리는 낯선 이를 모두 적으로 여겨 길을 닫은 게 아니야. 길을 지킬 책임보다 채굴을 앞세운 우리에게도 잘못이 있었지.",
			    L"감시 아래 옛 교역길을 열면 분지와 바로 오가며 부품과 소식을 나눌 수 있어. 대신 울림을 지켜볼 사람이 더 필요해.",
			    L"봉인을 유지하면 조사할 시간을 얻지만 교역은 먼 산길을 돌아야 하지. 어느 쪽이든 도시는 네 기록을 남길 거야. 우리의 다음 걸음을 함께 정해 줘."};
			m_StoryAction = StoryAction::Council;
		}
		else if (m_Journal.DwarfProgress() == DwarfStage::Choice)
			m_ChoosingDwarf = true;
		else
			m_Dialogue = {
			    m_Journal.DwarfChoice() == 1
			        ? L"브린: 도시는 여행자를 교역 협력자로 맞이한다. 분지 지름길을 열고 감시와 수리를 함께 맡기로 했다. 길을 여는 것은 책임을 나누는 일이겠지."
			    : m_Journal.DwarfChoice() == 2
			        ? L"브린: 도시는 기록 보존과 안전 점검에 집중한다. 지름길은 닫혀 있어도 기존 산길과 우리의 대화는 열려 있다."
			        : L"브린: 먼저 폐광의 작업 기록을 읽고 와 줘. 이 도시의 판단에는 우리가 남긴 기록이 필요해."};
	}
}

void FirstLevel::FinishStory()
{
	m_Dialogue.clear();
	m_DialoguePage = 0;
	if (m_StoryAction == StoryAction::Start)
		m_Journal.StartDwarfStory();
	else if (m_StoryAction == StoryAction::Record)
		m_Journal.ReadDwarfRecord();
	else if (m_StoryAction == StoryAction::Council && m_Journal.HearDwarfCouncil())
		m_ChoosingDwarf = true;
	else if (m_StoryAction == StoryAction::DragonStart)
		m_Journal.StartDragonStory();
	else if (m_StoryAction == StoryAction::DragonTrace)
		m_Journal.ReadDragonTrace();
	else if (m_StoryAction == StoryAction::DragonAudience && m_Journal.HearDragon())
		m_ChoosingDragon = true;
	else if (m_StoryAction == StoryAction::DragonMemory && m_Journal.ReadDragonMemory())
	{
		GainExperience(75);
		Message(m_Journal.DragonChoice() == 3
		            ? L"고룡과 거리 두기 · 고원으로 돌아가는 길은 유지됩니다."
		            : L"고룡의 기억 기록 · 돌등성이로 향하는 바람길이 열렸습니다.");
	}
	else if (m_StoryAction == StoryAction::CoastDream && m_Journal.HearCoastDream())
		Message(L"나루의 꿈 기록 · 썰물길이 열렸습니다. 동쪽 출입구를 확인하세요.");
	else if (m_StoryAction == StoryAction::TidalShrine && m_Journal.ReadTidalShrine())
		m_ChoosingCoast = true;
	else if (m_StoryAction == StoryAction::ConfluenceBriefing && m_Journal.HearConfluenceBriefing())
		Message(L"지역 기록을 대조했습니다. 서고 중앙의 겹지도를 확인하세요.");
	else if (m_StoryAction == StoryAction::ConfluenceChart && m_Journal.ReadConfluenceChart())
		Message(L"겹지도 완성 · 서고 북쪽에 세계의 경계로 가는 문이 열렸습니다.");
	else if (m_StoryAction == StoryAction::BoundaryRecords && m_Journal.ReadBoundaryRecords())
		Message(L"관측 기록 확인 · 중앙의 봉인을 조사하세요.");
	else if (m_StoryAction == StoryAction::BoundarySeal && m_Journal.ExamineBoundarySeal())
	{
		GainExperience(90);
		Message(L"경계 원정 완료 · 봉인 앞에서 E로 결말을 선택할 수 있습니다.");
	}
	else if (m_StoryAction == StoryAction::EndingReport && m_Journal.ReportEnding())
		Message(L"후일담 완료 · 아직 가 보지 않은 곳을 계속 탐험할 수 있습니다.");
	m_StoryAction = StoryAction::None;
}

Point FirstLevel::Project(Point p, int width, int height) const
{
	return {width * .5f + (p.x - p.y - m_Camera.x + m_Camera.y) * 23,
	        height * .53f + (p.x + p.y - m_Camera.x - m_Camera.y) * 11.5f};
}

void FirstLevel::ModelActor(Actor& actor, LevelModel model, int enemy)
{
	actor.SetLayer(ActorLayer::World);
	actor.SetDraw(
	    [this, model, enemy](Actor& node, Renderer& r)
	    {
		    Point s = Project(node.WorldPosition(), m_Width, m_Height);
		    float margin = model == LevelModel::Dragon ? 140.f : 100.f;
		    if (s.x < -margin || s.x > m_Width + margin || s.y < -50 || s.y > m_Height + 140)
			    return;
		    Color tint = {1, 1, 1, 1};
		    if (enemy >= 0 && m_Enemies[enemy].flash > 0)
			    tint = {1.8f, .7f, .6f, 1};
		    if (model == LevelModel::Tree)
		    {
			    Point hero = Project(m_Player, m_Width, m_Height);
			    auto smooth = [](float value)
			    {
				    value = std::max(0.f, std::min(1.f, value));
				    return value * value * (3 - 2 * value);
			    };
			    float dy = s.y - hero.y;
			    float overlap = smooth((55 - std::abs(s.x - hero.x)) / 20) * smooth(dy / 20) *
			                    smooth((110 - dy) / 30);
			    tint.a = 1 - .9f * overlap;
		    }
		    if (enemy >= 0 && m_Enemies[enemy].kind >= EnemyKind::Bandit &&
		        m_Enemies[enemy].kind <= EnemyKind::Priest)
		    {
			    const Enemy& foe = m_Enemies[enemy];
			    Color coat = Stats(foe.kind).color;
			    if (foe.flash > 0)
				    coat = {1, .25f, .2f, 1};
			    r.Character(
			        s.x, s.y, foe.facing, foe.moving ? static_cast<int>(m_Time * 10) % 8 : 8, coat);
			    if (foe.kind == EnemyKind::Priest)
			    {
				    r.Rect(s.x + 13, s.y - 52, 3, 50, {.52f, .36f, .2f, 1});
				    r.Ellipse(s.x + 14, s.y - 54, 5, 5, {.9f, .5f, 1.4f, 1});
			    }
			    else if (foe.kind == EnemyKind::Archer)
				    r.Polygon({{s.x + 12, s.y - 43}, {s.x + 25, s.y - 27}, {s.x + 12, s.y - 10}},
				              {.6f, .4f, .2f, 1});
			    else
				    r.Polygon({{s.x + 12, s.y - 12}, {s.x + 28, s.y - 38}, {s.x + 31, s.y - 32}},
				              {.85f, .85f, .75f, 1});
		    }
		    else
		    {
			    if (model == LevelModel::WindSprite || model == LevelModel::EchoJelly)
				    s.y -= 5 + std::sin(m_Time * 3 + node.WorldPosition().x) * 4;
			    if (enemy >= 0 && m_Enemies[enemy].moving)
				    s.y -=
				        std::abs(std::sin(m_Time * (model == LevelModel::Guardian ? 4 : 12))) * 2;
			    r.Model(s, m_Models.Get(model), tint);
		    }
		    if (enemy >= 0 && m_Enemies[enemy].glow > 0)
			    r.SoftEllipse(s.x, s.y - 25, 27, 35, {.2f, 1.3f, .55f, .35f});
	    });
	Actor& shadow = actor.AddChild("Shadow");
	shadow.SetLayer(ActorLayer::Shadow);
	shadow.SetDraw(
	    [this, model, enemy](Actor& node, Renderer& r)
	    {
		    Point s = Project(node.WorldPosition(), m_Width, m_Height);
		    bool warning = enemy >= 0 && (m_Enemies[enemy].windup > 0 || m_Enemies[enemy].heat > 0);
		    if (!warning &&
		        (s.x < -100 || s.x > m_Width + 100 || s.y < -50 || s.y > m_Height + 140))
			    return;
		    r.SoftEllipse(s.x + 8,
		                  s.y + 3,
		                  model == LevelModel::Dragon ? 85.f
		                  : model == LevelModel::Tree ? 38.f
		                                              : 23.f,
		                  model == LevelModel::Dragon ? 25.f : 10.f,
		                  {.025f, .035f, .03f, .32f});
		    if (enemy >= 0 && m_Enemies[enemy].windup > 0 &&
		        m_Enemies[enemy].kind == EnemyKind::BoundaryWatcher)
		    {
			    constexpr int sides = 24;
			    const auto point = [this, &node, sides](int side, float distance)
			    {
				    float angle = side * (6.283185307f / sides);
				    Point center = node.WorldPosition();
				    return Project({center.x + distance * std::cos(angle),
				                    center.y + distance * std::sin(angle)},
				                   m_Width,
				                   m_Height);
			    };
			    for (int side = 0; side < sides; ++side)
				    r.Polygon({point(side, WatchInnerRange),
				               point(side, WatchOuterRange),
				               point(side + 1, WatchOuterRange),
				               point(side + 1, WatchInnerRange)},
				              {.85f, .25f, 1.2f, .48f});
		    }
		    else if (enemy >= 0 && m_Enemies[enemy].windup > 0)
		    {
			    const Enemy& foe = m_Enemies[enemy];
			    Point warning =
			        foe.kind == EnemyKind::Archer || foe.kind == EnemyKind::Priest ||
			                foe.kind == EnemyKind::Wolf || foe.kind == EnemyKind::Guardian ||
			                foe.kind == EnemyKind::ScaleLizard ||
			                foe.kind == EnemyKind::WindSprite || foe.kind == EnemyKind::Emberling ||
			                foe.kind == EnemyKind::EchoJelly
			            ? Project(foe.attackTarget, m_Width, m_Height)
			            : s;
			    float radius =
			        foe.kind == EnemyKind::Guardian || foe.kind == EnemyKind::Emberling ||
			                foe.kind == EnemyKind::TidalCrab || foe.kind == EnemyKind::EchoJelly
			            ? 76.f
			            : 38.f;
			    Color danger = foe.kind == EnemyKind::EchoJelly ? Color{.32f, .72f, 1, .52f}
			                                                    : Color{1, .19f, .10f, .35f};
			    r.Ellipse(warning.x, warning.y, radius, radius * .5f, danger);
			    if (foe.kind == EnemyKind::ScaleLizard)
				    r.Polygon({{s.x - 4, s.y}, {s.x + 4, s.y}, warning}, {1, .50f, .16f, .35f});
		    }
		    if (enemy >= 0 && m_Enemies[enemy].heat > 0)
		    {
			    Point p = Project(m_Enemies[enemy].attackTarget, m_Width, m_Height);
			    if (m_Enemies[enemy].kind == EnemyKind::EchoJelly)
			    {
				    r.Ellipse(p.x, p.y, 65, 32, {.30f, .76f, 1.2f, .55f});
				    r.SoftEllipse(p.x, p.y, 45, 22, {.60f, 1, 1.2f, .38f});
				    return;
			    }
			    r.Ellipse(p.x, p.y, 65, 32, {1.2f, .31f, .08f, .48f});
			    r.Polygon(
			        {{p.x - 30, p.y}, {p.x + 30, p.y}, {p.x + 30, p.y - 32}, {p.x - 30, p.y - 32}},
			        {1, 1, 1, .75f},
			        Material::Flame,
			        {{-1, 0}, {1, 0}, {1, 1}, {-1, 1}});
		    }
	    });
	if (enemy >= 0)
		actor.AddChild("HealthBar")
		    .SetDraw(
		        [this, enemy](Actor& node, Renderer& r)
		        {
			        Point s = Project(node.WorldPosition(), m_Width, m_Height);
			        if (s.x < -100 || s.x > m_Width + 100 || s.y < -50 || s.y > m_Height + 140)
				        return;
			        r.Rect(s.x - 18, s.y - 43, 36, 4, {.12f, .08f, .06f, 1});
			        r.Rect(s.x - 18,
			               s.y - 43,
			               36.f * m_Enemies[enemy].hp / Stats(m_Enemies[enemy].kind).hp,
			               4,
			               {.75f, .26f, .15f, 1});
		        });
}

void FirstLevel::DrawPond(Renderer& r, int cell, Point center) const
{
	const Point middle = Project(center, m_Width, m_Height);
	const unsigned int neighbors = m_PondNeighbors[cell];
	const auto hasWater = [neighbors](int index)
	{
		return (neighbors >> index) & 1u;
	};
	constexpr float cornerDepth[] = {-.25f, .24f, .60f, .95f};
	Point outline[8];
	float depth[8];

	for (int i = 0; i < 8; ++i)
	{
		const Point edge = {center.x + PondOffsets[i][0] * (TileSize * .5f),
		                    center.y + PondOffsets[i][1] * (TileSize * .5f)};
		outline[i] = Project(edge, m_Width, m_Height);
		// The four cells at a corner contribute equally to the shared shoreline.
		depth[i] = i % 2 == 0 ? cornerDepth[hasWater((i + 7) % 8) + hasWater(i) + hasWater(i + 1)]
		           : hasWater(i) ? .95f
		                         : .16f;
	}

	for (int i = 0; i < 8; ++i)
	{
		int next = (i + 1) % 8;
		r.Polygon({middle, outline[i], outline[next]},
		          {.20f, .38f, .34f, 1},
		          Material::Pond,
		          {{1, 0}, {depth[i], 0}, {depth[next], 0}});
	}
}

void FirstLevel::BuildScene()
{
	m_StaticActors.ClearChildren();
	m_PlayerActor.ClearChildren();
	m_Exits.clear();
	m_SurveyStone = nullptr;
	m_StoryContact = m_Smith = nullptr;
	m_DragonTrace = nullptr;
	Color terrainColor = m_Region == Region::Highlands     ? Color{.43f, .48f, .35f, 1}
	                     : m_Region == Region::DragonRoost ? Color{.40f, .37f, .32f, 1}
	                     : m_Region == Region::DwarfMine   ? Color{.34f, .33f, .28f, 1}
	                     : m_Region == Region::DwarfCity   ? Color{.43f, .43f, .36f, 1}
	                     : m_Region == Region::StoneRidge  ? Color{.39f, .40f, .29f, 1}
	                     : m_Region == Region::MistShore   ? Color{.24f, .36f, .35f, 1}
	                     : m_Region == Region::TidalRuins  ? Color{.25f, .37f, .37f, 1}
	                     : m_Region == Region::Confluence  ? Color{.34f, .42f, .42f, 1}
	                     : m_Region == Region::Boundary    ? Color{.28f, .27f, .38f, 1}
	                                                       : Color{.25f, .34f, .18f, 1};
	const bool paved = m_Region == Region::DwarfCity || m_Region == Region::TidalRuins ||
	                   m_Region == Region::Confluence || m_Region == Region::Boundary;
	const bool mine = m_Region == Region::DwarfMine;
	for (int i = 0; i < Columns * Rows; ++i)
	{
		if (m_Tiles[i] != Tile::Water)
			continue;

		unsigned int neighbors = 0;
		for (int j = 0; j < 8; ++j)
		{
			const int x = i % Columns + PondOffsets[j][0];
			const int y = i / Columns + PondOffsets[j][1];
			if (x >= 0 && x < Columns && y >= 0 && y < Rows &&
			    m_Tiles[y * Columns + x] == Tile::Water)
				neighbors |= 1u << j;
		}
		m_PondNeighbors[i] = static_cast<uint8_t>(neighbors);
	}

	if (!paved && !mine)
		for (int y = 0; y <= Rows; ++y)
			for (int x = 0; x <= Columns; ++x)
			{
				const Point p = {x * TileSize, y * TileSize};
				const float road = (3.9f - TravelRoadDistance(p)) / 2.0f;
				const float camp = (10.f - Distance(p, Camp)) / 2.2f;
				m_RoadCoverage[y * (Columns + 1) + x] = std::clamp(std::max(road, camp), 0.f, 1.f);
			}

	// Aggregate ground tiles in 8x8 groups; props still have independent Actor ownership.
	for (int cy = 0; cy < Rows; cy += 8)
		for (int cx = 0; cx < Columns; cx += 8)
		{
			Actor& chunk = m_StaticActors.AddChild("Ground/" + std::to_string(cy * Columns + cx),
			                                       {cx * TileSize, cy * TileSize});
			chunk.SetLayer(ActorLayer::Ground);
			chunk.SetDraw(
			    [this, cx, cy, terrainColor, paved, mine](Actor& actor, Renderer& r)
			    {
				    Point origin = actor.WorldPosition();
				    Point middle = Project({origin.x + 8, origin.y + 8}, m_Width, m_Height);
				    if (middle.x < -450 || middle.x > m_Width + 450 || middle.y < -250 ||
				        middle.y > m_Height + 250)
					    return;
				    for (int y = 0; y < 8 && cy + y < Rows; ++y)
					    for (int x = 0; x < 8 && cx + x < Columns; ++x)
					    {
						    int i = (cy + y) * Columns + cx + x;
						    Point p = {origin.x + (x + .5f) * TileSize,
						               origin.y + (y + .5f) * TileSize};
						    auto project = [this](Point point)
						    {
							    return Project(point, m_Width, m_Height);
						    };
						    Point screen = project(p);
						    if (screen.x < -100 || screen.x > m_Width + 100 || screen.y < -50 ||
						        screen.y > m_Height + 140)
							    continue;
						    std::initializer_list<Point> quad = {project({p.x - 1, p.y - 1}),
						                                         project({p.x + 1, p.y - 1}),
						                                         project({p.x + 1, p.y + 1}),
						                                         project({p.x - 1, p.y + 1})};
						    if (paved || mine)
							    r.Polygon(quad, terrainColor, Material::Stone);
						    else
						    {
							    const size_t corner = (cy + y) * (Columns + 1) + cx + x;
							    const float a = m_RoadCoverage[corner];
							    const float b = m_RoadCoverage[corner + 1];
							    const float c = m_RoadCoverage[corner + Columns + 2];
							    const float d = m_RoadCoverage[corner + Columns + 1];
							    if (a + b + c + d > 0.f)
								    r.Polygon(quad,
								              terrainColor,
								              Material::MeadowTrail,
								              {{a, 0}, {b, 0}, {c, 0}, {d, 0}});
							    else
								    r.Polygon(quad, terrainColor, Material::Grass);
						    }
						    if (m_Tiles[i] == Tile::Water)
							    DrawPond(r, i, p);
					    }
			    });
			for (int y = cy; y < cy + 8 && y < Rows; ++y)
				for (int x = cx; x < cx + 8 && x < Columns; ++x)
				{
					int i = y * Columns + x;
					if ((m_Tiles[i] != Tile::Tree && m_Tiles[i] != Tile::Rock) || x == 0 ||
					    y == 0 || x == Columns - 1 || y == Rows - 1)
						continue;
					Point p = Center(i);
					if (m_Tiles[i] == Tile::Tree)
					{
						p.x += (WorldTravel::SceneryVariation(x, y, m_Seed) - .5f) * .94f;
						p.y += (WorldTravel::SceneryVariation(x, y, m_Seed + 1) - .5f) * .94f;
					}
					Actor& prop = chunk.AddChild("Prop/" + std::to_string(i),
					                             {p.x - cx * TileSize, p.y - cy * TileSize});
					ModelActor(prop,
					           m_Tiles[i] == Tile::Tree ? LevelModel::Tree : LevelModel::Rock);
				}
		}
	ModelActor(m_StaticActors.AddChild("Campfire", {Camp.x + 1.5f, Camp.y - 1.5f}),
	           LevelModel::Camp);
	for (const auto& exit : WorldTravel::Exits(m_Region))
	{
		Actor& gate =
		    m_StaticActors.AddChild("Exit/" + std::to_string(m_Exits.size()), exit.position);
		m_Exits.push_back(&gate);
		Region destination = exit.destination;
		gate.SetDraw(
		    [this, destination](Actor& actor, Renderer& r)
		    {
			    Point screen = Project(actor.WorldPosition(), m_Width, m_Height);
			    if (screen.x > -100 && screen.x < m_Width + 100 && screen.y > -50 &&
			        screen.y < m_Height + 150)
			    {
				    WorldTravel::DrawGate(r, screen, true);
				    if (!m_Journal.CanTravel(m_Region, destination))
					    for (int x = -18; x <= 18; x += 9)
						    r.Rect(screen.x + x, screen.y - 53, 3, 53, {.50f, .40f, .22f, 1});
			    }
		    });
	}
	if (m_Region == Region::Basin || m_Region == Region::StoneRidge ||
	    m_Region == Region::MistShore)
	{
		m_SurveyStone = &m_StaticActors.AddChild("SurveyStone", WorldTravel::SurveyStone);
		ModelActor(*m_SurveyStone, LevelModel::Rock);
	}
	for (int cy = -WorldTravel::VisualMargin; cy < Rows * 2 + WorldTravel::VisualMargin; cy += 16)
		for (int cx = -WorldTravel::VisualMargin; cx < Columns * 2 + WorldTravel::VisualMargin;
		     cx += 16)
		{
			if (cx >= 0 && cy >= 0 && cx < Columns * 2 && cy < Rows * 2)
				continue;
			Actor& border =
			    m_StaticActors.AddChild("Boundary/" + std::to_string(cy) + "/" + std::to_string(cx),
			                            {static_cast<float>(cx), static_cast<float>(cy)});
			border.SetLayer(ActorLayer::Ground);
			border.SetDraw(
			    [this, terrainColor, paved, mine](Actor& actor, Renderer& r)
			    {
				    Point p = actor.WorldPosition();
				    r.Polygon({Project(p, m_Width, m_Height),
				               Project({p.x + 16, p.y}, m_Width, m_Height),
				               Project({p.x + 16, p.y + 16}, m_Width, m_Height),
				               Project({p.x, p.y + 16}, m_Width, m_Height)},
				              terrainColor,
				              paved || mine ? Material::Stone : Material::Grass);
			    });
			for (int y = 3; y < 16; y += 5)
				for (int x = 3; x < 16; x += 5)
				{
					using WorldTravel::SceneryVariation;
					if (SceneryVariation(cx + x, cy + y, m_Seed) < .12f)
						continue;
					const Point p = {
					    x + (SceneryVariation(cx + x, cy + y, m_Seed + 1) - .5f) * 4.1f,
					    y + (SceneryVariation(cx + x, cy + y, m_Seed + 2) - .5f) * 4.1f};
					const bool rocky = mine || m_Region == Region::Boundary;
					ModelActor(border.AddChild("Scenery/" + std::to_string(y * 16 + x), p),
					           rocky ? LevelModel::Rock : LevelModel::Tree);
				}
		}
	for (size_t i = 0; i < m_Enemies.size(); ++i)
	{
		ModelActor(m_Enemies[i].actor, EnemyModel(m_Enemies[i].kind), static_cast<int>(i));
		m_Enemies[i].actor.SetUpdate(
		    [this, i](Actor&, float dt)
		    {
			    UpdateEnemy(m_Enemies[i], dt);
		    });
	}
	BuildDwarfScene();
	BuildDragonScene();
	BuildCoastScene();
	BuildConfluenceScene();
	BuildBoundaryScene();
	m_PlayerActor.SetUpdate(
	    [this](Actor&, float dt)
	    {
		    if (m_Input)
			    UpdatePlayer(dt);
	    });
	m_PlayerActor.SetDraw(
	    [this](Actor& actor, Renderer& r)
	    {
		    Point s = Project(actor.WorldPosition(), m_Width, m_Height);
		    Color coat = m_HitCooldown > 0                  ? Color{1, .30f, .25f, 1}
		                 : m_Gear[1] == GearState::Equipped ? Color{.47f, .59f, .45f, 1}
		                                                    : Color{.35f, .49f, .67f, 1};
		    float cadence = m_Input && m_Input[GameInput::Sprint] ? 20.f : 10.f;
		    r.Character(
		        s.x, s.y, m_Facing, m_Walking ? static_cast<int>(m_Time * cadence) % 8 : 8, coat);
	    });
	Actor& shadow = m_PlayerActor.AddChild("Shadow");
	shadow.SetLayer(ActorLayer::Shadow);
	shadow.SetDraw(
	    [this](Actor& actor, Renderer& r)
	    {
		    Point s = Project(actor.WorldPosition(), m_Width, m_Height);
		    r.SoftEllipse(s.x + 8, s.y + 3, 23, 10, {.025f, .035f, .03f, .32f});
	    });
	m_PlayerActor.AddChild("Weapon").SetDraw(
	    [this](Actor& actor, Renderer& r)
	    {
		    if (m_Swing <= 0)
			    return;
		    Point s = Project(actor.WorldPosition(), m_Width, m_Height);
		    float angle = std::atan2((m_Aim.x + m_Aim.y) * 11.5f, (m_Aim.x - m_Aim.y) * 23);
		    float swing = (1 - m_Swing / .18f) * 1.8f - .9f;
		    Point tip = {s.x + std::cos(angle + swing) * 46,
		                 s.y - 19 + std::sin(angle + swing) * 30};
		    Color steel = m_Gear[0] == GearState::Equipped ? Color{.85f, 1.2f, 1.6f, .9f}
		                                                   : Color{1.6f, 1.35f, .75f, .9f};
		    r.Polygon({{s.x - 3, s.y - 17}, tip, {s.x + 3, s.y - 23}}, steel);
	    });
}

void FirstLevel::Draw(Renderer& r, int width, int height, bool postprocess, bool paused)
{
	m_Width = width;
	m_Height = height;
	m_Paused = paused;
	for (const auto& chunk : m_StaticActors.Children())
	{
		if (chunk->Layer() != ActorLayer::Ground)
			continue;
		Point origin = chunk->WorldPosition();
		Point center = Project({origin.x + 8, origin.y + 8}, width, height);
		chunk->SetVisible(center.x >= -450 && center.x <= width + 450 && center.y >= -250 &&
		                  center.y <= height + 250);
	}
	r.Begin(width,
	        height,
	        m_Time,
	        Project({0, 0}, width, height),
	        WorldDetails::WeatherVisual(m_Region, m_World.seconds));
	m_Scene.DrawWorld(r);
	r.FinishWorld(postprocess);
	m_Scene.DrawUI(r);
}

void FirstLevel::DrawHud(Renderer& r, int width, int height, bool paused)
{
	r.Rect(15, 15, 520, 142, {.025f, .055f, .055f, .94f});
	r.Text(30,
	       24,
	       std::wstring(WorldTravel::Name(m_Region)) +
	           (WorldTravel::IsPeaceful(m_Region)  ? L" · 대화 지역"
	            : WorldTravel::IsPassage(m_Region) ? L" · 위험한 교역길"
	                                               : L" · 탐험 지역"),
	       Gold);
	r.Text(30,
	       51,
	       L"Lv." + std::to_wstring(m_Level) + L"   체력 " + std::to_wstring(m_Hp) + L" / " +
	           std::to_wstring(MaxHp()) + L"   공격 " + std::to_wstring(AttackPower()) +
	           L"   방어 " + std::to_wstring(Defense()),
	       Cream);
	const auto weather = WorldDetails::WeatherAt(m_Region, m_World.seconds);
	r.Text(width - 140.f, 116, WorldDetails::WeatherName(weather), Gold);
	int start = ExperienceAt(m_Level), goal = ExperienceAt(m_Level + 1);
	float progress =
	    m_Level == 10 ? 1.f : static_cast<float>(m_Experience - start) / (goal - start);
	r.Rect(30, 82, 475, 8, {.12f, .19f, .15f, 1});
	r.Rect(30, 82, 475 * progress, 8, {.49f, .72f, .34f, 1});
	r.Text(30,
	       98,
	       L"누적 경험치 " + std::to_wstring(m_Experience) +
	           (m_Level == 10 ? L" · 최고 레벨" : L" / 다음 레벨 " + std::to_wstring(goal)),
	       Cream);
	r.Text(30,
	       126,
	       m_Region == Region::DragonRoost  ? L"고룡에게 E로 대화 · 시험은 주황색 바닥 예고 회피"
	       : m_Region == Region::DwarfCity  ? L"평화 구역 · 기록관과 대장장이에게 E로 대화"
	       : m_Region == Region::MistShore  ? L"등대지기 나루에게 E로 대화 · 호숫가의 꿈 조사"
	       : m_Region == Region::TidalRuins ? L"침수 신전 기록 조사 · 파란 조수 예고 피하기"
	       : m_Region == Region::Confluence ? L"평화 구역 · 이솔과 겹지도에 E로 상호작용"
	       : m_Region == Region::Boundary   ? L"관측 기록과 봉인 조사 · 파수체의 보라색 고리 피하기"
	       : m_Level >= 3 && m_Shards > 0
	           ? L"성장 목표 달성 · 출입구에서 E로 다음 지역 이동"
	           : L"성장 목표: 3레벨 + 탐험 결정 1개 · 출구는 언제든 이용 가능",
	       Gold);
	r.Rect(15,
	       static_cast<float>(height - 88),
	       static_cast<float>(width - 30),
	       72,
	       {.025f, .055f, .055f, .94f});
	r.Text(30,
	       static_cast<float>(height - 78),
	       L"WASD 이동 · Shift 달리기 · Space 공격 · E 전리품/출입구 상호작용",
	       Cream);
	r.Text(30,
	       static_cast<float>(height - 49),
	       L"I 가방·장비·회복 · J 여행 일지 · M 지도 · P 후처리 비교 · Esc 일시정지",
	       Cream);
	auto route = m_Journal.RouteToNext(m_Region);
	r.Rect(15, 167, width - 30.f, 63, {.025f, .055f, .055f, .94f});
	r.Text(30, 174, m_Journal.Objective(), Gold);
	if (route.size() > 1)
		r.Text(30,
		       201,
		       std::wstring(L"다음 출입구: ") + WorldTravel::Name(route[1]) + L"   [J] 경로와 기록",
		       Cream);
	else if (m_Journal.NextDestination() == m_Region)
		r.Text(30, 201, L"표시된 주민·기록대·이정표에서 E · 지도에서 노란 점 확인", Cream);
	if (m_MessageTime > 0)
		r.Text(30, 242, m_Message, Gold);
	int nearbyExit = NearbyExit();
	if (nearbyExit >= 0 && !m_Map && !m_Stats && !paused && m_Hp > 0)
		r.Text(
		    30,
		    height - 120.f,
		    std::wstring(L"[E] ") +
		        WorldTravel::Name(WorldTravel::Exits(m_Region)[nearbyExit].destination) +
		        (m_Journal.CanTravel(m_Region, WorldTravel::Exits(m_Region)[nearbyExit].destination)
		             ? L" 이동"
		             : L" · 봉인된 길"),
		    Gold);
	if (((m_StoryContact && Distance(m_Player, m_StoryContact->WorldPosition()) < 2.5f) ||
	     (m_Smith && Distance(m_Player, m_Smith->WorldPosition()) < 2.5f)) &&
	    !m_Map && !m_Stats && !paused && !IsStoryOpen())
		r.Text(30, height - 120.f, L"[E] 이야기 · 대화/기록 조사", Gold);
	if (m_DragonTrace && Distance(m_Player, m_DragonTrace->WorldPosition()) < 2.5f &&
	    !IsStoryOpen() && !m_Map && !m_Stats && !paused)
		r.Text(30, height - 120.f, L"[E] 벗겨진 비늘과 경계문 조사", Gold);
	if ((m_Region == Region::Confluence || m_Region == Region::Boundary) && m_SurveyStone &&
	    Distance(m_Player, m_SurveyStone->WorldPosition()) < 2.5f && !IsStoryOpen() && !m_Map &&
	    !m_Stats && !paused && m_Hp > 0)
		r.Text(30,
		       height - 120.f,
		       m_Region == Region::Confluence ? L"[E] 겹지도 조사"
		       : m_Journal.BoundaryProgress() != QuestJournal::BoundaryStage::Complete
		           ? L"[E] 봉인 조사"
		       : m_Journal.SealDecision() == Ending::None ? L"[E] 봉인 결정"
		                                                  : L"[E] 봉인의 결과 확인",
		       Gold);
	if (m_TrialWaves > 0)
		r.Text(30,
		       274,
		       L"회피 시험 · 남은 울림 " + std::to_wstring(m_TrialWaves) +
		           L" · 바닥 예고에서 벗어나세요",
		       Gold);
	if (m_Map)
	{
		float scale = std::min((width - 100.f) / Columns, (height - 140.f) / Rows);
		float left = (width - Columns * scale) * .5f, top = (height - Rows * scale) * .5f;
		r.Rect(left - 16,
		       top - 40,
		       Columns * scale + 32,
		       Rows * scale + 64,
		       {.02f, .045f, .04f, .98f});
		for (int i = 0; i < Columns * Rows; ++i)
		{
			Color c = m_Tiles[i] == Tile::Ground && OnTravelRoad(Center(i))
			              ? Color{.60f, .51f, .34f, 1}
			          : m_Tiles[i] == Tile::Ground ? Color{.36f, .43f, .27f, 1}
			          : m_Tiles[i] == Tile::Water  ? Color{.13f, .35f, .45f, 1}
			                                       : Color{.12f, .20f, .11f, 1};
			r.Rect(left + (i % Columns) * scale, top + (i / Columns) * scale, scale, scale, c);
		}
		auto mark = [&](Point p, Color c)
		{
			r.Ellipse(left + p.x / 2 * scale, top + p.y / 2 * scale, 4, 4, c);
		};
		for (const auto& enemy : m_Enemies)
			if (enemy.hp > 0)
				mark(enemy.position, {1, .25f, .15f, 1});
		for (size_t i = 0; i < m_Exits.size(); ++i)
		{
			Point position = m_Exits[i]->WorldPosition();
			bool target =
			    route.size() > 1 && WorldTravel::Exits(m_Region)[i].destination == route[1];
			bool open = m_Journal.CanTravel(m_Region, WorldTravel::Exits(m_Region)[i].destination);
			mark(position,
			     !open    ? Color{.7f, .4f, .2f, 1}
			     : target ? Gold
			              : Color{.3f, 1, .85f, 1});
			float labelX = std::min(left + position.x / 2 * scale, left + (Columns - 24) * scale);
			r.Text(labelX,
			       top + position.y / 2 * scale + 8,
			       std::wstring(open ? L"" : L"[봉인] ") +
			           WorldTravel::Name(WorldTravel::Exits(m_Region)[i].destination),
			       Cream);
		}
		if (m_SurveyStone)
		{
			mark(m_SurveyStone->WorldPosition(),
			     m_Journal.NextDestination() == m_Region &&
			             Distance(StoryTarget(), WorldTravel::SurveyStone) < .1f
			         ? Gold
			         : Color{.8f, .7f, .4f, 1});
			if (m_Region == Region::Confluence || m_Region == Region::Boundary)
				r.Text(left + m_SurveyStone->WorldPosition().x / 2 * scale - 40,
				       top + m_SurveyStone->WorldPosition().y / 2 * scale + 8,
				       m_Region == Region::Boundary ? L"봉인" : L"겹지도",
				       Cream);
		}
		if (m_StoryContact)
		{
			bool target = m_Journal.NextDestination() == m_Region &&
			              Distance(StoryTarget(), m_StoryContact->WorldPosition()) < .1f;
			mark(m_StoryContact->WorldPosition(), target ? Gold : Color{.75f, .55f, 1, 1});
			r.Text(left + m_StoryContact->WorldPosition().x / 2 * scale - 65,
			       top + m_StoryContact->WorldPosition().y / 2 * scale - 28,
			       m_Region == Region::Highlands     ? L"길잡이 세라"
			       : m_Region == Region::DragonRoost ? L"고룡 아르켄"
			       : m_Region == Region::DwarfMine   ? L"작업 기록대"
			       : m_Region == Region::DwarfCity   ? L"기록관 브린"
			       : m_Region == Region::MistShore   ? L"등대지기 나루"
			       : m_Region == Region::TidalRuins  ? L"물결의 기록대"
			       : m_Region == Region::Confluence  ? L"기록지기 이솔"
			       : m_Region == Region::Boundary    ? L"관측 기록"
			                                         : L"파수꾼 토르빅",
			       Cream);
		}
		if (m_DragonTrace)
		{
			mark(m_DragonTrace->WorldPosition(),
			     m_Journal.DragonProgress() == QuestJournal::DragonStage::Trace
			         ? Gold
			         : Color{.8f, .7f, .4f, 1});
			r.Text(
			    left + 49.f / 2 * scale - 90, top + 41.f / 2 * scale + 10, L"비늘과 경계문", Cream);
		}
		mark(m_Player, {1, 1, 1, 1});
		r.Text(left,
		       top - 30,
		       L"M 닫기 · 노랑: 다음 목표 / 청록: 출입구 / 황토: 이정표 / 빨강: 적",
		       Cream);
	}
	if (m_Stats)
	{
		float x = width * .5f - 380, y = height * .5f - 215;
		r.Rect(x, y, 760, 430, {.025f, .055f, .055f, .98f});
		r.Text(x + 22, y + 20, L"가방과 장비 · [I] 닫기", Gold);
		r.Text(x + 22,
		       y + 60,
		       L"동전 " + std::to_wstring(m_Coins) + L" · 탐험 결정 " + std::to_wstring(m_Shards) +
		           L" · 남은 부활 비용 " + std::to_wstring(m_RevivalDebt),
		       Cream);
		r.Text(x + 22,
		       y + 95,
		       L"처치 " + std::to_wstring(m_Kills) + L" · 누적 경험치 " +
		           std::to_wstring(m_Experience) + L" · 공격 " + std::to_wstring(AttackPower()) +
		           L" · 방어 " + std::to_wstring(Defense()),
		       Cream);
		r.Text(x + 22, y + 145, L"재료", Gold);
		r.Text(x + 22,
		       y + 172,
		       L"야외 재료 " + std::to_wstring(m_Materials[0]) + L" · 광맥 광석 " +
		           std::to_wstring(m_Materials[1]) + L" · 수호체 부품 " +
		           std::to_wstring(m_Materials[2]),
		       Cream);
		r.Text(x + 22,
		       y + 201,
		       L"능선 비늘 " + std::to_wstring(m_Materials[3]) + L" · 바람 결정 " +
		           std::to_wstring(m_Materials[4]) + L" · 열맥 잔재 " +
		           std::to_wstring(m_Materials[5]),
		       Cream);
		r.Text(x + 22,
		       y + 230,
		       L"조수 껍질 " + std::to_wstring(m_Materials[6]) + L" · 물결 결정 " +
		           std::to_wstring(m_Materials[7]) + L" · 경계 파편 " +
		           std::to_wstring(m_Materials[8]),
		       Cream);
		for (size_t slot = 0; slot < m_Gear.size(); ++slot)
		{
			std::wstring line = L"[" + std::to_wstring(slot + 1) + L"] " + GearNames[slot];
			line += slot == 0 ? L" · 공격 +" + std::to_wstring(SwordAttack)
			                  : L" · 방어 +" + std::to_wstring(CoatDefense);
			GearState state = m_Gear[slot];
			line += state == GearState::Unmade
			            ? L" · 제작: 야외 재료 " + std::to_wstring(GearCosts[slot]) + L"개"
			        : state == GearState::Equipped ? L" · 장착 중 (누르면 해제)"
			                                       : L" · 보관 중 (누르면 장착)";
			r.Text(x + 22, y + 273 + 31 * static_cast<float>(slot), line, Gold);
		}
		r.Text(x + 22,
		       y + 351,
		       L"[H] 회복 · 동전 " + std::to_wstring(RecoveryCost) + L"개 · 최대 체력의 30%",
		       Gold);
		if (m_MessageTime > 0)
			r.Text(x + 22, y + 385, m_Message, Cream);
	}
	if (!paused && m_Hp <= 0)
	{
		r.Rect(
		    0, 0, static_cast<float>(width), static_cast<float>(height), {.02f, .035f, .03f, .85f});
		r.Text(
		    width * .5f - 220, height * .5f - 30, L"원정 실패 · 체력이 모두 소진되었습니다.", Gold);
		r.Text(width * .5f - 220,
		       height * .5f + 12,
		       L"[R] 부활 · 동전 " + std::to_wstring(RevivalCost) +
		           L"개 · 현재 지역 야영지에서 체력 절반",
		       Cream);
		r.Text(width * .5f - 220,
		       height * .5f + 44,
		       L"부족한 동전은 이후 획득하는 동전으로 갚습니다.",
		       Cream);
	}

	if (IsStoryOpen() && !paused)
	{
		float panelWidth = std::min(1000.f, width - 70.f), left = (width - panelWidth) * .5f;
		float top = height - 320.f;
		r.Rect(left, top, panelWidth, 210, {.035f, .065f, .065f, .98f});
		r.Text(left + 22,
		       top + 15,
		       m_Region == Region::Highlands || m_Region == Region::DragonRoost
		           ? L"바람이 기억하는 경계"
		       : m_Region == Region::MistShore || m_Region == Region::TidalRuins
		           ? L"물결이 돌려준 이름"
		       : m_Region == Region::Confluence ? L"서로 다른 진실"
		       : m_Region == Region::Boundary   ? L"세계의 경계 원정"
		                                        : L"돌에 새긴 귀환 약속",
		       Gold);
		if (m_ChoosingSeal)
		{
			const bool exchange = m_Journal.CanArrangeExchange();
			r.Text(left + 22, top + 51, L"[1] 봉인 유지 · 귀환 표식 보존", Cream);
			r.Text(left + 22, top + 81, L"[2] 경계 개방 · 왕래 확대, 강해지는 울림", Cream);
			r.Text(left + 22,
			       top + 111,
			       exchange ? L"[3] 조건부 교류 · 교대 감시 아래 제한 통행"
			                : L"[3] 잠김 · 드워프 교역, 고룡 동의, 호숫가 인사 필요",
			       exchange ? Cream : Gold);
			r.Text(left + 22, top + 165, L"결정은 변경할 수 없습니다. [E] 나중에 결정", Gold);
		}
		else if (m_ChoosingDragon)
		{
			r.Text(left + 22, top + 55, L"[1] 협상 · 서식지 보존 약속, 바람길 개방", Cream);
			r.Text(
			    left + 22, top + 88, L"[2] 회피 시험 · 세 번의 울림 회피 후 기억과 바람길", Cream);
			r.Text(left + 22,
			       top + 121,
			       L"[3] 거리 두기 · 경고만 기록, 바람길 닫힘, 고원 길 유지",
			       Cream);
			r.Text(left + 22,
			       top + 170,
			       L"접근 방식은 변경할 수 없습니다. 시험 실패 시 E로 재시도합니다.",
			       Gold);
		}
		else if (m_ChoosingCoast)
		{
			r.Text(left + 22, top + 55, L"[1] 이름 없이 인사 전하기 · 응답의 빛을 남김", Cream);
			r.Text(left + 22, top + 91, L"[2] 전달 고리 잠재우기 · 목소리 연결 중단", Cream);
			r.Text(left + 22, top + 145, L"두 선택 모두 썰물길을 통해 돌아갈 수 있습니다.", Gold);
		}
		else if (m_ChoosingDwarf)
		{
			r.Text(left + 22, top + 55, L"[1] 감시 아래 교역 재개 · 분지 지름길 개방", Cream);
			r.Text(left + 22,
			       top + 91,
			       L"[2] 봉인 유지 · 기존 산길 이용, 기록과 안전 점검 우선",
			       Cream);
			r.Text(left + 22,
			       top + 145,
			       L"선택은 이번 여행에 남습니다. 두 선택 모두 다음 모험으로 이어집니다.",
			       Gold);
		}
		else
		{
			const auto& line = m_Dialogue[m_DialoguePage];
			int columns = std::max(1, static_cast<int>((panelWidth - 44) / 19));
			for (size_t i = 0; i < line.size(); i += columns)
				r.Text(left + 22,
				       top + 53 + static_cast<float>(i / columns) * 27,
				       line.substr(i, columns),
				       Cream);
			r.Text(left + 22,
			       top + 170,
			       L"[E / Space] 다음 · " + std::to_wstring(m_DialoguePage + 1) + L" / " +
			           std::to_wstring(m_Dialogue.size()),
			       Gold);
		}
	}
	m_Journal.Draw(r, width, height, m_Region);
	r.Flush();
}
