#pragma once

#include <functional>
#include <set>
#include <vector>

#include <GeneralDefinitions.h>
#include <GeneralStructures.h>

class BuildingClass;
class BuildingTypeClass;
class CellClass;
class FootClass;
class HouseClass;
class TechnoClass;
class TechnoTypeClass;

enum class FoundationTerrainMode
{
	Default,
	Amphibious,
	Navy,
	Everywhere
};

struct FoundationPreview
{
	bool Valid = false;
	std::vector<CellStruct> Cells{};
	std::set<CellClass*> BlockedCells{};
	std::set<CellClass*> TerrainOrOverlayCells{};
	std::set<CellClass*> BuildingCells{};
	std::set<BuildingClass*> Buildings{};
	std::set<FootClass*> Foots{};
	bool HasOverlay = false;
};

class SkillPlacement
{
public:
	static CellStruct GetBuildingAnchor(const BuildingTypeClass* pType, CellStruct center) noexcept;
	static CellStruct GetBuildingAnchor(const BuildingClass* pBuilding, CellStruct center) noexcept;

	static bool PreviewFoundation(
		const BuildingTypeClass* pType,
		const CoordStruct& location,
		BuildingClass* pExclude,
		FoundationPreview& out,
		FoundationTerrainMode mode = FoundationTerrainMode::Default);

	static int CallEngineFlushForPlacement(
		const BuildingTypeClass* pType,
		const CellStruct& anchor,
		HouseClass* pHouse);

	static bool GetInfantryPlacementCoords(
		CellClass* pCell,
		CoordStruct& outCoords,
		int preferredSlot = -1);

	static bool PutMobile(
		TechnoClass* pTechno,
		CellClass* pCell,
		bool forceCreate,
		CoordStruct& outCoords);

	static bool PutBuilding(
		BuildingClass* pBuilding,
		const CoordStruct& location,
		CellClass* pCell,
		bool killOccupying,
		BuildingClass* pExclude,
		bool& deferred,
		const CellStruct* pAnchor = nullptr,
		bool noBuildup = false,
		int waitFrames = 0);

	static bool SetCallbacks(
		BuildingClass* pBuilding,
		std::function<void(BuildingClass*)> onPlaced,
		std::function<void(BuildingClass*)> onFailed = nullptr,
		TechnoClass* callbackOwner = nullptr);

	static void Update();
	static void Flush();
	static void Clear();
	static void OnObjectRemoved(TechnoClass* pTechno);

private:
	struct PendingItem
	{
		BuildingClass* Building = nullptr;
		TechnoClass* CallbackOwner = nullptr;
		CellStruct Anchor = CellStruct::Empty;
		CoordStruct Location = CoordStruct::Empty;
		bool NoBuildup = false;
		bool KillOccupying = false;
		int WaitedFrames = 0;
		int MaxWaitFrames = 30;
		std::function<void(BuildingClass*)> OnPlaced{};
		std::function<void(BuildingClass*)> OnFailed{};
	};

	static bool CollectBuildingsOnCell(CellClass* pCell, std::set<BuildingClass*>& buildings, BuildingClass* pExclude);
	static bool CollectFootsOnCell(CellClass* pCell, std::set<FootClass*>& foots);
	static void EvictFootsFromFoundation(
		const BuildingTypeClass* pType,
		const CellStruct& anchor,
		HouseClass* pOwner,
		const std::set<CellClass*>& foundationCells,
		const std::set<FootClass*>& foots);
	static void PrepareFoundationAndEvict(
		BuildingClass* pBuilding,
		const CellStruct& anchor,
		BuildingClass* pExclude,
		bool killOccupying);
	static bool IsFoundationClearForPlace(const BuildingTypeClass* pType, const CellStruct& anchor);
	static bool FinalizeBuildingPlacement(
		BuildingClass* pBuilding,
		const CellStruct& anchor,
		const CoordStruct& location,
		bool noBuildup,
		bool killOccupying,
		bool relocateStragglers);

	inline static std::vector<PendingItem> _pending{};
};

using PlacementManager = SkillPlacement;

TechnoClass* CreateAndPutTechno(
	TechnoTypeClass* pType,
	HouseClass* pHouse,
	CoordStruct location,
	CellClass* pCell = nullptr,
	bool buildUp = false,
	bool killOccupying = false,
	BuildingClass* pExclude = nullptr,
	bool* outDeferred = nullptr,
	const CellStruct* pBuildingAnchor = nullptr,
	bool virtualUnit = false,
	int waitFrames = 0);
