#include "Body.h"

#include <Ext/House/Body.h>

// Universal handler of the rolls-weights system
std::vector<int> SWTypeExt::WeightedRollsHandler(ValueableVector<float>* rolls, std::vector<ValueableVector<int>>* weights, size_t size)
{
	bool rollOnce = false;
	size_t rollsSize = rolls->size();
	const size_t weightsSize = weights->size();
	int index;
	std::vector<int> indices;

	// if no RollChances are supplied, do only one roll
	if (rollsSize == 0)
	{
		rollsSize = 1;
		rollOnce = true;
	}

	indices.reserve(rollsSize);

	for (size_t i = 0; i < rollsSize; i++)
	{
		this->RandomBuffer = ScenarioClass::Instance->Random.RandomDouble();

		if (!rollOnce && this->RandomBuffer > (*rolls)[i])
			continue;

		// If there are more rolls than weight lists, use the last weight list
		const size_t j = std::min(weightsSize - 1, i);
		index = GeneralUtils::ChooseOneWeighted(this->RandomBuffer, &(*weights)[j]);

		// If modder provides more weights than there are objects and we hit one of these, ignore it
		// otherwise add
		if (size_t(index) < size)
			indices.push_back(index);
	}

	return indices;
}

// =============================
// Ares 0.A helpers
// Inhibitors check
bool SWTypeExt::IsInhibitorEligible(HouseClass* pOwner, TechnoClass* pTechno) const
{
	if (pTechno->IsAlive && pTechno->Health > 0 && !pTechno->InLimbo && !pTechno->Deactivated)
	{
		if (!pOwner->IsAlliedWith(pTechno))
		{
			if (const auto pBld = abstract_cast<BuildingClass*, true>(pTechno))
			{
				if (!pBld->IsPowerOnline())
					return false;
			}

			return true;
		}
	}

	return false;
}

bool SWTypeExt::IsInhibitorEligibleInRange(HouseClass* pOwner, const CellStruct& coords, TechnoClass* pTechno, double range) const
{
	if (this->IsInhibitorEligible(pOwner, pTechno))
	{
		// get the inhibitor's center
		const auto center = pTechno->GetCenterCoords();

		// has to be closer than the inhibitor range (which defaults to Sight)
		return coords.DistanceFromSquared(CellClass::Coord2Cell(center)) <= range * range;
	}

	return false;
}

bool SWTypeExt::HasInhibitor(HouseClass* pOwner, const CellStruct& coords) const
{
	if (this->SW_AnyInhibitor)
	{
		for (auto const pType : TechnoTypeClass::Array)
		{
			auto const pTypeExt = TechnoTypeExt::Fetch(pType);

			if (const int range = pTypeExt->InhibitorRange.Get(pType->Sight))
			{
				auto const& items = pTypeExt->Array;
				return std::any_of(items.begin(), items.end(), [=, &coords](TechnoClass* pTechno)
					{ return this->IsInhibitorEligibleInRange(pOwner, coords, pTechno, (double)range); }
				);
			}
		}
	}
	else if (this->SW_Inhibitors.size() > 0)
	{
		for (auto const pType : this->SW_Inhibitors)
		{
			auto const pTypeExt = TechnoTypeExt::Fetch(pType);

			if (const int range = pTypeExt->InhibitorRange.Get(pType->Sight))
			{
				auto const& items = pTypeExt->Array;
				return std::any_of(items.begin(), items.end(), [=, &coords](TechnoClass* pTechno)
					{ return this->IsInhibitorEligibleInRange(pOwner, coords, pTechno, (double)range); }
				);
			}
		}
	}

	return false;
}

// Designators check
bool SWTypeExt::IsDesignatorEligible(HouseClass* pOwner, TechnoClass* pTechno) const
{
	if (pTechno->Owner == pOwner && pTechno->IsAlive && pTechno->Health > 0 && !pTechno->InLimbo && !pTechno->Deactivated)
		return true;

	return false;
}

bool SWTypeExt::IsDesignatorEligibleInRange(HouseClass* pOwner, const CellStruct& coords, TechnoClass* pTechno, double range) const
{
	if (this->IsDesignatorEligible(pOwner, pTechno))
	{
		// get the designator's center
		const auto center = pTechno->GetCenterCoords();

		// has to be closer than the designator range (which defaults to Sight)
		return coords.DistanceFromSquared(CellClass::Coord2Cell(center)) <= range * range;
	}

	return false;
}

bool SWTypeExt::HasDesignator(HouseClass* pOwner, const CellStruct& coords) const
{
	if (this->SW_AnyDesignator)
	{
		for (auto const pType : TechnoTypeClass::Array)
		{
			auto const pTypeExt = TechnoTypeExt::Fetch(pType);

			if (const int range = pTypeExt->DesignatorRange.Get(pType->Sight))
			{
				auto const& items = pTypeExt->Array;
				return std::any_of(items.begin(), items.end(), [=, &coords](TechnoClass* pTechno)
					{ return this->IsDesignatorEligibleInRange(pOwner, coords, pTechno, (double)range); }
				);
			}
		}
	}
	else if (this->SW_Designators.size() > 0)
	{
		for (auto const pType : this->SW_Designators)
		{
			auto const pTypeExt = TechnoTypeExt::Fetch(pType);

			if (const int range = pTypeExt->DesignatorRange.Get(pType->Sight))
			{
				auto const& items = pTypeExt->Array;
				return std::any_of(items.begin(), items.end(), [=, &coords](TechnoClass* pTechno)
					{ return this->IsDesignatorEligibleInRange(pOwner, coords, pTechno, (double)range); }
				);
			};
		}
	}

	return true;
}

bool SWTypeExt::IsLaunchSiteEligible(const CellStruct& Coords, BuildingClass* pBuilding, bool ignoreRange) const
{
	if (!this->IsLaunchSite(pBuilding))
		return false;

	if (ignoreRange)
		return true;

	// get the range for this building
	const auto range = this->GetLaunchSiteRange(pBuilding);
	const double minRange = range.first;
	const double maxRange = range.second;

	const auto coords = pBuilding->GetCenterCoords();
	const auto center = CellClass::Coord2Cell(coords);
	const double distanceSq = Coords.DistanceFromSquared(center);

	// negative range values just pass the test
	return (minRange < 0.0 || distanceSq >= minRange * minRange)
		&& (maxRange < 0.0 || distanceSq <= maxRange * maxRange);
}

bool SWTypeExt::IsLaunchSite(BuildingClass* pBuilding) const
{
	if (pBuilding->IsAlive && pBuilding->Health > 0 && !pBuilding->InLimbo && pBuilding->IsPowerOnline())
	{
		auto const pExt = BuildingExt::Fetch(pBuilding);
		return pExt->HasSuperWeapon(this->OwnerObject()->ArrayIndex);
	}

	return false;
}

std::pair<double, double> SWTypeExt::GetLaunchSiteRange(BuildingClass* pBuilding) const
{
	return std::make_pair(this->SW_RangeMinimum.Get(), this->SW_RangeMaximum.Get());
}

bool SWTypeExt::IsAvailable(HouseClass* pHouse) const
{
	if (pHouse->TechLevel < this->SW_TechLevel)
		return false;

	const auto pThis = this->OwnerObject();
	const int shots = this->SW_Shots;

	if (shots >= 0 && HouseExt::Fetch(pHouse)->SuperExts[pThis->ArrayIndex].ShotCount >= shots)
		return false;

	if (pHouse->IsControlledByHuman())
	{
		if (!this->SW_AllowPlayer)
			return false;
	}
	else if (this->SW_AllowAI.size() == 1)
	{
		if (!this->SW_AllowAI[0])
			return false;
	}
	else if (this->SW_AllowAI.size() == 3)
	{
		if (!this->SW_AllowAI[pHouse->GetAIDifficultyIndex()])
			return false;
	}

	// allow only certain houses, disallow forbidden houses
	const auto ownerBits = 1u << pHouse->Type->ArrayIndex;

	if (!(this->SW_RequiredHouses & ownerBits) || (this->SW_ForbiddenHouses & ownerBits))
		return false;

	auto IsTechnoPresent = [pHouse](TechnoTypeClass* pType)
		{
			const auto pBuildingType = abstract_cast<BuildingTypeClass*, true>(pType);

			// June 7, 2026 - Starkku: PowersUpBuilding is now put in PowersUp_Buildings
			// so removed  BuildingTypeClass::Find(pBuildingType->PowersUpBuilding check here.
			if (pBuildingType && !BuildingTypeExt::Fetch(pBuildingType)->PowersUp_Buildings.empty())
				return BuildingTypeExt::GetUpgradesAmount(pBuildingType, pHouse) > 0;

			return HouseExt::Fetch(pHouse)->CountOwnedPresentAndLimboed(pType) > 0;
		};

	// check whether the optional aux building exists
	if (pThis->AuxBuilding && !IsTechnoPresent(pThis->AuxBuilding))
		return false;

	// check that any aux building exist and no neg building

	const auto& auxBuildings = this->SW_AuxBuildings;

	if (!auxBuildings.empty() && std::ranges::none_of(auxBuildings, IsTechnoPresent))
		return false;

	const auto& negBuildings = this->SW_NegBuildings;

	if (std::ranges::any_of(negBuildings, IsTechnoPresent))
		return false;

	const auto& auxTechnos = this->SW_AuxTechnos;

	if (!auxTechnos.empty() && std::ranges::none_of(auxTechnos, IsTechnoPresent))
		return false;

	const auto& negTechnos = this->SW_NegTechnos;

	if (std::ranges::any_of(negTechnos, IsTechnoPresent))
		return false;

	return true;
}

std::vector<BuildingClass*> SWTypeExt::GetEMPulseCannons(HouseClass* pOwner, const CellStruct& cell) const
{
	std::vector<BuildingClass*> emCannons;

	for (auto const& pBuilding : pOwner->Buildings)
	{
		bool eligible = false;
		auto const pType = pBuilding->Type;

		if (!this->EMPulse_Cannons.empty() && this->EMPulse_Cannons.Contains(pType) && pBuilding->IsAlive
			&& pBuilding->Health > 0 && !pBuilding->InLimbo && pBuilding->IsPowerOnline())
		{
			eligible = true;
		}
		else if (pType->EMPulseCannon && this->IsLaunchSite(pBuilding))
		{
			eligible = true;
		}

		if (eligible)
		{
			const auto range = this->GetEMPulseCannonRange(pBuilding);
			const double& minRange = range.first;
			const double& maxRange = range.second;
			const auto center = CellClass::Coord2Cell(pBuilding->GetCenterCoords());
			const double distanceSq = cell.DistanceFromSquared(center);

			if ((minRange < 0.0 || distanceSq >= minRange * minRange)
				&& (maxRange < 0.0 || distanceSq <= maxRange * maxRange))
			{
				emCannons.push_back(pBuilding);
			}
		}
	}

	return emCannons;
}

std::pair<double, double> SWTypeExt::GetEMPulseCannonRange(BuildingClass* pBuilding) const
{
	if (this->EMPulse_TargetSelf)
		return std::make_pair(-1.0, -1.0);

	if (!pBuilding)
		return std::make_pair(0.0, 0.0);

	if (auto pWeapon = pBuilding->GetWeapon(0)->WeaponType)
	{
		double maxRange = this->SW_RangeMaximum;
		if (maxRange < 0.0)
			maxRange = pWeapon->Range / (double)Unsorted::LeptonsPerCell;

		double minRange = this->SW_RangeMinimum;
		if (minRange < 0.0)
		{
			minRange = pWeapon->MinimumRange / (double)Unsorted::LeptonsPerCell;
		}

		return std::make_pair(minRange, maxRange);
	}

	return std::make_pair(this->SW_RangeMinimum.Get(), this->SW_RangeMaximum.Get());
}

void SWTypeExt::PrintMessage(const CSFText& message, HouseClass* pFirer) const
{
	if (message.empty())
		return;

	int color = ColorScheme::FindIndex("Gold");
	if (this->Message_FirerColor)
	{
		// firer color
		if (pFirer)
		{
			color = pFirer->ColorSchemeIndex;
		}
	}
	else
	{
		if (this->Message_ColorScheme > -1)
		{
			// user defined color
			color = this->Message_ColorScheme;
		}
		else if (const auto pCurrent = HouseClass::CurrentPlayer)
		{
			// default way: the current player's color
			color = pCurrent->ColorSchemeIndex;
		}
	}

	// print the message
	MessageListClass::Instance.PrintMessage(message, RulesClass::Instance->MessageDelay, color);
}

SuperClass* __stdcall SWTypeExt::IsSuperAvailable(int swIdx, HouseClass* pHouse)
{
	if (const auto pSuper = pHouse->Supers.GetItemOrDefault(swIdx))
	{
		const auto pExt = SWTypeExt::Fetch(pSuper->Type);

		if (pExt->IsAvailable(pHouse))
			return pSuper;
	}

	return nullptr;
}
