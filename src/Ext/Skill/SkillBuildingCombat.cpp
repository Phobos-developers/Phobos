#include "SkillStatusInternal.h"

using namespace SkillStatusDetail;

bool SkillStatus::OccupantSuppressesNativeFire(const BuildingClass* building,
	const InfantryClass* occupant)
{
	if (!building || !occupant || !occupant->UniqueID)
	{
		return false;
	}
	// Suppress native OccupyWeapon only when this occupant really owns a skill
	// channel on the building; an invalid Occupy.Skills list must not disarm it.
	const SkillStatus* status = SkillStatus::From(building);
	if (!status)
	{
		return false;
	}
	if (status->MembersDirty && occupant->Type)
	{
		// Channels are re-derived next update; until then trust the configuration so
		// a fresh garrison never gets one frame of native OccupyWeapon fire.
		if (const TechnoTypeExt* td = GetSkillTechnoTypeExt(occupant->Type))
		{
			if (!td->OccupySkills.empty() || !td->OccupyEliteSkills.empty())
			{
				return true;
			}
		}
	}
	for (const auto& [skillId, runtime] : status->Runtimes)
	{
		(void)skillId;
		if (runtime.Source == SkillChannelSource::Occupant
			&& runtime.SourceUnitId == occupant->UniqueID)
		{
			return true;
		}
		for (const SkillRuntimeChannel& ch : runtime.ExtraChannels)
		{
			if (ch.Source == SkillChannelSource::Occupant
				&& ch.SourceUnitId == occupant->UniqueID)
			{
				return true;
			}
		}
	}
	return false;
}

bool SkillStatus::BuildingHasAnyNativeFireOccupant(const BuildingClass* building)
{
	if (!building)
	{
		return false;
	}
	for (int i = 0; i < building->Occupants.Count; ++i)
	{
		const InfantryClass* occ = building->Occupants.Items[i];
		if (occ && !OccupantSuppressesNativeFire(building, occ))
		{
			return true;
		}
	}
	return false;
}

bool SkillStatus::HasAnyOccupantSkillChannel() const
{
	for (const auto& [skillId, runtime] : this->Runtimes)
	{
		(void)skillId;
		if (runtime.Source == SkillChannelSource::Occupant)
		{
			return true;
		}
		for (const SkillRuntimeChannel& ch : runtime.ExtraChannels)
		{
			if (ch.Source == SkillChannelSource::Occupant)
			{
				return true;
			}
		}
	}
	return false;
}

bool SkillStatus::BuildingHasAnyOccupantSkill(const BuildingClass* building)
{
	if (!building || building->Occupants.Count <= 0)
	{
		return false;
	}
	const SkillStatus* status = SkillStatus::From(building);
	return status && status->HasAnyOccupantSkillChannel();
}

bool SkillStatus::CanOccupantSkillEngageTarget(BuildingClass* building,
	const SkillTypeData* data, AbstractClass* target, bool checkRange, bool forceFire)
{
	if (!building || !building->Owner || !data || !target || data->Type != SkillType::Target)
	{
		return false;
	}
	SkillStatus* status = SkillStatus::From(building);
	if (!status)
	{
		return false;
	}

	CoordStruct targetPos{};
	if (ObjectClass* obj = abstract_cast<ObjectClass*>(target))
	{
		if (obj == building || !obj->IsAlive || obj->InLimbo)
		{
			return false;
		}
		if (const ObjectTypeClass* oType = obj->GetType())
		{
			if (oType->Immune)
			{
				return false;
			}
		}
		targetPos = obj->GetCoords();
		const CellStruct targetCell = CellClass::Coord2Cell(targetPos);
		if (!status->IsCellAllowed(data->Id, targetCell))
		{
			return false;
		}

		if (TechnoClass* techno = abstract_cast<TechnoClass*>(obj))
		{
			if (data->HasBuildingEffect() && !abstract_cast<BuildingClass*>(obj))
			{
				return false;
			}
			const bool airborne = techno->IsInAir();
			if (airborne && !data->AllowAir)
			{
				return false;
			}
			if (!airborne && !data->AllowGroundTarget && !(forceFire && data->AllowGround))
			{
				return false;
			}
			if (!forceFire && !status->IsValidTarget(data->Id, techno))
			{
				return false;
			}
		}
		else
		{
			// Non-Techno ObjectClass (trees / walls / overlays): valid on Ctrl force-fire or AllowGround
			if (!forceFire && !data->AllowGround)
			{
				return false;
			}
			if (data->HasBuildingEffect() || data->HasOwnerTransfer())
			{
				return false;
			}
		}
	}
	else if (CellClass* pCell = abstract_cast<CellClass*>(target))
	{
		if ((!forceFire && !data->AllowGround)
			|| (!data->AllowGround && !data->AllowGroundTarget))
		{
			return false;
		}
		if (data->HasBuildingEffect() || data->HasOwnerTransfer())
		{
			return false;
		}
		if (!status->IsCellAllowed(data->Id, pCell->MapCoords))
		{
			return false;
		}
		targetPos = pCell->GetCoordsWithBridge();
	}
	else
	{
		return false;
	}

	if (checkRange && !data->GlobalRange)
	{
		int rangeCells = data->Range != 0 ? data->Range : data->AutoCastRange;
		if (rangeCells == 0)
		{
			return false;
		}
		if (rangeCells > 0)
		{
			rangeCells += GetBuildingOccupyRangeBonusCells(building);
			const CoordStruct myPos = building->GetCenterCoords();
			const long long dx = static_cast<long long>(targetPos.X) - myPos.X;
			const long long dy = static_cast<long long>(targetPos.Y) - myPos.Y;
			const long long distSq = dx * dx + dy * dy;
			const long long maxLeptons = static_cast<long long>(rangeCells) * 256;
			if (distSq > maxLeptons * maxLeptons)
			{
				return false;
			}
			if (data->MinRange > 0)
			{
				const long long minLeptons = static_cast<long long>(data->MinRange) * 256;
				if (distSq < minLeptons * minLeptons)
				{
					return false;
				}
			}
		}
	}
	return true;
}

bool SkillStatus::CanAnyOccupantSkillEngage(BuildingClass* building,
	AbstractClass* target, bool checkRange, bool forceFire)
{
	if (!building || !target || !building->IsAlive || building->InLimbo
		|| building->Occupants.Count <= 0
		|| building->IsBeingDrained() || building->IsBeingWarpedOut()
		|| building->CurrentMission == Mission::Construction
		|| building->CurrentMission == Mission::Selling
		|| !building->IsPowerOnline())
	{
		return false;
	}
	SkillStatus* status = SkillStatus::From(building);
	if (!status)
	{
		return false;
	}

	for (const auto& [skillId, runtime] : status->Runtimes)
	{
		const bool hasOcc = runtime.Source == SkillChannelSource::Occupant
			|| std::any_of(runtime.ExtraChannels.begin(), runtime.ExtraChannels.end(),
				[](const SkillRuntimeChannel& ch) { return ch.Source == SkillChannelSource::Occupant; });
		if (!hasOcc)
		{
			continue;
		}
		const SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (!data)
		{
			continue;
		}
		if (status->EvaluateAvailabilityRaw(data) != SkillAvailability::Available
			|| !status->CheckPreconditions(data))
		{
			continue;
		}
		if (CanOccupantSkillEngageTarget(building, data, target, checkRange, forceFire))
		{
			return true;
		}
	}
	return false;
}

FireError SkillStatus::EvaluateBuildingOccupantSkillCanFire(
	BuildingClass* building, AbstractClass* target, bool checkRange)
{
	if (!building || !target || !building->IsAlive || building->InLimbo
		|| building->Occupants.Count <= 0
		|| building->IsBeingDrained() || building->IsBeingWarpedOut()
		|| building->CurrentMission == Mission::Construction
		|| building->CurrentMission == Mission::Selling)
	{
		return FireError::ILLEGAL;
	}
	if (!building->IsPowerOnline())
	{
		return FireError::CANT;
	}
	if (ObjectClass* obj = abstract_cast<ObjectClass*>(target))
	{
		if (!obj->IsAlive || obj->InLimbo)
		{
			return FireError::ILLEGAL;
		}
	}
	const bool forceFire = (building->CurrentMission == Mission::Attack);
	if (CanAnyOccupantSkillEngage(building, target, checkRange, forceFire))
	{
		// Keep BuildingClass::Mission_Attack locked onto TarCom without firing
		// a normalized vanilla weapon; ProcessAutoCast fires ready occupant channels.
		return FireError::BUSY;
	}
	if (checkRange && CanAnyOccupantSkillEngage(building, target, false, forceFire))
	{
		return FireError::RANGE;
	}
	return FireError::ILLEGAL;
}

Action SkillStatus::EvaluateBuildingOccupantWhatActionObject(
	BuildingClass* building, ObjectClass* object, bool disallowForce, Action currentAction, bool forceFireKeyPressed)
{
	if (!building || !object || object == building
		|| !building->IsOwnedByCurrentPlayer
		|| building->Occupants.Count <= 0
		|| !BuildingHasAnyOccupantSkill(building))
	{
		return currentAction;
	}
	if (currentAction == Action::Attack || currentAction == Action::Self_Deploy
		|| currentAction == Action::ToggleSelect
		|| currentAction == Action::Repair || currentAction == Action::Sell)
	{
		return currentAction;
	}

	const InputManagerClass* input = InputManagerClass::Instance;
	const bool shiftDown = !disallowForce && input && input->IsForceSelectKeyPressed();
	const bool altDown = !disallowForce && input && input->IsForceMoveKeyPressed();
	bool ctrlDown = !disallowForce && (forceFireKeyPressed || (input && input->IsForceFireKeyPressed()));
	if (shiftDown && !ctrlDown)
	{
		return currentAction;
	}
	if (altDown)
	{
		return currentAction;
	}

	bool isHostileTarget = false;
	if (TechnoClass* targetTechno = abstract_cast<TechnoClass*>(object))
	{
		const TechnoTypeClass* targetType = targetTechno->GetTechnoType();
		if (targetType && targetType->LegalTarget
			&& building->Owner && !building->Owner->IsAlliedWith(targetTechno->Owner))
		{
			const bool disguisedAsAlly = targetTechno->IsDisguisedAs(building->Owner)
				&& !(RulesClass::Instance && RulesClass::Instance->AttackCursorOnDisguise)
				&& !targetTechno->DisguiseBlinkTimer.HasTimeLeft();
			if (!disguisedAsAlly)
			{
				isHostileTarget = true;
			}
		}
	}

	if (!ctrlDown && !isHostileTarget)
	{
		return currentAction;
	}

	if (const ObjectTypeClass* oType = object->GetType())
	{
		if (oType->Immune)
		{
			return ctrlDown ? Action::NoMove : Action::None;
		}
	}

	if (CanAnyOccupantSkillEngage(building, object, true, ctrlDown))
	{
		return Action::Attack;
	}
	if (isHostileTarget || ctrlDown)
	{
		return Action::None;
	}
	return currentAction;
}

Action SkillStatus::EvaluateBuildingOccupantWhatActionCell(
	BuildingClass* building, const CellStruct& cell, bool disallowForce, Action currentAction, bool forceFireKeyPressed)
{
	if (!building || !building->IsOwnedByCurrentPlayer
		|| building->Occupants.Count <= 0
		|| currentAction == Action::Attack
		|| !BuildingHasAnyOccupantSkill(building))
	{
		return currentAction;
	}

	const InputManagerClass* input = InputManagerClass::Instance;
	const bool shiftDown = !disallowForce && input && input->IsForceSelectKeyPressed();
	const bool altDown = !disallowForce && input && input->IsForceMoveKeyPressed();
	if (altDown)
	{
		return currentAction;
	}

	CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
	if (!pCell)
	{
		return currentAction;
	}

	const bool ctrlDown = !disallowForce && !shiftDown && (forceFireKeyPressed || (input && input->IsForceFireKeyPressed()));

	bool hostileWall = false;
	if (!ctrlDown && !shiftDown && pCell->OverlayTypeIndex >= 0 && building->Owner)
	{
		if (const OverlayTypeClass* ov = OverlayTypeClass::Array.GetItemOrDefault(pCell->OverlayTypeIndex))
		{
			if (ov->Wall && pCell->WallOwnerIndex >= 0)
			{
				HouseClass* wallHouse = HouseClass::Array.GetItemOrDefault(pCell->WallOwnerIndex);
				if (wallHouse && !building->Owner->IsAlliedWith(wallHouse))
				{
					hostileWall = true;
				}
			}
		}
	}

	if (!ctrlDown && !hostileWall)
	{
		return currentAction;
	}

	if (CanAnyOccupantSkillEngage(building, pCell, true, true))
	{
		return Action::Attack;
	}
	return currentAction;
}
