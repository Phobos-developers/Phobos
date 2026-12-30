#include "SkillPlacement.h"

#include <algorithm>
#include <climits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <BuildingClass.h>
#include <BuildingTypeClass.h>
#include <CellClass.h>
#include <FootClass.h>
#include <Helpers/Enumerators.h>
#include <HouseClass.h>
#include <InfantryClass.h>
#include <MapClass.h>
#include <RulesClass.h>
#include <TechnoClass.h>
#include <TerrainClass.h>
#include <UnitClass.h>
#include <Unsorted.h>

#include <Ext/Techno/Body.h>
#include <Ext/TerrainType/Body.h>
#include <Utilities/Debug.h>

namespace
{
	constexpr CoordStruct kInfSubcells[3] =
	{
		{  64, -64, 0 }, // East
		{ -64,  64, 0 }, // South
		{  64,  64, 0 }, // Southeast
	};

	struct ScenarioInitGuard
	{
		ScenarioInitGuard() noexcept { ++Unsorted::ScenarioInit; }
		~ScenarioInitGuard() noexcept { --Unsorted::ScenarioInit; }
	};

	bool HasBuildOnTerrain(CellClass* pCell)
	{
		TerrainClass* pTerrain = pCell ? pCell->GetTerrain(false) : nullptr;
		if (!pTerrain)
		{
			return false;
		}
		if (const auto* pTerrainExt = TerrainTypeExt::TryFetch(pTerrain->Type))
		{
			if (pTerrainExt->CanBeBuiltOn)
			{
				return false;
			}
		}
		return true;
	}

	void FinalizeInstantBuilding(BuildingClass* pBuilding)
	{
		pBuilding->BState = static_cast<int>(BStateType::None);
		pBuilding->QueueBState = static_cast<int>(BStateType::None);
		pBuilding->BeginMode(BStateType::Idle);
		pBuilding->IsReadyToCommence = true;
		pBuilding->Place(false);
		pBuilding->QueueMission(Mission::Guard, false);
	}
}

CellStruct SkillPlacement::GetBuildingAnchor(const BuildingTypeClass* pType, CellStruct center) noexcept
{
	if (pType && (pType->GetFoundationWidth() > 2 || pType->GetFoundationHeight(false) > 2))
	{
		--center.X;
		--center.Y;
	}
	return center;
}

CellStruct SkillPlacement::GetBuildingAnchor(const BuildingClass* pBuilding, CellStruct center) noexcept
{
	return GetBuildingAnchor(pBuilding ? pBuilding->Type : nullptr, center);
}

int SkillPlacement::CallEngineFlushForPlacement(
	const BuildingTypeClass* pType,
	const CellStruct& anchor,
	HouseClass* pHouse)
{
	if (!pType)
	{
		return 2;
	}
	// Verified in gamemd.exe decomp (builtype.cpp:687): BuildingTypeClass::Flush_For_Placement is 0x45EE70
	using FlushFn = int(__thiscall*)(const BuildingTypeClass*, const CellStruct&, HouseClass*);
	return reinterpret_cast<FlushFn>(0x45EE70)(pType, anchor, pHouse);
}

bool SkillPlacement::CollectBuildingsOnCell(
	CellClass* pCell,
	std::set<BuildingClass*>& buildings,
	BuildingClass* pExclude)
{
	if (!pCell)
	{
		return false;
	}
	bool found = false;
	for (NextObject object(pCell->GetContent()); object; ++object)
	{
		BuildingClass* pTarget = abstract_cast<BuildingClass*, true>(*object);
		if (!pTarget || pTarget == pExclude)
		{
			continue;
		}
		buildings.insert(pTarget);
		found = true;
	}
	return found;
}

bool SkillPlacement::CollectFootsOnCell(CellClass* pCell, std::set<FootClass*>& foots)
{
	if (!pCell)
	{
		return false;
	}
	bool found = false;
	for (NextObject object(pCell->GetContent()); object; ++object)
	{
		if (FootClass* pTarget = abstract_cast<FootClass*, true>(*object))
		{
			foots.insert(pTarget);
			found = true;
		}
	}
	return found;
}

bool SkillPlacement::PreviewFoundation(
	const BuildingTypeClass* pType,
	const CoordStruct& location,
	BuildingClass* pExclude,
	FoundationPreview& out,
	FoundationTerrainMode mode)
{
	out = {};
	if (!pType || !pType->FoundationData)
	{
		return false;
	}

	std::set<CellClass*> cells{};
	for (const CellStruct* p = pType->FoundationData; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
	{
		const CellStruct cell{
			static_cast<short>(location.X / 256 + p->X),
			static_cast<short>(location.Y / 256 + p->Y)
		};

		CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
		if (!pCell || !cells.insert(pCell).second)
		{
			continue;
		}

		out.Cells.push_back(pCell->MapCoords);
		const bool hasBlockingTerrain = HasBuildOnTerrain(pCell);
		const bool hasOverlay = pCell->OverlayTypeIndex != -1;
		bool terrainOrOverlay = false;

		switch (mode)
		{
		case FoundationTerrainMode::Default:
			terrainOrOverlay = hasOverlay
				|| hasBlockingTerrain
				|| pCell->LandType == LandType::Rock
				|| pCell->LandType == LandType::Wall
				|| pCell->LandType == LandType::Water;
			break;
		case FoundationTerrainMode::Amphibious:
			terrainOrOverlay = hasOverlay
				|| hasBlockingTerrain
				|| pCell->LandType == LandType::Rock
				|| pCell->LandType == LandType::Wall;
			break;
		case FoundationTerrainMode::Navy:
			terrainOrOverlay = pCell->LandType != LandType::Water
				|| hasOverlay
				|| hasBlockingTerrain;
			break;
		case FoundationTerrainMode::Everywhere:
			terrainOrOverlay = false;
			break;
		}

		if (hasOverlay)
		{
			out.HasOverlay = true;
		}
		if (terrainOrOverlay)
		{
			out.TerrainOrOverlayCells.insert(pCell);
		}

		const bool hasBuilding = CollectBuildingsOnCell(pCell, out.Buildings, pExclude);
		if (hasBuilding)
		{
			out.BuildingCells.insert(pCell);
		}

		CollectFootsOnCell(pCell, out.Foots);

		if (terrainOrOverlay || hasBuilding)
		{
			out.BlockedCells.insert(pCell);
		}
	}

	out.Valid = !out.Cells.empty();
	return out.Valid;
}

bool SkillPlacement::GetInfantryPlacementCoords(
	CellClass* pCell,
	CoordStruct& outCoords,
	int preferredSlot)
{
	outCoords = CoordStruct::Empty;
	if (!pCell)
	{
		return false;
	}

	const CoordStruct center = pCell->GetCoordsWithBridge();
	outCoords = center;

	auto trySlot = [&](int slot) -> bool
	{
		if (slot < 0 || slot >= 3)
		{
			return false;
		}
		CoordStruct wanted = center;
		wanted.X += kInfSubcells[slot].X;
		wanted.Y += kInfSubcells[slot].Y;

		CoordStruct sub{};
		pCell->FindInfantrySubposition(&sub, wanted, false, false, true);
		if (sub.X == -1 && sub.Y == -1)
		{
			return false;
		}
		outCoords = sub;
		return true;
	};

	if (preferredSlot >= 0 && preferredSlot < 3 && trySlot(preferredSlot))
	{
		return true;
	}
	for (int slot = 0; slot < 3; ++slot)
	{
		if (slot != preferredSlot && trySlot(slot))
		{
			return true;
		}
	}
	return false;
}

bool SkillPlacement::PutMobile(
	TechnoClass* pTechno,
	CellClass* pCell,
	bool forceCreate,
	CoordStruct& outCoords)
{
	if (!pTechno || !pCell)
	{
		return false;
	}
	outCoords = pCell->GetCoordsWithBridge();
	if (pTechno->WhatAmI() == AbstractType::Infantry)
	{
		GetInfantryPlacementCoords(pCell, outCoords);
	}

	if (forceCreate)
	{
		ScenarioInitGuard guard;
		return pTechno->Unlimbo(outCoords, DirType::East);
	}
	return pTechno->Unlimbo(outCoords, DirType::East);
}

void SkillPlacement::EvictFootsFromFoundation(
	const BuildingTypeClass* pType,
	const CellStruct& anchor,
	HouseClass* pOwner,
	const std::set<CellClass*>& foundationCells,
	const std::set<FootClass*>& foots)
{
	if (!pType || foots.empty())
	{
		return;
	}

	// First trigger engine UnitDelivery-style Flush_For_Placement (0x45EE70) scatter signal
	CallEngineFlushForPlacement(pType, anchor, pOwner);

	// 1x1 foundation: fast Scatter
	if (foundationCells.size() <= 1)
	{
		const CoordStruct center = CellClass::Cell2Coord(anchor);
		for (FootClass* pFoot : foots)
		{
			if (pFoot && pFoot->IsAlive && !pFoot->InLimbo)
			{
				pFoot->Scatter(center, true, false);
			}
		}
		return;
	}

	// Multi-cell eviction algorithm from 7e80372: build perimeter cells from
	// FoundationOutside + 8-neighbors (excluding foundation cells themselves)
	auto cellKey = [](const CellStruct& c) noexcept -> int
	{
		return (static_cast<int>(c.Y) << 16) | static_cast<unsigned short>(c.X);
	};

	std::unordered_set<int> foundationKeys{};
	foundationKeys.reserve(foundationCells.size() * 2);
	for (CellClass* pCell : foundationCells)
	{
		if (pCell)
		{
			foundationKeys.insert(cellKey(pCell->MapCoords));
		}
	}

	std::unordered_map<int, CellClass*> candidateMap{};
	candidateMap.reserve(foundationCells.size() * 4 + 16);
	auto addCandidate = [&](const CellStruct& pos)
	{
		const int key = cellKey(pos);
		if (foundationKeys.contains(key) || candidateMap.contains(key))
		{
			return;
		}
		if (CellClass* pCell = MapClass::Instance.TryGetCellAt(pos))
		{
			if (!pCell->GetBuilding())
			{
				candidateMap.emplace(key, pCell);
			}
		}
	};

	if (pType->FoundationOutside)
	{
		for (const CellStruct* p = pType->FoundationOutside; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
		{
			addCandidate(CellStruct{
				static_cast<short>(anchor.X + p->X),
				static_cast<short>(anchor.Y + p->Y)
			});
		}
	}

	static constexpr CellStruct kNeighbors[8] =
	{
		{ -1, -1 }, {  0, -1 }, {  1, -1 },
		{ -1,  0 },              {  1,  0 },
		{ -1,  1 }, {  0,  1 }, {  1,  1 }
	};
	for (CellClass* pFoundationCell : foundationCells)
	{
		if (!pFoundationCell)
		{
			continue;
		}
		const CellStruct center = pFoundationCell->MapCoords;
		for (const CellStruct& off : kNeighbors)
		{
			addCandidate(CellStruct{
				static_cast<short>(center.X + off.X),
				static_cast<short>(center.Y + off.Y)
			});
		}
	}

	if (candidateMap.empty())
	{
		return;
	}

	std::vector<CellClass*> candidates{};
	candidates.reserve(candidateMap.size());
	for (auto& [k, cellPtr] : candidateMap)
	{
		(void)k;
		candidates.push_back(cellPtr);
	}

	for (FootClass* pFoot : foots)
	{
		if (!pFoot || !pFoot->IsAlive || pFoot->Health <= 0 || pFoot->InLimbo)
		{
			continue;
		}

		// Undeploy deployed infantry / simple deployer units so they can move off
		if (auto* pInf = abstract_cast<InfantryClass*>(pFoot))
		{
			if (pInf->IsDeployed())
			{
				pInf->PlayAnim(Sequence::Undeploy, true);
			}
		}
		else if (auto* pUnit = abstract_cast<UnitClass*>(pFoot))
		{
			if (pUnit->Deployed)
			{
				pUnit->Undeploy();
			}
		}

		const CellStruct from = pFoot->GetMapCoords();
		CellClass* pBest = nullptr;
		int bestDist = INT_MAX;
		for (CellClass* pCand : candidates)
		{
			const int dx = pCand->MapCoords.X - from.X;
			const int dy = pCand->MapCoords.Y - from.Y;
			const int dist = dx * dx + dy * dy;
			if (dist < bestDist)
			{
				bestDist = dist;
				pBest = pCand;
			}
		}
		if (pBest)
		{
			pFoot->SetDestination(pBest, true);
			pFoot->QueueMission(Mission::Move, true);
		}
	}
}

void SkillPlacement::PrepareFoundationAndEvict(
	BuildingClass* pBuilding,
	const CellStruct& anchor,
	BuildingClass* pExclude,
	bool killOccupying)
{
	if (!pBuilding || !pBuilding->Type || !pBuilding->Type->FoundationData)
	{
		return;
	}

	std::set<CellClass*> cells{};
	std::set<BuildingClass*> buildings{};
	std::set<FootClass*> foots{};

	for (const CellStruct* p = pBuilding->Type->FoundationData; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
	{
		const CellStruct pos{
			static_cast<short>(anchor.X + p->X),
			static_cast<short>(anchor.Y + p->Y)
		};
		if (CellClass* pCell = MapClass::Instance.TryGetCellAt(pos))
		{
			cells.insert(pCell);
			CollectBuildingsOnCell(pCell, buildings, pExclude);
			CollectFootsOnCell(pCell, foots);

			// Clean buildable terrain objects (Phobos CanBeBuiltOn)
			if (TerrainClass* pTerrain = pCell->GetTerrain(false))
			{
				if (const auto* pTerrainExt = TerrainTypeExt::TryFetch(pTerrain->Type))
				{
					if (pTerrainExt->CanBeBuiltOn)
					{
						pCell->RemoveContent(pTerrain, false);
						TerrainTypeExt::Remove(pTerrain);
					}
				}
			}
		}
	}

	EvictFootsFromFoundation(pBuilding->Type, anchor, pBuilding->Owner, cells, foots);

	if (killOccupying)
	{
		for (BuildingClass* pTarget : buildings)
		{
			if (!pTarget)
			{
				continue;
			}
			if (pTarget->Health > 0 && pTarget->IsAlive)
			{
				int killDmg = pTarget->Health + 1;
				WarheadTypeClass* pWH = RulesClass::Instance ? RulesClass::Instance->C4Warhead : nullptr;
				pTarget->ReceiveDamage(&killDmg, 0, pWH, nullptr, true, !pTarget->Type->Crewed, nullptr);
			}
			if (!pTarget->InLimbo)
			{
				pTarget->Limbo();
			}
			pTarget->AfterDestruction();
			pTarget->UnInit();
		}

		for (CellClass* pCell : cells)
		{
			if (pCell->OverlayTypeIndex != -1)
			{
				pCell->OverlayTypeIndex = -1;
				pCell->OverlayData = 0;
			}
		}
	}
}

bool SkillPlacement::IsFoundationClearForPlace(const BuildingTypeClass* pType, const CellStruct& anchor)
{
	if (!pType || !pType->FoundationData)
	{
		return false;
	}
	for (const CellStruct* p = pType->FoundationData; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
	{
		const CellStruct pos{
			static_cast<short>(anchor.X + p->X),
			static_cast<short>(anchor.Y + p->Y)
		};
		CellClass* pCell = MapClass::Instance.TryGetCellAt(pos);
		if (!pCell)
		{
			continue;
		}
		// 0x20 Units, 0x40 Aircraft, 0x80 Buildings, plus infantry subcell flags 0x1C
		if (pCell->OccupationFlags & (0x1C | 0x20 | 0x40 | 0x80))
		{
			return false;
		}
		std::set<FootClass*> foots{};
		if (CollectFootsOnCell(pCell, foots))
		{
			return false;
		}
		std::set<BuildingClass*> buildings{};
		if (CollectBuildingsOnCell(pCell, buildings, nullptr))
		{
			return false;
		}
	}
	return true;
}

bool SkillPlacement::FinalizeBuildingPlacement(
	BuildingClass* pBuilding,
	const CellStruct& anchor,
	const CoordStruct& location,
	bool noBuildup,
	bool killOccupying,
	bool relocateStragglers)
{
	if (!pBuilding || !pBuilding->Type || !pBuilding->Type->FoundationData)
	{
		return false;
	}

	std::set<CellClass*> cells{};
	std::set<BuildingClass*> buildings{};
	std::set<FootClass*> foots{};
	for (const CellStruct* p = pBuilding->Type->FoundationData; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
	{
		const CellStruct pos{
			static_cast<short>(anchor.X + p->X),
			static_cast<short>(anchor.Y + p->Y)
		};
		if (CellClass* pCell = MapClass::Instance.TryGetCellAt(pos))
		{
			cells.insert(pCell);
			CollectBuildingsOnCell(pCell, buildings, nullptr);
			CollectFootsOnCell(pCell, foots);
		}
	}

	if (!buildings.empty())
	{
		if (!killOccupying)
		{
			return false;
		}
		PrepareFoundationAndEvict(pBuilding, anchor, nullptr, true);
	}

	std::vector<std::pair<FootClass*, CellStruct>> displaced{};
	if (!foots.empty())
	{
		if (!relocateStragglers)
		{
			return false;
		}
		displaced.reserve(foots.size());
		for (FootClass* pFoot : foots)
		{
			if (pFoot && pFoot->IsAlive && !pFoot->InLimbo)
			{
				const CellStruct oldCell = pFoot->GetMapCoords();
				pFoot->SetDestination(nullptr, true);
				pFoot->Limbo();
				displaced.emplace_back(pFoot, oldCell);
			}
		}
	}

	const CoordStruct xyz = CellClass::Cell2Coord(anchor, location.Z);
	bool placed = false;
	{
		ScenarioInitGuard guard;
		placed = pBuilding->Unlimbo(xyz, DirType::North);
	}

	if (placed && !pBuilding->InLimbo)
	{
		if (noBuildup)
		{
			FinalizeInstantBuilding(pBuilding);
		}
		else
		{
			if (auto* pExt = TechnoExt::TryFetch(pBuilding))
			{
				pExt->ForcePlaced = true;
			}
			pBuilding->DestroyNthAnim(BuildingAnimSlot::All);
			pBuilding->BeginMode(BStateType::Construction);
			pBuilding->IsReadyToCommence = false;
			if (pBuilding->CurrentMission != Mission::Construction)
			{
				pBuilding->QueueMission(Mission::Construction, false);
				pBuilding->NextMission();
			}
		}
	}

	for (auto& [pFoot, oldCell] : displaced)
	{
		if (!pFoot || !pFoot->InLimbo || !pFoot->GetTechnoType())
		{
			continue;
		}
		TechnoTypeClass* pFootType = pFoot->GetTechnoType();
		const CellStruct nearCell = MapClass::Instance.NearByLocation(
			oldCell,
			pFootType->SpeedType,
			-1,
			pFootType->MovementZone,
			false,
			1, 1,
			true,
			false,
			false,
			true,
			oldCell,
			false,
			false);
		CellClass* pNearbyCell = MapClass::Instance.TryGetCellAt(nearCell);
		CoordStruct outCoords{};
		if (!pNearbyCell || !PutMobile(pFoot, pNearbyCell, true, outCoords))
		{
			pFoot->UnInit();
		}
	}

	return placed && !pBuilding->InLimbo;
}

bool SkillPlacement::PutBuilding(
	BuildingClass* pBuilding,
	const CoordStruct& location,
	CellClass* pCell,
	bool killOccupying,
	BuildingClass* pExclude,
	bool& deferred,
	const CellStruct* pAnchor,
	bool noBuildup,
	int waitFrames)
{
	deferred = false;
	if (!pBuilding || !pBuilding->Type || !pBuilding->Type->FoundationData || (!pCell && !pAnchor))
	{
		return false;
	}

	const CellStruct anchor = pAnchor
		? *pAnchor
		: GetBuildingAnchor(pBuilding->Type, pCell->MapCoords);

	PrepareFoundationAndEvict(pBuilding, anchor, pExclude, killOccupying);

	if (IsFoundationClearForPlace(pBuilding->Type, anchor))
	{
		return FinalizeBuildingPlacement(pBuilding, anchor, location, noBuildup, killOccupying, true);
	}

	int cellCount = 0;
	for (const CellStruct* p = pBuilding->Type->FoundationData; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
	{
		++cellCount;
	}

	PendingItem item{};
	item.Building = pBuilding;
	item.Anchor = anchor;
	item.Location = CellClass::Cell2Coord(anchor, location.Z);
	item.NoBuildup = noBuildup;
	item.KillOccupying = killOccupying;
	item.MaxWaitFrames = waitFrames > 0 ? waitFrames : (30 + cellCount * 3);
	_pending.push_back(std::move(item));
	deferred = true;
	return true;
}

bool SkillPlacement::SetCallbacks(
	BuildingClass* pBuilding,
	std::function<void(BuildingClass*)> onPlaced,
	std::function<void(BuildingClass*)> onFailed,
	TechnoClass* callbackOwner)
{
	for (PendingItem& item : _pending)
	{
		if (item.Building == pBuilding)
		{
			item.OnPlaced = std::move(onPlaced);
			item.OnFailed = std::move(onFailed);
			item.CallbackOwner = callbackOwner;
			return true;
		}
	}
	return false;
}

void SkillPlacement::Update()
{
	if (_pending.empty())
	{
		return;
	}

	std::vector<PendingItem> batch{};
	batch.swap(_pending);

	for (PendingItem& item : batch)
	{
		if (!item.Building || !item.Building->InLimbo)
		{
			continue;
		}
		if (item.CallbackOwner && !item.CallbackOwner->IsAlive)
		{
			if (item.OnFailed)
			{
				item.OnFailed(item.Building);
			}
			else if (item.Building->InLimbo)
			{
				item.Building->UnInit();
			}
			continue;
		}

		++item.WaitedFrames;
		const bool ready = IsFoundationClearForPlace(item.Building->Type, item.Anchor);
		const bool timedOut = item.WaitedFrames >= item.MaxWaitFrames;

		if (!ready && !timedOut)
		{
			// Re-nudge any units still standing on the foundation
			PrepareFoundationAndEvict(item.Building, item.Anchor, nullptr, item.KillOccupying);
			_pending.push_back(std::move(item));
			continue;
		}

		const bool placed = FinalizeBuildingPlacement(
			item.Building, item.Anchor, item.Location, item.NoBuildup, item.KillOccupying, true);
		if (placed)
		{
			if (item.OnPlaced)
			{
				item.OnPlaced(item.Building);
			}
		}
		else
		{
			if (item.OnFailed)
			{
				item.OnFailed(item.Building);
			}
			else if (item.Building && item.Building->InLimbo)
			{
				item.Building->UnInit();
			}
		}
	}
}

void SkillPlacement::Flush()
{
	if (_pending.empty())
	{
		return;
	}
	std::vector<PendingItem> batch{};
	batch.swap(_pending);
	for (PendingItem& item : batch)
	{
		if (!item.Building || !item.Building->InLimbo)
		{
			continue;
		}
		const bool placed = FinalizeBuildingPlacement(
			item.Building, item.Anchor, item.Location, item.NoBuildup, item.KillOccupying, true);
		if (placed)
		{
			if (item.OnPlaced)
			{
				item.OnPlaced(item.Building);
			}
		}
		else
		{
			if (item.OnFailed)
			{
				item.OnFailed(item.Building);
			}
			else if (item.Building && item.Building->InLimbo)
			{
				item.Building->UnInit();
			}
		}
	}
}

void SkillPlacement::Clear()
{
	_pending.clear();
}

void SkillPlacement::OnObjectRemoved(TechnoClass* pTechno)
{
	if (!pTechno || _pending.empty())
	{
		return;
	}
	for (auto it = _pending.begin(); it != _pending.end();)
	{
		if (it->Building == pTechno)
		{
			it = _pending.erase(it);
			continue;
		}
		if (it->CallbackOwner == pTechno)
		{
			BuildingClass* bld = it->Building;
			auto failFn = std::move(it->OnFailed);
			it = _pending.erase(it);
			if (failFn)
			{
				failFn(bld);
			}
			else if (bld && bld->InLimbo)
			{
				bld->UnInit();
			}
			continue;
		}
		++it;
	}
}

TechnoClass* CreateAndPutTechno(
	TechnoTypeClass* pType,
	HouseClass* pHouse,
	CoordStruct location,
	CellClass* pCell,
	bool buildUp,
	bool killOccupying,
	BuildingClass* pExclude,
	bool* outDeferred,
	const CellStruct* pBuildingAnchor,
	bool /*virtualUnit*/,
	int waitFrames)
{
	if (outDeferred)
	{
		*outDeferred = false;
	}
	if (!pType || !pHouse)
	{
		return nullptr;
	}
	if (!pCell)
	{
		pCell = MapClass::Instance.TryGetCellAt(location);
	}
	if (!pCell && !pBuildingAnchor)
	{
		return nullptr;
	}

	TechnoClass* pTechno = static_cast<TechnoClass*>(pType->CreateObject(pHouse));
	if (!pTechno)
	{
		return nullptr;
	}

	if (auto* pBuilding = abstract_cast<BuildingClass*>(pTechno))
	{
		bool deferred = false;
		const bool noBuildup = !buildUp && false; // Skill spawns play buildup unless instant
		if (!SkillPlacement::PutBuilding(
			pBuilding, location, pCell, killOccupying, pExclude,
			deferred, pBuildingAnchor, noBuildup, waitFrames))
		{
			if (pBuilding->InLimbo)
			{
				pBuilding->UnInit();
			}
			return nullptr;
		}
		if (outDeferred)
		{
			*outDeferred = deferred;
		}
		return pBuilding;
	}

	CoordStruct placedCoords{};
	if (!SkillPlacement::PutMobile(pTechno, pCell, true, placedCoords))
	{
		if (pTechno->InLimbo)
		{
			pTechno->UnInit();
		}
		return nullptr;
	}
	return pTechno;
}
