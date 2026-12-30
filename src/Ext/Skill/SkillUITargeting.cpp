#include "SkillUIInternal.h"

using namespace SkillUIDetail;

static void RetargetPendingCaster(SkillStatus* status, const SkillTypeData* data,
	uint8_t kind, const CellStruct& cell, TargetClass target)
{
	if (!status || !data)
	{
		return;
	}
	if (IsProductionSkill(data))
	{
		SkillCommandEvent::Raise(status->pTechno, data->Id,
			SkillCommandEvent::Command::PlaceProduction, cell);
		return;
	}
	SkillCastEvent::Raise(status->pTechno, data->Id,
		static_cast<SkillCastEvent::TargetKind>(kind), cell, target.As_Object());
}
static uint64_t MakeClientReservationKey(DWORD unitId, uint64_t skillId)
{
	return (static_cast<uint64_t>(unitId) * 11400714819323198485ULL) ^ skillId;
}

int SkillUIManager::ClientReservedCasterCount(DWORD unitId, uint64_t skillId) const
{
	if (!unitId || !skillId || this->ClientReservations.empty())
	{
		return 0;
	}
	const uint64_t key = MakeClientReservationKey(unitId, skillId);
	auto it = this->ClientReservations.find(key);
	if (it == this->ClientReservations.end())
	{
		return 0;
	}
	const int frame = static_cast<int>(Unsorted::CurrentFrame);
	if (frame < it->second.Frame || frame - it->second.Frame > 12)
	{
		this->ClientReservations.erase(it);
		return 0;
	}
	return it->second.Count;
}

void SkillUIManager::ReserveClientCaster(const TechnoClass* unit, uint64_t skillId)
{
	if (!unit || !unit->UniqueID || !skillId)
	{
		return;
	}
	const int frame = static_cast<int>(Unsorted::CurrentFrame);
	const uint64_t key = MakeClientReservationKey(unit->UniqueID, skillId);
	auto& entry = this->ClientReservations[key];
	if (frame < entry.Frame || frame - entry.Frame > 12)
	{
		entry.Count = 0;
	}
	entry.Frame = frame;
	++entry.Count;
}

void SkillUIManager::ClearClientCasterReservation(DWORD unitId, uint64_t skillId)
{
	if (!unitId || this->ClientReservations.empty())
	{
		return;
	}
	if (skillId != 0)
	{
		this->ClientReservations.erase(MakeClientReservationKey(unitId, skillId));
	}
}

void SkillUIManager::ClearAllClientCasterReservations()
{
	this->ClientReservations.clear();
}

namespace SkillUIDetail
{
bool IsEligibleCaster(SkillStatus* status, uint64_t skillId, bool placement)
{
	if (!status || !status->HasSkill(skillId) || !status->pTechno)
	{
		return false;
	}
	const int reserved = SkillUIManager::Instance.ClientReservedCasterCount(
		status->pTechno->UniqueID, skillId);
	if (placement)
	{
		const int ready = status->GetProductionReadyCount(skillId);
		return ready > reserved
			&& !status->IsProductionPendingPlace(skillId)
			&& status->CanExecuteReadyNext(skillId)
			&& !status->HasPendingCast();
	}
	if (reserved > 0)
	{
		const int readyNextCount = status->GetReadyNextCount(skillId);
		if (readyNextCount <= 0 || reserved >= readyNextCount)
		{
			return false;
		}
	}
	const bool canCast = status->CanCast(skillId);
	const bool readyNext = status->GetReadyNextCount(skillId) > reserved
		&& status->CanExecuteReadyNext(skillId);
	if (!canCast && !readyNext)
	{
		return false;
	}
	if (canCast && status->IsReadyNextBlocked(skillId))
	{
		return false;
	}
	return !status->HasPendingCast();
}

TechnoClass* PickNearestCaster(const std::vector<TechnoClass*>& units,
	const CellStruct& cell)
{
	const CoordStruct target = CellClass::Cell2Coord(cell);
	TechnoClass* nearest = nullptr;
	long long nearestDistance = 0;
	for (TechnoClass* unit : units)
	{
		if (!unit)
		{
			continue;
		}
		const CoordStruct pos = unit->GetCoords();
		const long long dx = static_cast<long long>(pos.X) - target.X;
		const long long dy = static_cast<long long>(pos.Y) - target.Y;
		const long long distance = dx * dx + dy * dy;
		if (!nearest || distance < nearestDistance)
		{
			nearest = unit;
			nearestDistance = distance;
		}
	}
	return nearest;
}

std::vector<TechnoClass*> ResolveUnitKeys(const std::vector<UnitKey>& keys)
{
	std::vector<TechnoClass*> units{};
	units.reserve(keys.size());
	for (const UnitKey& key : keys)
	{
		if (TechnoClass* unit = key.Resolve())
		{
			units.push_back(unit);
		}
	}
	return units;
}

std::vector<UnitKey> MakeUnitKeys(const std::vector<TechnoClass*>& units)
{
	std::vector<UnitKey> keys{};
	keys.reserve(units.size());
	for (TechnoClass* unit : units)
	{
		if (unit)
		{
			keys.push_back(UnitKey(unit));
		}
	}
	return keys;
}

bool RetargetPendingCasters(const SkillTypeData* data,
	const std::vector<TechnoClass*>& pool, uint8_t kind,
	const CellStruct& cell, TargetClass target)
{
	if (!data || pool.empty())
	{
		return false;
	}
	std::vector<SkillStatus*> pending{};
	for (TechnoClass* unit : pool)
	{
		SkillStatus* status = SkillStatus::From(unit);
		if (status && status->HasPendingCast())
		{
			pending.push_back(status);
		}
	}
	if (pending.empty())
	{
		return false;
	}
	int retargeted = 0;
	if (data->SelectCaster == SkillSelectCaster::All)
	{
		for (SkillStatus* status : pending)
		{
			RetargetPendingCaster(status, data, kind, cell, target);
			++retargeted;
		}
	}
	else
	{
		RetargetPendingCaster(pending.front(), data, kind, cell, target);
		retargeted = 1;
	}

	return retargeted > 0;
}

bool RetargetPendingCasters(const SkillTypeData* data,
	const std::vector<UnitKey>& pool, uint8_t kind,
	const CellStruct& cell, TargetClass target)
{
	return RetargetPendingCasters(data, ResolveUnitKeys(pool), kind, cell, target);
}

TechnoClass* ChooseCasterFromPool(const SkillTypeData* skill,
	const std::vector<TechnoClass*>& pool, const CellStruct& cell, TechnoClass* exclude,
	bool placement)
{
	std::vector<TechnoClass*> candidates{};
	for (TechnoClass* unit : pool)
	{
		if (!unit)
		{
			continue;
		}
		SkillStatus* status = SkillStatus::From(unit);
		if (!status)
		{
			continue;
		}
		if (IsEligibleCaster(status, skill->Id, placement))
		{
			candidates.push_back(unit);
		}
	}
	if (candidates.empty())
	{
		return nullptr;
	}
	if (exclude && candidates.size() > 1)
	{
		candidates.erase(std::remove(candidates.begin(), candidates.end(), exclude), candidates.end());
	}
	if (candidates.empty())
	{
		return nullptr;
	}
	if (skill->SelectCaster == SkillSelectCaster::Nearest)
	{
		return PickNearestCaster(candidates, cell);
	}

	// SelectCaster::All callers that need every caster iterate the pool; this
	// single-pick helper must be deterministic and must not consume a process RNG.
	return candidates.front();
}

TechnoClass* ChooseCasterFromPool(const SkillTypeData* skill,
	const std::vector<UnitKey>& pool, const CellStruct& cell, TechnoClass* exclude,
	bool placement)
{
	return ChooseCasterFromPool(skill, ResolveUnitKeys(pool), cell, exclude, placement);
}

TechnoClass* ChooseQueuedCaster(const SkillTypeData* skill,
	const std::vector<TechnoClass*>& pool, const CellStruct& cell)
{
	std::vector<TechnoClass*> candidates{};
	int bestLoad = INT_MAX;
	for (TechnoClass* unit : pool)
	{
		SkillStatus* status = SkillStatus::From(unit);
		if (!status || !status->CanEnqueueCast(skill))
		{
			continue;
		}
		const int load = status->GetQueuedCastCount(skill->Id);
		if (load < bestLoad)
		{
			bestLoad = load;
			candidates.clear();
		}
		if (load == bestLoad)
		{
			candidates.push_back(unit);
		}
	}
	return candidates.empty() ? nullptr : PickNearestCaster(candidates, cell);
}

TechnoClass* ChooseQueuedCaster(const SkillTypeData* skill,
	const std::vector<UnitKey>& pool, const CellStruct& cell)
{
	return ChooseQueuedCaster(skill, ResolveUnitKeys(pool), cell);
}

void FilterCasterUnits(const SkillTypeData* skill,
	std::vector<TechnoClass*>& units, const CellStruct& cell)
{
	if (!skill)
	{
		return;
	}
	const bool placementSkill = IsProductionSkill(skill)
		&& skill->ProductionMode == SkillProductionMode::Building;
	units.erase(std::remove_if(units.begin(), units.end(),
		[&](TechnoClass* unit)
		{
			SkillStatus* status = SkillStatus::From(unit);
			if (!status)
			{
				return true;
			}
			if (placementSkill)
			{
				return !IsEligibleCaster(status, skill->Id, true);
			}
			return !status->IsCellAllowed(skill->Id, cell);
		}), units.end());
	if (skill->SelectCaster != SkillSelectCaster::Nearest || units.size() < 2)
	{
		return;
	}
	TechnoClass* chosen = ChooseCasterFromPool(skill, units, cell, nullptr, placementSkill);
	units.clear();
	if (chosen)
	{
		units.push_back(chosen);
	}
}

void FilterCasterUnits(const SkillTypeData* skill,
	std::vector<UnitKey>& units, const CellStruct& cell)
{
	std::vector<TechnoClass*> raw = ResolveUnitKeys(units);
	FilterCasterUnits(skill, raw, cell);
	units = MakeUnitKeys(raw);
}

}

void SkillUIManager::ResetTargetingState()
{
	this->Targeting = false;
	this->TargetingRepeat = false;
	this->PlacementMode = false;
	this->PlacementSkill = 0;
	this->TargetingSkill = 0;
	this->TargetingKind = 0;
	this->RepeatRemaining = 0;
	this->TargetingPool.clear();
	this->TargetingSingle = false;
	this->TargetingWaitRelease = true;
	this->SuppressNextClick = false;
	this->SuppressNextRightRelease = false;
	this->TargetClickCell = {};
	this->TargetClickObject = TargetClass();
	this->TargetClickCellValid = false;
}

void SkillUIManager::RefreshTargetingCounters()
{
	if (this->TargetingPool.empty())
	{
		this->TargetingSingle = false;
		this->RepeatRemaining = 0;
		return;
	}
	this->TargetingSingle = this->TargetingSingle || this->TargetingPool.size() == 1;
	this->RepeatRemaining = 0;
	const SkillTypeData* data = SkillTypeRegistry::Get(this->TargetingSkill);
	if (!data || data->SpawnType.empty())
	{
		return;
	}
	for (TechnoClass* unit : ResolveUnitKeys(this->TargetingPool))
	{
		SkillStatus* status = SkillStatus::From(unit);
		if (status)
		{
			this->RepeatRemaining += status->GetReadyNextCount(this->TargetingSkill);
		}
	}
}

void SkillUIManager::ProcessHotkeys()
{
	if (!this->Input.KeyboardAllowed)
	{
		return;
	}

	if (SidebarClass* sidebar = &SidebarClass::Instance)
	{
		int activeTab = sidebar->ActiveTabIndex;
		for (int tab = 0; tab < 4; ++tab)
		{
			if (!this->Input.TabPressed[tab])
			{
				continue;
			}

			if (OriginalSidebar::TabOverrideActive(tab) && sidebar->ActiveTabIndex != tab)
			{
				reinterpret_cast<void(__thiscall*)(SidebarClass*, int)>(0x6A7590)(sidebar, tab);
				OriginalSidebar::RefreshLayout();
				activeTab = sidebar->ActiveTabIndex;
			}

			if (this->Targeting || this->PlacementMode)
			{
				continue;
			}

			// 1. Check buttons overriding this original Sidebar tab directly.
			if (OriginalSidebar::TabOverrideActive(tab))
			{
				for (const OriginalSidebar::Slot& slot : OriginalSidebar::GetTabs()[tab].Slots)
				{
					SkillButton* button = slot.Button;
					if (!button || !button->Button || button->UiHidden)
					{
						continue;
					}
					SkillPanel* panel = this->FindPanelById(slot.PanelId);
					if (!panel)
					{
						continue;
					}
					const ButtonRuntime* runtime = this->FindButtonRuntime(
						panel->Group, button->Button);
					if (runtime && runtime->Aggregate.TotalReady > 0)
					{
						this->Input.LastActiveSidebarTab = activeTab;
						this->OnButtonClick(button);
						return;
					}
				}
			}

			// 2. Check on-screen panels explicitly mapped to this original tab.
			for (uint64_t panelId : this->ActivePanels)
			{
				SkillPanel* panel = this->FindPanelById(panelId);
				if (!panel || panel->Presentation == SkillPanelPresentation::Sidebar)
				{
					continue;
				}
				for (SkillButton* button : panel->Buttons)
				{
					if (!button || !button->Button || button->UiHidden)
					{
						continue;
					}
					if (ResolveExplicitOrOverrideTab(*panel, button->Button) != tab)
					{
						continue;
					}
					const ButtonRuntime* runtime = this->FindButtonRuntime(
						panel->Group, button->Button);
					if (runtime && runtime->Aggregate.TotalReady > 0)
					{
						this->Input.LastActiveSidebarTab = activeTab;
						this->OnButtonClick(button);
						return;
					}
				}
			}

			// 3. Fallback for unmapped global on-screen panels when pressing the active tab key again.
			if (activeTab == tab && this->Input.LastActiveSidebarTab == tab)
			{
				for (uint64_t panelId : this->ActivePanels)
				{
					SkillPanel* panel = this->FindPanelById(panelId);
					if (!panel || !panel->Global || !panel->Bar
						|| panel->Presentation == SkillPanelPresentation::Sidebar)
					{
						continue;
					}
					for (SkillButton* button : panel->Buttons)
					{
						if (!button || !button->Button || !button->LayoutVisible
							|| button->UiHidden
							|| ResolveExplicitOrOverrideTab(*panel, button->Button) >= 0)
						{
							continue;
						}
						const ButtonRuntime* runtime = this->FindButtonRuntime(
							panel->Group, button->Button);
						if (runtime && runtime->Aggregate.TotalReady > 0)
						{
							this->Input.LastActiveSidebarTab = activeTab;
							this->OnButtonClick(button);
							return;
						}
					}
				}
			}
		}
		this->Input.LastActiveSidebarTab = activeTab;
	}

	for (uint64_t panelId : this->ActivePanels)
	{
		SkillPanel* panel = this->FindPanelById(panelId);
		if (!panel || (!panel->Global && !this->Visible))
		{
			continue;
		}
		for (SkillButton* button : panel->Buttons)
		{
			if (!button || !button->Button || button->UiHidden)
			{
				continue;
			}
			const int vk = button->Button->HotkeyVK;
			if (this->Input.ConsumeKeyPressed(vk))
			{
				this->OnButtonClick(button);
				return;
			}
		}
	}
}

void SkillUIManager::OnButtonClick(SkillButton* button)
{

	if (!button || !button->Button)
	{
		return;
	}
	std::vector<TechnoClass*> buttonUnits = this->ButtonUnits(button);
	const bool castButton = button->Button->Action == CommandAction::CastSkill;
	if (castButton)
	{
		buttonUnits.erase(
			std::remove_if(buttonUnits.begin(), buttonUnits.end(),
				[](TechnoClass* unit) { return !IsPanelUnit(unit); }),
			buttonUnits.end());
	}
	if (castButton && buttonUnits.empty())
	{
		return;
	}

	if (this->Targeting)
	{
		this->CancelTargeting();
	}

	switch (button->Button->Action)
	{
	case CommandAction::OpenSet:
		this->OpenSet(button->Button->CommandSet, this->ButtonScope(button));
		return;

	case CommandAction::Back:
		this->Back();
		return;

	case CommandAction::Cancel:
	{
		const std::vector<TechnoClass*> scope = this->ButtonScope(button);
		this->Cancel(&scope);
	}
		return;

	case CommandAction::EjectPassenger:
	{
		TechnoClass* container = button->ContainerKey.Resolve();
		TechnoClass* member = button->MemberKey.Resolve();
		if (container && member
			&& container->IsAlive && !container->InLimbo
			&& container->IsOwnedByCurrentPlayer)
		{
			SkillCommandEvent::RaiseEjectContainerMember(
				container, member, button->MemberIsOccupant);
		}
	}
		return;

	case CommandAction::CastSkill:
		break;

	default:
		return;
	}

	if (button->Button->SkillId == 0)
	{
		return;
	}

	const SkillTypeData* skill = SkillTypeRegistry::Get(button->Button->SkillId);
	if (skill && IsProductionSkill(skill))
	{
		const std::vector<TechnoClass*>& prodUnits = buttonUnits;
		std::vector<SkillStatus*> statuses{};
		for (TechnoClass* unit : prodUnits)
		{
			if (!unit)
			{
				continue;
			}
			SkillStatus* status = SkillStatus::From(unit);
			if (status && status->HasSkill(button->Button->SkillId))
			{
				statuses.push_back(status);
			}
		}
		if (statuses.empty())
		{
			return;
		}

		// Left click on a held production resumes every held caster.
		std::vector<TechnoClass*> resumedCasters{};
		for (SkillStatus* status : statuses)
		{
			if (status->IsProductionHeld(button->Button->SkillId))
			{

				resumedCasters.push_back(status->pTechno);
			}
		}
		if (!resumedCasters.empty())
		{
			SkillCommandEvent::EnqueueBatch(resumedCasters, button->Button->SkillId,
				SkillCommandEvent::Command::ProductionResume);
			return;
		}

// Ready has priority: placement never adds a new order.
		for (SkillStatus* status : statuses)
		{
			if (status->GetProductionReadyCount(button->Button->SkillId) <= 0
				|| status->HasPendingCast())
			{
				continue;
			}
			const uint64_t nextSkill = status->TakeReadyNextSkill(button->Button->SkillId);
			if (skill->ProductionMode == SkillProductionMode::Building)
			{
				SkillCommandEvent::Raise(status->pTechno, button->Button->SkillId,
					SkillCommandEvent::Command::ProductionReadySelect);
				const std::vector<TechnoClass*> scope = this->ButtonScope(button);
				this->BeginPlacement(button->Button->SkillId, nullptr, &scope);
				return;
			}
			if (nextSkill)
			{
				const SkillTypeData* next = SkillTypeRegistry::Get(nextSkill);
				if (next)
				{
					std::vector<TechnoClass*> readyOwners{};
					for (SkillStatus* candidate : statuses)
					{
						if (candidate && candidate->pTechno
							&& candidate->GetProductionReadyCount(button->Button->SkillId) > 0
							&& !candidate->HasPendingCast())
						{
							readyOwners.push_back(candidate->pTechno);
						}
					}
					if (!readyOwners.empty())
					{
						SkillCommandEvent::EnqueueBatch(readyOwners, button->Button->SkillId,
							SkillCommandEvent::Command::ProductionReadySelect);
					}
					this->BeginTargeting(nextSkill, next->AllowGround ? 3 : 2, true,
						&prodUnits);
					return;
				}
			}
			SkillCommandEvent::Raise(status->pTechno, button->Button->SkillId,
				SkillCommandEvent::Command::ProductionReadySelect);
			this->BeginPlacement(button->Button->SkillId);
			return;
		}

		const bool shiftHeld = this->Input.IsShiftHeld();
		const int orderCount = shiftHeld ? 5 : 1;
		if (skill->SelectCaster == SkillSelectCaster::Nearest)
		{
			SkillStatus* leastBusy = nullptr;
			int leastTime = INT_MAX;
			for (SkillStatus* status : statuses)
			{
				if (!status || !status->pTechno
					|| !status->CanCast(button->Button->SkillId)
					|| status->HasPausedProduction(skill->QueueName))
				{
					continue;
				}
				const int remaining = status->GetProductionQueueRemainingTime(
					skill->QueueName);
				if (!leastBusy || remaining < leastTime)
				{
					leastBusy = status;
					leastTime = remaining;
				}
			}
			if (leastBusy)
			{
				for (int i = 0; i < orderCount; ++i)
				{
					SkillCommandEvent::Raise(leastBusy->pTechno,
						button->Button->SkillId,
						SkillCommandEvent::Command::ProductionAdd);
				}
			}
		}
		else
		{
			std::vector<TechnoClass*> addCasters{};
			for (SkillStatus* status : statuses)
			{
				if (status && status->CanCast(button->Button->SkillId)
					&& !status->HasPausedProduction(skill->QueueName))
				{
					addCasters.push_back(status->pTechno);
				}
			}
			for (int i = 0; i < orderCount; ++i)
			{
				SkillCommandEvent::EnqueueBatch(addCasters, button->Button->SkillId,
					SkillCommandEvent::Command::ProductionAdd);
			}
		}
		return;
	}
	if (skill && skill->Type != SkillType::Self)
	{
		this->BeginTargeting(button->Button->SkillId,
			skill->AllowGround ? 3 : 2, false, &buttonUnits);
		return;
	}

	const std::vector<TechnoClass*>& castUnits = buttonUnits;
	std::vector<TechnoClass*> selfCasters{};
	for (TechnoClass* unit : castUnits)
	{
		if (!unit)
		{
			continue;
		}

		SkillStatus* status = SkillStatus::From(unit);
		const bool eligible = skill && skill->Queueable
			? (status && status->CanEnqueueCast(skill))
			: IsEligibleCaster(status, button->Button->SkillId);
		if (!eligible)
		{
			continue;
		}

		selfCasters.push_back(unit);
	}
	const bool queueable = skill && skill->Queueable;
	if (queueable && skill->SelectCaster == SkillSelectCaster::Nearest && selfCasters.size() > 1)
	{
		TechnoClass* chosen = ChooseQueuedCaster(skill, selfCasters,
			CellClass::Coord2Cell(selfCasters.front()->GetCoords()));
		selfCasters.clear();
		if (chosen)
		{
			selfCasters.push_back(chosen);
		}
	}
	SkillCastEvent::EnqueueBatch(selfCasters, button->Button->SkillId,
		SkillCastEvent::TargetKind::Self, CellStruct{}, nullptr, queueable);
}

void SkillUIManager::OnButtonRightClick(SkillButton* button)
{

	if (!button || !button->Button || button->Button->Action != CommandAction::CastSkill)
	{
		return;
	}
	const std::vector<TechnoClass*> buttonUnits = this->ButtonUnits(button);
	if (buttonUnits.empty())
	{
		return;
	}
	std::vector<TechnoClass*> ownerUnits{};
	ownerUnits.reserve(buttonUnits.size());
	for (TechnoClass* unit : buttonUnits)
	{
		if (IsPanelUnit(unit))
		{
			ownerUnits.push_back(unit);
		}
	}
	if (ownerUnits.empty())
	{
		return;
	}
	const SkillTypeData* skill = SkillTypeRegistry::Get(button->Button->SkillId);
	if (skill && IsProductionSkill(skill))
	{
		std::vector<SkillStatus*> statuses{};
		auto collect = [&](TechnoClass* unit)
		{
			if (!unit)
			{
				return;
			}
			SkillStatus* status = SkillStatus::From(unit);
			if (status && status->HasSkill(button->Button->SkillId))
			{
				statuses.push_back(status);
			}
		};

		for (TechnoClass* unit : ownerUnits)
		{
			collect(unit);
		}

		if (statuses.empty())
		{
			return;
		}

		bool hasActive = false;
		bool hasExecuting = false;
		bool hasHold = false;
		bool hasReady = false;
		int holdCount = 0;
		for (SkillStatus* status : statuses)
		{
			const bool activeFlag = status->IsProductionActive(button->Button->SkillId);

			if (status->IsProductionHeld(button->Button->SkillId))
			{
				hasHold = true;
				++holdCount;
			}
			if (status->GetProductionReadyCount(button->Button->SkillId) > 0)
			{
				hasReady = true;
			}
			if (activeFlag || status->IsProductionNoFunds(button->Button->SkillId))
			{
				hasActive = true;
				hasExecuting = true;
			}
		}


		if (hasExecuting)
		{
			std::vector<TechnoClass*> suspendCasters{};
			for (SkillStatus* status : statuses)
			{
				if (status->IsProductionActive(button->Button->SkillId)
					|| status->IsProductionNoFunds(button->Button->SkillId))
				{
					suspendCasters.push_back(status->pTechno);
				}
			}
			SkillCommandEvent::EnqueueBatch(suspendCasters, button->Button->SkillId,
				SkillCommandEvent::Command::ProductionSuspend);

			return;
		}

		if (hasActive && !hasHold)
		{

			return;
		}
		for (SkillStatus* status : statuses)
		{
			if (status->GetProductionOrderCount(button->Button->SkillId) > 0)
			{

				SkillCommandEvent::Raise(status->pTechno, button->Button->SkillId,
					SkillCommandEvent::Command::ProductionCancelQueue);
				return;
			}
		}
		if (hasHold)
		{
			for (SkillStatus* status : statuses)
			{
				if (status->IsProductionHeld(button->Button->SkillId))
				{

					SkillCommandEvent::Raise(status->pTechno, button->Button->SkillId,
						SkillCommandEvent::Command::ProductionCancelOrder);
					return;
				}
			}
		}
		if (hasReady)
		{
			for (SkillStatus* status : statuses)
			{
				if (status->GetProductionReadyCount(button->Button->SkillId) > 0)
				{

					SkillCommandEvent::Raise(status->pTechno, button->Button->SkillId,
						SkillCommandEvent::Command::ProductionCancelReady);
					return;
				}
			}
		}

		return;
	}

	if (!skill || !skill->AutoCast)
	{
		return;
	}

	std::vector<SkillStatus*> statuses{};
	std::vector<TechnoClass*> autoCasters{};
	bool anyEnabled = false;
	auto collect = [&](TechnoClass* unit)
	{
		if (!unit)
		{
			return;
		}

		if (SkillStatus* status = SkillStatus::From(unit))
		{
			if (status->HasSkill(button->Button->SkillId))
			{
				statuses.push_back(status);
				autoCasters.push_back(status->pTechno);
				anyEnabled = anyEnabled || status->IsAutoCastEnabled(button->Button->SkillId);
			}
		}
	};

	for (TechnoClass* unit : ownerUnits)
	{
		collect(unit);
	}

	if (statuses.empty())
	{
		return;
	}

	const bool desired = !anyEnabled;
	SkillCommandEvent::EnqueueBatch(autoCasters, button->Button->SkillId,
		SkillCommandEvent::Command::AutoCastToggle, CellStruct{}, desired);
}
void SkillUIManager::OpenSet(const std::string& id,
	const std::vector<TechnoClass*>& scope)
{
	CommandSetData* next = CommandSetRegistry::GetOrRegister(id);
	if (!next || next->IsGlobal)
	{
		return;
	}
	const bool alreadyOpen = std::any_of(
		this->ActiveOverrides.begin(), this->ActiveOverrides.end(),
		[&](const SkillSetOverride& entry) { return entry.Id == id; });
	if (!alreadyOpen)
	{
		this->ActiveOverrides.push_back({ id, MakeUnitKeys(scope) });
	}

	std::vector<TechnoClass*> units = this->PanelUnitsForScope(scope);
	const std::set<std::string> groups{ NormalizeGroupId(next->Group) };
	this->RebuildGroupsForUnits(units, false, &groups);
	this->Invalidate(SkillInvalidateReason::LocalGroups);
}

void SkillUIManager::Cancel(const std::vector<TechnoClass*>* scope)
{
	this->CancelPendingForUnits(scope);
	std::set<std::string> groups{};
	for (const SkillSetOverride& entry : this->ActiveOverrides)
	{
		if (CommandSetData* set = CommandSetRegistry::GetOrRegister(entry.Id))
		{
			groups.insert(NormalizeGroupId(set->Group));
		}
	}
	this->ActiveOverrides.clear();
	if (!groups.empty())
	{
		std::vector<TechnoClass*> scopeUnits = scope
			? *scope : ResolveUnitKeys(this->SelectedUnits);
		std::vector<TechnoClass*> units = this->PanelUnitsForScope(scopeUnits);
		this->RebuildGroupsForUnits(units, false, &groups);
		this->Invalidate(SkillInvalidateReason::LocalGroups);
	}
}

void SkillUIManager::RequestPlayerTargeting(uint64_t skillId, uint8_t targetKind,
	const std::vector<TechnoClass*>& casters)
{
	if (!skillId || casters.empty())
	{
		return;
	}
	if (!casters.front() || !casters.front()->IsOwnedByCurrentPlayer)
	{
		return;
	}
	SkillUIManager::Instance.BeginTargeting(skillId, targetKind, false, &casters);
}

void SkillUIManager::BeginTargeting(uint64_t skillId, uint8_t targetKind, bool singleCaster,
	const std::vector<TechnoClass*>* casters)
{
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || data->Type == SkillType::Self)
	{
		return;
	}

	if (data->HasBuildingEffect() || data->HasOwnerTransfer())
	{
		targetKind = 2;
	}

	this->TargetingPool.clear();
	std::vector<TechnoClass*> candidates{};
	if (casters)
	{
		candidates = *casters;
	}
	else
	{
		candidates = ResolveUnitKeys(this->SelectedUnits);
	}
	for (TechnoClass* unit : candidates)
	{
		if (!unit)
		{
			continue;
		}
		SkillStatus* unitStatus = SkillStatus::From(unit);
		if (IsEligibleCaster(unitStatus, skillId))
		{
			this->TargetingPool.push_back(UnitKey(unit));
		}
	}
	if (this->TargetingPool.empty())
	{
		this->CancelTargeting();
		return;
	}

	this->TargetingSingle = singleCaster;
	this->Targeting = true;
	this->TargetingRepeat = false;
	this->TargetingSkill = skillId;
	this->RepeatRemaining = 0;
	if (!data->SpawnType.empty())
	{
		for (TechnoClass* unit : ResolveUnitKeys(this->TargetingPool))
		{
			SkillStatus* unitStatus = SkillStatus::From(unit);
			if (unitStatus)
			{
				this->RepeatRemaining += unitStatus->GetReadyNextCount(skillId);
			}
		}
	}
	this->TargetingKind = targetKind;
	this->TargetingWaitRelease = true;
	this->SuppressNextClick = false;
	this->SuppressNextRightRelease = false;
	this->TargetClickObject = TargetClass();
	this->TargetClickCellValid = false;
	MouseClass::Instance.UpdateCursor(MouseCursorType::Attack, false);
}

void SkillUIManager::BeginPlacement(uint64_t skillId, TechnoClass* exclude,
	const std::vector<TechnoClass*>* casters)
{
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !IsProductionSkill(data)
		|| data->ProductionMode != SkillProductionMode::Building)
	{
		return;
	}
	const std::vector<TechnoClass*> previousPool = ResolveUnitKeys(this->TargetingPool);
	const bool previousPoolMatches = exclude && this->TargetingSkill == skillId
		&& !previousPool.empty();
	this->TargetingPool.clear();
	std::vector<TechnoClass*> candidates{};
	if (casters && !casters->empty())
	{
		candidates = *casters;
	}
	else if (previousPoolMatches)
	{
		candidates = previousPool;
	}
	else
	{
		candidates = ResolveUnitKeys(this->SelectedUnits);
	}
	for (TechnoClass* unit : candidates)
	{
		if (!unit)
		{
			continue;
		}
		SkillStatus* unitStatus = SkillStatus::From(unit);
		if (IsEligibleCaster(unitStatus, skillId, true))
		{
			this->TargetingPool.push_back(UnitKey(unit));
		}
	}
	if (this->TargetingPool.empty())
	{
		this->CancelTargeting();
		return;
	}

	this->TargetingSingle = true;

	if (this->TargetingPool.size() > 1)
	{
		CellStruct anchor{};
		if (TechnoClass* focus = this->ActivePanelFocus())
		{
			anchor = CellClass::Coord2Cell(focus->GetCoords());
		}
		if (WWMouseClass* mouse = WWMouseClass::Instance)
		{
			if (CellClass* cell = MapClass::Instance.TryGetCellAt(ResolveClickCellFromMouse()))
			{
				anchor = cell->MapCoords;
			}
		}
		TechnoClass* chosen = ChooseCasterFromPool(data, this->TargetingPool, anchor, exclude, true);
		if (!chosen)
		{
			return;
		}
		this->TargetingPool.clear();
		this->TargetingPool.push_back(UnitKey(chosen));
	}

	this->Targeting = false;
	this->TargetingSkill = skillId;
	this->TargetingKind = 3;
	this->TargetingWaitRelease = true;
	this->SuppressNextClick = false;
	this->SuppressNextRightRelease = false;
	this->TargetClickObject = TargetClass();
	this->TargetClickCellValid = false;

	this->PlacementMode = true;
	this->PlacementSkill = skillId;
	MouseClass::Instance.UpdateCursor(MouseCursorType::Attack, false);
}

void SkillUIManager::EndPlacement()
{
	this->PlacementMode = false;
	this->PlacementSkill = 0;
	this->EndTargeting();
}

void SkillUIManager::CancelTargeting()
{
	this->ResetTargetingState();
}

void SkillUIManager::EndTargeting()
{

	this->ResetTargetingState();
}

bool SkillUIManager::IsTargeting() const
{
	return this->Targeting || this->PlacementMode;
}

void SkillUIManager::RecordResolvedTargetingClick(const CellStruct& cell, ObjectClass* object)
{
	if (!this->IsTargeting() || this->TargetingWaitRelease || this->IsMouseOver())
	{
		return;
	}
	this->TargetClickCell = cell;
	this->TargetClickObject = object ? TargetClass(object) : TargetClass();
	this->TargetClickCellValid = true;
}

void SkillUIManager::CancelActiveTargetingFromRightClick()
{
	if (this->PlacementMode)
	{
		this->EndPlacement();
	}
	else if (this->Targeting)
	{
		this->CancelTargeting();
	}
}

bool SkillUIManager::ConsumeSuppressClick()
{
	const bool value = this->SuppressNextClick;
	this->SuppressNextClick = false;
	return value;
}

bool SkillUIManager::ConsumeSuppressRightRelease()
{
	const bool value = this->SuppressNextRightRelease;
	this->SuppressNextRightRelease = false;
	return value;
}

void SkillUIManager::ProcessTargetingInput()
{
	if (!this->Targeting && !this->PlacementMode)
	{
		return;
	}

	if (!this->Input.MouseAllowed)
	{
		this->TargetClickCellValid = false;
		this->TargetClickObject = TargetClass();
		if (this->Input.LeftDown)
		{
			this->TargetingWaitRelease = true;
		}
		return;
	}

	if (this->PlacementMode)
	{
		if (this->Input.EscDown)
		{
			this->EndPlacement();
			return;
		}

		if (this->IsMouseOver())
		{
			return;
		}

		const bool lmbDown = this->Input.LeftDown;
		if (this->TargetingWaitRelease)
		{
			if (!lmbDown)
			{
				this->TargetingWaitRelease = false;
			}
			return;
		}

		const bool clickTriggered = this->Input.LeftPressed || this->TargetClickCellValid;
		if (clickTriggered)
		{
			CellStruct cell{};
			bool haveCell = false;
			if (this->TargetClickCellValid)
			{
				cell = this->TargetClickCell;
				this->TargetClickCellValid = false;
				this->TargetClickObject = TargetClass();
				haveCell = true;
			}
			else if (WWMouseClass::Instance)
			{
				const ResolvedClick& click = GetFrameResolvedClick();
				if (click.FromEngine)
				{
					if (CellClass* targetCell = MapClass::Instance.TryGetCellAt(ResolveClickCellFromMouse()))
					{
						cell = targetCell->MapCoords;
						haveCell = true;
					}
				}
			}
			if (haveCell)
			{
				const SkillTypeData* placementSkill =
					SkillTypeRegistry::Get(this->PlacementSkill);
				bool accepted = placementSkill != nullptr;
				if (accepted)
				{
					const std::string& buildingType =
						ResolveProductionBuildingType(placementSkill);
					BuildingTypeClass* type = buildingType.empty()
						? nullptr : BuildingTypeClass::Find(buildingType.c_str());
					if (!type)
					{
						accepted = false;
					}
					else
					{
						const CellStruct anchor =
							PlacementManager::GetBuildingAnchor(type, cell);
						FoundationPreview preview{};
						accepted = PlacementManager::PreviewFoundation(
							type, CellClass::Cell2Coord(anchor), nullptr, preview,
							placementSkill->Cast.SpawnOnTerrains);
						if (accepted
							&& (!preview.TerrainOrOverlayCells.empty()
								|| (!placementSkill->Cast.KillOccupying
									&& !preview.BuildingCells.empty())))
						{
							accepted = false;
						}
						if (accepted)
						{
							for (const CellStruct& footprintCell : preview.Cells)
							{
								if (!SkillStatus::IsLandAllowed(placementSkill, footprintCell))
								{
									accepted = false;
									break;
								}
							}
						}
					}
				}
				if (!accepted)
				{
					this->SuppressNextClick = true;
					return;
				}
				std::vector<TechnoClass*> casters = ResolveUnitKeys(this->TargetingPool);
				FilterCasterUnits(placementSkill, casters, cell);
				if (casters.empty())
				{
					this->SuppressNextClick = true;
					return;
				}
				SkillCommandEvent::EnqueueBatch(casters,
					this->PlacementSkill, SkillCommandEvent::Command::PlaceProduction, cell);
				for (TechnoClass* placedCaster : casters)
				{
					this->ReserveClientCaster(placedCaster, this->PlacementSkill);
				}
				const bool shiftHeld = this->Input.ShiftDown;
				bool anyRemainingReady = false;
				if (shiftHeld || placementSkill->Repeat)
				{
					for (const UnitKey& poolKey : this->TargetingPool)
					{
						if (SkillStatus* poolStatus = SkillStatus::From(poolKey.Resolve()))
						{
							if (IsEligibleCaster(poolStatus, this->PlacementSkill, true))
							{
								anyRemainingReady = true;
								break;
							}
						}
					}
				}
				if ((!shiftHeld && !placementSkill->Repeat) || !anyRemainingReady)
				{
					this->EndPlacement();
				}
				else
				{
					this->TargetingWaitRelease = true;
				}
				return;
			}
			return;
		}
		return;
	}

	if (this->IsMouseOver())
	{
		return;
	}

	if (this->Input.EscDown)
	{
		this->CancelTargeting();
		return;
	}

	const bool leftDown = this->Input.LeftDown;
	if (this->TargetingWaitRelease)
	{
		if (!leftDown)
		{
			this->TargetingWaitRelease = false;
		}
		return;
	}

	const bool clickTriggered = this->Input.LeftPressed || this->TargetClickCellValid;
	if (clickTriggered)
	{
		CellStruct cell{};
		ObjectClass* clickedObject = nullptr;
		bool haveCell = false;
		if (this->TargetClickCellValid)
		{
			cell = this->TargetClickCell;
			clickedObject = this->TargetClickObject.As_Object();
			this->TargetClickCellValid = false;
			this->TargetClickObject = TargetClass();
			haveCell = MapClass::Instance.TryGetCellAt(cell) != nullptr;
		}
		else if (WWMouseClass::Instance)
		{
			const ResolvedClick& click = GetFrameResolvedClick();
			if (click.FromEngine)
			{
				clickedObject = click.Object;
				if (CellClass* targetCell = MapClass::Instance.TryGetCellAt(ResolveClickCellFromMouse()))
				{
					cell = targetCell->MapCoords;
					haveCell = true;
				}
			}
		}
		if (!haveCell)
		{
			return;
		}

		const SkillTypeData* data = SkillTypeRegistry::Get(this->TargetingSkill);
		TechnoClass* selfCaster = nullptr;
		uint8_t kind = this->TargetingKind;
		CellClass* pCell = MapClass::Instance.GetCellAt(cell);
		TargetClass target{};
		if (kind == 2 || kind == 3)
		{
			ObjectClass* object = clickedObject
				? clickedObject
				: (pCell ? pCell->GetContent() : nullptr);
			TechnoClass* objectTechno = abstract_cast<TechnoClass*>(object);
			if (object && !objectTechno)
			{
				// Trees and other non-Techno cell content are valid ground
				// targets when the skill allows ground placement.
				if (data && data->AllowGround)
				{
					kind = 1;
					target = TargetClass(object);
				}
				else
				{
					return;
				}
			}
			else if (object)
			{
				bool clickedCaster = false;
				for (TechnoClass* unit : ResolveUnitKeys(this->TargetingPool))
				{
					if (unit == objectTechno)
					{
						clickedCaster = true;
						break;
					}
				}
				if (!clickedCaster)
				{
					for (TechnoClass* unit : ResolveUnitKeys(this->SelectedUnits))
					{
						if (unit == objectTechno)
						{
							clickedCaster = true;
							break;
						}
					}
				}
				if (clickedCaster && data && !data->HasBuildingEffect())
				{
					if (!data->UseOnSelf)
					{
						this->TargetingWaitRelease = true;
						this->SuppressNextClick = true;
						return;
					}
					selfCaster = objectTechno;
					kind = 2;
					target = TargetClass(objectTechno);
					cell = CellClass::Coord2Cell(objectTechno->GetCoords());
					pCell = MapClass::Instance.TryGetCellAt(cell);
				}
				else
				{
					TechnoClass* caster = !this->TargetingPool.empty()
						? this->TargetingPool.front().Resolve() : this->ActivePanelFocus();
					SkillStatus* casterStatus = SkillStatus::From(caster);
					if (!casterStatus || !casterStatus->IsValidTarget(this->TargetingSkill, object))
					{
						return;
					}

					kind = 2;
					target = TargetClass(object);
					cell = CellClass::Coord2Cell(object->GetCoords());
					pCell = MapClass::Instance.TryGetCellAt(cell);
				}
			}
			else if (kind == 3)
			{
				kind = 1;
				target = TargetClass(cell);
			}
			else
			{
				return;
			}
		}
		else
		{
			kind = 1;
			target = TargetClass(cell);
		}

		std::vector<TechnoClass*> casters{};

		const bool queueable = data && data->Queueable;
		if (this->TargetingSingle)
		{
			TechnoClass* chosen = queueable
				? ChooseQueuedCaster(data, this->TargetingPool, cell)
				: ChooseCasterFromPool(data, this->TargetingPool, cell, nullptr);
			if (!chosen)
			{
				if (!queueable && RetargetPendingCasters(data, this->TargetingPool, kind, cell, target))
				{
					this->TargetingWaitRelease = true;
					this->SuppressNextClick = true;
					return;
				}
				this->TargetingWaitRelease = true;
				this->SuppressNextClick = true;
				return;
			}
			casters.push_back(chosen);
		}
		else
		{
			casters = ResolveUnitKeys(this->TargetingPool);
			if (kind != 0 && data)
			{
				if (queueable && data->SelectCaster == SkillSelectCaster::Nearest)
				{
					TechnoClass* chosen = ChooseQueuedCaster(data, casters, cell);
					casters.clear();
					if (chosen)
					{
						casters.push_back(chosen);
					}
				}
				else
				{
					FilterCasterUnits(data, casters, cell);
				}
			}
		}

		if (casters.empty())
		{
			if (!queueable && RetargetPendingCasters(data, this->TargetingPool, kind, cell, target))
			{
				this->TargetingWaitRelease = true;
				this->SuppressNextClick = true;
				return;
			}
			this->TargetingWaitRelease = true;
			this->SuppressNextClick = true;
			return;
		}
		bool anyUsableCaster = false;
		for (TechnoClass* unit : casters)
		{
			SkillStatus* status = SkillStatus::From(unit);
			if (!status)
			{
				continue;
			}
			if (!data || data->Range <= 0 || status->IsInRangeForSkill(data, cell, data->Range, data->MinRange)
				|| abstract_cast<FootClass*>(unit))
			{
				anyUsableCaster = true;
				break;
			}
		}
		if (!anyUsableCaster)
		{
			this->TargetingWaitRelease = true;
			this->SuppressNextClick = true;
			return;
		}

		if (data)
		{
			bool spawnTargetValid = false;
			for (TechnoClass* unit : casters)
			{
				SkillStatus* status = SkillStatus::From(unit);
				if (status && status->CanSpawnAt(data, cell, true))
				{
					spawnTargetValid = true;
					break;
				}
			}
			if (!spawnTargetValid)
			{
				this->TargetingWaitRelease = true;
				this->SuppressNextClick = true;
				return;
			}
		}
		bool raised = false;
		std::vector<TechnoClass*> commonCasters{};
		AbstractClass* commonTarget = target.As_Object()
			? static_cast<AbstractClass*>(target.As_Object())
			: (kind == 2
				? static_cast<AbstractClass*>(pCell ? pCell->GetContent() : nullptr)
				: static_cast<AbstractClass*>(pCell));
		for (TechnoClass* unit : casters)
		{
			SkillStatus* status = SkillStatus::From(unit);
			const bool eligible = queueable && data
				? (status && status->CanEnqueueCast(data))
				: IsEligibleCaster(status, this->TargetingSkill);
			if (!eligible)
			{
				continue;
			}

			if (selfCaster && unit == selfCaster)
			{
				SkillCastEvent::EnqueueBatch({ unit }, this->TargetingSkill,
					SkillCastEvent::TargetKind::Self,
					CellClass::Coord2Cell(unit->GetCoords()), unit, queueable);
				raised = true;
				continue;
			}
			commonCasters.push_back(unit);
		}
		raised = SkillCastEvent::EnqueueBatch(commonCasters, this->TargetingSkill,
			static_cast<SkillCastEvent::TargetKind>(kind), cell, commonTarget, queueable) || raised;

		if (!raised)
		{
			if (!queueable && RetargetPendingCasters(data, this->TargetingPool, kind, cell, target))
			{
				this->TargetingWaitRelease = true;
				this->SuppressNextClick = true;
				return;
			}
			this->TargetingWaitRelease = true;
			this->SuppressNextClick = true;
			return;
		}
		if (!queueable)
		{
			if (selfCaster)
			{
				this->ReserveClientCaster(selfCaster, this->TargetingSkill);
			}
			for (TechnoClass* reservedCaster : commonCasters)
			{
				this->ReserveClientCaster(reservedCaster, this->TargetingSkill);
			}
		}
		const bool shiftHeld = this->Input.ShiftDown;
		const bool fireOnce = data && data->FireOnce;
		const bool repeatMode = !fireOnce && (shiftHeld || (data && data->Repeat));
		this->TargetingRepeat = repeatMode;
		if (fireOnce || !repeatMode)
		{
			// Valid click is final: ignore Shift/Repeat and close targeting.
			// Next, if present, is started by the cast chain independently.
			this->EndTargeting();
		}
		else
		{
			this->TargetingWaitRelease = true;
			MouseClass::Instance.UpdateCursor(MouseCursorType::Attack, false);
		}
	}
}

void SkillUIManager::Back()
{
	if (this->ActiveOverrides.empty())
	{
		for (auto& [groupId, group] : this->Groups)
		{
			(void)groupId;
			if (!group.Global)
			{
				group.Dirty = true;
			}
		}
		this->Invalidate(SkillInvalidateReason::LocalGroups);
		return;
	}

	const SkillSetOverride entry = this->ActiveOverrides.back();
	this->ActiveOverrides.pop_back();
	CommandSetData* set = CommandSetRegistry::GetOrRegister(entry.Id);
	if (!set || set->IsGlobal)
	{
		this->Invalidate(SkillInvalidateReason::LocalGroups);
		return;
	}
	std::vector<TechnoClass*> scope{};
	if (!this->ActiveOverrides.empty())
	{
		scope = ResolveUnitKeys(this->ActiveOverrides.back().Units);
	}
	else
	{
		scope = ResolveUnitKeys(this->SelectedUnits);
	}
	std::vector<TechnoClass*> units = this->PanelUnitsForScope(scope);
	const std::set<std::string> groups{ NormalizeGroupId(set->Group) };
	this->RebuildGroupsForUnits(units, false, &groups);
	this->Invalidate(SkillInvalidateReason::LocalGroups);
}

bool SkillUIManager::ScrollPanelAt(const Point2D& point, int direction)
{
	for (SkillPanel& panel : this->Panels)
	{
		if (!panel.Bar || panel.Bar->SidebarSurface || panel.Bar->UiHidden)
		{
			continue;
		}
		SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
		CommandSetData* collector = panel.Set && (panel.Set->Collector || panel.Set->ShowPassengers)
			? panel.Set : nullptr;
		const int scrollMode = collector && collector->ScrollMode != 0
			? collector->ScrollMode : (group ? group->ScrollMode : 0);
		if (scrollMode == 0)
		{
			continue;
		}
		if (point.X < panel.Bar->X || point.X >= panel.Bar->X + panel.Bar->Width
			|| point.Y < panel.Bar->Y || point.Y >= panel.Bar->Y + panel.Bar->Height)
		{
			continue;
		}

		const int step = std::max(1, collector ? collector->ScrollStep
			: (group ? group->ScrollStep : 1));
		if (scrollMode == 1)
		{
			panel.VisibleStartRow = std::max(0, panel.VisibleStartRow + direction * step);
		}
		else
		{
			panel.VisibleStartColumn = std::max(0,
				panel.VisibleStartColumn + direction * step);
		}
		LayoutPanel(panel, panel.LayoutX, panel.LayoutY, 0);
		return true;
	}
	return false;
}

bool SkillUIManager::IsMouseOver() const
{
	WWMouseClass* mouse = WWMouseClass::Instance;
	if (!mouse)
	{
		return false;
	}

	Point2D point{};
	if (!mouse->GetCoords(&point))
	{
		return false;
	}

	for (uint64_t activeId : this->ActivePanels)
	{
		SkillPanel* active = this->FindPanelById(activeId);
		if (!active)
		{
			continue;
		}
		const SkillPanel& panel = *active;
		if (panel.Bar && !panel.Bar->UiHidden
			&& point.X >= panel.Bar->X
			&& point.X < panel.Bar->X + panel.Bar->Width
			&& point.Y >= panel.Bar->Y
			&& point.Y < panel.Bar->Y + panel.Bar->Height)
		{
			return true;
		}
	}

	return false;
}
void SkillUIManager::CancelPendingForUnits(const std::vector<TechnoClass*>* scope)
{
	std::vector<TechnoClass*> cancelUnits{};
	auto cancel = [&](TechnoClass* unit)
	{
		if (!unit)
		{
			return;
		}
		SkillStatus* status = SkillStatus::From(unit);
		if (status
			&& std::find(cancelUnits.begin(), cancelUnits.end(), unit) == cancelUnits.end())
		{
			cancelUnits.push_back(unit);
		}
	};
	if (scope)
	{
		for (TechnoClass* unit : *scope)
		{
			cancel(unit);
		}
	}
	else
	{
		for (TechnoClass* unit : ResolveUnitKeys(this->TargetingPool))
		{
			cancel(unit);
		}
		for (TechnoClass* unit : ResolveUnitKeys(this->SelectedUnits))
		{
			cancel(unit);
		}
		for (TechnoClass* unit : this->ActivePanelUnits())
		{
			cancel(unit);
		}
	}
	SkillCommandEvent::EnqueueBatch(cancelUnits, 0,
		SkillCommandEvent::Command::CancelPending);
}
