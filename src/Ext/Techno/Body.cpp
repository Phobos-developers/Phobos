#include <Ext/Aircraft/Body.h>
#include <Ext/Anim/Body.h>
#include <Ext/Building/Body.h>
#include <Ext/House/Body.h>
#include <Ext/Infantry/Body.h>
#include <Ext/Unit/Body.h>
#include <Ext/UnitType/Body.h>
#include <Ext/Scenario/Body.h>
#include <Ext/WeaponType/Body.h>
#include <Ext/Event/Body.h>

#include <Utilities/AresFunctions.h>
#include <Utilities/AresHelper.h>
#include <Utilities/Enum.h>
#include <Utilities/Helpers.Alex.h>
#include <Interop/TechnoExt.h>

TechnoExt::~TechnoExt()
{
	auto const pTypeExt = this->TypeExtData;
	auto const pType = pTypeExt->OwnerObject();
	auto const pThis = this->OwnerObject();
	// Besides BuildingClass, calling pThis->WhatAmI() here will only result in AbstractType::None
	auto const whatAmI = pType->WhatAmI();

	pTypeExt->Array.Remove(pThis);

	if (pTypeExt->AutoDeath_Behavior.isset())
	{
		auto& vec = ScenarioExt::Global()->AutoDeathObjects;
		vec.erase(std::remove(vec.begin(), vec.end(), this), vec.end());
	}

	if (whatAmI != AbstractType::AircraftType && whatAmI != AbstractType::BuildingType
		&& pType->Ammo > 0 && pTypeExt->ReloadInTransport.Get(RulesExt::Global()->ReloadInTransport))
	{
		auto& vec = ScenarioExt::Global()->TransportReloaders;
		vec.erase(std::remove(vec.begin(), vec.end(), this), vec.end());
	}

	if (this->IsSelected)
	{
		auto& vec = ScenarioExt::Global()->LimboLaunchers;
		vec.erase(std::remove(vec.begin(), vec.end(), this), vec.end());
	}

	if (this->AnimRefCount > 0)
		AnimExt::InvalidateTechnoPointers(pThis);

	if (pTypeExt->Harvester_Counted)
	{
		auto& vec = HouseExt::Fetch(pThis->Owner)->OwnedCountedHarvesters;
		vec.erase(std::remove(vec.begin(), vec.end(), pThis), vec.end());
	}

	for (auto const pBolt : this->ElectricBolts)
	{
		pBolt->Owner = nullptr;
	}

	this->ElectricBolts.clear();

	if (this->SpecialTracked)
		ScenarioExt::Global()->SpecialTracker.Remove(pThis);

	if (this->FallingDownTracked)
		ScenarioExt::Global()->FallingDownTracker.Remove(pThis);
}

bool TechnoExt::IsActive(TechnoClass* pThis)
{
	return pThis
		&& pThis->IsAlive
		&& pThis->Health > 0
		&& !pThis->InLimbo
		&& !pThis->TemporalTargetingMe
		&& !pThis->IsBeingWarpedOut()
		&& !pThis->Deactivated
		&& !pThis->IsUnderEMP()
		;
}

bool TechnoExt::IsHarvesting(TechnoClass* pThis)
{
	if (!TechnoExt::IsActive(pThis))
		return false;

	auto const pSlaveManager = pThis->SlaveManager;

	if (pSlaveManager && pSlaveManager->State != SlaveManagerStatus::Ready)
		return true;

	if (pThis->WhatAmI() == AbstractType::Building)
		return pThis->IsPowerOnline();

	if (TechnoExt::HasAvailableDock(pThis))
	{
		switch (pThis->GetCurrentMission())
		{
		case Mission::Harvest:
			if (auto const pUnit = abstract_cast<UnitClass*, true>(pThis))
			{
				if (pUnit->HasAnyLink() && !TechnoExt::HasRadioLinkWithDock(pUnit)) // Probably still in factory.
					return false;

				if (pUnit->IsUseless) // Harvesters currently sitting without purpose are idle even if they are on harvest mission.
					return false;
			}
			return true;
		case Mission::Unload:
			return true;
		case Mission::Enter:
			if (pThis->HasAnyLink())
			{
				auto const pLink = pThis->GetNthLink(0);

				if (pLink->WhatAmI() != AbstractType::Building) // Enter mission + non-building link = not trying to unload
					return false;
			}
			return true;
		case Mission::Guard:
			if (auto const pUnit = abstract_cast<UnitClass*, true>(pThis))
			{
				if (pUnit->ArchiveTarget && pUnit->GetStoragePercentage() > 0.0 && pUnit->Locomotor->Is_Moving()) // Edge-case, waiting to be able to unload.
					return true;
			}
			return false;
		default:
			return false;
		}
	}

	return false;
}

bool TechnoExt::HasAvailableDock(TechnoClass* pThis)
{
	for (auto const pBld : pThis->GetTechnoType()->Dock)
	{
		if (pThis->Owner->CountOwnedAndPresent(pBld))
			return true;
	}

	return false;
}

bool TechnoExt::HasRadioLinkWithDock(TechnoClass* pThis)
{
	if (pThis->HasAnyLink())
	{
		auto const pLink = abstract_cast<BuildingClass*, true>(pThis->GetNthLink(0));

		if (pLink && pThis->GetTechnoType()->Dock.FindItemIndex(pLink->Type) >= 0)
			return true;
	}

	return false;
}

// Syncs Iron Curtain or Force Shield timer to another techno.
void TechnoExt::SyncInvulnerability(TechnoClass* pFrom, TechnoClass* pTo)
{
	if (pFrom->IsIronCurtained())
	{
		const auto pTypeExt = TechnoExt::Fetch(pFrom)->TypeExtData;
		const bool isForceShielded = pFrom->ForceShielded;
		const bool allowSyncing = !isForceShielded
			? pTypeExt->IronCurtain_KeptOnDeploy.Get(RulesExt::Global()->IronCurtain_KeptOnDeploy)
			: pTypeExt->ForceShield_KeptOnDeploy.Get(RulesExt::Global()->ForceShield_KeptOnDeploy);

		if (allowSyncing)
		{
			pTo->IronCurtainTimer = pFrom->IronCurtainTimer;
			pTo->IronTintStage = pFrom->IronTintStage;
			pTo->ForceShielded = isForceShielded;
		}
	}
}

bool TechnoExt::HasAdditionalAbility(TechnoClass* pThis, AdditionalAbility ability)
{
	if (!pThis || (!pThis->Veterancy.IsVeteran() && !pThis->Veterancy.IsElite()))
		return false;

	const auto index = static_cast<size_t>(ability);
	const auto pTypeExt = TechnoExt::Fetch(pThis)->TypeExtData;

	if (pThis->Veterancy.IsElite())
	{
		return pTypeExt->AdditionalVeteranAbilities.test(index)
			|| pTypeExt->AdditionalEliteAbilities.test(index);
	}

	return pTypeExt->AdditionalVeteranAbilities.test(index);
}

double TechnoExt::GetCurrentFirepowerMultiplier(TechnoClass* pThis)
{
	double mult = pThis->FirepowerMultiplier * pThis->Owner->FirepowerMultiplier * TechnoExt::Fetch(pThis)->AE.FirepowerMultiplier *
		(pThis->HasAbility(Ability::Firepower) ? RulesClass::Instance->VeteranCombat : 1.0);

	if (const auto pBuilding = abstract_cast<BuildingClass*, true>(pThis))
	{
		const auto pBuildingType = pBuilding->Type;

		if (pBuildingType->CanBeOccupied && pBuildingType->CanOccupyFire && pBuildingType->MaxNumberOccupants)
		{
			const auto pBuildingTypeExt = BuildingTypeExt::Fetch(pBuildingType);
			mult *= pBuildingTypeExt->BuildingOccupyDamageMult.Get(RulesClass::Instance->OccupyDamageMultiplier);
		}
	}
	else if (const auto pBunker = abstract_cast<BuildingClass*>(pThis->BunkerLinkedItem))
	{
		const auto pBunkerTypeExt = BuildingTypeExt::Fetch(pBunker->Type);
		mult *= pBunkerTypeExt->BuildingBunkerDamageMult.Get(RulesClass::Instance->BunkerDamageMultiplier);
	}
	else if (pThis->InOpenToppedTransport && pThis->Transporter)
	{
		const auto pTransporterTypeExt = TechnoExt::Fetch(pThis->Transporter)->TypeExtData;
		mult *= pTransporterTypeExt->OpenTopped_DamageMultiplier.Get(RulesClass::Instance->OpenToppedDamageMultiplier);
		mult *= TechnoExt::Fetch(pThis)->TypeExtData->OpenTransport_DamageMultiplier.Get(RulesExt::Global()->OpenTransport_DamageMultiplier);
	}

	return mult;
}

double TechnoExt::GetCurrentArmorMultiplier(TechnoClass* pThis, TechnoTypeClass* pType, HouseClass* pSourceHouse, WarheadTypeClass* pWarhead)
{
	return pThis->ArmorMultiplier * pThis->Owner->GetArmorMultiplier(pType) * TechnoExt::CalculateArmorMultipliers(pThis, pWarhead, pSourceHouse) *
		(pThis->HasAbility(Ability::Stronger) ? RulesClass::Instance->VeteranArmor : 1.0);
}

CoordStruct TechnoExt::PassengerKickOutLocation(TechnoClass* pThis, FootClass* pPassenger, int maxAttempts = 1)
{
	if (!pThis || !pPassenger)
		return CoordStruct::Empty;

	if (maxAttempts < 1)
		maxAttempts = 1;

	const auto pTypePassenger = pPassenger->GetTechnoType();
	auto placeCoords = CellStruct::Empty;
	short extraDistance = 1;
	auto speedType = pTypePassenger->SpeedType;
	auto movementZone = pTypePassenger->MovementZone;

	if (pTypePassenger->WhatAmI() == AbstractType::AircraftType)
	{
		speedType = SpeedType::Track;
		movementZone = MovementZone::Normal;
	}
	do
	{
		placeCoords = pThis->GetMapCoords() - CellStruct { static_cast<short>(extraDistance / 2), static_cast<short>(extraDistance / 2) };
		placeCoords = MapClass::Instance.NearByLocation(placeCoords, speedType, -1, movementZone, false, extraDistance, extraDistance, true, false, false, false, CellStruct::Empty, false, false);

		if (placeCoords == CellStruct::Empty)
			return CoordStruct::Empty;

		const auto pCell = MapClass::Instance.GetCellAt(placeCoords);

		if (pThis->IsCellOccupied(pCell, FacingType::None, -1, nullptr, false) == Move::OK)
			break;

		extraDistance++;
	}
	while (extraDistance <= maxAttempts);

	if (const auto pCell = MapClass::Instance.TryGetCellAt(placeCoords))
		return pCell->GetCoordsWithBridge();

	return CoordStruct::Empty;
}

bool TechnoExt::AllowedTargetByZone(TechnoClass* pThis, TechnoClass* pTarget, TargetZoneScanType zoneScanType, WeaponTypeClass* pWeapon, bool useZone, int zone)
{
	if (!pThis || !pTarget)
		return false;

	if (pThis->WhatAmI() == AbstractType::Aircraft)
		return true;

	auto const pType = pThis->GetTechnoType();
	auto const mZone = pType->MovementZone;
	const int currentZone = useZone ? zone : MapClass::Instance.GetMovementZoneType(pThis->GetMapCoords(), mZone, pThis->OnBridge);

	if (currentZone != -1)
	{
		if (zoneScanType == TargetZoneScanType::Any)
			return true;

		const int targetZone = MapClass::Instance.GetMovementZoneType(pTarget->GetMapCoords(), mZone, pTarget->OnBridge);

		if (zoneScanType == TargetZoneScanType::Same)
		{
			if (currentZone != targetZone)
				return false;
		}
		else
		{
			if (currentZone == targetZone)
				return true;

			auto const speedType = pType->SpeedType;
			auto const cellStruct = MapClass::Instance.NearByLocation(CellClass::Coord2Cell(pTarget->Location),
				speedType, -1, mZone, false, 1, 1, true,
				false, false, speedType != SpeedType::Float, CellStruct::Empty, false, false);

			if (cellStruct == CellStruct::Empty)
				return false;

			auto const pCell = MapClass::Instance.TryGetCellAt(cellStruct);

			if (!pCell)
				return false;

			if (!pWeapon)
			{
				const int weaponIndex = pThis->SelectWeapon(pTarget);

				if (weaponIndex < 0)
					return false;

				pWeapon = pThis->GetWeapon(weaponIndex)->WeaponType;
			}

			const double distanceSq = pCell->GetCoordsWithBridge().DistanceFromSquared(pTarget->GetCenterCoords());
			const double range = (double)pWeapon->Range;

			if (distanceSq > range * range)
				return false;
		}
	}

	return true;
}

// Feature for common usage : TechnoType conversion -- Trsdy
// BTW, who said it was merely a Type pointer replacement and he could make a better one than Ares?
bool TechnoExt::ConvertToType(FootClass* pThis, TechnoTypeClass* pToType)
{
	const auto pType = pThis->GetTechnoType();

	// It really should be at the beginning.
	if (pType == pToType || pType->WhatAmI() != pToType->WhatAmI())
	{
		Debug::Log("Incompatible types between %s and %s\n", pThis->get_ID(), pToType->get_ID());
		return false;
	}

	if (AresFunctions::ConvertTypeTo)
	{
		if (AresFunctions::ConvertTypeTo(pThis, pToType))
		{
			FootExt::Fetch(pThis)->UpdateTypeData(pToType);
			return true;
		}

		return false;
	}

	// In case not using Ares 3.0. Only update necessary vanilla properties
	AbstractType rtti;
	TechnoTypeClass** nowTypePtr;

	// Different types prohibited
	switch (pThis->WhatAmI())
	{
	case AbstractType::Infantry:
		nowTypePtr = reinterpret_cast<TechnoTypeClass**>(&(static_cast<InfantryClass*>(pThis)->Type));
		rtti = AbstractType::InfantryType;
		break;
	case AbstractType::Unit:
		nowTypePtr = reinterpret_cast<TechnoTypeClass**>(&(static_cast<UnitClass*>(pThis)->Type));
		rtti = AbstractType::UnitType;
		break;
	case AbstractType::Aircraft:
		nowTypePtr = reinterpret_cast<TechnoTypeClass**>(&(static_cast<AircraftClass*>(pThis)->Type));
		rtti = AbstractType::AircraftType;
		break;
	default:
		Debug::Log("%s is not FootClass, conversion not allowed\n", pToType->get_ID());
		return false;
	}

	// Detach CLEG targeting
	auto const tempUsing = pThis->TemporalImUsing;
	if (tempUsing && tempUsing->Target)
		tempUsing->LetGo();

	auto const pOwner = pThis->Owner;

	// Remove tracking of old techno
	if (!pThis->InLimbo)
		pOwner->RegisterLoss(pThis, false);
	pOwner->RemoveTracking(pThis);

	const int oldHealth = pThis->Health;

	// Generic type-conversion
	auto const prevType = *nowTypePtr;
	*nowTypePtr = pToType;

	// Readjust health according to percentage
	pThis->SetHealthPercentage((double)(oldHealth) / (double)prevType->Strength);
	pThis->EstimatedHealth = pThis->Health;

	// Add tracking of new techno
	pOwner->AddTracking(pThis);
	if (!pThis->InLimbo)
		pOwner->RegisterGain(pThis, false);
	pOwner->RecheckTechTree = true;

	// Update Ares AttachEffects -- skipped
	// Ares RecalculateStats -- skipped

	// Adjust ammo
	const int originalAmmo = pThis->Ammo;
	const int maxAmmo = pToType->Ammo;
	pThis->Ammo = Math::min(originalAmmo, maxAmmo);

	if (originalAmmo > maxAmmo)
		pThis->Mark(MarkType::Change);

	// Ares ResetSpotlights -- skipped

	// Adjust ROT
	if (rtti == AbstractType::AircraftType)
		pThis->SecondaryFacing.SetROT(pToType->ROT);
	else
		pThis->PrimaryFacing.SetROT(pToType->ROT);
	// Adjust Ares TurretROT -- skipped
	//  pThis->SecondaryFacing.SetROT(TechnoTypeExt::Fetch(pToType)->TurretROT.Get(pToType->ROT));

	// Locomotor change, referenced from Ares 0.A's abduction code, not sure if correct, untested
	CLSID nowLocoID;
	ILocomotion* iloco = pThis->Locomotor;
	const auto& toLoco = pToType->Locomotor;
	if ((SUCCEEDED(static_cast<LocomotionClass*>(iloco)->GetClassID(&nowLocoID)) && nowLocoID != toLoco))
	{
		// because we are throwing away the locomotor in a split second, piggybacking
		// has to be stopped. otherwise the object might remain in a weird state.
		while (LocomotionClass::End_Piggyback(pThis->Locomotor));
		// throw away the current locomotor and instantiate
		// a new one of the default type for this unit.
		if (auto const newLoco = LocomotionClass::CreateInstance(toLoco))
		{
			newLoco->Link_To_Object(pThis);
			pThis->Locomotor = std::move(newLoco);
		}
	}

	const auto& jjLoco = LocomotionClass::CLSIDs::Jumpjet;
	if (pToType->BalloonHover && pToType->DeployToLand && prevType->Locomotor != jjLoco && toLoco == jjLoco)
		pThis->Locomotor->Move_To(pThis->Location);

	FootExt::Fetch(pThis)->UpdateTypeData(pToType);
	return true;
}

TechnoTypeClass* TechnoExt::GetDeployTargetType(TechnoClass* pThis)
{
	if (!pThis)
		return nullptr;

	auto const pType = pThis->GetTechnoType();
	auto const pTypeExt = TechnoTypeExt::Fetch(pType);

	if (AresFunctions::ConvertTypeTo && pTypeExt->Convert_Deploy)
		return pTypeExt->Convert_Deploy;

	if (auto const pUnit = abstract_cast<UnitClass*>(pThis))
	{
		if (pUnit->Type->DeploysInto)
			return pUnit->Type->DeploysInto;
	}

	return pType;
}

bool TechnoExt::CanTechnoExistOnCell(TechnoClass* pThis, TechnoTypeClass* pTargetType, CellClass* pCell)
{
	if (!pThis)
		return false;

	if (!pCell)
		pCell = pThis->GetCell();

	if (!pCell)
		return false;

	if (!pTargetType)
		pTargetType = pThis->GetTechnoType();

	if (auto const pBuildingType = abstract_cast<BuildingTypeClass*>(pTargetType))
	{
		if (auto const pUnit = abstract_cast<UnitClass*>(pThis))
			return UnitExt::CanDeployIntoBuilding(pUnit);

		auto mapCoords = pCell->MapCoords;
		if (pBuildingType->GetFoundationWidth() > 2 || pBuildingType->GetFoundationHeight(false) > 2)
			mapCoords += CellStruct { -1, -1 };

		return pBuildingType->CanCreateHere(mapCoords, pThis->Owner);
	}

	auto const pType = pThis->GetTechnoType();

	if (auto const pUnitType = abstract_cast<UnitTypeClass*>(pType))
	{
		auto const pUnitTypeExt = UnitTypeExt::Fetch(pUnitType);
		if (pUnitTypeExt->IsSimpleDeployer_DisallowedLandTypes.isset())
		{
			if (IsLandTypeInFlags(pUnitTypeExt->IsSimpleDeployer_DisallowedLandTypes.Get(), pCell->LandType))
				return false;
		}
	}

	const bool isWaterCell = (pCell->LandType == LandType::Water);
	const bool onBridge = pCell->ContainsBridge();

	auto const speed = pTargetType->SpeedType;
	auto const mZone = pTargetType->MovementZone;

	const bool supportsWater = pTargetType->Naval
		|| speed == SpeedType::Float
		|| speed == SpeedType::FloatBeach
		|| speed == SpeedType::Hover
		|| speed == SpeedType::Amphibious
		|| mZone == MovementZone::Water
		|| mZone == MovementZone::WaterBeach
		|| mZone == MovementZone::Amphibious
		|| mZone == MovementZone::AmphibiousDestroyer
		|| mZone == MovementZone::AmphibiousCrusher;

	const bool isPureWaterOnly = (mZone == MovementZone::Water || speed == SpeedType::Float)
		&& speed != SpeedType::FloatBeach
		&& speed != SpeedType::Hover
		&& speed != SpeedType::Amphibious
		&& mZone != MovementZone::WaterBeach
		&& mZone != MovementZone::Amphibious
		&& mZone != MovementZone::AmphibiousDestroyer
		&& mZone != MovementZone::AmphibiousCrusher;

	if (isWaterCell && !supportsWater && !onBridge)
	{
		const bool isFlyingNoLand = (speed == SpeedType::Winged || mZone == MovementZone::Fly) && !pType->DeployToLand;
		if (!isFlyingNoLand)
			return false;
	}

	if (isPureWaterOnly && !isWaterCell && pCell->LandType != LandType::Beach)
		return false;

	if (speed == SpeedType::Winged || mZone == MovementZone::Fly)
	{
		if (pType->DeployToLand)
		{
			if (isWaterCell && !supportsWater && !onBridge)
				return false;

			if (!isWaterCell && isPureWaterOnly)
				return false;
		}
	}
	else if (speed != SpeedType::None && mZone != MovementZone::None)
	{
		if (!pCell->IsClearToMove(speed, true, true, -1, mZone, -1, onBridge))
			return false;
	}

	const bool targetIsGround = (speed != SpeedType::Winged && mZone != MovementZone::Fly)
		|| pType->DeployToLand || pTargetType->DeployToLand;

	if (targetIsGround)
	{
		ObjectClass* pFirstObj = nullptr;
		if (pCell->ContainsBridge())
			pFirstObj = (pThis->IsInAir() || pThis->GetHeight() > 0 || pThis->OnBridge) ? pCell->AltObject : pCell->FirstObject;
		else
			pFirstObj = pCell->FirstObject;

		int groundInfantryCount = 0;
		for (auto pObj = pFirstObj; pObj; pObj = pObj->NextObject)
		{
			if (pObj == pThis)
				continue;

			// Objects flying overhead do not occupy ground space
			if (pObj->IsInAir() || pObj->GetHeight() > 0)
				continue;

			// Any ground building blocks ground deployment
			if (abstract_cast<BuildingClass*>(pObj))
				return false;

			// Any ground vehicle blocks ground deployment
			if (abstract_cast<UnitClass*>(pObj))
				return false;

			// Any landed aircraft blocks ground deployment
			if (abstract_cast<AircraftClass*>(pObj))
				return false;

			// Ground infantry
			if (auto const pInfantry = abstract_cast<InfantryClass*>(pObj))
			{
				// Ground vehicles/buildings cannot share a cell with infantry
				if (abstract_cast<UnitTypeClass*>(pTargetType) || abstract_cast<BuildingTypeClass*>(pTargetType))
					return false;

				// Enemy infantry cannot share cell
				if (pInfantry->Owner && pThis->Owner && !pThis->Owner->IsAlliedWith(pInfantry->Owner))
					return false;

				groundInfantryCount++;
				// In RA2, only 4 subcell positions are valid (Top / 0x2 was abandoned from Tiberian Sun)
				if (groundInfantryCount >= 4)
					return false;
			}
		}
	}

	return true;
}

bool TechnoExt::CanDeployOnCell(TechnoClass* pThis, CellClass* pCell)
{
	return CanTechnoExistOnCell(pThis, GetDeployTargetType(pThis), pCell);
}

bool TechnoExt::CanUndeployOnCell(TechnoClass* pThis, CellClass* pCell)
{
	if (!pThis)
		return false;

	auto const pTypeExt = TechnoTypeExt::Fetch(pThis->GetTechnoType());
	auto const pTargetType = pTypeExt->Convert_Undeploy ? pTypeExt->Convert_Undeploy.Get() : pThis->GetTechnoType();
	return CanTechnoExistOnCell(pThis, pTargetType, pCell);
}

CellClass* TechnoExt::FindNearbyDeployCell(FootClass* pThis, CellClass* pCurrentCell, int maxRange)
{
	if (!pThis || !pCurrentCell)
		return nullptr;

	auto const pTargetType = GetDeployTargetType(pThis);
	if (!pTargetType)
		return nullptr;

	auto const speed = pTargetType->SpeedType;
	auto const mZone = pTargetType->MovementZone;

	if (speed != SpeedType::None && mZone != MovementZone::None)
	{
		const auto targetCoord = MapClass::Instance.NearByLocation(
			pCurrentCell->MapCoords,
			speed,
			-1,
			mZone,
			false,
			maxRange, maxRange,
			false, false, false, true,
			CellStruct::Empty, false, false
		);

		if (targetCoord != CellStruct::Empty)
		{
			if (auto const pCandidate = MapClass::Instance.TryGetCellAt(targetCoord))
			{
				if (pCandidate != pCurrentCell && CanDeployOnCell(pThis, pCandidate))
					return pCandidate;
			}
		}
	}

	const auto center = pCurrentCell->MapCoords;
	for (int r = 1; r <= maxRange; ++r)
	{
		for (int dx = -r; dx <= r; ++dx)
		{
			for (int dy = -r; dy <= r; ++dy)
			{
				if (std::abs(dx) != r && std::abs(dy) != r)
					continue;

				CellStruct const candidateCoords { static_cast<short>(center.X + dx), static_cast<short>(center.Y + dy) };
				if (auto const pCandidate = MapClass::Instance.TryGetCellAt(candidateCoords))
				{
					if (CanDeployOnCell(pThis, pCandidate))
						return pCandidate;
				}
			}
		}
	}

	return nullptr;
}

bool TechnoExt::IsTypeImmune(TechnoClass* pThis, TechnoTypeClass* pType, TechnoClass* pSource)
{
	if (!pSource || !pType->TypeImmune)
		return false;

	if (pThis->Owner == pSource->Owner && pType == pSource->GetTechnoType())
		return true;

	return false;
}

// Gets whether or not techno has listed AttachEffect types active on it
bool TechnoExt::ExtData::HasAttachedEffects(std::vector<AttachEffectTypeClass*> const& attachEffectTypes, bool requireAll, bool ignoreSameSource, bool sameSourceOnly,
	TechnoClass* pInvoker, AbstractClass* pSource, std::vector<int> const* minCounts, std::vector<int> const* maxCounts, bool requireAnims, AffectedHouse affectedHouse) const
{
	unsigned int foundCount = 0;
	unsigned int typeCounter = 1;
	const bool needHouseCheck = pInvoker && affectedHouse != AffectedHouse::All;
	ignoreSameSource = ignoreSameSource && pInvoker && pSource;
	sameSourceOnly = sameSourceOnly && pInvoker && pSource;

	for (auto const& pType : attachEffectTypes)
	{
		if (pType->Cumulative)
		{
			const int cumulativeCount = this->GetAttachedEffectCumulativeCount(pType, ignoreSameSource, sameSourceOnly, pInvoker, pSource, requireAnims, affectedHouse);
			bool matched = cumulativeCount > 0;
			const unsigned int minSize = minCounts ? minCounts->size() : 0;
			const unsigned int maxSize = maxCounts ? maxCounts->size() : 0;

			if (matched && minSize > 0)
			{
				if (cumulativeCount < minCounts->at(typeCounter - 1 >= minSize ? minSize - 1 : typeCounter - 1))
					matched = false;
			}

			if (matched && maxSize > 0)
			{
				if (cumulativeCount > maxCounts->at(typeCounter - 1 >= maxSize ? maxSize - 1 : typeCounter - 1))
					matched = false;
			}

			if (matched)
			{
				// Only need to find one match, can stop here.
				if (!requireAll)
					return true;

				foundCount++;
			}
		}
		else
		{
			for (auto const& attachEffect : this->AttachedEffects)
			{
				const auto type = attachEffect->GetType();

				if (type == pType && attachEffect->IsActive() && (!requireAnims || !type->HasAnim() || attachEffect->HasAnim()))
				{
					if (ignoreSameSource && attachEffect->IsFromSource(pInvoker, pSource))
						continue;

					if (sameSourceOnly && !attachEffect->IsFromSource(pInvoker, pSource))
						continue;

					if (needHouseCheck && !EnumFunctions::CanTargetHouse(affectedHouse, pInvoker->Owner, attachEffect->GetInvoker() ? attachEffect->GetInvoker()->Owner : attachEffect->GetInvokerHouse()))
						continue;

					// Only need to find one match, can stop here.
					if (!requireAll)
						return true;

					foundCount++;
					break;
				}
			}
		}

		// One of the required types was not found, can stop here.
		if (requireAll && foundCount < typeCounter)
			return false;

		typeCounter++;
	}

	if (requireAll && foundCount == attachEffectTypes.size())
		return true;

	return false;
}

// Gets how many counts of same cumulative AttachEffect type instance techno has active on it.
int TechnoExt::GetAttachedEffectCumulativeCount(AttachEffectTypeClass* pAttachEffectType, bool ignoreSameSource, bool sameSourceOnly, TechnoClass* pInvoker, AbstractClass* pSource, bool requireAnims, AffectedHouse affectedHouse) const
{
	unsigned int foundCount = 0;
	const bool needHouseCheck = pInvoker && affectedHouse != AffectedHouse::All;

	for (auto const& attachEffect : this->AttachedEffects)
	{
		const auto type = attachEffect->GetType();

		if (type == pAttachEffectType && attachEffect->IsActive() && (!requireAnims || !type->HasAnim() || attachEffect->HasAnim()))
		{
			if (ignoreSameSource && attachEffect->IsFromSource(pInvoker, pSource))
				continue;

			if (sameSourceOnly && !attachEffect->IsFromSource(pInvoker, pSource))
				continue;

			if (needHouseCheck && !EnumFunctions::CanTargetHouse(affectedHouse, pInvoker->Owner, attachEffect->GetInvoker() ? attachEffect->GetInvoker()->Owner : attachEffect->GetInvokerHouse()))
				continue;

			foundCount++;
		}
	}

	return foundCount;
}

// Check adjacent cells from the center
// The current MapClass::Instance.PlacePowerupCrate(...) doesn't like slopes and maybe other cases
bool TechnoExt::TryToCreateCrate(CoordStruct location, Powerup selectedPowerup, int maxCellRange)
{
	CellStruct centerCell = CellClass::Coord2Cell(location);
	short currentRange = 0;
	bool placed = false;

	do
	{
		short x = -currentRange;
		short y = -currentRange;

		CellStruct checkedCell;
		checkedCell.Y = centerCell.Y + y;

		// Check upper line
		for (short i = -currentRange; i <= currentRange; i++)
		{
			checkedCell.X = centerCell.X + i;
			placed = MapClass::Instance.PlacePowerupCrate(checkedCell, selectedPowerup);

			if (placed)
				break;
		}

		if (placed)
			break;

		checkedCell.Y = centerCell.Y + (short)std::abs(y);

		// Check lower line
		for (short i = -currentRange; i <= currentRange; i++)
		{
			checkedCell.X = centerCell.X + i;
			placed = MapClass::Instance.PlacePowerupCrate(checkedCell, selectedPowerup);

			if (placed)
				break;
		}

		if (placed)
			break;

		checkedCell.X = centerCell.X + x;

		// Check left line
		for (short j = -currentRange + 1; j < currentRange; j++)
		{
			checkedCell.Y = centerCell.Y + j;
			placed = MapClass::Instance.PlacePowerupCrate(checkedCell, selectedPowerup);

			if (placed)
				break;
		}

		if (placed)
			break;

		checkedCell.X = centerCell.X + (short)std::abs(x);

		// Check right line
		for (short j = -currentRange + 1; j < currentRange; j++)
		{
			checkedCell.Y = centerCell.Y + j;
			placed = MapClass::Instance.PlacePowerupCrate(checkedCell, selectedPowerup);

			if (placed)
				break;
		}

		currentRange++;
	}
	while (!placed && currentRange < (short)maxCellRange);

	if (!placed)
		Debug::Log(__FUNCTION__": Failed to place a crate in the cell (%d,%d) and around that location.\n", centerCell.X, centerCell.Y, maxCellRange);

	return placed;
}

void TechnoExt::ResetDelayedFireTimer()
{
	this->DelayedFireTimer.Stop();
	this->DelayedFireWeaponIndex = -1;
	this->DelayedFireSequencePaused = false;

	if (this->CurrentDelayedFireAnim)
	{
		if (AnimExt::Fetch(this->CurrentDelayedFireAnim)->DelayedFireRemoveOnNoDelay)
			this->CurrentDelayedFireAnim->UnInit();
	}
}

void TechnoExt::CreateDelayedFireAnim(TechnoClass* pThis, AnimTypeClass* pAnimType, int weaponIndex, bool attach, bool center, bool removeOnNoDelay, bool onTurret, CoordStruct firingCoords)
{
	if (pAnimType)
	{
		CoordStruct coords;

		if (center)
			coords = pThis->GetCenterCoords();
		else
			coords = TechnoExt::GetFLHAbsoluteCoords(pThis, firingCoords, onTurret);

		auto const pAnim = GameCreate<AnimClass>(pAnimType, coords);

		if (attach)
			pAnim->SetOwnerObject(pThis);

		auto const pAnimExt = AnimExt::Fetch(pAnim);
		pAnim->Owner = pThis->Owner;
		pAnimExt->SetInvoker(pThis);

		if (attach)
		{
			pAnimExt->DelayedFireRemoveOnNoDelay = removeOnNoDelay;
			TechnoExt::Fetch(pThis)->CurrentDelayedFireAnim = pAnim;
		}
	}
}

bool TechnoExt::HandleDelayedFireWithPauseSequence(TechnoClass* pThis, WeaponTypeClass* pWeapon, int weaponIndex, int frame, int firingFrame)
{
	auto const pExt = TechnoExt::Fetch(pThis);
	auto& timer = pExt->DelayedFireTimer;
	auto const pWeaponExt = WeaponTypeExt::Fetch(pWeapon);

	if (pExt->DelayedFireWeaponIndex >= 0 && pExt->DelayedFireWeaponIndex != weaponIndex)
	{
		pExt->ResetDelayedFireTimer();
		pExt->DelayedFireSequencePaused = false;
	}

	if (pWeaponExt->DelayedFire_PauseFiringSequence && pWeaponExt->DelayedFire_Duration.isset() && (!pThis->Transporter || !pWeaponExt->DelayedFire_SkipInTransport))
	{
		if (pWeapon->Burst <= 1 || !pWeaponExt->DelayedFire_OnlyOnInitialBurst || pThis->CurrentBurstIndex == 0)
		{
			if (frame == firingFrame)
				pExt->DelayedFireSequencePaused = true;

			if (!timer.HasStarted())
			{
				pExt->DelayedFireWeaponIndex = weaponIndex;
				timer.Start(Math::max(GeneralUtils::GetRangedRandomOrSingleValue(pWeaponExt->DelayedFire_Duration), 0));
				auto pAnimType = pWeaponExt->DelayedFire_Animation;

				if (pThis->Transporter && pWeaponExt->DelayedFire_OpenToppedAnimation.isset())
					pAnimType = pWeaponExt->DelayedFire_OpenToppedAnimation;

				auto firingCoords = pThis->GetWeapon(weaponIndex)->FLH;

				if (pWeaponExt->DelayedFire_AnimOffset.isset())
					firingCoords = pWeaponExt->DelayedFire_AnimOffset;

				TechnoExt::CreateDelayedFireAnim(pThis, pAnimType, weaponIndex, pWeaponExt->DelayedFire_AnimIsAttached, pWeaponExt->DelayedFire_CenterAnimOnFirer,
					pWeaponExt->DelayedFire_RemoveAnimOnNoDelay, pWeaponExt->DelayedFire_AnimOnTurret, firingCoords);

				return true;
			}
			else if (timer.InProgress())
			{
				return true;
			}

			if (timer.Completed())
				pExt->ResetDelayedFireTimer();
		}

		pExt->DelayedFireSequencePaused = false;
	}

	return false;
}

bool TechnoExt::IsHealthInThreshold(TechnoClass* pObject, double min, double max)
{
	if (pObject->Health <= 0 && !pObject->GetType()->Strength)
		return true;

	const double hp = pObject->GetHealthPercentage();
	return (hp > 0 ? hp > min : hp >= min) && hp <= max;
}

void TechnoExt::ClickedApproachObject(FootClass* pThis, ObjectClass* pObject)
{
	if (Unsorted::MoveFeedback)
		pThis->VoiceMove();

	EventExt event {};
	event.Type = EventTypeExt::ApproachObject;
	event.HouseIndex = static_cast<char>(pThis->Owner->ArrayIndex);
	event.Frame = Unsorted::CurrentFrame;
	event.ApproachObject.Whom = TargetClass(pThis);
	event.ApproachObject.Target = TargetClass(pObject);
	event.AddEvent();
}

struct AresTechnoExt
{
	char _[0x50];
	CDTimerClass DisableWeaponsTimer;
	char __[0xC];
	int HijackerHealth;
	HouseClass* HijackerOwner;
	VeterancyStruct HijackerVeterancy;
	char ___[0x27];
	bool SurvivorsDone;
	bool DriverKilled;
};

static_assert(offsetof(AresTechnoExt, HijackerHealth) == 0x68, "AresTechnoExt layout slipped");
static_assert(offsetof(AresTechnoExt, SurvivorsDone) == 0x9B, "AresTechnoExt layout slipped");

struct AresTechnoTypeExt
{
	char _[0x14];
	Promotable<int> Survivors_PilotChance;
	Promotable<int> Survivors_PassengerChance;
	char __[0xC8];
	ValueableVector<TechnoTypeClass*> Operators;
	bool Operator_Any;
	char ___[0xCF];
	ValueableIdx<VocClass> VehicleThief_LeaveSound;
	Valueable<int> VehicleThief_KillPilots;
	char ____[0x2];
	Valueable<bool> VehicleThief_OneTime;
};

static_assert(offsetof(AresTechnoTypeExt, Survivors_PilotChance) == 0x14, "AresTechnoTypeExt layout slipped");
static_assert(offsetof(AresTechnoTypeExt, VehicleThief_LeaveSound) == 0x1D0, "AresTechnoTypeExt layout slipped");
static_assert(offsetof(AresTechnoTypeExt, VehicleThief_OneTime) == 0x1DA, "AresTechnoTypeExt layout slipped");

void TechnoExt::SpawnSurvivors(FootClass* pThis, TechnoClass* pKiller, bool select, bool preventEscape)
{
	const auto pType = pThis->GetTechnoType();
	const auto pTypeExt = TechnoTypeExt::Fetch(pType);
	const auto pTypeExt_Ares = reinterpret_cast<AresTechnoTypeExt*>(pType->align_2FC);
	const auto coords = pThis->Location;
	const auto replaceTagTo = pTypeExt->Survivors_ReplaceTagTo.Get(RulesExt::Global()->Survivors_ReplaceTagTo);
	const auto pExt_Ares = reinterpret_cast<AresTechnoExt*>(pThis->align_154);

	if (!std::exchange(pExt_Ares->SurvivorsDone, true) && !pExt_Ares->DriverKilled && !preventEscape)
	{
		int pilotCount = pThis->GetCrewCount();

		do
		{
			const int hijackerTypeIdx = pThis->HijackerInfantryType;

			if (hijackerTypeIdx == -1)
				break;

			const auto pHijackerInfantryType = InfantryTypeClass::Array[hijackerTypeIdx];
			pThis->HijackerInfantryType = -1;
			const auto pHijackerInfantryTypeExt_Ares = reinterpret_cast<AresTechnoTypeExt*>(pHijackerInfantryType->align_2FC);

			if (pHijackerInfantryTypeExt_Ares->VehicleThief_OneTime)
				break;

			const auto pOwner = pExt_Ares->HijackerOwner ? pExt_Ares->HijackerOwner : pThis->Owner;

			if (pOwner->Defeated)
				break;

			const auto pHijacker = static_cast<InfantryClass*>(pHijackerInfantryType->CreateObject(pOwner));
			pHijacker->Health = std::max(pExt_Ares->HijackerHealth, 10) / 2;
			pHijacker->Veterancy = pExt_Ares->HijackerVeterancy;

			if (TechnoExt::EjectRandomly(pHijacker, coords, 144, select))
			{
				if (replaceTagTo & AffectedSurvivor::VehicleThief)
				{
					const auto pTag = pThis->AttachedTag;

					if (pTag && pTag->ShouldReplace())
						pHijacker->ReplaceTag(pTag);
				}

				if (const auto pController = pThis->MindControlledBy)
				{
					const auto pManager = pController->CaptureManager;
					++Unsorted::ScenarioInit;
					pManager->FreeUnit(pThis);
					pManager->CaptureUnit(pHijacker);
					--Unsorted::ScenarioInit;
					pHijacker->QueueMission(Mission::Guard, true);
				}

				VocClass::PlayAt(pHijackerInfantryTypeExt_Ares->VehicleThief_LeaveSound, coords);
				const int kills = pHijackerInfantryTypeExt_Ares->VehicleThief_KillPilots;

				if (kills >= 0)
					pilotCount -= kills;
				else
					pilotCount = 0;
			}
			else
			{
				pHijacker->RegisterDestruction(pKiller);
				pHijacker->UnInit();
			}
		}
		while (false);

		do
		{
			if (!pType->Crewed)
				break;

			int pilotChance = pTypeExt_Ares->Survivors_PilotChance.Get(pThis);

			if (pilotChance < 0)
			{
				pilotChance = static_cast<int>(RulesClass::Instance->CrewEscape * 100);

				if (pilotChance < 0)
					break;
			}

			const auto pScenario = ScenarioClass::Instance;

			for (; pilotCount > 0; --pilotCount)
			{
				const auto pPilotType = pThis->GetCrew();

				if (!pPilotType || pScenario->Random(1, 100) > pilotChance)
					continue;

				const auto pPilot = static_cast<InfantryClass*>(pPilotType->CreateObject(pThis->Owner));
				pPilot->Health /= 2;
				pPilot->Veterancy = pThis->Veterancy;

				if (TechnoExt::EjectRandomly(pPilot, coords, 144, select))
				{
					if (replaceTagTo & AffectedSurvivor::Crew)
					{
						const auto pTag = pThis->AttachedTag;

						if (pTag && pTag->ShouldReplace())
							pPilot->ReplaceTag(pTag);
					}
				}
				else
				{
					pPilot->RegisterDestruction(pKiller);
					pPilot->UnInit();
				}
			}
		}
		while (false);
	}

	if (!pThis->Passengers.GetFirstPassenger())
		return;

	const int passengerChance = pTypeExt_Ares->Survivors_PassengerChance.Get(pThis);
	const auto pUnit = abstract_cast<UnitClass*>(pThis);
	const auto pCell = pUnit ? pThis->GetCell() : nullptr;

	while (pThis->Passengers.GetFirstPassenger())
	{
		const auto pPassenger = pThis->RemoveFirstPassenger();

		if (!preventEscape)
		{
			bool spawn = false;

			if (passengerChance > 0)
				spawn = ScenarioClass::Instance->Random(1, 100) <= passengerChance;
			else if (passengerChance != 0 && pUnit)
				spawn = Helpers::Alex::is_any_of(pPassenger->IsCellOccupied(pCell, FacingType::None, -1, nullptr, true), Move::OK, Move::MovingBlock);

			if (spawn && TechnoExt::EjectRandomly(pPassenger, coords, 128, select))
			{
				if (replaceTagTo & AffectedSurvivor::Passengers)
				{
					const auto pTag = pThis->AttachedTag;

					if (pTag && pTag->ShouldReplace())
						pPassenger->ReplaceTag(pTag);
				}

				continue;
			}
		}

		pPassenger->RegisterDestruction(pKiller);
		pPassenger->UnInit();
	}
}

bool TechnoExt::EjectRandomly(FootClass* pEjectee, const CoordStruct& coords, int distance, bool select)
{
	std::vector<CoordStruct> usableCoords;

	for (int direction = 0; direction < 8; ++direction)
	{
		const CellStruct tmpCoords = Unsorted::AdjacentCell[direction];
		CoordStruct ejectCoords { coords.X + tmpCoords.X * distance, coords.Y + tmpCoords.Y * distance, coords.Z };
		const auto pCell = MapClass::Instance.TryGetCellAt(ejectCoords);

		if (!pCell)
			continue;

		const auto occupied = pEjectee->IsCellOccupied(pCell, FacingType::None, -1, nullptr, true);

		if (occupied != Move::OK && occupied != Move::MovingBlock)
			continue;

		if (pEjectee->WhatAmI() == InfantryClass::AbsID)
		{
			ejectCoords = pCell->FindInfantrySubposition(ejectCoords, false, false, false);

			// Jan 31, 2026 - Starkku: FindInfantrySubposition has several code paths that return empty CoordStruct. We should ignore those.
			if (ejectCoords == CoordStruct::Empty)
				continue;

			ejectCoords.Z = coords.Z;
		}
		else
		{
			ejectCoords = CellClass::Cell2Coord(pCell->MapCoords, coords.Z);
		}

		usableCoords.emplace_back(ejectCoords);
	}

	const int count = static_cast<int>(usableCoords.size());

	if (!count)
		return false;

	return TechnoExt::EjectSurvivor(pEjectee, usableCoords[ScenarioClass::Instance->Random(0, count - 1)], select);
}

bool TechnoExt::EjectSurvivor(FootClass* pSurvivor, CoordStruct coords, bool select)
{
	const auto pCell = MapClass::Instance.GetCellAt(coords);

	pSurvivor->OnBridge = pCell->ContainsBridge();

	const int floorZ = pCell->GetCoordsWithBridge().Z;
	const bool chuted = (coords.Z - floorZ > 2 * Unsorted::LevelHeight);

	if (chuted)
	{
		pSurvivor->Limbo();

		++Unsorted::ScenarioInit;
		const bool result = pSurvivor->SpawnParachuted(coords);
		--Unsorted::ScenarioInit;

		if (!result)
			return false;
	}
	else
	{
		coords.Z = floorZ;

		++Unsorted::ScenarioInit;
		const bool result = pSurvivor->Unlimbo(coords, static_cast<DirType>(ScenarioClass::Instance->Random(0, 7)));
		--Unsorted::ScenarioInit;

		if (!result)
			return false;
	}

	if (const auto pTransporter = pSurvivor->Transporter)
	{
		if (pTransporter->GetTechnoType()->OpenTopped)
			pTransporter->ExitedOpenTopped(pSurvivor);

		pSurvivor->Transporter = nullptr;
	}

	pSurvivor->LastMapCoords = pCell->MapCoords;

	if (chuted)
	{
		const bool scat = pSurvivor->OnBridge;
		const auto occupation = scat ? pCell->AltOccupationFlags : pCell->OccupationFlags;

		if (occupation & 0x1C)
			pCell->ScatterContent(CoordStruct::Empty, true, true, scat);
	}
	else
	{
		pSurvivor->Scatter(CoordStruct::Empty, true, false);
		pSurvivor->QueueMission(pSurvivor->Owner->IsControlledByHuman() ? Mission::Guard : Mission::Hunt, 0);
	}

	pSurvivor->ShouldEnterOccupiable = false;
	pSurvivor->ShouldGarrisonStructure = false;

	if (select)
		pSurvivor->Select();

	return true;
}

bool __fastcall TechnoExt::ApplyKillDriver(TechnoClass** pData, void*, HouseClass* pToHouse, TechnoClass* pKiller, bool resetVeterancy)
{
	const auto pThis = abstract_cast<FootClass*, true>(*pData);

	if (!pThis)
		return false;

	const bool passive = pToHouse->IsNeutral();
	const auto pExt_Ares = reinterpret_cast<AresTechnoExt*>(pThis->align_154);
	pExt_Ares->DriverKilled = passive;

	if (pThis->Owner == pToHouse)
		return false;

	const auto pType = pThis->GetTechnoType();
	const auto pTypeExt_Ares = reinterpret_cast<AresTechnoTypeExt*>(pType->align_2FC);
	auto& passengers = pThis->Passengers;

	do
	{
		if (!passengers.GetFirstPassenger())
			break;

		if (pTypeExt_Ares->Operator_Any)
		{
			const auto pOperator = pThis->RemoveFirstPassenger();
			pOperator->RegisterDestruction(pKiller);
			pOperator->UnInit();
		}
		else if (!pTypeExt_Ares->Operators.empty())
		{
			for (NextObject passenger(passengers.GetFirstPassenger()); passenger; ++passenger)
			{
				if (!pTypeExt_Ares->Operators.Contains(passenger->GetTechnoType()))
					continue;

				const auto pOperator = static_cast<FootClass*>(*passenger);
				passengers.RemovePassenger(pOperator);

				if (pType->Gunner && passengers.NumPassengers <= 0)
					pThis->RemoveGunner(pOperator);

				pOperator->RegisterDestruction(pKiller);
				pOperator->UnInit();
				break;
			}
		}

		const auto pTypeExt = TechnoTypeExt::Fetch(pType);

		if (passive && pTypeExt->DriverKilled_KeptPassengers.Get(RulesExt::Global()->DriverKilled_KeptPassengers))
			break;

		const bool kill = pTypeExt->DriverKilled_KillPassengers.Get(RulesExt::Global()->DriverKilled_KillPassengers);

		while (auto pPassenger = passengers.GetFirstPassenger())
		{
			const auto pNextPassenger = abstract_cast<FootClass*>(pPassenger->NextObject);
			passengers.RemovePassenger(pPassenger);

			if (pType->Gunner && passengers.NumPassengers <= 0)
				pThis->RemoveGunner(pPassenger);

			if (kill || !TechnoExt::EjectRandomly(pPassenger, pThis->Location, 128, false))
			{
				pPassenger->RegisterDestruction(nullptr);
				pPassenger->UnInit();
			}
			else if (pType->OpenTopped)
			{
				pThis->ExitedOpenTopped(pPassenger);
			}

			pPassenger = pNextPassenger;
		}
	}
	while (false);

	pThis->HijackerInfantryType = -1;

	if (resetVeterancy)
		pThis->Veterancy.SetRookie(false);

	if (const auto pControlledBy = pThis->MindControlledBy)
	{
		if (const auto pManager = pControlledBy->CaptureManager)
			pManager->FreeUnit(pThis);
	}

	pThis->MindControlledByAUnit = false;
	pThis->MindControlledByHouse = nullptr;

	if (const auto pRingAnim = pThis->MindControlRingAnim)
	{
		pRingAnim->UnInit();
		pThis->MindControlRingAnim = nullptr;
	}

	if (const auto pTeam = pThis->Team)
		pTeam->LiberateMember(pThis);

	if (const auto pManager = pThis->CaptureManager)
		pManager->FreeAll();

	if (const auto pManager = pThis->SpawnManager)
	{
		pManager->KillNodes();
		pManager->ResetTarget();
	}

	if (const auto pManager = pThis->SlaveManager)
	{
		pManager->Killed(pKiller);
		pManager->AllGuard();
		pManager->Owner = pThis;

		if (passive)
			pManager->SuspendWork();
		else
			pManager->ResumeWork();
	}

	pThis->SetOwningHouse(pToHouse);

	if (passive)
		pThis->QueueMission(Mission::Harmless, true);

	pThis->SetTarget(nullptr);
	pThis->SetDestination(nullptr, false);

	// Thank you to NetsuNegi for the guidance.
	if (!pThis->LocomotorSource)
		pThis->StopMoving();

	auto pTag = pThis->AttachedTag;

	if (pTag)
		pTag->RaiseEvent(static_cast<TriggerEvent>(0x44), pThis, CellStruct::Empty, false, pKiller);

	pTag = pThis->AttachedTag;

	if (pTag && pThis->IsAlive)
		pTag->RaiseEvent(static_cast<TriggerEvent>(0x43), pThis, CellStruct::Empty);

	return true;
}

int TechnoExt::GetSight()
{
	double sight = this->TypeExtData->OwnerObject()->Sight;

	for (auto& callback : TechnoExtInterop::CalculateSightCallbacks)
	{
		if (callback)
			sight = callback(this->OwnerObject(), sight);
	}

	return static_cast<int>(sight);
}

bool TechnoExt::CanReceiveEvent(TechnoClass* pThis, HouseClass* pHouse)
{
	if (pThis->Berzerk)
		return false;

	if (pThis->GetTechnoType()->Spawned)
		return false;

	if (pThis->SlaveOwner)
		return false;

	auto const pOwner = pThis->GetOwningHouse();

	if (pOwner != pHouse && !(pHouse->IsCurrentPlayer() && pOwner->IsControlledByCurrentPlayer()))
		return false;

	return true;
}

bool TechnoExt::HasWeaponsDisabled(TechnoClass* pThis)
{
	if (TechnoExt::Fetch(pThis)->AE.DisableWeapons)
		return true;

	if (AresHelper::CanUseAres)
	{
		const auto pExt_Ares = reinterpret_cast<AresTechnoExt*>(pThis->align_154);

		if (pExt_Ares->DisableWeaponsTimer.InProgress())
			return true;
	}

	return false;
}

FireError TechnoExt::GetFireErrorIgnoreDisableWeapons(TechnoClass* pThis, AbstractClass* pTarget, int weaponIndex, bool ignoreRange)
{
	auto const pExt = TechnoExt::Fetch(pThis);
	auto const pExt_Ares = reinterpret_cast<AresTechnoExt*>(pThis->align_154);
	bool const canUseAres = AresHelper::CanUseAres;
	bool const disableWeapons = pExt->AE.DisableWeapons;
	int timeLeft = 0;

	pExt->AE.DisableWeapons = false;

	if (canUseAres)
	{
		timeLeft = pExt_Ares->DisableWeaponsTimer.GetTimeLeft();
		pExt_Ares->DisableWeaponsTimer.Stop();
	}

	auto const fireError = pThis->GetFireError(pTarget, weaponIndex, ignoreRange);
	pExt->AE.DisableWeapons = disableWeapons;

	if (canUseAres && timeLeft > 0)
		pExt_Ares->DisableWeaponsTimer.Start(timeLeft);

	return fireError;
}

bool TechnoExt::DriverKilled(TechnoClass* pThis)
{
	// Determine whether the driver was killed.
	return AresHelper::CanUseAres && reinterpret_cast<AresTechnoExt*>(pThis->align_154)->DriverKilled;
}

Mission TechnoExt::DriverKilledMission(TechnoClass* pThis, Mission mission)
{
	// After the driver is killed, the vehicle will no longer perform any missions other than `Harmless`.
	return TechnoExt::DriverKilled(pThis) ? Mission::Harmless : mission;
}

#pragma region SelfHealHelper

namespace
{
	int CalculateSelfHealCount(HouseClass* pOwner, bool infantryHeal)
	{
		auto const pRules = RulesExt::Global();
		const bool hasCap = infantryHeal ? pRules->InfantryGainSelfHealCap.isset() : pRules->UnitsGainSelfHealCap.isset();
		const int cap = std::max(infantryHeal ? pRules->InfantryGainSelfHealCap.Get() : pRules->UnitsGainSelfHealCap.Get(), 1);

		auto healCount = [infantryHeal](HouseClass* pHouse)
			{
				return infantryHeal ? pHouse->InfantrySelfHeal : pHouse->UnitsSelfHeal;
			};

		int count = healCount(pOwner);

		if (hasCap && count >= cap)
			return cap;

		const bool isCampaign = SessionClass::IsCampaign();
		const bool fromPlayer = pRules->GainSelfHealFromPlayerControl && isCampaign && (pOwner->IsHumanPlayer || pOwner->IsInPlayerControl);
		const bool fromAllies = pRules->GainSelfHealFromAllies;

		if (fromPlayer || fromAllies)
		{
			auto checkHouse = [fromPlayer, fromAllies, isCampaign, pOwner](HouseClass* pHouse)
				{
					if (pHouse == pOwner)
						return false;

					return (fromPlayer && (pHouse->IsHumanPlayer || pHouse->IsInPlayerControl))
						|| (fromAllies && (!isCampaign || (!pHouse->IsHumanPlayer && !pHouse->IsInPlayerControl)) && pHouse->IsAlliedWith(pOwner));
				};

			for (auto const pHouse : HouseClass::Array)
			{
				if (checkHouse(pHouse))
				{
					count += healCount(pHouse);

					if (hasCap && count >= cap)
						return cap;
				}
			}
		}

		return count;
	}
}

int TechnoExt::GetSelfHealCount(HouseClass* pOwner, bool infantryHeal)
{
	static int cachedFrame = -1;
	static std::vector<int> cachedCounts[2];
	const int houseCount = HouseClass::Array.Count;
	const int houseIndex = pOwner->ArrayIndex;

	if (cachedFrame != Unsorted::CurrentFrame || static_cast<int>(cachedCounts[0].size()) != houseCount)
	{
		cachedFrame = Unsorted::CurrentFrame;
		cachedCounts[0].assign(houseCount, -1);
		cachedCounts[1].assign(houseCount, -1);
	}

	if (houseIndex < 0 || houseIndex >= houseCount || HouseClass::Array[houseIndex] != pOwner)
		return CalculateSelfHealCount(pOwner, infantryHeal);

	int& count = cachedCounts[infantryHeal ? 1 : 0][houseIndex];

	if (count < 0)
		count = CalculateSelfHealCount(pOwner, infantryHeal);

	return count;
}

#pragma endregion

// =============================
// load / save

template <typename T>
void TechnoExt::Serialize(T& Stm)
{
	Stm
		.Process(this->TypeExtData)
		.Process(this->RandomFactor)
		.Process(this->Shield)
		.Process(this->LaserTrails)
		.Process(this->AttachedEffects)
		.Process(this->AE)
		.Process(this->AnimRefCount)
		.Process(this->PassengerDeletionTimer)
		.Process(this->CurrentShieldType)
		.Process(this->ChargeTurretTimer)
		.Process(this->AutoDeathTimer)
		.Process(this->MindControlRingAnimType)
		.Process(this->DamageNumberOffset)
		.Process(this->HasBeenPlacedOnMap)
		.Process(this->ForceFullRearmDelay)
		.Process(this->LastRearmWasFullDelay)
		.Process(this->CanCloakDuringRearm)
		.Process(this->WHAnimRemainingCreationInterval)
		.Process(this->LastWeaponType)
		.Process(this->FiringObstacleCell)
		.Process(this->IsDetachingForCloak)
		.Process(this->BeControlledThreatFrame)
		.Process(this->LastTargetID)
		.Process(this->AccumulatedGattlingValue)
		.Process(this->ShouldUpdateGattlingValue)
		.Process(this->AirstrikeTargetingMe)
		.Process(this->DelayedFireSequencePaused)
		.Process(this->DelayedFireTimer)
		.Process(this->DelayedFireWeaponIndex)
		.Process(this->CurrentDelayedFireAnim)
		.Process(this->DropCrate)
		.Process(this->DropCrateType)
		.Process(this->AttachedEffectInvokerCount)
		.Process(this->IsSelected)
		.Process(this->TintColorOwner)
		.Process(this->TintColorAllies)
		.Process(this->TintColorEnemies)
		.Process(this->TintIntensityOwner)
		.Process(this->TintIntensityAllies)
		.Process(this->TintIntensityEnemies)
		.Process(this->SpecialTracked)
		.Process(this->FallingDownTracked)
		.Process(this->OnParachuted)
		.Process(this->HoverShutdown)
		.Process(this->LastTargetCrd)
		.Process(this->LastTargetCrdClearTimer)
		.Process(this->AutoDeathFlag)
		.Process(this->PreventCrewEscape)
		.Process(this->OriginVeterancy)
		;
}

void TechnoExt::OnDetach(AirstrikeClass* pTarget, bool removed)
{
	if (removed)
		AnnounceInvalidPointer(this->AirstrikeTargetingMe, pTarget);
}

void TechnoExt::LoadFromStream(PhobosStreamReader& Stm)
{
	RadioExt::LoadFromStream(Stm);
	this->Serialize(Stm);
}

void TechnoExt::SaveToStream(PhobosStreamWriter& Stm)
{
	RadioExt::SaveToStream(Stm);
	this->Serialize(Stm);
}

bool TechnoExt::LoadGlobals(PhobosStreamReader& Stm)
{
	return Stm
		.Success();
}

bool TechnoExt::SaveGlobals(PhobosStreamWriter& Stm)
{
	return Stm
		.Success();
}

// =============================
// container hooks

// The extension is allocated by the concrete leaf constructors (UnitClass/InfantryClass/
// BuildingClass/AircraftClass), not here at the abstract TechnoClass level.

// The extension is removed by the leaf destructor hooks; this only keeps the
// tech tree recheck side effect at the shared base destructor.
DEFINE_HOOK(0x6F4500, TechnoClass_DTOR, 0x5)
{
	GET(TechnoClass*, pItem, ECX);

	if (pItem->AbstractFlags & AbstractFlags::Foot)
		pItem->Owner->RecheckTechTree = true; // for SW.AuxTechons and SW.NegTechnos

	return 0;
}

DEFINE_HOOK(0x710415, TechnoClass_DetachAnim, 0x6)
{
	GET(TechnoClass*, pThis, ECX);
	GET(AbstractClass*, pTarget, EAX);

	auto const pExt = TechnoExt::Fetch(pThis);

	if (pExt->CurrentDelayedFireAnim == pTarget)
		pExt->CurrentDelayedFireAnim = nullptr;

	return 0;
}
