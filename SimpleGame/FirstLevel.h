#pragma once
#include "LevelModels.h"
#include "GameInput.h"
#include "SceneGraph.h"
#include "WorldDetails.h"
#include <array>
#include <cstdint>
#include <string>

struct MonitorSnapshot;
class QuestJournal;

namespace GameSave
{
	struct Progress;
	struct GroundLoot;
}

class FirstLevel
{
  public:
	using Region = WorldTravel::Region;
	using Exit = WorldTravel::Region;

	explicit FirstLevel(QuestJournal& journal);
	void Reset();
	void ClearInput();
	bool IsSimulationPaused() const;

	SceneGraph& Scene()
	{
		return m_Scene;
	}

	void Begin(uint32_t seed,
	           bool resetProgress = false,
	           Region region = Region::Passage,
	           Region from = Region::Village);
	bool Update(float seconds, const bool* keys);
	bool Key(unsigned char key);
	bool CanSave() const;
	Point PlayerPosition() const;
	GameSave::Progress CaptureProgress() const;
	void RestoreProgress(const GameSave::Progress& progress);
	std::vector<GameSave::GroundLoot> CaptureGroundLoot() const;
	void RestoreGroundLoot(const std::vector<GameSave::GroundLoot>& loot);
	bool RestorePosition(Point position);
	bool BuyVillageMeal();
	bool SellVillageShard();

	WorldDetails::State& World()
	{
		return m_World;
	}

	const WorldDetails::State& World() const
	{
		return m_World;
	}

	bool CanOpenJournal() const
	{
		return !m_Map && !m_Stats && !IsStoryOpen() && m_TrialWaves == 0 && m_Hp > 0;
	}

	bool IsStoryOpen() const
	{
		return !m_Dialogue.empty() || m_ChoosingDwarf || m_ChoosingDragon || m_ChoosingCoast ||
		       m_ChoosingSeal;
	}

	Exit RequestedExit() const
	{
		return m_RequestedExit;
	}

	Region CurrentRegion() const
	{
		return m_Region;
	}

	void Draw(Renderer& renderer, int width, int height, bool postprocess, bool paused);
	void CaptureMonitorState(MonitorSnapshot& snapshot) const;

  private:
	static constexpr int Columns = WorldTravel::Columns;
	static constexpr int Rows = WorldTravel::Rows;
	static constexpr float TileSize = 2.f;
	enum class Tile : unsigned char
	{
		Ground,
		Tree,
		Rock,
		Water
	};

	enum class EnemyKind
	{
		Slime,
		Bandit,
		Archer,
		Priest,
		Wolf,
		Beetle,
		Guardian,
		ScaleLizard,
		WindSprite,
		Emberling,
		TidalCrab,
		EchoJelly,
		BoundaryWatcher,
		Count
	};

	struct EnemyStats
	{
		int hp, damage, experience, coins;
		float speed, range, windup, cooldown;
		Color color;
	};

	static const EnemyStats& Stats(EnemyKind kind);

	struct Enemy
	{
		Actor& actor;
		Point& position;
		Point home;
		EnemyKind kind;
		Point attackTarget = {0, 0};
		float supportCooldown = 3, glow = 0, charge = 0;
		float heat = 0;
		Point chargeDirection = {};
		int facing = 1;
		bool moving = false;
		int hp = 24;
		float cooldown = 1, windup = 0, flash = 0;
		double respawn = 0;

		Enemy(Actor& node, Point origin, EnemyKind type)
		    : actor(node), position(node.Position()), home(origin), kind(type), hp(Stats(type).hp)
		{
		}
	};

	struct Drop
	{
		Actor* actor;
		int coins, shards;
		int material = -1;
	};

	enum class GearState
	{
		Unmade,
		Stored,
		Equipped
	};

	enum class StoryAction
	{
		None,
		Start,
		Record,
		Council,
		DragonStart,
		DragonTrace,
		DragonAudience,
		DragonMemory,
		CoastDream,
		TidalShrine,
		ConfluenceBriefing,
		ConfluenceChart,
		BoundaryRecords,
		BoundarySeal,
		EndingReport
	};

	QuestJournal& m_Journal;
	SceneGraph m_Scene;
	Actor& m_PlayerActor;
	Actor& m_StaticActors;
	Actor& m_EnemyActors;
	Actor& m_DropActors;
	Point& m_Player;
	const bool* m_Input = nullptr;
	int m_Width = 1280, m_Height = 800;
	bool m_Paused = false;
	std::array<Tile, Columns * Rows> m_Tiles;
	std::array<uint8_t, Columns * Rows> m_PondNeighbors = {};
	std::array<float, (Columns + 1) * (Rows + 1)> m_RoadCoverage = {};
	std::array<int, Columns * Rows> m_Distance;
	std::vector<Enemy> m_Enemies;
	std::vector<Drop> m_Drops;
	std::vector<Actor*> m_Exits;
	Actor* m_SurveyStone = nullptr;
	Actor* m_StoryContact = nullptr;
	Actor* m_Smith = nullptr;
	Actor* m_DragonTrace = nullptr;
	std::vector<std::wstring> m_Dialogue;
	size_t m_DialoguePage = 0;
	StoryAction m_StoryAction = StoryAction::None;
	bool m_ChoosingDwarf = false;
	bool m_ChoosingDragon = false;
	bool m_ChoosingCoast = false;
	bool m_ChoosingSeal = false;
	int m_TrialWaves = 0;
	float m_TrialWindup = 0;
	Point m_TrialTarget = {};
	Region m_Region = Region::Passage;
	WorldDetails::State m_World;
	Exit m_RequestedExit = Exit::None;
	WorldTravel::ReturnTrail m_ReturnTrail;
	bool m_ReturnedFromEdge = false;
	LevelModels m_Models;
	Point m_Camera = WorldTravel::NearGate, m_Aim = {1, 0};
	int m_Level = 1, m_Experience = 0, m_Hp = 100, m_Coins = 0, m_Shards = 0;
	std::array<int, 9> m_Materials = {};
	std::array<GearState, 2> m_Gear = {};
	int m_RevivalDebt = 0;
	int m_Facing = 1, m_Kills = 0, m_FlowTarget = -1;
	uint32_t m_Seed = 1, m_Random = 1;
	float m_Time = 0, m_AttackCooldown = 0, m_Swing = 0, m_HitCooldown = 0, m_MessageTime = 0;
	bool m_Initialized = false, m_Walking = false, m_Map = false, m_Stats = false;
	bool m_AttackQueued = false;
	std::wstring m_Message;
	int AttackPower() const;
	void ResetProgress();
	int MaxHp() const;
	int Defense() const;
	static int ExperienceAt(int level);
	uint32_t Random();
	void Generate();
	bool Connected() const;
	bool NeighborPathsConnected(int cell) const;
	int Cell(Point position) const;
	Point Center(int cell) const;
	bool Walkable(Point position) const;
	bool ClearLine(Point from, Point to) const;
	bool SafeExit(Point position, float margin = 9) const;
	bool OnTravelRoad(Point position) const;
	float TravelRoadDistance(Point position) const;
	int NearbyExit() const;
	void Move(Point& position, Point delta);
	void RebuildFlow();
	void Step(float dt, const bool* keys);
	void UpdatePlayer(float dt);
	void UpdateEnemy(Enemy& enemy, float dt);
	void BuildScene();
	void DrawPond(Renderer& renderer, int cell, Point center) const;
	void BuildDwarfScene();
	void BuildDragonScene();
	void BuildCoastScene();
	void BuildConfluenceScene();
	void BuildBoundaryScene();
	void InteractCoast();
	void InteractConfluence(bool atChart);
	void InteractBoundary(bool atSeal);
	void InteractDragon();
	void StartDragonTrial();
	void UpdateDragonTrial(float dt);
	void InteractStory();
	void FinishStory();
	Point StoryTarget() const;
	LevelModel EnemyModel(EnemyKind kind) const;
	void ModelActor(Actor& actor, LevelModel model, int enemy = -1);
	void DrawHud(Renderer& renderer, int width, int height, bool paused);
	void Attack();
	void AddDrop(const GameSave::GroundLoot& loot, const std::string& name);
	int EarnCoins(int coins);
	void Pickup();
	void UseGear(size_t slot);
	void Recover();
	void Revive();
	void GainExperience(int amount);
	void Message(const std::wstring& text);
	Point Project(Point point, int width, int height) const;
};
