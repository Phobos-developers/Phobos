#include "SkillStatusInternal.h"

using namespace SkillStatusDetail;

void SkillStatus::SyncOccupantSkillInstances(BuildingClass* building)
{
	if (!building)
	{
		return;
	}
	this->EnsureBusinessInitialized();
	std::vector<std::pair<TechnoClass*, int>> members{};
	members.reserve(static_cast<size_t>(std::max(0, building->Occupants.Count)));
	for (int i = 0; i < building->Occupants.Count; ++i)
	{
		if (InfantryClass* occ = building->Occupants.Items[i])
		{
			members.emplace_back(occ, i);
		}
	}
	this->SyncContainerChannels(SkillChannelSource::Occupant, members);
}

void SkillStatus::SyncPassengerSkillInstances()
{
	if (!this->pTechno)
	{
		return;
	}
	this->EnsureBusinessInitialized();
	std::vector<std::pair<TechnoClass*, int>> members{};
	int index = 0;
	for (FootClass* p = this->pTechno->Passengers.FirstPassenger; p;
		p = abstract_cast<FootClass*>(p->NextObject))
	{
		members.emplace_back(p, index++);
	}
	this->SyncContainerChannels(SkillChannelSource::Passenger, members);
}

// Reconciles container-sourced channels with the real member list: drops channels
// of departed members, refreshes slot hints, and (re)builds any member whose
// configured skill set (elite-aware) differs from the channels it currently owns.
void SkillStatus::SyncContainerChannels(SkillChannelSource source,
	const std::vector<std::pair<TechnoClass*, int>>& members)
{
	std::unordered_map<DWORD, int> liveSlot{};
	liveSlot.reserve(members.size());
	for (const auto& [member, slot] : members)
	{
		if (member && member->UniqueID != 0)
		{
			liveSlot[member->UniqueID] = slot;
		}
	}

	std::unordered_map<DWORD, std::vector<uint64_t>> existing{};
	std::vector<DWORD> staleUnits{};
	auto visit = [&](DWORD unitId, uint64_t skillId, int& slotHint)
	{
		auto found = liveSlot.find(unitId);
		if (found == liveSlot.end())
		{
			if (std::find(staleUnits.begin(), staleUnits.end(), unitId) == staleUnits.end())
			{
				staleUnits.push_back(unitId);
			}
			return;
		}
		slotHint = found->second;
		existing[unitId].push_back(skillId);
	};
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		if (runtime.Source == source && runtime.SourceUnitId != 0)
		{
			visit(runtime.SourceUnitId, skillId, runtime.SlotHint);
		}
		for (SkillRuntimeChannel& extra : runtime.ExtraChannels)
		{
			if (extra.Source == source && extra.SourceUnitId != 0)
			{
				visit(extra.SourceUnitId, skillId, extra.SlotHint);
			}
		}
	}
	for (DWORD staleId : staleUnits)
	{
		this->RemoveSkillInstancesBySourceUnit(staleId);
	}

	const bool occupant = source == SkillChannelSource::Occupant;
	for (const auto& [member, slot] : members)
	{
		if (!member || !member->UniqueID || !member->GetTechnoType())
		{
			continue;
		}
		TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(member->GetTechnoType());
		if (!typeData)
		{
			continue;
		}
		const std::vector<std::string>& eliteList = occupant
			? typeData->OccupyEliteSkills : typeData->PassengerEliteSkills;
		const std::vector<std::string>& baseList = occupant
			? typeData->OccupySkills : typeData->PassengerSkills;
		const std::vector<std::string>& skills =
			(member->Veterancy.IsElite() && !eliteList.empty()) ? eliteList : baseList;

		std::vector<uint64_t> desired{};
		for (const std::string& name : skills)
		{
			if (SkillTypeData* d = SkillTypeRegistry::GetOrRegister(name))
			{
				desired.push_back(d->Id);
			}
		}
		std::vector<uint64_t> have{};
		if (auto it = existing.find(member->UniqueID); it != existing.end())
		{
			have = it->second;
		}
		std::sort(desired.begin(), desired.end());
		std::sort(have.begin(), have.end());
		if (desired == have)
		{
			continue;
		}
		if (!have.empty())
		{
			this->RemoveSkillInstancesBySourceUnit(member->UniqueID);
		}
		for (const std::string& name : skills)
		{
			this->AddSkillInstance(name, source, member->UniqueID, {}, slot);
		}
	}
}

void SkillStatus::SyncContainerMembers(TechnoClass* container)
{
	if (!container)
	{
		return;
	}
	SkillStatus* status = SkillStatus::From(container);
	if (!status)
	{
		return;
	}
	if (BuildingClass* building = abstract_cast<BuildingClass*>(container))
	{
		status->SyncOccupantSkillInstances(building);
	}
	status->SyncPassengerSkillInstances();
	SkillUiBus::PublishContainerMembersChanged(container);
}

// Event-driven (no polling): called when a member's veterancy changes while it is
// carried; re-picks Passenger/Occupy Skills vs *EliteSkills on its container.
void SkillStatus::OnMemberVeterancyChanged(TechnoClass* member)
{
	if (!member)
	{
		return;
	}
	if (TechnoClass* transporter = member->Transporter)
	{
		SkillStatus::SyncContainerMembers(transporter);
		return;
	}
	InfantryClass* infantry = abstract_cast<InfantryClass*>(member);
	if (!infantry || false)
	{
		return;
	}
	// Occupants have no back-pointer to their building; promotions are rare, so a
	// one-off scan here is cheaper than any per-frame bookkeeping.
	for (int b = 0; b < BuildingClass::Array.Count; ++b)
	{
		BuildingClass* building = BuildingClass::Array.GetItem(b);
		if (!building || building->Occupants.Count <= 0)
		{
			continue;
		}
		for (int i = 0; i < building->Occupants.Count; ++i)
		{
			if (building->Occupants.Items[i] == infantry)
			{
				SkillStatus::SyncContainerMembers(building);
				return;
			}
		}
	}
}

// (OnPassengerSkillAttach/Detach removed: ReconcileContainerMembers owns this.)

namespace
{
	bool MemberHasConfiguredContainerSkills(TechnoClass* member, bool isOccupant)
	{
		if (!member || !member->GetTechnoType())
		{
			return false;
		}
		const TechnoTypeExt* td = GetSkillTechnoTypeExt(member->GetTechnoType());
		if (!td)
		{
			return false;
		}
		return isOccupant
			? (!td->OccupySkills.empty() || !td->OccupyEliteSkills.empty())
			: (!td->PassengerSkills.empty() || !td->PassengerEliteSkills.empty());
	}

	void PlayLocalEjectFailFeedback(TechnoClass* container)
	{
		if (!container || !container->IsOwnedByCurrentPlayer || !RulesClass::Instance)
		{
			return;
		}
		if (RulesClass::Instance->ScoldSound >= 0)
		{
			VocClass::PlayGlobal(RulesClass::Instance->ScoldSound, 0x2000, 1.0f);
		}
	}

	struct DetachedCargoSnapshot
	{
		ObjectClass* Prev = nullptr;
		ObjectClass* Next = nullptr;
		bool WasTail = false;
	};

	void ClearEjectedPassengerTransportOrder(TechnoClass* container, FootClass* passenger, bool clearTarget)
	{
		if (!passenger)
		{
			return;
		}
		passenger->SendToEachLink(RadioCommand::NotifyUnlink);
		if (container && container->ContainsLink(passenger))
		{
			container->SendCommand(RadioCommand::NotifyUnlink, passenger);
		}
		SetTechnoFocus(passenger, nullptr);
		passenger->unknown_5A0 = nullptr;
		passenger->SetDestination(nullptr, true);
		passenger->LastDestination = nullptr;
		passenger->unknown_abstract_array_588.Clear();
		passenger->ClearNavigationList();
		if (clearTarget)
		{
			passenger->SetTarget(nullptr);
		}
	}

	bool DetachSpecificPassengerWithSnapshot(PassengersClass& cargo,
		FootClass* target, DetachedCargoSnapshot& outSnap)
	{
		outSnap = {};
		if (!target || !cargo.FirstPassenger)
		{
			return false;
		}
		ObjectClass* prev = nullptr;
		ObjectClass* cur = cargo.FirstPassenger;
		while (cur && cur != target)
		{
			prev = cur;
			cur = cur->NextObject;
		}
		if (cur != target)
		{
			return false;
		}
		outSnap.Prev = prev;
		outSnap.Next = target->NextObject;
		outSnap.WasTail = (target->NextObject == nullptr);
		if (prev)
		{
			prev->NextObject = target->NextObject;
		}
		else
		{
			cargo.FirstPassenger = abstract_cast<FootClass*>(target->NextObject);
		}
		target->NextObject = nullptr;
		if (cargo.NumPassengers > 0)
		{
			--cargo.NumPassengers;
		}
		return true;
	}

	void RestoreDetachedPassengerSnapshot(PassengersClass& cargo,
		FootClass* target, const DetachedCargoSnapshot& snap)
	{
		if (!target)
		{
			return;
		}
		target->Limbo();
		target->NextObject = snap.Next;
		if (snap.Prev)
		{
			snap.Prev->NextObject = target;
		}
		else
		{
			cargo.FirstPassenger = target;
		}
		++cargo.NumPassengers;
	}

	FootClass* FindTailGunnerPassenger(const PassengersClass& cargo)
	{
		ObjectClass* cur = cargo.FirstPassenger;
		FootClass* last = nullptr;
		while (cur)
		{
			if (FootClass* foot = abstract_cast<FootClass*>(cur))
			{
				last = foot;
			}
			cur = cur->NextObject;
		}
		return last;
	}

	void UpdateTransportGunnerAfterEject(TechnoClass* container,
		FootClass* ejected, bool wasTail)
	{
		FootClass* footTransport = abstract_cast<FootClass*>(container);
		TechnoTypeClass* cType = container ? container->GetTechnoType() : nullptr;
		if (!footTransport || !cType || !cType->Gunner)
		{
			return;
		}
		if (container->Passengers.NumPassengers <= 0 || !container->Passengers.FirstPassenger)
		{
			footTransport->RemoveGunner(ejected);
			return;
		}
		if (wasTail)
		{
			footTransport->RemoveGunner(ejected);
			if (FootClass* nextGunner = FindTailGunnerPassenger(container->Passengers))
			{
				footTransport->ReceiveGunner(nextGunner);
			}
		}
	}

	CellStruct OffsetByFacing8(const CellStruct& origin, int facing8)
	{
		static constexpr short kDx[8]{ 0, 1, 1, 1, 0, -1, -1, -1 };
		static constexpr short kDy[8]{ -1, -1, 0, 1, 1, 1, 0, -1 };
		const int f = ((facing8 % 8) + 8) % 8;
		return CellStruct{
			static_cast<short>(origin.X + kDx[f]),
			static_cast<short>(origin.Y + kDy[f]) };
	}
}

void SkillStatus::OnContainerPassengerAttached(TechnoClass* container, FootClass* passenger)
{
	if (!container || !passenger)
	{
		return;
	}
	// Hook fires before the list is mutated: only flag the container; the next
	// OnUpdate reconciles channels against the real passenger chain.
	if (MemberHasConfiguredContainerSkills(passenger, false))
	{
		SkillStatus::MarkContainerMembersDirty(container);
	}
}

void SkillStatus::OnContainerPassengerDetached(TechnoClass* container, FootClass* passenger)
{
	if (!container || !passenger)
	{
		return;
	}
	if (MemberHasConfiguredContainerSkills(passenger, false))
	{
		SkillStatus::MarkContainerMembersDirty(container);
	}
}

void SkillStatus::OnContainerOccupantEntering(BuildingClass* building, InfantryClass* occupant)
{
	if (!building || !occupant || !occupant->Type || !occupant->UniqueID)
	{
		return;
	}
	if (MemberHasConfiguredContainerSkills(occupant, true))
	{
		SkillStatus::MarkContainerMembersDirty(building);
	}
}

void SkillStatus::MarkContainerMembersDirty(TechnoClass* container)
{
	if (SkillStatus* status = SkillStatus::From(container))
	{
		status->MembersDirty = true;
		status->InvalidateWorkCache();
	}
}

// Single mutator for container-sourced channels: rebuild them from the real
// occupant list / passenger chain. Hooks only flag the container as dirty.
void SkillStatus::ReconcileContainerMembers()
{
	this->MembersDirty = false;
	if (!this->pTechno)
	{
		return;
	}
	if (BuildingClass* building = abstract_cast<BuildingClass*>(this->pTechno))
	{
		this->SyncOccupantSkillInstances(building);
	}
	this->SyncPassengerSkillInstances();
}

bool SkillStatus::EjectContainerMember(TechnoClass* container, TechnoClass* member, bool isOccupant)
{
	if (!container || !member || !container->IsAlive || container->InLimbo || !member->IsAlive)
	{
		return false;
	}

	if (isOccupant)
	{
		BuildingClass* building = abstract_cast<BuildingClass*>(container);
		InfantryClass* occupant = abstract_cast<InfantryClass*>(member);
		if (!building || !building->Type || !occupant)
		{
			return false;
		}
		int occIndex = -1;
		for (int i = 0; i < building->Occupants.Count; ++i)
		{
			if (building->Occupants.Items[i] == occupant)
			{
				occIndex = i;
				break;
			}
		}
		if (occIndex < 0)
		{
			return false;
		}

		const CellStruct baseCell = building->GetMapCoords();
		const int width = std::max(1, static_cast<int>(building->Type->GetFoundationWidth()));
		const int height = std::max(1, static_cast<int>(building->Type->GetFoundationHeight(false)));
		CellClass* exitCell = nullptr;
		auto tryPerimeterCell = [&](short x, short y) -> bool
		{
			CellClass* candidate = MapClass::Instance.TryGetCellAt(CellStruct{ x, y });
			if (!candidate)
			{
				return false;
			}
			if (occupant->IsCellOccupied(candidate, FacingType::None, -1, nullptr, true) == Move::OK)
			{
				exitCell = candidate;
				return true;
			}
			return false;
		};

		// Exact perimeter walk matching retail BuildingClass::EvacuateOccupants (0x457DE0)
		for (int y = baseCell.Y + height; y >= baseCell.Y && !exitCell; --y)
		{
			tryPerimeterCell(static_cast<short>(baseCell.X + width), static_cast<short>(y));
		}
		for (int x = baseCell.X + width - 1; x >= baseCell.X && !exitCell; --x)
		{
			tryPerimeterCell(static_cast<short>(x), static_cast<short>(baseCell.Y + height));
		}
		for (int x = baseCell.X - 1; x < baseCell.X + width && !exitCell; ++x)
		{
			tryPerimeterCell(static_cast<short>(x), static_cast<short>(baseCell.Y - 1));
		}
		for (int y = baseCell.Y - 1; y < baseCell.Y + height && !exitCell; ++y)
		{
			tryPerimeterCell(static_cast<short>(baseCell.X - 1), static_cast<short>(y));
		}

		if (!exitCell)
		{
			PlayLocalEjectFailFeedback(building);
			return false;
		}

		const CoordStruct spawnSpot = MapClass::PickInfantrySublocation(
			exitCell->GetCoordsWithBridge(), false);
		++Unsorted::ScenarioInit;
		const bool unlimboed = occupant->Unlimbo(spawnSpot, DirType::North);
		--Unsorted::ScenarioInit;
		if (!unlimboed)
		{
			occupant->Limbo();
			PlayLocalEjectFailFeedback(building);
			return false;
		}

		building->Occupants.RemoveItem(occIndex);
		if (occIndex < building->FiringOccupantIndex)
		{
			--building->FiringOccupantIndex;
		}
		if (building->FiringOccupantIndex >= building->Occupants.Count
			|| building->FiringOccupantIndex < 0)
		{
			building->FiringOccupantIndex = 0;
		}
		if (occupant->Owner && occupant->Owner->IsControlledByHuman())
		{
			occupant->ShouldGarrisonStructure = false;
			occupant->ShouldEnterOccupiable = false;
		}
		occupant->SetTarget(nullptr);
		occupant->Scatter(building->GetCenterCoords(), true, true);

		if (SkillStatus* bldStatus = SkillStatus::From(building))
		{
			bldStatus->SyncOccupantSkillInstances(building);
		}
		// Retail garrison state / civilian abandon check (0x458200) & cell threat update (0x70F6E0)
		if (CellClass* bldCell = building->GetCell())
		{
			building->UpdateThreatInCell(bldCell);
		}
		reinterpret_cast<void(__thiscall*)(BuildingClass*)>(0x458200)(building);
		building->Mark(MarkType::Change);
		SkillUiBus::PublishContainerMembersChanged(building);
		return true;
	}

	// PassengersClass ejection (ground/naval stationary or moving, or airborne paradrop)
	FootClass* passenger = abstract_cast<FootClass*>(member);
	if (!passenger)
	{
		return false;
	}
	DetachedCargoSnapshot snapshot{};
	if (!DetachSpecificPassengerWithSnapshot(container->Passengers, passenger, snapshot))
	{
		return false;
	}

	TechnoTypeClass* containerType = container->GetTechnoType();
	const bool isAirborne = container->IsInAir() || container->GetHeight() > 0;
	if (isAirborne)
	{
		const CoordStruct dropCoord = container->GetCoords();
		if (!passenger->SpawnParachuted(dropCoord))
		{
			RestoreDetachedPassengerSnapshot(container->Passengers, passenger, snapshot);
			PlayLocalEjectFailFeedback(container);
			return false;
		}

		if (containerType && containerType->OpenTopped)
		{
			container->ExitedOpenTopped(passenger);
		}
		passenger->Transporter = nullptr;
		UpdateTransportGunnerAfterEject(container, passenger, snapshot.WasTail);
		if (containerType && containerType->LeaveTransportSound >= 0)
		{
			VocClass::PlayIndexAtPos(containerType->LeaveTransportSound, dropCoord);
		}
		ClearEjectedPassengerTransportOrder(container, passenger, true);
		passenger->ForceMission(Mission::Guard);
		passenger->QueueMission(Mission::Guard, false);
		SkillStatus::SyncContainerMembers(container);
		SkillUiBus::PublishContainerMembersChanged(container);
		return true;
	}

	// Ground / naval ejection (works both stationary and while moving)
	const CellStruct centerCell = container->GetMapCoords();
	const int containerLevel = container->GetCellLevel();
	const int rearFacing8 = ((static_cast<int>(container->PrimaryFacing.Current().Raw) >> 13) + 4) & 7;
	CellClass* chosenNearCell = nullptr;
	CellClass* chosenMoveCell = nullptr;
	int chosenFacing8 = rearFacing8;

	for (int pass = 0; pass < 2 && !chosenNearCell; ++pass)
	{
		const bool preferFar = (pass == 0);
		for (int attempt = 0; attempt < 8; ++attempt)
		{
			const int facing8 = (rearFacing8 + attempt) & 7;
			const CellStruct nearCoords = OffsetByFacing8(centerCell, facing8);
			const CellStruct farCoords = OffsetByFacing8(nearCoords, facing8);
			CellClass* nearCell = MapClass::Instance.TryGetCellAt(nearCoords);
			if (!nearCell || nearCell->ContainsBridge())
			{
				continue;
			}
			const bool nearOk = passenger->IsCellOccupied(
				nearCell, static_cast<FacingType>(facing8), containerLevel, nullptr, true) == Move::OK;
			if (!nearOk)
			{
				continue;
			}
			CellClass* farCell = MapClass::Instance.TryGetCellAt(farCoords);
			const bool farOk = farCell
				&& passenger->IsCellOccupied(farCell, static_cast<FacingType>(facing8), containerLevel, nullptr, true) == Move::OK;
			if (preferFar && !farOk)
			{
				continue;
			}
			chosenNearCell = nearCell;
			chosenMoveCell = (preferFar && farCell) ? farCell : nearCell;
			chosenFacing8 = facing8;
			break;
		}
	}

	if (!chosenNearCell)
	{
		RestoreDetachedPassengerSnapshot(container->Passengers, passenger, snapshot);
		PlayLocalEjectFailFeedback(container);
		return false;
	}

	CoordStruct spawnPos = chosenNearCell->GetCoordsWithBridge();
	if (passenger->WhatAmI() == AbstractType::Infantry)
	{
		spawnPos = MapClass::PickInfantrySublocation(spawnPos, false);
	}
	const DirType exitDir = static_cast<DirType>((chosenFacing8 * 32) & 0xFF);
	++Unsorted::ScenarioInit;
	const bool placed = passenger->Unlimbo(spawnPos, exitDir);
	--Unsorted::ScenarioInit;
	if (!placed)
	{
		RestoreDetachedPassengerSnapshot(container->Passengers, passenger, snapshot);
		PlayLocalEjectFailFeedback(container);
		return false;
	}

	if (BuildingClass* absorbBld = abstract_cast<BuildingClass*>(container))
	{
		if (absorbBld->Type && absorbBld->Type->InfantryAbsorb)
		{
			if (InfantryClass* inf = abstract_cast<InfantryClass*>(passenger))
			{
				if (RulesClass::Instance && RulesClass::Instance->LeaveBioReactorSound >= 0)
				{
					VocClass::PlayIndexAtPos(
						RulesClass::Instance->LeaveBioReactorSound, absorbBld->GetCenterCoords());
				}
				if (inf->Owner && inf->Owner->IsControlledByHuman())
				{
					inf->ShouldEnterAbsorber = false;
				}
				inf->Absorbed = false;
			}
			if (absorbBld->Owner)
			{
				absorbBld->Owner->RecheckPower = true;
			}
		}
	}

	const bool clearEnemyOpenTopTarget = containerType
		&& containerType->OpenTopped
		&& container->Owner != passenger->Owner;
	if (containerType && containerType->OpenTopped)
	{
		container->ExitedOpenTopped(passenger);
	}
	passenger->Transporter = nullptr;
	UpdateTransportGunnerAfterEject(container, passenger, snapshot.WasTail);
	if (containerType && containerType->LeaveTransportSound >= 0)
	{
		VocClass::PlayIndexAtPos(containerType->LeaveTransportSound, container->GetCoords());
	}
	ClearEjectedPassengerTransportOrder(container, passenger, clearEnemyOpenTopTarget);
	passenger->ForceMission(Mission::Move);
	passenger->QueueMission(Mission::Move, false);
	passenger->SetDestination(chosenMoveCell ? chosenMoveCell : chosenNearCell, true);
	SkillStatus::SyncContainerMembers(container);
	SkillUiBus::PublishContainerMembersChanged(container);
	return true;
}
