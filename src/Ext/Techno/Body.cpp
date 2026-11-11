#include <Ext/Aircraft/Body.h>
#include <Ext/Anim/Body.h>
#include <Ext/Building/Body.h>
#include <Ext/BuildingType/Body.h>
#include <Ext/CaptureManager/Body.h>
#include <Ext/Cell/Body.h>
#include <Ext/House/Body.h>
#include <Ext/Infantry/Body.h>
#include <Ext/Unit/Body.h>
#include <Ext/Scenario/Body.h>
#include <Ext/WeaponType/Body.h>
#include <Ext/Event/Body.h>

#include <Utilities/AresFunctions.h>
#include <Utilities/AresHelper.h>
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

// Can a building of the given type be created where pFromTechno currently stands? The source
// itself is excluded from the placement check through TechnoExt::Deployer, which
// CellClass::CanThisExistHere understands.
bool TechnoExt::CanCreateBuildingHere(TechnoClass* pFromTechno, BuildingTypeClass* pToBuildingType)
{
	if (!pFromTechno || !pToBuildingType)
		return false;

	CellStruct location;
	if (auto const pFromBuilding = abstract_cast<BuildingClass*>(pFromTechno))
	{
		auto const buildingCell = CellClass::Coord2Cell(pFromTechno->GetCoords());
		auto const tmpCell = BuildingTypeExt::GetBuildingTopLeftCellFromDeployCell(pFromBuilding->Type, buildingCell);
		location = buildingCell + buildingCell - tmpCell;
	}
	else
	{
		location = CellClass::Coord2Cell(pFromTechno->GetCoords());
	}

	location = BuildingTypeExt::GetBuildingTopLeftCellFromDeployCell(pToBuildingType, location);

	auto const pPreviousDeployer = TechnoExt::Deployer;
	TechnoExt::Deployer = pFromTechno;
	const bool canCreate = pToBuildingType->CanCreateHere(location, pFromTechno->Owner);
	TechnoExt::Deployer = pPreviousDeployer;

	return canCreate;
}

// First of the two conversion steps: may pFromTechno be replaced by pToType right now?
// Unlike ConvertToType this has no side effects, so callers that only need to know (deploy
// checks, the infantry walk to the cell centre) can ask without changing anything.
bool TechnoExt::CanConvertToType(TechnoClass* pFromTechno, TechnoTypeClass* pToType)
{
	if (!pFromTechno || !pToType || pFromTechno->GetTechnoType() == pToType)
		return false;

	// A building that is busy with its own mission (building up, selling, ...) has no state
	// to hand over yet.
	if (auto const pFromBuilding = abstract_cast<BuildingClass*>(pFromTechno))
	{
		if (pFromBuilding->CurrentMission == Mission::None)
			return false;
	}

	// A building target needs its whole foundation free where the source stands, everything
	// else is created on the spot the source already occupies.
	if (auto const pToBuildingType = abstract_cast<BuildingTypeClass*>(pToType))
		return TechnoExt::CanCreateBuildingHere(pFromTechno, pToBuildingType);

	return true;
}

// Second step: performs the conversion. Every caller is expected to have asked
// CanConvertToType first, but it is checked again here so nothing can bypass it.
static bool XConvertToType(TechnoClass* pFromTechno, TechnoTypeClass* pToType)
{
	auto const pToTechno = static_cast<TechnoClass*>(pToType->CreateObject(pFromTechno->Owner));
	if (!pToTechno)
		return false;

	auto const wasSelected = pFromTechno->IsSelected;

	TechnoExt::TransferStatus(pFromTechno, pToTechno);

	pToTechno->SetTarget(pFromTechno->Target);

	auto direction = pFromTechno->PrimaryFacing.Current().GetDir();
	auto location = pFromTechno->GetCoords();
	auto const pFromFoot = abstract_cast<FootClass*>(pFromTechno);
	auto const pFromBuilding = abstract_cast<BuildingClass*>(pFromTechno);
	auto const pToBuilding = abstract_cast<BuildingClass*>(pToTechno);
	auto const pToInfantry = abstract_cast<InfantryClass*>(pToTechno);
	if (pFromBuilding)
	{
		auto const buildingCell = CellClass::Coord2Cell(location);
		auto const tmpCell = BuildingTypeExt::GetBuildingTopLeftCellFromDeployCell(pFromBuilding->Type, buildingCell);
		location = CellClass::Cell2Coord(buildingCell + buildingCell - tmpCell, location.Z);

		auto const pFromBuildingTypeExt = BuildingTypeExt::Fetch(pFromBuilding->Type);
		direction = pFromBuildingTypeExt->Convert_Direction.Get(direction);
	}
	if (pToBuilding)
	{
		auto const deployCell = CellClass::Coord2Cell(location);
		auto const buildingCell = BuildingTypeExt::GetBuildingTopLeftCellFromDeployCell(pToBuilding->Type, deployCell);
		location = CellClass::Cell2Coord(buildingCell, location.Z);
	}

	if (pFromFoot)
		pToTechno->SetDestination(pFromFoot->Destination, true);
	pToTechno->QueueMission(pFromTechno->CurrentMission, false);

	if (pFromBuilding && pFromBuilding->Occupants.Count > 0)
	{
		if (pToBuilding
			&& pToBuilding->Type->CanBeOccupied
			&& pToBuilding->Type->MaxNumberOccupants >= pFromBuilding->Occupants.Count)
		{
			pToBuilding->Occupants = pFromBuilding->Occupants;
		}
		else
		{
			pFromBuilding->Mission_Unload();
		}
	}

	if (pFromFoot && pFromFoot->IsDeploying)
	{
		if (pToInfantry->Type->Sequence->GetSequence(Sequence::Deployed).CountFrames)
		{
			pToInfantry->PlayAnim(Sequence::Deployed, true);
		}
		else
		{
			pToInfantry->PlayAnim(Sequence::Ready, true);
		}
	}

	Unsorted::ScenarioInit++;
	pToTechno->Unlimbo(location, direction);
	Unsorted::ScenarioInit--;

	// Keep selection
	if (wasSelected)
		pToTechno->Select();

	bool showBuildupFrom = false;
	if (pFromBuilding && pFromBuilding->CanBeSold() && !pFromBuilding->IsStrange())
	{
		auto const pFromBuildingExt = BuildingExt::Fetch(pFromBuilding);
		showBuildupFrom = pFromBuildingExt->TypeExtData->Convert_ShowBuildupFrom.Get(RulesExt::Global()->Convert_ShowBuildupFrom)
			|| pFromBuildingExt->TypeExtData->Convert_ShowBuildup.Get(RulesExt::Global()->Convert_ShowBuildup);
	}

	if (showBuildupFrom)
	{
		pFromBuilding->SetArchiveTarget(nullptr);
		pFromBuilding->Sell(1);
	}
	else
	{
		pFromTechno->Limbo();
		pFromTechno->UnInit();
	}


	if (!pToBuilding)
		return true;

	auto const pToBuildingExt = BuildingExt::Fetch(pToBuilding);
	bool showBuildupTo = false;
	if (pToBuilding->Type->Buildup)
		showBuildupTo = pToBuildingExt->TypeExtData->Convert_ShowBuildupTo.Get(RulesExt::Global()->Convert_ShowBuildupTo)
			|| pToBuildingExt->TypeExtData->Convert_ShowBuildup.Get(RulesExt::Global()->Convert_ShowBuildup);

	if (showBuildupTo)
	{
		pToBuilding->BeginMode(BStateType::Construction);
		pToBuilding->QueueMission(Mission::Construction, false);
		VoxClass::PlayAtPos(RulesClass::Instance->BuildingSlam, &location);
	}
	else
	{
		pToBuilding->BeginMode(BStateType::Idle);
		pToBuilding->QueueMission(Mission::Guard, false);
		pToBuilding->NextMission();
	}

	pToBuilding->Place(!pFromTechno->Owner->IsNeutral() || pFromTechno->Owner->IsCurrentPlayer());

	return true;
}

// Feature for common usage : TechnoType conversion -- Trsdy
// BTW, who said it was merely a Type pointer replacement and he could make a better one than Ares?
bool TechnoExt::ConvertToType(TechnoClass* pThisTechno, TechnoTypeClass* pToType)
{
	const auto pType = pThisTechno->GetTechnoType();

	// It really should be at the beginning.
	if (pType == pToType)
	{
		Debug::Log("Incompatible types between %s and %s\n", pThisTechno->get_ID(), pToType->get_ID());
		return false;
	}

	if (!TechnoExt::CanConvertToType(pThisTechno, pToType))
		return false;

	const auto absType = pType->WhatAmI();

	if (absType != pToType->WhatAmI() || absType == AbstractType::BuildingType)
		return XConvertToType(pThisTechno, pToType);

	auto const pThis = abstract_cast<FootClass*>(pThisTechno);
	if (!pThis)
		return false;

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

void TechnoExt::HealthAutoConvertActions()
{
	const auto pTypeExt = this->TypeExtData;

	if (!pTypeExt->Convert_Health.isset())
		return;

	const double min = pTypeExt->Convert_Health_AbovePercent;
	const double max = pTypeExt->Convert_Health_BelowPercent;

	if (min < 0 && max < 0)
		return;

	if (const auto pBuilding = abstract_cast<BuildingClass*>(this->OwnerObject()))
	{
		if (BuildingTypeExt::Fetch(pBuilding->Type)->Convert_Health_AfterBuildup.Get())
		{
			switch (pBuilding->CurrentMission)
			{
			case Mission::None:
			case Mission::Construction:
			case Mission::Selling:
				return;
			}
		}
	}

	const auto pThis = this->OwnerObject();

	if (TechnoExt::IsHealthInThreshold(pThis, min, max))
		TechnoExt::ConvertToType(pThis, pTypeExt->Convert_Health);
}

void TechnoExt::TransferStatus(TechnoClass* pFrom, TechnoClass* pTo)
{
	pTo->SetHealthPercentage(pFrom->GetHealthPercentage());
	pTo->Veterancy = pFrom->Veterancy;
	TechnoExt::TransferMindControlOnDeploy(pFrom, pTo);
	ShieldClass::SyncShieldToAnother(pFrom, pTo);
	TechnoExt::SyncInvulnerability(pFrom, pTo);
	AttachEffectClass::TransferAttachedEffects(pFrom, pTo);
	pTo->ArmorMultiplier = pFrom->ArmorMultiplier;
	pTo->FirepowerMultiplier = pFrom->FirepowerMultiplier;
	if (auto const pFromFoot = abstract_cast<FootClass*>(pFrom),
		pToFoot = abstract_cast<FootClass*>(pTo);
		pFromFoot && pToFoot)
	{
		pToFoot->SpeedMultiplier = pFromFoot->SpeedMultiplier;
	}

	if (pFrom->SlaveManager)
		pFrom->SlaveManager->SetOwner(pTo);
}

void TechnoExt::TransferMindControlOnDeploy(TechnoClass* pTechnoFrom, TechnoClass* pTechnoTo)
{
	const auto pAnimType = pTechnoFrom->MindControlRingAnim
		? pTechnoFrom->MindControlRingAnim->Type
		: TechnoExt::Fetch(pTechnoFrom)->MindControlRingAnimType;

	if (const auto pController = pTechnoFrom->MindControlledBy)
	{
		if (const auto pManager = pController->CaptureManager)
		{
			CaptureManagerExt::FreeUnit(pManager, pTechnoFrom, true);

			if (CaptureManagerExt::CaptureUnit(pManager, pTechnoTo, false, pAnimType, true))
			{
				if (const auto pBld = abstract_cast<BuildingClass*, true>(pTechnoTo))
				{
					// Capturing the building after unlimbo before buildup has finished or even started appears to throw certain things off,
					// Hopefully this is enough to fix most of it like anims playing prematurely etc.
					pBld->ActuallyPlacedOnMap = false;
					pBld->DestroyNthAnim(BuildingAnimSlot::All);

					pBld->BeginMode(BStateType::Construction);
					pBld->QueueMission(Mission::Construction, false);
				}
			}
			else
			{
				int nSound = pTechnoTo->GetTechnoType()->MindClearedSound;
				if (nSound == -1)
					nSound = RulesClass::Instance->MindClearedSound;

				if (nSound != -1)
					VocClass::PlayIndexAtPos(nSound, pTechnoTo->Location);
			}
		}
	}
	else if (const auto phMC = pTechnoFrom->MindControlledByHouse)
	{
		pTechnoTo->MindControlledByHouse = phMC;
		pTechnoFrom->MindControlledByHouse = nullptr;
	}
	else if (pTechnoFrom->MindControlledByAUnit) // Perma MC
	{
		pTechnoTo->MindControlledByAUnit = true;

		const auto pBuilding = abstract_cast<BuildingClass*, true>(pTechnoTo);
		CoordStruct location = pTechnoTo->GetCoords();

		location.Z += pBuilding
			? pBuilding->Type->Height * Unsorted::LevelHeight
			: pTechnoTo->GetTechnoType()->MindControlRingOffset;

		const auto pAnim = pAnimType
			? GameCreate<AnimClass>(pAnimType, location, 0, 1)
			: nullptr;

		if (pAnim)
		{
			if (pBuilding)
				pAnim->ZAdjust = -1024;

			pTechnoTo->MindControlRingAnim = pAnim;
			pAnim->SetOwnerObject(pTechnoTo);
		}
	}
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

	EventExt event { };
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
