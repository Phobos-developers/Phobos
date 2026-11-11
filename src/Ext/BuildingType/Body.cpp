#include "Body.h"

#include <EventClass.h>
#include <TunnelLocomotionClass.h>

#include <Ext/House/Body.h>
#include <Ext/SWType/Body.h>

BuildingTypeExt::ExtContainer BuildingTypeExt::ExtMap;

std::vector<TechnoClass*> BuildingTypeExt::CleanCheckedTechnos;
std::vector<CellClass*> BuildingTypeExt::CleanCheckedCells;
std::vector<CellClass*> BuildingTypeExt::CleanOptionalCells;
std::vector<TechnoClass*> BuildingTypeExt::CleanReCheckedTechnos;
std::vector<BuildingTypeExt::InfantryCountInCell> BuildingTypeExt::CleanInfantryCells;
std::vector<BuildingTypeExt::TechnoWithDestination> BuildingTypeExt::CleanFinalOrder;
std::vector<CellClass*> BuildingTypeExt::CleanDeleteCells;
std::vector<TechnoClass*> BuildingTypeExt::CleanOptionalTechnos;

static bool InitStaticBuildingTypeContainers()
{
	BuildingTypeExt::CleanCheckedTechnos.reserve(24);
	BuildingTypeExt::CleanCheckedTechnos.clear();
	BuildingTypeExt::CleanCheckedCells.reserve(24);
	BuildingTypeExt::CleanCheckedCells.clear();
	BuildingTypeExt::CleanOptionalCells.reserve(24);
	BuildingTypeExt::CleanOptionalCells.clear();
	BuildingTypeExt::CleanReCheckedTechnos.reserve(12);
	BuildingTypeExt::CleanReCheckedTechnos.clear();
	BuildingTypeExt::CleanInfantryCells.reserve(4);
	BuildingTypeExt::CleanInfantryCells.clear();
	BuildingTypeExt::CleanFinalOrder.reserve(24);
	BuildingTypeExt::CleanFinalOrder.clear();
	BuildingTypeExt::CleanDeleteCells.reserve(4);
	BuildingTypeExt::CleanDeleteCells.clear();
	BuildingTypeExt::CleanOptionalTechnos.reserve(4);
	BuildingTypeExt::CleanOptionalTechnos.clear();

	return true;
}

bool BuildingTypeExt::ContainersInit = InitStaticBuildingTypeContainers();
BuildingTypeExt::ExtContainer::ExtContainer() : Container("BuildingTypeClass") { }
BuildingTypeExt::ExtContainer::~ExtContainer() = default;

// Assuming SuperWeapon & SuperWeapon2 are used (for the moment)
int BuildingTypeExt::GetSuperWeaponCount() const
{
	// The user should only use SuperWeapon and SuperWeapon2 if the attached sw count isn't bigger than 2
	const auto pThis = this->OwnerObject();
	int count = pThis->SuperWeapon >= 0 ? 1 : 0;
	count += pThis->SuperWeapon2 >= 0 ? 1 : 0;
	return count + this->SuperWeapons.size();
}

int BuildingTypeExt::GetSuperWeaponIndex(const int index, HouseClass* pHouse) const
{
	const int idxSW = this->GetSuperWeaponIndex(index);

	if (const auto pSuper = pHouse->Supers.GetItemOrDefault(idxSW))
	{
		const auto pExt = SWTypeExt::Fetch(pSuper->Type);

		if (!pExt->IsAvailable(pHouse))
			return -1;
	}

	return idxSW;
}

int BuildingTypeExt::GetSuperWeaponIndex(const int index) const
{
	const auto pThis = this->OwnerObject();

	// 2 = SuperWeapon & SuperWeapon2
	if (index < 2)
		return !index ? pThis->SuperWeapon : pThis->SuperWeapon2;
	else if (index - 2 < (int)this->SuperWeapons.size())
		return this->SuperWeapons[index - 2];

	return -1;
}

void BuildingTypeExt::PlayBunkerSound(BuildingClass const* pThis, bool buildUp)
{
	auto const pTypeExt = BuildingTypeExt::Fetch(pThis->Type);
	auto const nSound = buildUp
		? pTypeExt->BunkerWallsUpSound.Get(RulesClass::Instance->BunkerWallsUpSound)
		: pTypeExt->BunkerWallsDownSound.Get(RulesClass::Instance->BunkerWallsDownSound);

	if (nSound != -1)
		VocClass::PlayAt(nSound, pThis->Location);
}

bool BuildingTypeExt::IsPoweredAnimBlocked(BuildingClass* pBuilding, bool powered, bool poweredLight, bool poweredEffect, bool poweredSpecial, bool isUpgrade)
{
	auto const pType = pBuilding->Type;

	if (!((pType->Powered && pType->PowerDrain > 0 && (powered || poweredLight || poweredEffect))
		|| (pType->PoweredSpecial && poweredSpecial)))
		return false;

	return pBuilding->CurrentMission != Mission::Construction
		&& pBuilding->CurrentMission != Mission::Selling
		&& !(isUpgrade || pBuilding->IsPowerOnline())
		&& !BuildingExt::Fetch(pBuilding)->HasPowerFromMapFile;
}

int BuildingTypeExt::CountOwnedNowWithDeployOrUpgrade(BuildingTypeClass* pType, HouseClass* pHouse)
{
	const auto upgrades = BuildingTypeExt::GetUpgradesAmount(pType, pHouse);

	if (upgrades != -1)
		return upgrades;

	if (const auto pUndeploy = pType->UndeploysInto)
		return pHouse->CountOwnedNow(pType) + pHouse->CountOwnedNow(pUndeploy);

	return pHouse->CountOwnedNow(pType);
}

int BuildingTypeExt::GetUpgradesAmount(BuildingTypeClass* pBuilding, HouseClass* pHouse) // not including producing upgrades
{
	int result = 0;
	bool isUpgrade = false;

	auto checkUpgrade = [pHouse, pBuilding, &result, &isUpgrade](BuildingTypeClass* pTPowersUp)
	{
		isUpgrade = true;

		for (auto const& pBld : pHouse->Buildings)
		{
			if (pBld->UpgradeLevel && pBld->Type == pTPowersUp)
			{
				for (auto const& pUpgrade : pBld->Upgrades)
				{
					if (pUpgrade == pBuilding)
						++result;
				}
			}
		}
	};

	// June 7, 2026 - Starkku: PowersUpBuilding is now put in PowersUp_Buildings
	/*
	auto const pPowersUp = pBuilding->PowersUpBuilding;

	if (pPowersUp[0])
	{
		if (auto const pTPowersUp = BuildingTypeClass::Find(pPowersUp))
			checkUpgrade(pTPowersUp);
	}*/

	for (auto const pTPowersUp : BuildingTypeExt::Fetch(pBuilding)->PowersUp_Buildings)
		checkUpgrade(pTPowersUp);

	return isUpgrade ? result : -1;
}

// Check whether can call the occupiers leave
bool BuildingTypeExt::CheckOccupierCanLeave(HouseClass* pBuildingHouse, HouseClass* pOccupierHouse)
{
	if (!pOccupierHouse || !pBuildingHouse)
		return false;
	else if (pOccupierHouse->IsAlliedWith(pBuildingHouse))
		return true;
	else if (SessionClass::IsCampaign() && pBuildingHouse->IsControlledByHuman() && pOccupierHouse->IsControlledByHuman())
		return true;

	return false;
}

// Force occupiers leave, return: whether it should stop right now
bool BuildingTypeExt::CleanUpBuildingSpace(BuildingTypeClass* pBuildingType, CellStruct topLeftCell, HouseClass* pHouse, TechnoClass* pExceptTechno)
{
	// Step 1: Find the technos inside of the building place grid.
	auto infantryCount = CellStruct::Empty;
	BuildingTypeExt::CleanCheckedTechnos.clear();
	BuildingTypeExt::CleanCheckedCells.clear();

	for (auto pFoundation = pBuildingType->GetFoundationData(false); *pFoundation != CellStruct { 0x7FFF, 0x7FFF }; ++pFoundation)
	{
		const auto currentCell = topLeftCell + *pFoundation;

		if (const auto pCell = MapClass::Instance.TryGetCellAt(currentCell))
		{
			for (auto pObject = pCell->FirstObject; pObject; pObject = pObject->NextObject)
			{
				const auto absType = pObject->WhatAmI();

				if (absType == AbstractType::Infantry || absType == AbstractType::Unit)
				{
					const auto pFoot = static_cast<FootClass*>(pObject);

					if (pFoot != pExceptTechno) // No need to check house
					{
						if (pFoot->GetCurrentSpeed() <= 0 || !pFoot->Locomotor->Is_Moving())
						{
							if (absType == AbstractType::Infantry)
								++infantryCount.X;

							BuildingTypeExt::CleanCheckedTechnos.push_back(pFoot);
						}
					}
				}
			}

			BuildingTypeExt::CleanCheckedCells.push_back(pCell);
		}
	}

	if (BuildingTypeExt::CleanCheckedTechnos.size() <= 0) // All in moving
		return false;

	// Step 2: Find the cells around the building.
	BuildingTypeExt::CleanOptionalCells.clear();

	for (auto pFoundation = pBuildingType->FoundationOutside; *pFoundation != CellStruct { 0x7FFF, 0x7FFF }; ++pFoundation)
	{
		const auto searchCell = topLeftCell + *pFoundation;

		if (const auto pSearchCell = MapClass::Instance.TryGetCellAt(searchCell))
		{
			if (!(pSearchCell->OccupationFlags & 0x80) && pSearchCell->IsClearToMove(SpeedType::Amphibious, true, true, -1, MovementZone::Amphibious, -1, false))
				BuildingTypeExt::CleanOptionalCells.push_back(pSearchCell);
		}
	}

	if (BuildingTypeExt::CleanOptionalCells.size() <= 0) // There is no place for scattering
		return true;

	// Step 3: Sort the technos by the distance out of the foundation.
	std::sort(BuildingTypeExt::CleanCheckedTechnos.begin(), BuildingTypeExt::CleanCheckedTechnos.end(), [](TechnoClass* pTechnoA, TechnoClass* pTechnoB)
	{
		int minA = INT_MAX;
		int minB = INT_MAX;

		for (const auto& pOptionalCell : BuildingTypeExt::CleanOptionalCells) // If there are many valid cells at start, it means most of occupiers will near to the edge
		{
			if (minA <= 65536) // If distance squared is lower or equal to 256^2, then no need to calculate any more because it is on the edge
			{
				if (minB <= 65536)
					break;
			}
			else
			{
				const int curA = static_cast<int>(pTechnoA->GetMapCoords().DistanceFromSquared(pOptionalCell->MapCoords));

				if (curA < minA)
					minA = curA;

				if (minB <= 65536)
					continue;
			}

			const int curB = static_cast<int>(pTechnoB->GetMapCoords().DistanceFromSquared(pOptionalCell->MapCoords));

			if (curB < minB)
				minB = curB;
		}

		return minA > minB;
	});

	// Step 4: Core, successively find the farthest techno and its closest valid destination.
	BuildingTypeExt::CleanReCheckedTechnos.clear();
	BuildingTypeExt::CleanInfantryCells.clear();
	BuildingTypeExt::CleanFinalOrder.clear();

	do
	{
		// Step 4.1: Push the technos discovered just now back to the vector.
		for (const auto& pRecheckedTechno : BuildingTypeExt::CleanReCheckedTechnos)
		{
			if (pRecheckedTechno->WhatAmI() == AbstractType::Infantry)
				++infantryCount.X;

			BuildingTypeExt::CleanCheckedTechnos.push_back(pRecheckedTechno);
		}

		BuildingTypeExt::CleanReCheckedTechnos.clear();

		// Step 4.2: Check the techno vector.
		for (const auto& pCheckedTechno : BuildingTypeExt::CleanCheckedTechnos)
		{
			// Step 4.2.1: Search the closest valid cell to be the destination.
			const auto location = pCheckedTechno->GetMapCoords();
			const auto pCheckedType = pCheckedTechno->GetTechnoType();
			const bool isInfantry = pCheckedTechno->WhatAmI() == AbstractType::Infantry;

			auto tryGetInfantryDestinationCell = [&]() -> CellClass*
				{
					if (isInfantry) // Try to maximizing cells utilization
					{
						if (BuildingTypeExt::CleanInfantryCells.size() && infantryCount.Y >= (infantryCount.X / 3 + (infantryCount.X % 3 ? 1 : 0)))
						{
							std::sort(BuildingTypeExt::CleanInfantryCells.begin(), BuildingTypeExt::CleanInfantryCells.end(), [location](InfantryCountInCell cellA, InfantryCountInCell cellB)
							{
								return cellA.Position->MapCoords.DistanceFromSquared(location) < cellB.Position->MapCoords.DistanceFromSquared(location);
							});

							for (auto& infantryCell : BuildingTypeExt::CleanInfantryCells)
							{
								if (infantryCell.Count < 3 && infantryCell.Position->IsClearToMove(pCheckedType->SpeedType, true, true, -1, pCheckedType->MovementZone, -1, false))
								{
									++infantryCell.Count;
									return infantryCell.Position;
								}
							}
						}
					}

					return nullptr;
				};
			auto pDestinationCell = tryGetInfantryDestinationCell();

			if (!pDestinationCell)
			{
				std::sort(BuildingTypeExt::CleanOptionalCells.begin(), BuildingTypeExt::CleanOptionalCells.end(), [location](CellClass* pCellA, CellClass* pCellB)
				{
					return pCellA->MapCoords.DistanceFromSquared(location) < pCellB->MapCoords.DistanceFromSquared(location);
				});
				const auto minDistanceSquaredFactor = BuildingTypeExt::CleanOptionalCells[0]->MapCoords.DistanceFromSquared(location);

				BuildingTypeExt::CleanDeleteCells.clear();

				for (const auto& pOptionalCell : BuildingTypeExt::CleanOptionalCells)
				{
					if (!pDestinationCell) // First find a feasible destination
					{
						BuildingTypeExt::CleanOptionalTechnos.clear();
						auto pObject = pOptionalCell->FirstObject;
						bool valid = true;

						for (; pObject; pObject = pObject->NextObject)
						{
							const auto absType = pObject->WhatAmI();

							if (absType == AbstractType::Infantry || absType == AbstractType::Unit)
							{
								const auto pCurTechno = static_cast<TechnoClass*>(pObject);

								if (!BuildingTypeExt::CheckOccupierCanLeave(pHouse, pCurTechno->Owner))
								{
									BuildingTypeExt::CleanDeleteCells.push_back(pOptionalCell);
									valid = false;
									break;
								}

								BuildingTypeExt::CleanOptionalTechnos.push_back(pCurTechno);
							}
							// Other types will be checked by IsClearToMove
						}

						if (valid && pOptionalCell->IsClearToMove(pCheckedType->SpeedType, true, true, -1, pCheckedType->MovementZone, -1, false))
						{
							// Record the foots on the destination cell, they also need to be evacuated
							for (const auto& pOptionalTechno : BuildingTypeExt::CleanOptionalTechnos)
							{
								BuildingTypeExt::CleanReCheckedTechnos.push_back(pOptionalTechno);
							}

							if (isInfantry) // Not need to remove it now
							{
								BuildingTypeExt::CleanInfantryCells.emplace_back(InfantryCountInCell { pOptionalCell, 1 });
								++infantryCount.Y;
							}

							pDestinationCell = pOptionalCell;

							// Prioritize selecting empty cells
							if (!pObject || pOptionalCell->MapCoords.DistanceFromSquared(location) > minDistanceSquaredFactor)
								break;
						}
					}
					else if (pOptionalCell->MapCoords.DistanceFromSquared(location) <= minDistanceSquaredFactor) // Not too far
					{
						// Only check empty cell
						if (!pOptionalCell->FirstObject && pOptionalCell->IsClearToMove(pCheckedType->SpeedType, true, true, -1, pCheckedType->MovementZone, -1, false))
						{
							if (isInfantry) // Not need to remove it now
							{
								BuildingTypeExt::CleanInfantryCells.emplace_back(InfantryCountInCell { pOptionalCell, 1 });
								++infantryCount.Y;
							}

							pDestinationCell = pOptionalCell;
							break;
						}
					}
					else // End immediately if the distance is longer
					{
						break;
					}
				}

				if (!pDestinationCell) // Can not build
					return true;

				for (const auto& pDeleteCell : BuildingTypeExt::CleanDeleteCells) // Mark the invalid cells
				{
					BuildingTypeExt::CleanCheckedCells.push_back(pDeleteCell);
					BuildingTypeExt::CleanOptionalCells.erase(std::remove(BuildingTypeExt::CleanOptionalCells.begin(), BuildingTypeExt::CleanOptionalCells.end(), pDeleteCell), BuildingTypeExt::CleanOptionalCells.end());
				}
			}

			// Step 4.2.2: Mark the cell and push back its surrounded cells, then prepare for the command.
			if (std::find(BuildingTypeExt::CleanCheckedCells.begin(), BuildingTypeExt::CleanCheckedCells.end(), pDestinationCell) == BuildingTypeExt::CleanCheckedCells.end())
				BuildingTypeExt::CleanCheckedCells.push_back(pDestinationCell);

			const auto it = std::find(BuildingTypeExt::CleanOptionalCells.begin(), BuildingTypeExt::CleanOptionalCells.end(), pDestinationCell);

			if (it != BuildingTypeExt::CleanOptionalCells.end())
			{
				BuildingTypeExt::CleanOptionalCells.erase(it);
				auto searchCell = pDestinationCell->MapCoords - CellStruct { 1, 1 };

				for (int i = 0; i < 4; ++i)
				{
					for (int j = 0; j < 2; ++j)
					{
						if (const auto pSearchCell = MapClass::Instance.TryGetCellAt(searchCell))
						{
							if (std::find(BuildingTypeExt::CleanCheckedCells.begin(), BuildingTypeExt::CleanCheckedCells.end(), pSearchCell) == BuildingTypeExt::CleanCheckedCells.end()
								&& std::find(BuildingTypeExt::CleanOptionalCells.begin(), BuildingTypeExt::CleanOptionalCells.end(), pSearchCell) == BuildingTypeExt::CleanOptionalCells.end()
								&& !(pSearchCell->OccupationFlags & 0x80)
								&& pSearchCell->IsClearToMove(SpeedType::Amphibious, true, true, -1, MovementZone::Amphibious, -1, false))
							{
								BuildingTypeExt::CleanOptionalCells.push_back(pSearchCell);
							}
						}

						if (i % 2)
							searchCell.Y += static_cast<short>((i / 2) ? -1 : 1);
						else
							searchCell.X += static_cast<short>((i / 2) ? -1 : 1);
					}
				}
			}

			BuildingTypeExt::CleanFinalOrder.emplace_back(TechnoWithDestination { pCheckedTechno, pDestinationCell });
		}

		BuildingTypeExt::CleanCheckedTechnos.clear();
	}
	while (BuildingTypeExt::CleanReCheckedTechnos.size());

	// Step 5: Confirm command execution.
	for (const auto& thisOrder : BuildingTypeExt::CleanFinalOrder)
	{
		const auto pCheckedTechno = thisOrder.Techno;
		const auto pDestinationCell = thisOrder.Destination;
		const auto absType = pCheckedTechno->WhatAmI();

		if (absType == AbstractType::Infantry)
		{
			const auto pInfantry = static_cast<InfantryClass*>(pCheckedTechno);

			if (pInfantry->IsDeployed())
				pInfantry->PlayAnim(Sequence::Undeploy, true);

			pInfantry->SetDestination(pDestinationCell, true);
		}
		else if (absType == AbstractType::Unit)
		{
			const auto pUnit = static_cast<UnitClass*>(pCheckedTechno);

			if (pUnit->Deployed && !(pUnit->Deploying || pUnit->Undeploying))
				pUnit->QueueMission(Mission::Unload, false);

			pUnit->SetDestination(pDestinationCell, true);
		}
	}

	return false;
}

bool BuildingTypeExt::IsSameBuildingType(BuildingTypeClass* pType1, BuildingTypeClass* pType2)
{
	return ((pType1->BuildCat != BuildCat::Combat) == (pType2->BuildCat != BuildCat::Combat));
}

bool BuildingTypeExt::AutoUpgradeBuilding(BuildingClass* pBuilding)
{
	const auto pBuildingType = pBuilding->Type;

	if (!pBuildingType->PowersUpBuilding[0])
		return false;

	if (const auto pTypeExt = BuildingTypeExt::Fetch(pBuildingType))
	{
		if (pTypeExt->AutoUpgrade)
		{
			const auto pHouse = pBuilding->Owner;
			const auto pHouseExt = HouseExt::Fetch(pHouse);

			for (const auto& pOwned : pHouse->Buildings)
			{
				if (pOwned->CanUpgradeBuilding(pBuildingType, pHouse))
				{
					if (pOwned->IsAlive && pOwned->Health > 0 && pOwned->IsOnMap && !pOwned->InLimbo && pOwned->CurrentMission != Mission::Selling)
					{
						const auto cell = pOwned->GetMapCoords();

						if (cell != CellStruct::Empty && !pHouseExt->OwnsLimboDeliveredBuilding(pOwned))
						{
							const EventClass event
							(
								pHouse->ArrayIndex,
								EventType::Place,
								AbstractType::Building,
								pBuildingType->GetArrayIndex(),
								pBuildingType->Naval,
								cell
							);
							EventClass::OutList.Add(event);

							return true;
						}
					}
				}
			}
		}
	}

	return false;
}

void BuildingTypeExt::UpdateAcademy(HouseExt* pHouseExt, BuildingClass* pAcademy, bool added)
{
	const auto it = std::find(pHouseExt->Academies.cbegin(), pHouseExt->Academies.cend(), pAcademy);

	if (added == (it != pHouseExt->Academies.cend()))
		return;

	if (added)
		pHouseExt->Academies.push_back(pAcademy);
	else
		pHouseExt->Academies.erase(it);
}

void BuildingTypeExt::ApplyAcademy(TechnoClass* const pTechno, AbstractType const considerAs)
{
	if (Unsorted::ScenarioInit)
		return;

	const auto pType = pTechno->GetTechnoType();

	if (!pType->Trainable)
		return;

	const auto pHouseExt = HouseExt::Fetch(pTechno->Owner);
	const auto pHouseTypeExt = HouseTypeExt::Fetch(pTechno->Owner->Type);
	const int countryIdx = pTechno->Owner->Type->ArrayIndex;

	if (!pHouseTypeExt->Academy_AllowCountryFilter)
		return;

	double maximumBonus = 0.0;

	for (const auto pBuilding : pHouseExt->Academies)
	{
		const auto pBuildingType = pBuilding->Type;
		const auto pBuildingTypeExt = BuildingTypeExt::Fetch(pBuildingType);

		const auto& academyWhiteList = pBuildingTypeExt->Academy_Country_Types[countryIdx];
		const auto& academyBlackList = pBuildingTypeExt->Academy_Country_Ignore[countryIdx];

		const bool canAffect = (academyWhiteList.empty() || academyWhiteList.Contains(pType))
			&& !academyBlackList.Contains(pType);

		if (!canAffect)
			continue;

		double veterancyBonus = 0.0;

		switch (considerAs)
		{
		case AbstractType::Infantry:
			veterancyBonus = pBuildingTypeExt->Academy_Infantry_Veterancy;
			break;

		case AbstractType::Unit:
			veterancyBonus = pBuildingTypeExt->Academy_Vehicle_Veterancy;
			break;

		case AbstractType::Aircraft:
			veterancyBonus = pBuildingTypeExt->Academy_Aircraft_Veterancy;
			break;

		case AbstractType::Building:
			veterancyBonus = pBuildingTypeExt->Academy_Building_Veterancy;
			break;

		default:
			break;
		}

		if (maximumBonus < veterancyBonus)
			maximumBonus = veterancyBonus;
	}

	auto& value = pTechno->Veterancy.Veterancy;
	value = static_cast<float>(TechnoExt::Fetch(pTechno)->OriginVeterancy);

	if (maximumBonus > value)
		value = static_cast<float>(std::min(maximumBonus, RulesClass::Instance->VeteranCap));
}

void BuildingTypeExt::SetOriginVeterancy(TechnoClass* pTechno)
{
	const auto pHouse = pTechno->Owner;

	switch (pTechno->WhatAmI())
	{
	case AbstractType::Infantry:
		if (pHouse->BarracksInfiltrated)
			TechnoExt::Fetch(pTechno)->OriginVeterancy = 1.0;

		break;

	case AbstractType::Unit:
		if (pHouse->WarFactoryInfiltrated)
			TechnoExt::Fetch(pTechno)->OriginVeterancy = 1.0;

		break;

	default:
		break;
	}
}

// Computes the top-left cell of the building that would be placed if the given
// foot deployed into the given building type at its current location. Mirrors the
// vanilla deploy logic, which offsets the top-left cell by (-1,-1) for any
// foundation larger than 2x2.
CellStruct BuildingTypeExt::GetBuildingTopLeftCellFromDeployCell(BuildingTypeClass* pBuilding, const CellStruct& cell)
{
	auto mapCoords = cell;

	if (pBuilding->GetFoundationWidth() > 2 || pBuilding->GetFoundationHeight(false) > 2)
		mapCoords += CellStruct { -1, -1 };

	return mapCoords;
}

void BuildingTypeExt::Initialize()
{
	TechnoTypeExt::Initialize();
}

// =============================
// load / save

void BuildingTypeExt::LoadFromINIFile(CCINIClass* const pINI)
{
	TechnoTypeExt::LoadFromINIFile(pINI);

	auto pThis = this->OwnerObject();
	const char* pSection = pThis->ID;
	const char* pArtSection = pThis->ImageFile;
	auto pArtINI = &CCINIClass::INI_Art;
	INI_EX exINI(pINI);
	INI_EX exArtINI(pArtINI);
	char tempBuffer[0x20];

	this->PowersUp_Owner.Read(exINI, pSection, "PowersUp.Owner");
	this->PowersUp_Buildings.Read(exINI, pSection, "PowersUp.Buildings");
	this->PowerPlant_DamageFactor.Read(exINI, pSection, "PowerPlant.DamageFactor");
	if (exINI.ReadString(pSection, "PowerPlantEnhancer.PowerPlants") > 0)
	{
		Debug::Log("[Developer warning][%s] PowerPlantEnhancer.PowerPlants is deprecated and has been replaced by PowerPlantEnhancer.AffectTypes! If both are set, the latter will be used.\n", pSection);
	}
	this->PowerPlantEnhancer_AffectTypes.Read(exINI, pSection, "PowerPlantEnhancer.PowerPlants");
	this->PowerPlantEnhancer_AffectTypes.Read(exINI, pSection, "PowerPlantEnhancer.AffectTypes");
	this->PowerPlantEnhancer_Range.Read(exINI, pSection, "PowerPlantEnhancer.Range");
	this->PowerPlantEnhancer_Amount.Read(exINI, pSection, "PowerPlantEnhancer.Amount");
	this->PowerPlantEnhancer_Factor.Read(exINI, pSection, "PowerPlantEnhancer.Factor");
	this->PowerPlantEnhancer_MaxCount.Read(exINI, pSection, "PowerPlantEnhancer.MaxCount");
	this->Powered_KillSpawns.Read(exINI, pSection, "Powered.KillSpawns");
	this->CanC4_AllowZeroDamage.Read(exINI, pSection, "CanC4.AllowZeroDamage");

	this->InitialStrength_Cloning.Read(exINI, pSection, "InitialStrength.Cloning");
	this->Cloning_Powered.Read(exINI, pSection, "Cloning.Powered");
	this->ExcludeFromMultipleFactoryBonus.Read(exINI, pSection, "ExcludeFromMultipleFactoryBonus");

	this->Grinding_AllowAllies.Read(exINI, pSection, "Grinding.AllowAllies");
	this->Grinding_AllowOwner.Read(exINI, pSection, "Grinding.AllowOwner");
	this->Grinding_AllowTypes.Read(exINI, pSection, "Grinding.AllowTypes");
	this->Grinding_DisallowTypes.Read(exINI, pSection, "Grinding.DisallowTypes");
	this->Grinding_Sound.Read(exINI, pSection, "Grinding.Sound");
	this->Grinding_PlayDieSound.Read(exINI, pSection, "Grinding.PlayDieSound");
	this->Grinding_Weapon.Read<true>(exINI, pSection, "Grinding.Weapon");
	this->Grinding_Weapon_RequiredCredits.Read(exINI, pSection, "Grinding.Weapon.RequiredCredits");

	this->DisplayIncome.Read(exINI, pSection, "DisplayIncome");
	this->DisplayIncome_Delay.Read(exINI, pSection, "DisplayIncome.Delay");
	if (this->DisplayIncome_Delay.isset() && this->DisplayIncome_Delay == 0)
	{
		Debug::Log("[Developer warning] [%s] DisplayIncome.Delay is set to 0, forcing to 1.\n", pSection);
		this->DisplayIncome_Delay = 1;
	}
	this->DisplayIncome_Houses.Read(exINI, pSection, "DisplayIncome.Houses");
	this->DisplayIncome_Offset.Read(exINI, pSection, "DisplayIncome.Offset");

	this->ConsideredVehicle.Read(exINI, pSection, "ConsideredVehicle");
	this->SellBuildupLength.Read(exINI, pSection, "SellBuildupLength");
	this->IsDestroyableObstacle.Read(exINI, pSection, "IsDestroyableObstacle");
	this->Explodes_DuringBuildup.Read(exINI, pSection, "Explodes.DuringBuildup");

	this->FactoryPlant_AllowTypes.Read(exINI, pSection, "FactoryPlant.AllowTypes");
	this->FactoryPlant_DisallowTypes.Read(exINI, pSection, "FactoryPlant.DisallowTypes");
	this->FactoryPlant_MaxCount.Read(exINI, pSection, "FactoryPlant.MaxCount");

	this->Units_RepairRate.Read(exINI, pSection, "Units.RepairRate");
	this->Units_RepairStep.Read(exINI, pSection, "Units.RepairStep");
	this->Units_RepairPercent.Read(exINI, pSection, "Units.RepairPercent");
	this->Units_UseRepairCost.Read(exINI, pSection, "Units.UseRepairCost");

	this->NoBuildAreaOnBuildup.Read(exINI, pSection, "NoBuildAreaOnBuildup");
	this->NoAlphaImageOnBuildup.Read(exINI, pSection, "NoAlphaImageOnBuildup");
	this->Adjacent_Allowed.Read(exINI, pSection, "Adjacent.Allowed");
	this->Adjacent_Disallowed.Read(exINI, pSection, "Adjacent.Disallowed");
	this->Adjacent_Disallowed_Prohibit.Read(exINI, pSection, "Adjacent.Disallowed.Prohibit");
	this->Adjacent_Disallowed_ProhibitDistance.Read(exINI, pSection, "Adjacent.Disallowed.ProhibitDistance");

	this->BarracksExitCell.Read(exINI, pSection, "BarracksExitCell");

	this->Overpower_KeepOnline.Read(exINI, pSection, "Overpower.KeepOnline");
	this->Overpower_ChargeWeapon.Read(exINI, pSection, "Overpower.ChargeWeapon");

	this->DisableDamageSound.Read(exINI, pSection, "DisableDamageSound");

	this->BuildingOccupyDamageMult.Read(exINI, pSection, "OccupyDamageMultiplier");
	this->BuildingOccupyROFMult.Read(exINI, pSection, "OccupyROFMultiplier");
	this->BuildingBunkerDamageMult.Read(exINI, pSection, "BunkerDamageMultiplier");

	if (exINI.ReadString(pSection, "BunkerROFMultMultiplier") > 0)
	{
		Debug::Log("[Developer warning][%s] BunkerROFMultMultiplier is deprecated and has been replaced by BunkerROFMultiplier! If both are set, the latter will be used.\n", pSection);
	}
	this->BuildingBunkerROFMult.Read(exINI, pSection, "BunkerROFMultMultiplier"); // Temporary solution for the INI tags renaming issue, see #2093
	this->BuildingBunkerROFMult.Read(exINI, pSection, "BunkerROFMultiplier");
	this->BunkerWallsUpSound.Read(exINI, pSection, "BunkerWallsUpSound");
	this->BunkerWallsDownSound.Read(exINI, pSection, "BunkerWallsDownSound");
	this->BunkerStateUpdateDelay.Read(exINI, pSection, "BunkerStateUpdateDelay");
	this->BuildingRepairedSound.Read(exINI, pSection, "BuildingRepairedSound");
	this->Refinery_UseStorage.Read(exINI, pSection, "Refinery.UseStorage");
	this->UndeploysInto_Sellable.Read(exINI, pSection, "UndeploysInto.Sellable");
	this->BuildingRadioLink_SyncOwner.Read(exINI, pSection, "BuildingRadioLink.SyncOwner");
	this->GuardRetryDelay.Read(exINI, pSection, "GuardRetryDelay");

	this->TurretAnim_IdleFrames.Read(exINI, pSection, "TurretAnim.IdleFrames");
	this->TurretAnim_LowPowerIdleFrames.Read(exINI, pSection, "TurretAnim.LowPowerIdleFrames");
	this->TurretAnim_FiringFrames.Read(exINI, pSection, "TurretAnim.FiringFrames");
	this->TurretAnim_LowPowerFiringFrames.Read(exINI, pSection, "TurretAnim.LowPowerFiringFrames");
	this->TurretAnim_IdleRate.Read(exINI, pSection, "TurretAnim.IdleRate");
	this->TurretAnim_FiringRate.Read(exINI, pSection, "TurretAnim.FiringRate");

	this->StartFacing.Read(exINI, pSection, "StartFacing");
	this->StartFacing_Random.Read(exINI, pSection, "StartFacing.Random");

	if (pThis->PowersUpBuilding[0] == NULL && this->PowersUp_Buildings.size() > 0)
	{
		strcpy_s(pThis->PowersUpBuilding, this->PowersUp_Buildings[0]->ID);
	}
	else if (pThis->PowersUpBuilding[0])
	{
		auto pPowerUpType = BuildingTypeClass::Find(pThis->PowersUpBuilding);

		if (pPowerUpType && !this->PowersUp_Buildings.Contains(pPowerUpType))
			this->PowersUp_Buildings.emplace_back(pPowerUpType);
	}

	this->SetTabBySelecting.Read(exINI, pSection, "SetTabBySelecting");

	this->RevealToAll_Radius.Read(exINI, pSection, "RevealToAll.Radius");

	if (pThis->NumberOfDocks > 0)
	{
		std::optional<DirType> empty;
		this->AircraftDockingDirs.resize(pThis->NumberOfDocks, empty);

		Nullable<DirType> nLandingDir;
		nLandingDir.Read(exINI, pSection, "AircraftDockingDir");

		if (nLandingDir.isset())
			this->AircraftDockingDirs[0] = nLandingDir.Get();

		for (int i = 0; i < pThis->NumberOfDocks; ++i)
		{
			_snprintf_s(tempBuffer, sizeof(tempBuffer), "AircraftDockingDir%d", i);
			nLandingDir.Read(exINI, pSection, tempBuffer);

			if (nLandingDir.isset())
				this->AircraftDockingDirs[i] = nLandingDir.Get();
		}
	}
	this->AircraftDockingDir_DefaultToPoseDir.Read(exArtINI, pArtSection, "AircraftDockingDir.DefaultToPoseDir");

	this->Refinery_UseNormalActiveAnim.Read(exArtINI, pArtSection, "Refinery.UseNormalActiveAnim");

	this->DeployFireDelay.Read(exINI, pSection, "DeployFireDelay");

	auto& preProdAnim = pThis->GetBuildingAnim(BuildingAnimSlot::PreProduction);
	preProdAnim.Powered = pArtINI->ReadBool(pArtSection, "PreProductionAnimPowered", preProdAnim.Powered);
	preProdAnim.PoweredLight = pArtINI->ReadBool(pArtSection, "PreProductionAnimPoweredLight", preProdAnim.PoweredLight);
	preProdAnim.PoweredEffect = pArtINI->ReadBool(pArtSection, "PreProductionAnimPoweredEffect", preProdAnim.PoweredEffect);
	preProdAnim.PoweredSpecial = pArtINI->ReadBool(pArtSection, "PreProductionAnimPoweredSpecial", preProdAnim.PoweredSpecial);

	auto& prodAnim = pThis->GetBuildingAnim(BuildingAnimSlot::Production);
	prodAnim.Powered = pArtINI->ReadBool(pArtSection, "ProductionAnimPowered", prodAnim.Powered);
	prodAnim.PoweredLight = pArtINI->ReadBool(pArtSection, "ProductionAnimPoweredLight", prodAnim.PoweredLight);
	prodAnim.PoweredEffect = pArtINI->ReadBool(pArtSection, "ProductionAnimPoweredEffect", prodAnim.PoweredEffect);
	prodAnim.PoweredSpecial = pArtINI->ReadBool(pArtSection, "ProductionAnimPoweredSpecial", prodAnim.PoweredSpecial);

	this->RoofProductionAnim.Read(exArtINI, pArtSection, "RoofProductionAnim");
	this->RoofProductionAnimDamaged.Read(exArtINI, pArtSection, "RoofProductionAnimDamaged");
	this->RoofProductionAnimGarrisoned.Read(exArtINI, pArtSection, "RoofProductionAnimGarrisoned");
	this->RoofProductionAnimX.Read(exArtINI, pArtSection, "RoofProductionAnimX");
	this->RoofProductionAnimY.Read(exArtINI, pArtSection, "RoofProductionAnimY");
	this->RoofProductionAnimZAdjust.Read(exArtINI, pArtSection, "RoofProductionAnimZAdjust");
	this->RoofProductionAnimYSort.Read(exArtINI, pArtSection, "RoofProductionAnimYSort");
	this->RoofProductionAnimPowered.Read(exArtINI, pArtSection, "RoofProductionAnimPowered");
	this->RoofProductionAnimPoweredLight.Read(exArtINI, pArtSection, "RoofProductionAnimPoweredLight");
	this->RoofProductionAnimPoweredEffect.Read(exArtINI, pArtSection, "RoofProductionAnimPoweredEffect");
	this->RoofProductionAnimPoweredSpecial.Read(exArtINI, pArtSection, "RoofProductionAnimPoweredSpecial");

	this->Academy_Infantry_Veterancy.Read(exINI, pSection, "Academy.InfantryVeterancy");
	this->Academy_Vehicle_Veterancy.Read(exINI, pSection, "Academy.VehicleVeterancy");
	this->Academy_Aircraft_Veterancy.Read(exINI, pSection, "Academy.AircraftVeterancy");
	this->Academy_Building_Veterancy.Read(exINI, pSection, "Academy.BuildingVeterancy");
	this->Academy = Academy_Infantry_Veterancy > 0.0
					|| Academy_Vehicle_Veterancy > 0.0
					|| Academy_Aircraft_Veterancy > 0.0
					|| Academy_Building_Veterancy > 0.0;

	for (size_t idx = 0; idx < std::min(std::size(this->Academy_Country_Types), std::size(this->Academy_Country_Ignore)); ++idx)
	{
		_snprintf_s(tempBuffer, sizeof(tempBuffer), "Academy.Country.Types.%d", idx);
		this->Academy_Country_Types[idx].Read(exINI, pSection, tempBuffer);

		_snprintf_s(tempBuffer, sizeof(tempBuffer), "Academy.Country.Ignore.%d", idx);
		this->Academy_Country_Ignore[idx].Read(exINI, pSection, tempBuffer);
	}

	this->AutoUpgrade.Read(exINI, pSection, "AutoUpgrade");
	this->AI_BasePlan_Rebuild.Read(exINI, pSection, "AI.BasePlan.Rebuild");
	this->Convert_Health_AfterBuildup.Read(exINI, pSection, "Convert.Health.AfterBuildup");
	this->Convert_Direction.Read(exINI, pSection, "Convert.Direction");

	// Ares tag
	this->SpyEffect_Custom.Read(exINI, pSection, "SpyEffect.Custom");
	if (SuperWeaponTypeClass::Array.Count > 0)
	{
		this->SuperWeapons.Read(exINI, pSection, "SuperWeapons");

		this->SpyEffect_VictimSuperWeapon.Read(exINI, pSection, "SpyEffect.VictimSuperWeapon");
		this->SpyEffect_InfiltratorSuperWeapon.Read(exINI, pSection, "SpyEffect.InfiltratorSuperWeapon");
	}

	if (pThis->MaxNumberOccupants > 10)
	{
		this->OccupierMuzzleFlashes.clear();
		this->OccupierMuzzleFlashes.resize(pThis->MaxNumberOccupants);

		for (int i = 0; i < pThis->MaxNumberOccupants; ++i)
		{
			Nullable<Point2D> nMuzzleLocation;
			_snprintf_s(tempBuffer, sizeof(tempBuffer), "MuzzleFlash%d", i);
			nMuzzleLocation.Read(exArtINI, pArtSection, tempBuffer);
			this->OccupierMuzzleFlashes[i] = nMuzzleLocation.Get(Point2D::Empty);
		}
	}

	// PlacementPreview
	{
		this->PlacementPreview.Read(exINI, pSection, "PlacementPreview");
		this->PlacementPreview_Shape.Read(exINI, pSection, "PlacementPreview.Shape");
		this->PlacementPreview_ShapeFrame.Read(exINI, pSection, "PlacementPreview.ShapeFrame");
		this->PlacementPreview_Offset.Read(exINI, pSection, "PlacementPreview.Offset");
		this->PlacementPreview_Remap.Read(exINI, pSection, "PlacementPreview.Remap");
		this->PlacementPreview_Palette.LoadFromINI(pINI, pSection, "PlacementPreview.Palette");
		this->PlacementPreview_Translucency.Read(exINI, pSection, "PlacementPreview.Translucency");
	}

	// Art
	this->IsAnimDelayedBurst.Read(exArtINI, pArtSection, "IsAnimDelayedBurst");
	this->ZShapePointMove_OnBuildup.Read(exArtINI, pArtSection, "ZShapePointMove.OnBuildup");

	// Ares 0.2
	this->CloningFacility.Read(exINI, pSection, "CloningFacility");

	// Ares 0.A
	this->RubbleIntact.Read(exINI, pSection, "Rubble.Intact");
	this->RubbleIntactRemove.Read(exINI, pSection, "Rubble.Intact.Remove");

	// Ares 0.E
	this->Tunnel = exINI.ReadString(pSection, "Tunnel");

	// Ares 2.0
	this->EngineerRepairable.Read(exINI, pSection, "EngineerRepairable");

	// Ares 3.0
	this->UnitSell.Read(exINI, pSection, "UnitSell");
}

void BuildingTypeExt::CompleteInitialization()
{
	auto const pThis = this->OwnerObject();
	UNREFERENCED_PARAMETER(pThis);
}

template <typename T>
void BuildingTypeExt::Serialize(T& Stm)
{
	Stm
		.Process(this->PowersUp_Owner)
		.Process(this->PowersUp_Buildings)
		.Process(this->PowerPlant_DamageFactor)
		.Process(this->PowerPlantEnhancer_AffectTypes)
		.Process(this->PowerPlantEnhancer_Range)
		.Process(this->PowerPlantEnhancer_Amount)
		.Process(this->PowerPlantEnhancer_Factor)
		.Process(this->PowerPlantEnhancer_MaxCount)
		.Process(this->SuperWeapons)
		.Process(this->OccupierMuzzleFlashes)
		.Process(this->Powered_KillSpawns)
		.Process(this->CanC4_AllowZeroDamage)
		.Process(this->InitialStrength_Cloning)
		.Process(this->Cloning_Powered)
		.Process(this->ExcludeFromMultipleFactoryBonus)
		.Process(this->Refinery_UseStorage)
		.Process(this->Grinding_AllowAllies)
		.Process(this->Grinding_AllowOwner)
		.Process(this->Grinding_AllowTypes)
		.Process(this->Grinding_DisallowTypes)
		.Process(this->Grinding_Sound)
		.Process(this->Grinding_PlayDieSound)
		.Process(this->Grinding_Weapon)
		.Process(this->Grinding_Weapon_RequiredCredits)
		.Process(this->DisplayIncome)
		.Process(this->DisplayIncome_Delay)
		.Process(this->DisplayIncome_Houses)
		.Process(this->DisplayIncome_Offset)
		.Process(this->PlacementPreview)
		.Process(this->PlacementPreview_Shape)
		.Process(this->PlacementPreview_ShapeFrame)
		.Process(this->PlacementPreview_Offset)
		.Process(this->PlacementPreview_Remap)
		.Process(this->PlacementPreview_Palette)
		.Process(this->PlacementPreview_Translucency)
		.Process(this->SpyEffect_Custom)
		.Process(this->SpyEffect_VictimSuperWeapon)
		.Process(this->SpyEffect_InfiltratorSuperWeapon)
		.Process(this->ConsideredVehicle)
		.Process(this->ZShapePointMove_OnBuildup)
		.Process(this->SellBuildupLength)
		.Process(this->AircraftDockingDirs)
		.Process(this->AircraftDockingDir_DefaultToPoseDir)
		.Process(this->FactoryPlant_AllowTypes)
		.Process(this->FactoryPlant_DisallowTypes)
		.Process(this->FactoryPlant_MaxCount)
		.Process(this->IsAnimDelayedBurst)
		.Process(this->IsDestroyableObstacle)
		.Process(this->Explodes_DuringBuildup)
		.Process(this->Units_RepairRate)
		.Process(this->Units_RepairStep)
		.Process(this->Units_RepairPercent)
		.Process(this->Units_UseRepairCost)
		.Process(this->NoBuildAreaOnBuildup)
		.Process(this->NoAlphaImageOnBuildup)
		.Process(this->Adjacent_Allowed)
		.Process(this->Adjacent_Disallowed)
		.Process(this->Adjacent_Disallowed_Prohibit)
		.Process(this->Adjacent_Disallowed_ProhibitDistance)
		.Process(this->BarracksExitCell)
		.Process(this->Overpower_KeepOnline)
		.Process(this->Overpower_ChargeWeapon)
		.Process(this->DisableDamageSound)
		.Process(this->BuildingOccupyDamageMult)
		.Process(this->BuildingOccupyROFMult)
		.Process(this->BuildingBunkerDamageMult)
		.Process(this->BuildingBunkerROFMult)
		.Process(this->BunkerWallsUpSound)
		.Process(this->BunkerWallsDownSound)
		.Process(this->BunkerStateUpdateDelay)
		.Process(this->BuildingRepairedSound)
		.Process(this->Refinery_UseNormalActiveAnim)
		.Process(this->HasPowerUpAnim)
		.Process(this->UndeploysInto_Sellable)
		.Process(this->BuildingRadioLink_SyncOwner)
		.Process(this->GuardRetryDelay)
		.Process(this->TurretAnim_IdleFrames)
		.Process(this->TurretAnim_LowPowerIdleFrames)
		.Process(this->TurretAnim_FiringFrames)
		.Process(this->TurretAnim_LowPowerFiringFrames)
		.Process(this->TurretAnim_IdleRate)
		.Process(this->TurretAnim_FiringFrames)
		.Process(this->StartFacing)
		.Process(this->StartFacing_Random)
		.Process(this->SetTabBySelecting)
		.Process(this->RevealToAll_Radius)
		.Process(this->DeployFireDelay)
		.Process(this->RoofProductionAnim)
		.Process(this->RoofProductionAnimDamaged)
		.Process(this->RoofProductionAnimGarrisoned)
		.Process(this->RoofProductionAnimX)
		.Process(this->RoofProductionAnimY)
		.Process(this->RoofProductionAnimZAdjust)
		.Process(this->RoofProductionAnimYSort)
		.Process(this->RoofProductionAnimPowered)
		.Process(this->RoofProductionAnimPoweredLight)
		.Process(this->RoofProductionAnimPoweredEffect)
		.Process(this->RoofProductionAnimPoweredSpecial)
		.Process(this->Academy)
		.Process(this->Academy_Infantry_Veterancy)
		.Process(this->Academy_Vehicle_Veterancy)
		.Process(this->Academy_Aircraft_Veterancy)
		.Process(this->Academy_Building_Veterancy)
		.Process(this->Academy_Country_Types)
		.Process(this->Academy_Country_Ignore)
		.Process(this->AutoUpgrade)
		.Process(this->AI_BasePlan_Rebuild)
		.Process(this->Convert_Health_AfterBuildup)
		.Process(this->Convert_Direction)

		// Ares 0.2
		.Process(this->CloningFacility)

		// Ares 0.A
		.Process(this->RubbleIntact)
		.Process(this->RubbleIntactRemove)

		// Ares 0.E
		.Process(this->Tunnel)

		// Ares 2.0
		.Process(this->EngineerRepairable)

		// Ares 3.0
		.Process(this->UnitSell)
		;
}

void BuildingTypeExt::LoadFromStream(PhobosStreamReader& Stm)
{
	TechnoTypeExt::LoadFromStream(Stm);
	this->Serialize(Stm);
}

void BuildingTypeExt::SaveToStream(PhobosStreamWriter& Stm)
{
	TechnoTypeExt::SaveToStream(Stm);
	this->Serialize(Stm);
}

bool BuildingTypeExt::LoadGlobals(PhobosStreamReader& Stm)
{
	return Stm.Success();
}

bool BuildingTypeExt::SaveGlobals(PhobosStreamWriter& Stm)
{
	return Stm.Success();
}

// =============================
// container

// container facade defined at the top of this file

// =============================
// container hooks

DEFINE_HOOK(0x45E50C, BuildingTypeClass_CTOR, 0x6)
{
	GET(BuildingTypeClass*, pItem, EAX);

	BuildingTypeExt::ExtMap.Allocate(pItem);

	return 0;
}

// The extension chain is read at the end of each concrete type class's LoadFromINI,
// once every native field - inherited and own alike - has been parsed.
//DEFINE_HOOK_AGAIN(0x464A56, BuildingTypeClass_LoadFromINI, 0xA)// Section dont exist!
DEFINE_HOOK(0x464A49, BuildingTypeClass_LoadFromINI, 0xA)
{
	GET(BuildingTypeClass*, pItem, EBP);
	GET_STACK(CCINIClass*, pINI, 0x364);

	if (auto const pExt = BuildingTypeExt::TryFetch(pItem))
		pExt->LoadFromINI(pINI);

	return 0;
}

// Late in every destructor body of the class, right before it chains into the
// base destructor: the last point where the extension is no longer used.
DEFINE_HOOK(0x45E732, BuildingTypeClass_DTOR, 0xE)
{
	GET(BuildingTypeClass*, pItem, ESI);

	BuildingTypeExt::ExtMap.Remove(pItem);

	return 0;
}
