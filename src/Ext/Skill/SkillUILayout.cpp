#include "SkillUIInternal.h"

using namespace SkillUIDetail;

void SkillUIManager::ClearPanel(SkillPanel& panel)
{

	this->UnregisterPanelSubscriptions(panel);
	OriginalSidebar::Invalidate();
	this->ReleasePanelButtons(panel);
	this->ApplyPanelPresentation(panel, SkillPanelPresentation::Hidden);
	panel.IndependentLocal = false;
	panel.Set = nullptr;
	panel.Sets.clear();
	this->ValidatePanelOwnership(panel);
}

void SkillUIManager::UpdateUnitAnchoredPanels()
{
	if (!this->HasUnitAnchoredPanels || !TacticalClass::Instance || this->Panels.empty())
	{
		return;
	}
	const RectangleStruct& view = DSurface::ViewBounds;
	constexpr int margin = 4;
	for (SkillPanel& panel : this->Panels)
	{
		if (!panel.Set || panel.Global
			|| panel.Set->Anchor != CommandAnchor::Unit
			|| panel.Presentation != SkillPanelPresentation::Screen
			|| !panel.Bar)
		{
			continue;
		}
		TechnoClass* anchor = this->PanelRepresentative(panel.Group);
		if (!anchor)
		{
			continue;
		}
		Point2D screen{};
		if (!SkillTryCoordsToClient(TacticalClass::Instance, anchor->GetCoords(), screen))
		{
			continue;
		}
		if (!panel.LayoutDirty
			&& panel.LastAnchorScreen.X == screen.X
			&& panel.LastAnchorScreen.Y == screen.Y
			&& panel.LastAnchorView.X == view.X
			&& panel.LastAnchorView.Y == view.Y
			&& panel.LastAnchorView.Width == view.Width
			&& panel.LastAnchorView.Height == view.Height)
		{
			continue;
		}
		panel.LastAnchorScreen = screen;
		panel.LastAnchorView = view;
		LayoutPanel(panel, screen.X + panel.Set->X,
			screen.Y + panel.Set->Y, 0);
		panel.LayoutDirty = false;

		bool haveBounds = false;
		int minX = 0;
		int minY = 0;
		int maxX = 0;
		int maxY = 0;
		auto include = [&](int x, int y, int w, int h)
		{
			if (!haveBounds)
			{
				haveBounds = true;
				minX = x;
				minY = y;
				maxX = x + w;
				maxY = y + h;
				return;
			}
			minX = std::min(minX, x);
			minY = std::min(minY, y);
			maxX = std::max(maxX, x + w);
			maxY = std::max(maxY, y + h);
		};
		include(panel.Bar->X, panel.Bar->Y,
			panel.Bar->Width, panel.Bar->Height);
		for (SkillButton* button : panel.Buttons)
		{
			if (button && button->Button)
			{
				include(button->X, button->Y,
					button->Width, button->Height);
			}
		}
		if (!haveBounds)
		{
			continue;
		}
		int dx = 0;
		int dy = 0;
		if (minX < view.X + margin)
		{
			dx = view.X + margin - minX;
		}
		else if (maxX > view.X + view.Width - margin)
		{
			dx = view.X + view.Width - margin - maxX;
		}
		if (minY < view.Y + margin)
		{
			dy = view.Y + margin - minY;
		}
		else if (maxY > view.Y + view.Height - margin)
		{
			dy = view.Y + view.Height - margin - maxY;
		}
		if (dx || dy)
		{
			panel.LayoutX += dx;
			panel.LayoutY += dy;
			panel.Bar->SetPosition(panel.Bar->X + dx, panel.Bar->Y + dy);
			for (SkillButton* button : panel.Buttons)
			{
				if (button)
				{
					button->SetPosition(button->X + dx, button->Y + dy);
				}
			}
		}
	}
}

bool SkillUIManager::BuildPanel(SkillPanel& panel,
	const std::vector<CommandSetData*>& sets,
	const std::vector<TechnoClass*>& units)
{
	if (sets.empty() || !sets.front() || units.empty())
	{
		return false;
	}
	std::vector<TechnoClass*> scopedUnits{};
	scopedUnits.reserve(units.size());
	for (TechnoClass* unit : units)
	{
		if (!IsLocalPanelUnit(unit) || !UnitMatchesPanelSets(unit, sets))
		{
			continue;
		}
		if (!panel.Global
			&& std::find(this->SelectedUnits.begin(), this->SelectedUnits.end(), UnitKey(unit))
				== this->SelectedUnits.end())
		{
			continue;
		}
		scopedUnits.push_back(unit);
	}
	if (scopedUnits.empty())
	{
		return false;
	}
	EnsurePanelAssets(sets);
	const GroupPreset* preset = nullptr;
	auto presetIt = this->GroupPresets.find(panel.Group);
	if (presetIt != this->GroupPresets.end())
	{
		preset = &presetIt->second;
	}
	CommandSetData* base = sets.front();
	for (CommandSetData* candidate : sets)
	{
		if (!candidate)
		{
			continue;
		}
		if (candidate->Priority > base->Priority
			|| (candidate->Priority == base->Priority
				&& candidate->StackMode == CommandStackMode::Add
				&& base->StackMode != CommandStackMode::Add))
		{
			base = candidate;
		}
	}
	std::vector<CommandSetData*> activeSets{ base };
	if (base->StackMode == CommandStackMode::Add || base->Combine)
	{
		for (CommandSetData* candidate : sets)
		{
			if (candidate && candidate != base
				&& candidate->Priority <= base->Priority
				&& std::find(activeSets.begin(), activeSets.end(), candidate)
					== activeSets.end())
			{
				activeSets.push_back(candidate);
			}
		}
	}
	panel.IndependentLocal = !panel.Global && !activeSets.empty()
		&& std::all_of(activeSets.begin(), activeSets.end(),
			[](const CommandSetData* s) { return s && s->ShowPassengers; });

	auto appendPassengerEntries = [&](CommandSetData* passengerSet,
		std::vector<PanelSlotEntry>& dst, int& nextSlotIndex)
	{
		if (!passengerSet || !passengerSet->ShowPassengers
			|| this->SelectedUnits.size() != 1 || scopedUnits.empty())
		{
			return;
		}
		TechnoClass* container = scopedUnits.front();
		if (!container || !this->IsUnitSelected(container)
			|| !UnitMatchesSet(container, passengerSet))
		{
			return;
		}
		const UnitKey containerKey = MakeUnitKey(container);
		std::vector<FootClass*> cargo{};
		for (ObjectClass* cur = container->Passengers.FirstPassenger;
			cur; cur = cur->NextObject)
		{
			if (FootClass* foot = abstract_cast<FootClass*>(cur))
			{
				if (foot->IsAlive)
				{
					cargo.push_back(foot);
				}
			}
		}
		std::reverse(cargo.begin(), cargo.end());
		for (FootClass* foot : cargo)
		{
			PanelSlotEntry entry{};
			entry.Set = passengerSet;
			entry.Slot = ++nextSlotIndex;
			entry.IsPassengerEntry = true;
			entry.MemberIsOccupant = false;
			entry.ContainerKey = containerKey;
			entry.MemberKey = MakeUnitKey(foot);
			dst.push_back(entry);
		}
		if (BuildingClass* bld = abstract_cast<BuildingClass*>(container))
		{
			for (int i = 0; i < bld->Occupants.Count; ++i)
			{
				InfantryClass* occ = bld->Occupants.GetItem(i);
				if (!occ || !occ->IsAlive)
				{
					continue;
				}
				PanelSlotEntry entry{};
				entry.Set = passengerSet;
				entry.Slot = ++nextSlotIndex;
				entry.IsPassengerEntry = true;
				entry.MemberIsOccupant = true;
				entry.ContainerKey = containerKey;
				entry.MemberKey = MakeUnitKey(occ);
				dst.push_back(entry);
			}
		}
	};

	if (panel.IndependentLocal)
	{
		std::vector<PanelSlotEntry> passengerEntries{};
		int passengerSlot = 0;
		for (CommandSetData* candidate : activeSets)
		{
			appendPassengerEntries(candidate, passengerEntries, passengerSlot);
			if (!passengerEntries.empty())
			{
				break;
			}
		}
		if (passengerEntries.empty())
		{
			ClearPanel(panel);
			return false;
		}
		return BuildPanelEntries(panel, base, activeSets, passengerEntries, scopedUnits);
	}

	const std::vector<TechnoClass*>& sourceUnits = scopedUnits;
	std::vector<PanelSlotEntry> entries{};
	int slot = 0;
	std::vector<SkillStatus*> ownerStatuses{};
	for (TechnoClass* unit : sourceUnits)
	{
		if (!IsLocalPanelUnit(unit) || !UnitMatchesPanelSets(unit, sets))
		{
			continue;
		}
		SkillStatus* unitStatus = SkillStatus::From(unit);
		if (unitStatus
			&& std::find(ownerStatuses.begin(), ownerStatuses.end(), unitStatus) == ownerStatuses.end())
		{
			ownerStatuses.push_back(unitStatus);
		}
	}
	CommandSetData* collector = nullptr;
	for (CommandSetData* candidate : activeSets)
	{
		if (candidate && candidate->Collector)
		{
			collector = candidate;
			break;
		}
	}
	if (collector)
	{
		std::vector<PanelSlotEntry> collected{};
		for (CommandButtonData* button : CommandSetRegistry::GetCollectorButtons(*collector))
		{
			for (SkillStatus* ownerStatus : ownerStatuses)
			{
				if (ownerStatus && ownerStatus->pTechno
					&& UnitMatchesSet(ownerStatus->pTechno, collector)
					&& ownerStatus->HasSkill(button->SkillId)
					&& IsCommandButtonVisible(button, ownerStatus, true))
				{
					collected.push_back(PanelSlotEntry{
						button, collector, static_cast<int>(collected.size()) });
					break;
				}
			}
		}
		int passengerSlot = static_cast<int>(collected.size());
		for (CommandSetData* candidate : activeSets)
		{
			if (candidate && candidate->ShowPassengers)
			{
				appendPassengerEntries(candidate, collected, passengerSlot);
			}
		}
		if (collected.empty())
		{
			ClearPanel(panel);
			return false;
		}
		return BuildPanelEntries(panel, collector, activeSets, collected, scopedUnits);
	}

	auto add = [&](CommandSetData* set, CommandButtonData* button)
	{
		if (button && slot < this->MaxSlots)
		{
			entries.push_back(PanelSlotEntry{ button, set, slot++ });
		}
	};

	if (preset && !preset->Buttons.empty())
	{
		for (const ButtonPreset& entry : preset->Buttons)
		{
			CommandSetData* set = const_cast<CommandSetData*>(
				entry.Set ? entry.Set : base);
			CommandButtonData* button = entry.Button;
			if (!button && !entry.ChoiceIds.empty())
			{
				for (SkillStatus* ownerStatus : ownerStatuses)
				{
					if (!ownerStatus || !ownerStatus->pTechno
						|| !UnitMatchesSet(ownerStatus->pTechno, set))
					{
						continue;
					}
					button = PickSlotButton(entry.ChoiceIds, ownerStatus, true);
					if (button)
					{
						break;
					}
				}
			}
			if (!button)
			{
				continue;
			}
			if (entry.Set
				&& std::find(activeSets.begin(), activeSets.end(), entry.Set)
					== activeSets.end())
			{
				continue;
			}
			bool visible = false;
			for (SkillStatus* ownerStatus : ownerStatuses)
			{
				if (ownerStatus && ownerStatus->pTechno
					&& UnitMatchesSet(ownerStatus->pTechno, set)
					&& IsCommandButtonVisible(button, ownerStatus, true))
				{
					visible = true;
					break;
				}
			}
			if (visible && slot < this->MaxSlots)
			{
				entries.push_back(PanelSlotEntry{ button, set, entry.Slot });
			}
		}
	}
	else
	{
		for (CommandSetData* set : activeSets)
		{
			if (!set)
			{
				continue;
			}
			if (!set->SlotButtons.empty())
			{
				for (const auto& [slotNumber, ids] : set->SlotButtons)
				{
					for (SkillStatus* ownerStatus : ownerStatuses)
					{
						if (!ownerStatus || !ownerStatus->pTechno
							|| !UnitMatchesSet(ownerStatus->pTechno, set))
						{
							continue;
						}
						CommandButtonData* button = PickSlotButton(ids, ownerStatus, true);
						if (button)
						{
							add(set, button);
							break;
						}
					}
				}
			}
			else
			{
				for (const std::string& id : set->Buttons)
				{
					CommandButtonData* button = CommandSetRegistry::GetButton(id);
					if (!button)
					{
						continue;
					}
					for (SkillStatus* ownerStatus : ownerStatuses)
					{
						if (!ownerStatus || !ownerStatus->pTechno
							|| !UnitMatchesSet(ownerStatus->pTechno, set))
						{
							continue;
						}
						if (IsCommandButtonVisible(button, ownerStatus, true))
						{
							add(set, button);
							break;
						}
					}
				}
			}
		}
	}
	for (CommandSetData* candidate : activeSets)
	{
		if (candidate && candidate->ShowPassengers)
		{
			appendPassengerEntries(candidate, entries, slot);
		}
	}
	return BuildPanelEntries(panel, base, activeSets, entries, scopedUnits);
}

bool SkillUIManager::RefreshPanel(SkillPanel& panel,
	const std::vector<CommandSetData*>& sets,
	const std::vector<TechnoClass*>& units)
{
	if (sets.empty() || !sets.front() || units.empty())
	{
		ClearPanel(panel);
		return false;
	}
	if (!BuildPanel(panel, sets, units))
	{
		return false;
	}
	CommandSetData* baseSet = panel.Set;
	if (!baseSet)
	{
		ClearPanel(panel);
		return false;
	}

	int count = 0;
	for (SkillButton* button : panel.Buttons)
	{
		if (button && button->Button)
		{
			++count;
		}
	}
	if (count <= 0)
	{
		ClearPanel(panel);
		return false;
	}

	if (baseSet->Anchor == CommandAnchor::Unit && !panel.Global
		&& TacticalClass::Instance)
	{
		TechnoClass* followUnit = this->PanelRepresentative(panel.Group);
		Point2D screen{};
		if (followUnit
			&& SkillTryCoordsToClient(TacticalClass::Instance, followUnit->GetCoords(), screen))
		{
			LayoutPanel(panel, screen.X + baseSet->X,
				screen.Y + baseSet->Y, count);
			return true;
		}
	}

	// Lay out relative to (0,0), measure the whole stack, then resolve the
	// base set's screen anchor against the union bounds.
	LayoutPanel(panel, 0, 0, count);
	bool haveBounds = false;
	int minX = 0;
	int minY = 0;
	int maxX = 0;
	int maxY = 0;
	for (SkillButton* button : panel.Buttons)
	{
		if (!button || !button->Button)
		{
			continue;
		}
		const int right = button->X + button->Width;
		const int bottom = button->Y + button->Height;
		if (!haveBounds)
		{
			haveBounds = true;
			minX = button->X;
			minY = button->Y;
			maxX = right;
			maxY = bottom;
		}
		else
		{
			minX = std::min(minX, button->X);
			minY = std::min(minY, button->Y);
			maxX = std::max(maxX, right);
			maxY = std::max(maxY, bottom);
		}
	}
	if (!haveBounds)
	{
		ClearPanel(panel);
		return false;
	}
	int anchorWidth = maxX - minX;
	int anchorHeight = maxY - minY;
	if (baseSet->ShowPassengers && !panel.Combine)
	{
		int maxCap = 0;
		TechnoClass* container = units.size() == 1 ? units.front() : nullptr;
		if (const BuildingClass* bld = abstract_cast<const BuildingClass*>(container))
		{
			if (bld->Type && (bld->Type->CanBeOccupied || bld->Type->MaxNumberOccupants > 0))
			{
				maxCap = std::max(maxCap, bld->Type->MaxNumberOccupants);
			}
		}
		if (container && container->GetTechnoType())
		{
			maxCap = std::max(maxCap, container->GetTechnoType()->Passengers);
		}
		const SkillGroupData* grp = SkillGroupRegistry::Find(panel.Group);
		const int maxColsCfg = baseSet->MaxColumns > 0
			? baseSet->MaxColumns : (grp ? grp->MaxColumns : 0);
		const int maxRowsCfg = baseSet->MaxRows > 0
			? baseSet->MaxRows : (grp ? grp->MaxRows : 0);

		SkillLogic::ComputeFixedCapacityAnchorSpan(
			maxCap, count, static_cast<int>(baseSet->Layout),
			baseSet->Columns, baseSet->Rows, maxColsCfg, maxRowsCfg,
			baseSet->ButtonWidth, baseSet->ButtonHeight, baseSet->Spacing,
			anchorWidth, anchorHeight);
	}

	int targetX = 0;
	int targetY = 0;
	if (!TryResolveScreenPosition(baseSet, anchorWidth, anchorHeight,
		targetX, targetY))
	{
		ClearPanel(panel);
		return false;
	}
	LayoutPanel(panel, targetX - minX, targetY - minY, count);
	return true;
}

bool SkillUIManager::BuildPanelEntries(SkillPanel& panel, CommandSetData* baseSet,
	const std::vector<CommandSetData*>& sets,
	const std::vector<PanelSlotEntry>& entries,
	const std::vector<TechnoClass*>& units)
{
	++SkillPerf::PanelBuilds;

	if (!baseSet || sets.empty() || entries.empty() || units.empty())
	{
		ClearPanel(panel);
		return false;
	}

	const bool setChanged = panel.Set != baseSet || panel.Sets != sets;
	if (setChanged)
	{
		this->UnregisterPanelSubscriptions(panel);
		this->ReleasePanelButtons(panel);
	}

	std::vector<SkillButton*> oldButtons{};
	if (!setChanged)
	{
		oldButtons = std::move(panel.Buttons);
		panel.Buttons.clear();
	}

	panel.Set = baseSet;
	panel.Sets = sets;
	panel.Combine = baseSet && baseSet->Combine;
	std::vector<PanelSlotEntry> effectiveEntries = entries;
	if (panel.Combine)
	{
		std::set<int> occupied{};
		for (const auto& [slot, ids] : baseSet->SlotButtons)
		{
			if (!ids.empty())
			{
				occupied.insert(slot);
			}
		}
		for (const PanelSlotEntry& entry : effectiveEntries)
		{
			if (entry.Set == baseSet && entry.Slot > 0)
			{
				occupied.insert(entry.Slot);
			}
		}
		int baseSlot = 1;
		for (PanelSlotEntry& entry : effectiveEntries)
		{
			if (entry.Set != baseSet || entry.Slot > 0)
			{
				continue;
			}
			while (occupied.find(baseSlot) != occupied.end())
			{
				++baseSlot;
			}
			entry.Slot = baseSlot;
			occupied.insert(baseSlot);
			++baseSlot;
		}
		int nextSlot = 1;
		for (PanelSlotEntry& entry : effectiveEntries)
		{
			if (entry.Set == baseSet)
			{
				continue;
			}
			while (occupied.find(nextSlot) != occupied.end())
			{
				++nextSlot;
			}
			entry.Slot = nextSlot;
			occupied.insert(nextSlot);
			++nextSlot;
		}
	}
	const std::vector<TechnoClass*>& castUnits = units;

	auto releaseButton = [&](SkillButton* button)
	{
		if (!button)
		{
			return;
		}
		this->UnregisterButton(button);
		SetGadgetInGScreen(button, button->InGScreen, false);
		GameDelete(button);
	};

	const bool limitSlots = !baseSet->Collector && !baseSet->ShowPassengers
		&& !std::any_of(sets.begin(), sets.end(),
			[](const CommandSetData* s) { return s && (s->Collector || s->ShowPassengers); });
	for (const PanelSlotEntry& entry : effectiveEntries)
	{
		if ((!entry.IsPassengerEntry && !entry.Data)
			|| (limitSlots && static_cast<int>(panel.Buttons.size()) >= this->MaxSlots))
		{
			continue;
		}

		if (entry.IsPassengerEntry)
		{
			TechnoClass* container = entry.ContainerKey.Resolve();
			TechnoClass* member = entry.MemberKey.Resolve();
			if (!container || !member || !member->IsAlive)
			{
				continue;
			}

			SkillButton* button = nullptr;
			for (auto it = oldButtons.begin(); it != oldButtons.end(); ++it)
			{
				if (*it && (*it)->IsPassengerButton
					&& (*it)->MemberKey == entry.MemberKey
					&& (*it)->MemberIsOccupant == entry.MemberIsOccupant)
				{
					button = *it;
					oldButtons.erase(it);
					break;
				}
			}
			if (!button)
			{
				for (auto it = oldButtons.begin(); it != oldButtons.end(); ++it)
				{
					if (*it && (*it)->IsPassengerButton)
					{
						button = *it;
						oldButtons.erase(it);
						break;
					}
				}
			}
			if (!button)
			{
				button = GameCreate<SkillButton>(
					entry.Slot, 0, 0, this->ButtonWidth, this->ButtonHeight);
				if (!button)
				{
					continue;
				}
				const bool inScreen = (panel.Presentation == SkillPanelPresentation::Screen);
				button->SetUiHidden(panel.Presentation == SkillPanelPresentation::Hidden);
				SetGadgetInGScreen(button, button->InGScreen, inScreen);
			}

			button->IsPassengerButton = true;
			button->MemberIsOccupant = entry.MemberIsOccupant;
			button->ContainerKey = entry.ContainerKey;
			button->MemberKey = entry.MemberKey;
			button->DynamicButtonData = CommandButtonData{};
			button->DynamicButtonData.Action = CommandAction::EjectPassenger;

			if (TechnoTypeClass* memberType = member->GetTechnoType())
			{
				const bool elite = member->Veterancy.IsElite();
				SHPStruct* cameo = (elite && memberType->AltCameo)
					? memberType->AltCameo : memberType->GetCameo();
				if (!cameo)
				{
					cameo = memberType->Cameo;
				}
				std::string pcxName{};
				if (INIBufferReader* rulesReader = INI::GetSection(INI::Rules, memberType->ID))
				{
					const std::string image = rulesReader->Get<std::string>("Image", memberType->ID);
					if (INIBufferReader* artReader = INI::GetSection(INI::Art, image.c_str()))
					{
						if (elite)
						{
							pcxName = artReader->Get<std::string>("AltCameoPCX", pcxName);
						}
						if (pcxName.empty())
						{
							pcxName = artReader->Get<std::string>("CameoPCX", pcxName);
						}
					}
					if (elite && pcxName.empty())
					{
						pcxName = rulesReader->Get<std::string>("AltCameoPCX", pcxName);
					}
					if (pcxName.empty())
					{
						pcxName = rulesReader->Get<std::string>("CameoPCX", pcxName);
					}
				}
				if (!pcxName.empty())
				{
					button->DynamicButtonData.IconPCX = pcxName;
				}
				else if (cameo)
				{
					button->DynamicButtonData.IconSHP = cameo;
					button->DynamicButtonData.IconSHPLoaded = true;
				}
			}

			button->Button = &button->DynamicButtonData;
			button->Slot = entry.Slot;
			button->Set = entry.Set ? entry.Set : baseSet;
			button->PanelId = this->EnsurePanelId(panel);
			button->GlobalPanel = panel.Global;
			button->CastDisabled = !container->IsOwnedByCurrentPlayer;
			button->SetUiHidden(panel.Presentation == SkillPanelPresentation::Hidden);
			this->EnsureButtonId(button);
			button->EnsureIcon();
			panel.Buttons.push_back(button);
			continue;
		}

		SkillButton* button = nullptr;
		for (auto it = oldButtons.begin(); it != oldButtons.end(); ++it)
		{
			if (*it && !(*it)->IsPassengerButton && (*it)->Button == entry.Data)
			{
				button = *it;
				oldButtons.erase(it);
				break;
			}
		}

		if (!button)
		{
			button = GameCreate<SkillButton>(
				entry.Slot, 0, 0, this->ButtonWidth, this->ButtonHeight);
			if (!button)
			{
				continue;
			}
			button->Button = entry.Data;
			const bool inScreen = (panel.Presentation == SkillPanelPresentation::Screen);
			button->SetUiHidden(panel.Presentation == SkillPanelPresentation::Hidden);
			SetGadgetInGScreen(button, button->InGScreen, inScreen);
		}
		else
		{
			button->Button = entry.Data;
		}
		button->IsPassengerButton = false;
		button->MemberIsOccupant = false;
		button->ContainerKey = {};
		button->MemberKey = {};

		this->EnsureButtonRuntime(panel.Group, entry.Data);
		button->Slot = entry.Slot;
		button->Set = entry.Set ? entry.Set : baseSet;
		std::vector<TechnoClass*> buttonUnits{};
		if (entry.Data->Action == CommandAction::CastSkill)
		{
			for (TechnoClass* unit : castUnits)
			{
				if (!UnitMatchesSet(unit, entry.Set ? entry.Set : baseSet))
				{
					continue;
				}
				SkillStatus* unitStatus = SkillStatus::From(unit);
				if (unitStatus && unitStatus->HasSkill(entry.Data->SkillId))
				{
					buttonUnits.push_back(unit);
				}
			}
		}
		else
		{
			buttonUnits = castUnits;
		}
		button->PanelId = this->EnsurePanelId(panel);
		button->GlobalPanel = panel.Global;
		button->SetUiHidden(panel.Presentation == SkillPanelPresentation::Hidden);
		this->EnsureButtonId(button);
		button->RefreshAvailability(buttonUnits);
		panel.Buttons.push_back(button);
	}

	for (SkillButton* button : oldButtons)
	{
		releaseButton(button);
	}
	if (panel.Buttons.empty())
	{
		ClearPanel(panel);
		return false;
	}

	this->RegisterPanelSubscriptions(panel);
	this->ValidatePanelOwnership(panel);
	return !panel.Buttons.empty();
}

bool SkillUIManager::BuildGroupViewport(SkillPanel& panel, int x, int y,
	int columns, int width, int height, int spacing, bool useSlot,
	PanelLayoutResult& result)
{
	SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
	CommandSetData* collector = panel.Set && (panel.Set->Collector || panel.Set->ShowPassengers)
		? panel.Set : nullptr;
	if (!group && !collector)
	{
		return false;
	}

	const bool useCameoLayout = (collector && collector->OverrideOriginal)
		|| (group && group->OverrideOriginal);
	if (useCameoLayout)
	{
		panel.VisibleStartRow = 0;
		panel.VisibleStartColumn = 0;
		return false;
	}

	const int groupMaxRows = group ? group->MaxRows : 0;
	const int groupMaxColumns = group ? group->MaxColumns : 0;
	const int groupScrollMode = group ? group->ScrollMode : 0;
	const int groupScrollStep = group ? group->ScrollStep : 1;
	const int maxRowsConfig = collector && collector->MaxRows > 0
		? collector->MaxRows : groupMaxRows;
	const int maxColumnsConfig = collector && collector->MaxColumns > 0
		? collector->MaxColumns : groupMaxColumns;
	const int scrollMode = collector && collector->ScrollMode != 0
		? collector->ScrollMode : groupScrollMode;
	const int scrollStep = collector && collector->ScrollStep > 0
		? collector->ScrollStep : groupScrollStep;
	(void)scrollStep;

	if ((maxRowsConfig <= 0 && maxColumnsConfig <= 0 && scrollMode == 0)
		|| columns <= 0 || panel.Buttons.empty())
	{
		panel.VisibleStartRow = 0;
		panel.VisibleStartColumn = 0;
		return false;
	}

	const int count = static_cast<int>(panel.Buttons.size());
	const int fullRows = std::max(1, (count + columns - 1) / columns);
	const int maxRows = maxRowsConfig > 0
		? std::min(fullRows, maxRowsConfig) : fullRows;
	const int maxColumns = maxColumnsConfig > 0
		? std::min(columns, maxColumnsConfig) : columns;

	int startRow = 0;
	int startColumn = 0;
	if (scrollMode == 1)
	{
		startRow = std::clamp(panel.VisibleStartRow, 0, std::max(0, fullRows - maxRows));
	}
	else if (scrollMode == 2)
	{
		startColumn = std::clamp(panel.VisibleStartColumn, 0,
			std::max(0, columns - maxColumns));
	}
	panel.VisibleStartRow = startRow;
	panel.VisibleStartColumn = startColumn;

	const int visibleRows = std::min(maxRows, std::max(0, fullRows - startRow));
	const int visibleColumns = std::min(maxColumns, std::max(0, columns - startColumn));
	const int pitchX = width + spacing;
	const int pitchY = height + spacing;

	for (size_t i = 0; i < panel.Buttons.size(); ++i)
	{
		SkillButton* button = panel.Buttons[i];
		if (!button)
		{
			continue;
		}
		const int slot = useSlot ? std::max(0, button->Slot - 1) : static_cast<int>(i);
		const int row = slot / columns;
		const int column = slot % columns;
		const bool visible = row >= startRow && row < startRow + visibleRows
			&& column >= startColumn && column < startColumn + visibleColumns;
		result.ButtonVisible[i] = visible ? 1 : 0;
		if (visible)
		{
			result.ButtonRects[i] = {
				x + (column - startColumn) * pitchX,
				y + (row - startRow) * pitchY,
				width, height };
		}
	}

	result.BarRect = {
		x, y,
		std::max(0, visibleColumns * pitchX - spacing),
		std::max(0, visibleRows * pitchY - spacing) };
	result.BarVisible = visibleColumns > 0 && visibleRows > 0;
	return true;
}

void SkillUIManager::ApplyPanelLayout(SkillPanel& panel, const PanelLayoutResult& result)
{
	if (!panel.Bar)
	{
		return;
	}
	if (panel.Presentation == SkillPanelPresentation::Screen
		&& TacticalClass::Instance
		&& panel.Bar->Width > 0 && panel.Bar->Height > 0
		&& (panel.Bar->X != result.BarRect.X
			|| panel.Bar->Y != result.BarRect.Y
			|| panel.Bar->Width != result.BarRect.Width
			|| panel.Bar->Height != result.BarRect.Height
			|| !result.BarVisible))
	{
		TacticalClass::Instance->RegisterDirtyArea(
			RectangleStruct{ panel.Bar->X, panel.Bar->Y, panel.Bar->Width, panel.Bar->Height },
			false);
	}
	panel.Bar->SetPosition(result.BarRect.X, result.BarRect.Y);
	panel.Bar->SetDimension(result.BarRect.Width, result.BarRect.Height);
	panel.Bar->SetUiHidden(!result.BarVisible
		|| panel.Presentation != SkillPanelPresentation::Screen);

	const size_t count = std::min(panel.Buttons.size(), result.ButtonRects.size());
	for (size_t i = 0; i < count; ++i)
	{
		SkillButton* button = panel.Buttons[i];
		if (!button)
		{
			continue;
		}
		const RectangleStruct& rect = result.ButtonRects[i];
		button->SetPosition(rect.X, rect.Y);
		button->SetDimension(rect.Width, rect.Height);
		button->LayoutVisible = i < result.ButtonVisible.size()
			&& result.ButtonVisible[i] != 0;
	}
}

void SkillUIManager::LayoutPanel(SkillPanel& panel, int x, int y, int countOverride)
{
	(void)countOverride;
	panel.LayoutX = x;
	panel.LayoutY = y;
	panel.LastAnchorScreen = { INT_MIN, INT_MIN };
	if (!panel.Bar)
	{
		return;
	}

	PanelLayoutResult result;
	result.ButtonRects.resize(panel.Buttons.size());
	result.ButtonVisible.assign(panel.Buttons.size(), 1);
	for (size_t i = 0; i < panel.Buttons.size(); ++i)
	{
		SkillButton* button = panel.Buttons[i];
		if (!button)
		{
			result.ButtonVisible[i] = 0;
			continue;
		}
		result.ButtonRects[i] = { button->X, button->Y, button->Width, button->Height };
	}

	auto setButtonRect = [&](size_t index, int bx, int by, int bw, int bh)
	{
		if (index < result.ButtonRects.size())
		{
			result.ButtonRects[index] = { bx, by, bw, bh };
		}
	};

	std::vector<CommandSetData*> sets = panel.Sets;
	if (panel.Set && (panel.Set->Collector || (panel.Set->ShowPassengers && !panel.Combine)))
	{
		CommandSetData* base = panel.Set;
		const int width = ClampInt(base->ButtonWidth, 16, 128);
		const int height = ClampInt(base->ButtonHeight, 16, 128);
		const int spacing = ClampInt(base->Spacing, 0, 32);
		const int count = static_cast<int>(panel.Buttons.size());
		int columns = base->Columns > 0 ? base->Columns : std::max(1, count);
		if (base->Layout == CommandLayout::Vertical)
		{
			columns = 1;
		}
		columns = std::max(1, std::min(columns, 32));
		for (size_t i = 0; i < panel.Buttons.size(); ++i)
		{
			const int col = static_cast<int>(i) % columns;
			const int row = static_cast<int>(i) / columns;
			setButtonRect(i, x + col * (width + spacing),
				y + row * (height + spacing), width, height);
		}
		const int rows = std::max(1, (count + columns - 1) / columns);
		result.BarRect = { x, y,
			columns * (width + spacing) - spacing,
			rows * (height + spacing) - spacing };
		result.BarVisible = true;
		BuildGroupViewport(panel, x, y, columns, width, height, spacing, false, result);
		ApplyPanelLayout(panel, result);
		return;
	}
	if (panel.Combine && panel.Set)
	{
		CommandSetData* base = panel.Set;
		const int width = ClampInt(base->ButtonWidth, 16, 128);
		const int height = ClampInt(base->ButtonHeight, 16, 128);
		const int spacing = ClampInt(base->Spacing, 0, 32);
		const int count = static_cast<int>(panel.Buttons.size());
		int columns = base->Columns > 0 ? base->Columns : std::max(1, count);
		if (base->Layout == CommandLayout::Vertical)
		{
			columns = 1;
		}
		columns = std::max(1, std::min(columns, 32));
		for (size_t i = 0; i < panel.Buttons.size(); ++i)
		{
			SkillButton* button = panel.Buttons[i];
			if (!button)
			{
				continue;
			}
			const int slot = std::max(0, button->Slot - 1);
			const int col = slot % columns;
			const int row = slot / columns;
			setButtonRect(i, x + col * (width + spacing),
				y + row * (height + spacing), width, height);
		}
		const int rows = std::max(1, (count + columns - 1) / columns);
		result.BarRect = { x, y,
			columns * (width + spacing) - spacing,
			rows * (height + spacing) - spacing };
		result.BarVisible = true;
		BuildGroupViewport(panel, x, y, columns, width, height, spacing, true, result);
		ApplyPanelLayout(panel, result);
		return;
	}

	if (sets.empty() && panel.Set)
	{
		sets.push_back(panel.Set);
	}
	if (sets.empty())
	{
		result.ButtonVisible.assign(panel.Buttons.size(), 0);
		result.BarVisible = false;
		result.BarRect = { 0, 0, 0, 0 };
		ApplyPanelLayout(panel, result);
		return;
	}

	bool haveButtons = false;
	int minX = 0;
	int minY = 0;
	int maxX = 0;
	int maxY = 0;
	int lastX = x;
	int lastY = y;

	for (CommandSetData* set : sets)
	{
		if (!set)
		{
			continue;
		}
		std::vector<SkillButton*> setButtons{};
		for (SkillButton* button : panel.Buttons)
		{
			if (!button || !button->Button)
			{
				continue;
			}
			if (button->Set == set || (!button->Set && set == panel.Set))
			{
				setButtons.push_back(button);
			}
		}
		if (setButtons.empty())
		{
			continue;
		}

		int originX = x;
		int originY = y;
		if (haveButtons)
		{
			originX = lastX + set->StackOffset.X;
			originY = lastY + set->StackOffset.Y;
		}

		const int buttonWidth = ClampInt(set->ButtonWidth, 16, 128);
		const int buttonHeight = ClampInt(set->ButtonHeight, 16, 128);
		const int spacing = ClampInt(set->Spacing, 0, 32);
		const int count = static_cast<int>(setButtons.size());
		int columns = set->Columns > 0 ? set->Columns : std::max(1, count);
		int rows = set->Rows > 0 ? set->Rows : (count + columns - 1) / columns;
		if (set->Layout == CommandLayout::Horizontal)
		{
			columns = count;
			rows = 1;
		}
		else if (set->Layout == CommandLayout::Vertical)
		{
			columns = 1;
			rows = count;
		}

		for (int i = 0; i < count; ++i)
		{
			SkillButton* button = setButtons[i];
			const int column = i % columns;
			const int row = i / columns;
			const int buttonX = originX + column * (buttonWidth + spacing);
			const int buttonY = originY + row * (buttonHeight + spacing);
			const auto it = std::find(panel.Buttons.begin(), panel.Buttons.end(), button);
			if (it == panel.Buttons.end())
			{
				continue;
			}
			setButtonRect(static_cast<size_t>(it - panel.Buttons.begin()),
				buttonX, buttonY, buttonWidth, buttonHeight);
			lastX = buttonX;
			lastY = buttonY;

			const int right = buttonX + buttonWidth;
			const int bottom = buttonY + buttonHeight;
			if (!haveButtons)
			{
				haveButtons = true;
				minX = buttonX;
				minY = buttonY;
				maxX = right;
				maxY = bottom;
			}
			else
			{
				minX = std::min(minX, buttonX);
				minY = std::min(minY, buttonY);
				maxX = std::max(maxX, right);
				maxY = std::max(maxY, bottom);
			}
		}
	}

	if (!haveButtons)
	{
		result.ButtonVisible.assign(panel.Buttons.size(), 0);
		result.BarVisible = false;
		result.BarRect = { 0, 0, 0, 0 };
		ApplyPanelLayout(panel, result);
		return;
	}
	result.BarRect = { minX - 4, minY - 4, maxX - minX + 8, maxY - minY + 8 };
	result.BarVisible = true;
	if (sets.size() == 1 && panel.Set && panel.Set->Layout == CommandLayout::Grid)
	{
		const int columns = panel.Set->Columns > 0
			? panel.Set->Columns : std::max(1, static_cast<int>(panel.Buttons.size()));
		const int width = ClampInt(panel.Set->ButtonWidth, 16, 128);
		const int height = ClampInt(panel.Set->ButtonHeight, 16, 128);
		const int spacing = ClampInt(panel.Set->Spacing, 0, 32);
		BuildGroupViewport(panel, x, y, columns, width, height, spacing, false, result);
	}
	ApplyPanelLayout(panel, result);
}

bool SkillUIManager::PanelOverrideActive(const SkillPanel& panel)
{
	const CommandSetData* collector = panel.Set && (panel.Set->Collector || panel.Set->ShowPassengers)
		? panel.Set : nullptr;
	if (collector && collector->OverrideOriginal)
	{
		return true;
	}
	const SkillGroupData* group = SkillGroupRegistry::Find(panel.Group);
	return group && group->OverrideOriginal;
}

void SkillUIManager::SetGadgetInGScreen(GadgetClass* gadget, bool& inGScreen, bool desired)
{
	if (!gadget || inGScreen == desired)
	{
		return;
	}
	if (desired)
	{
		inGScreen = GScreenAddButton(&GScreenClass::Instance, gadget);
		return;
	}
	ClearGadgetReferences(gadget);
	GScreenRemoveButton(&GScreenClass::Instance, gadget);
	inGScreen = false;
}

void SkillUIManager::ApplyPanelPresentation(SkillPanel& panel, SkillPanelPresentation mode)
{
	const bool changed = (panel.Presentation != mode);
	if (changed && panel.Presentation == SkillPanelPresentation::Screen
		&& TacticalClass::Instance && panel.Bar
		&& panel.Bar->Width > 0 && panel.Bar->Height > 0)
	{
		TacticalClass::Instance->RegisterDirtyArea(
			RectangleStruct{ panel.Bar->X, panel.Bar->Y, panel.Bar->Width, panel.Bar->Height },
			false);
	}

	if (mode == SkillPanelPresentation::Hidden)
	{
		if (panel.Bar)
		{
			panel.Bar->SidebarSurface = false;
			panel.Bar->SetUiHidden(true);
			SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, false);
		}
		for (SkillButton* button : panel.Buttons)
		{
			if (!button)
			{
				continue;
			}
			button->SidebarSurface = false;
			button->LayoutVisible = false;
			button->SetUiHidden(true);
			SetGadgetInGScreen(button, button->InGScreen, false);
		}
	}
	else if (mode == SkillPanelPresentation::Sidebar)
	{
		if (panel.Bar)
		{
			panel.Bar->SidebarSurface = false;
			panel.Bar->SetUiHidden(true);
			SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, false);
		}
		for (SkillButton* button : panel.Buttons)
		{
			if (!button)
			{
				continue;
			}
			button->SidebarSurface = false;
			button->LayoutVisible = false;
			button->SetUiHidden(false);
			SetGadgetInGScreen(button, button->InGScreen, false);
		}
	}
	else
	{
		if (panel.Bar)
		{
			panel.Bar->SidebarSurface = false;
			if (changed)
			{
				panel.Bar->SetUiHidden(true);
			}
			SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, true);
		}
		for (SkillButton* button : panel.Buttons)
		{
			if (!button)
			{
				continue;
			}
			button->SidebarSurface = false;
			if (changed)
			{
				button->LayoutVisible = false;
			}
			button->SetUiHidden(false);
			SetGadgetInGScreen(button, button->InGScreen, true);
		}
	}
	if (changed)
	{
		panel.LayoutDirty = mode != SkillPanelPresentation::Hidden;
		panel.Presentation = mode;
	}
}

void SkillUIManager::RefreshActivePanelLayouts()
{
	for (SkillPanel& panel : this->Panels)
	{
		if (!panel.LayoutDirty)
		{
			continue;
		}
		if (panel.Presentation == SkillPanelPresentation::Screen)
		{
			LayoutPanel(panel, panel.LayoutX, panel.LayoutY, 0);
			panel.LayoutDirty = false;
		}
		else if (panel.Presentation == SkillPanelPresentation::Hidden)
		{
			panel.LayoutDirty = false;
		}
	}
}

void SkillUIManager::MarkSidebarLayoutClean()
{
	for (SkillPanel& panel : this->Panels)
	{
		if (panel.Presentation == SkillPanelPresentation::Sidebar)
		{
			panel.LayoutDirty = false;
		}
	}
}

void SkillUIManager::CommitPresentationState(bool hideAll)
{
	this->ActivePanels.clear();
	bool anyUnitAnchored = false;
	for (SkillPanel& panel : this->Panels)
	{
		const bool active = !hideAll && (panel.Global || panel.IndependentLocal
			|| (!this->DisplayedGroup.empty() && panel.Group == this->DisplayedGroup));
		if (!active || !panel.Set || !panel.Bar || panel.Buttons.empty())
		{
			this->ApplyPanelPresentation(panel, SkillPanelPresentation::Hidden);
			continue;
		}

		const auto mode = PanelOverrideActive(panel)
			? SkillPanelPresentation::Sidebar
			: SkillPanelPresentation::Screen;
		this->ApplyPanelPresentation(panel, mode);
		this->ActivePanels.push_back(this->EnsurePanelId(panel));
		if (mode == SkillPanelPresentation::Screen
			&& !panel.Global && panel.Set->Anchor == CommandAnchor::Unit)
		{
			anyUnitAnchored = true;
		}
	}
	this->HasUnitAnchoredPanels = anyUnitAnchored;
	this->Visible = !this->ActivePanels.empty();
}

void SkillUIManager::RebuildActivePanels()
{
	this->CommitPresentationState(false);
}
