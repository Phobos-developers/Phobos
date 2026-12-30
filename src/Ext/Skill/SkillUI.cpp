#include "SkillUIInternal.h"

using namespace SkillUIDetail;

SkillUIManager SkillUIManager::Instance{};

namespace SkillUIDetail
{
	MouseCursorType BuiltinCursor(const std::string& name)
	{
		static const std::map<std::string, MouseCursorType> names{
			{ "DEFAULT", MouseCursorType::Default },
			{ "MOVE", MouseCursorType::Move },
			{ "NOMOVE", MouseCursorType::NoMove },
			{ "SELECT", MouseCursorType::Select },
			{ "ATTACK", MouseCursorType::Attack },
			{ "ATTACKOUTOFRANGE", MouseCursorType::AttackOutOfRange },
			{ "ATTACKOUTOFRANGE2", MouseCursorType::AttackOutOfRange2 },
			{ "ENTER", MouseCursorType::Enter },
			{ "NOENTER", MouseCursorType::NoEnter },
			{ "DEPLOY", MouseCursorType::Deploy },
			{ "NODEPLOY", MouseCursorType::NoDeploy },
			{ "SELL", MouseCursorType::Sell },
			{ "SELLUNIT", MouseCursorType::SellUnit },
			{ "NOSELL", MouseCursorType::NoSell },
			{ "REPAIR", MouseCursorType::Repair },
			{ "ENGINEERREPAIR", MouseCursorType::EngineerRepair },
			{ "NOREPAIR", MouseCursorType::NoRepair },
			{ "DISGUISE", MouseCursorType::Disguise },
			{ "IVANBOMB", MouseCursorType::IvanBomb },
			{ "MINDCONTROL", MouseCursorType::MindControl },
			{ "CRUSH", MouseCursorType::Crush },
			{ "SPYTECH", MouseCursorType::SpyTech },
			{ "SPYPOWER", MouseCursorType::SpyPower },
			{ "PARADROP", MouseCursorType::ParaDrop },
			{ "LIGHTNINGSTORM", MouseCursorType::LightningStorm },
			{ "DETONATE", MouseCursorType::Detonate },
			{ "DEMOLISH", MouseCursorType::Demolish },
			{ "NUKE", MouseCursorType::Nuke },
			{ "IRONCURTAIN", MouseCursorType::IronCurtain },
			{ "CHRONOSPHERE", MouseCursorType::Chronosphere },
			{ "DISARM", MouseCursorType::Disarm },
			{ "FORCESHIELD", MouseCursorType::ForceShield },
			{ "NOFORCESHIELD", MouseCursorType::NoForceShield },
			{ "GENETICMUTATOR", MouseCursorType::GeneticMutator },
			{ "AIRSTRIKE", MouseCursorType::AirStrike },
			{ "PSYCHICDOMINATOR", MouseCursorType::PsychicDominator },
		};
		auto it = names.find(uppercase(name));
		return it != names.end() ? it->second : MouseCursorType::Default;
	}

	bool ParseCursorInt(const std::string& text, int& value)
	{
		if (text.empty())
		{
			return false;
		}
		char* end = nullptr;
		const long parsed = std::strtol(text.c_str(), &end, 10);
		if (end == text.c_str())
		{
			return false;
		}
		value = static_cast<int>(parsed);
		return true;
	}

	MouseCursor ParseCursorDef(const std::string& value)
	{
		MouseCursor cursor{};
		std::vector<std::string> parts{};
		std::string current{};
		for (char ch : value)
		{
			if (ch == ',')
			{
				parts.push_back(current);
				current.clear();
			}
			else
			{
				current.push_back(ch);
			}
		}
		parts.push_back(current);

		int frame = 0;
		int count = 1;
		int interval = 0;
		int miniFrame = -1;
		int miniCount = -1;
		if (parts.size() > 0) ParseCursorInt(parts[0], frame);
		if (parts.size() > 1) ParseCursorInt(parts[1], count);
		if (parts.size() > 2) ParseCursorInt(parts[2], interval);
		if (parts.size() > 3) ParseCursorInt(parts[3], miniFrame);
		if (parts.size() > 4) ParseCursorInt(parts[4], miniCount);

		cursor.Frame = frame;
		cursor.Count = count;
		cursor.Interval = interval;
		cursor.MiniFrame = miniFrame;
		cursor.MiniCount = miniCount;
		cursor.HotX = MouseHotSpotX::Center;
		cursor.HotY = MouseHotSpotY::Middle;

		if (parts.size() > 5)
		{
			if (_stricmp(parts[5].c_str(), "LEFT") == 0) cursor.HotX = MouseHotSpotX::Left;
			else if (_stricmp(parts[5].c_str(), "RIGHT") == 0) cursor.HotX = MouseHotSpotX::Right;
		}
		if (parts.size() > 6)
		{
			if (_stricmp(parts[6].c_str(), "TOP") == 0) cursor.HotY = MouseHotSpotY::Top;
			else if (_stricmp(parts[6].c_str(), "BOTTOM") == 0) cursor.HotY = MouseHotSpotY::Bottom;
		}
		return cursor;
	}

	std::map<std::string, MouseCursor>& CustomCursorsMap()
	{
		static std::map<std::string, MouseCursor> cursors{};
		return cursors;
	}

	bool& CustomCursorsLoadedFlag()
	{
		static bool loaded = false;
		return loaded;
	}

	void ResetCustomCursorsCache()
	{
		CustomCursorsMap().clear();
		CustomCursorsLoadedFlag() = false;
	}

	const std::map<std::string, MouseCursor>& CustomCursors()
	{
		auto& cursors = CustomCursorsMap();
		bool& loaded = CustomCursorsLoadedFlag();
		if (!loaded)
		{
			loaded = true;
			if (INIBufferReader* reader = INI::GetSection(INI::Rules, "MouseCursors"))
			{
				reader->Raw().ForEachKey([&](const char* key)
				{
					if (!key || !*key)
					{
						return;
					}
					std::string value;
					if (reader->Raw().ReadRaw(key, value) && !value.empty())
					{
						cursors[uppercase(key)] = ParseCursorDef(value);
					}
				});
			}
		}
		return cursors;
	}

	MouseCursorType ResolveCursor(const std::string& name, MouseCursorType fallback)
	{
		if (name.empty())
		{
			return fallback;
		}

		const std::string key = uppercase(name);
		if (key == "ATTACK") return MouseCursorType::Attack;
		if (key == "ATTACKOUTOFRANGE") return MouseCursorType::AttackOutOfRange;
		if (key == "DEFAULT") return MouseCursorType::Default;
		if (key == "MOVE") return MouseCursorType::Move;
		if (key == "NOMOVE") return MouseCursorType::NoMove;
		if (key == "SELECT") return MouseCursorType::Select;
		if (key == "ENTER") return MouseCursorType::Enter;
		if (key == "NOENTER") return MouseCursorType::NoEnter;

		int numeric = 0;
		if (ParseCursorInt(name, numeric))
		{
			return static_cast<MouseCursorType>(numeric);
		}

		const auto& custom = CustomCursors();
		auto it = custom.find(key);
		if (it != custom.end())
		{
			MouseCursor* pCursor = const_cast<MouseCursor*>(&it->second);
			return reinterpret_cast<MouseCursorType&>(pCursor);
		}

		return BuiltinCursor(name) == MouseCursorType::Default ? fallback : BuiltinCursor(name);
	}

	void EnsureSkillCursorsResolved(const SkillTypeData* skill)
	{
		if (!skill || skill->CursorsResolved)
		{
			return;
		}
		skill->CursorsResolved = true;
		const MouseCursorType inRange = ResolveCursor(skill->CursorInRange, MouseCursorType::Attack);
		const MouseCursorType outOfRange = ResolveCursor(skill->CursorOutOfRange, MouseCursorType::AttackOutOfRange);
		const MouseCursorType noCast = ResolveCursor(skill->CursorNoCast, MouseCursorType::NoMove);
		skill->CachedCursorInRange = static_cast<uint32_t>(inRange);
		skill->CachedCursorOutOfRange = static_cast<uint32_t>(outOfRange);
		skill->CachedCursorNoCast = static_cast<uint32_t>(noCast);
	}

	MouseCursorType SkillCursorInRange(const SkillTypeData* skill)
	{
		if (!skill) return MouseCursorType::Attack;
		EnsureSkillCursorsResolved(skill);
		return static_cast<MouseCursorType>(skill->CachedCursorInRange);
	}

	MouseCursorType SkillCursorOutOfRange(const SkillTypeData* skill)
	{
		if (!skill) return MouseCursorType::AttackOutOfRange;
		EnsureSkillCursorsResolved(skill);
		return static_cast<MouseCursorType>(skill->CachedCursorOutOfRange);
	}

	MouseCursorType SkillCursorNoCast(const SkillTypeData* skill)
	{
		if (!skill) return MouseCursorType::NoMove;
		EnsureSkillCursorsResolved(skill);
		return static_cast<MouseCursorType>(skill->CachedCursorNoCast);
	}


}

namespace SkillUIDetail
{
	bool IsCommandButtonVisible(CommandButtonData* button, SkillStatus* ownerStatus, bool hasParentSet)
	{
		if (!button || !ownerStatus)
		{
			return false;
		}

		if (button->Action == CommandAction::CastSkill)
		{
			if (button->SkillId == 0
				|| !ownerStatus->HasSkill(button->SkillId)
				|| !ownerStatus->IsVisible(button->SkillId))
			{
				return false;
			}
			const SkillTypeData* skill = SkillTypeRegistry::Get(button->SkillId);
			if (!skill || ownerStatus->EvaluateAvailabilityRaw(skill) == SkillAvailability::Hide)
			{
				return false;
			}
		}
		else if (button->Action == CommandAction::OpenSet)
		{
			if (button->CommandSet.empty())
			{
				return false;
			}
		}
		else if (button->Action == CommandAction::Back || button->Action == CommandAction::Cancel)
		{
			if (!hasParentSet)
			{
				return false;
			}
		}
		else if (button->Action == CommandAction::Nothing)
		{
			// display-only button; no skill and no action
		}
		else
		{
			return false;
		}

		const bool requirementsOk = ownerStatus->CheckRequirements(
			button->RequireAE, button->RequireMark, button->RequireMode);
		return requirementsOk || button->OnFail != SkillOnFail::Hide;
	}

		CommandButtonData* PickSlotButton(const std::vector<std::string>& ids, SkillStatus* status, bool hasParentSet)
	{
		if (!status)
		{
			return nullptr;
		}
		CommandButtonData* fallback = nullptr;
		for (const std::string& id : ids)
		{
			CommandButtonData* button = CommandSetRegistry::GetButton(id);
			if (!button || !IsCommandButtonVisible(button, status, hasParentSet))
			{
				continue;
			}
			if (button->Action == CommandAction::CastSkill)
			{
				SkillTypeData* skill = SkillTypeRegistry::Get(button->SkillId);
				if (!skill)
				{
					continue;
				}
				const SkillAvailability availability = status->EvaluateAvailabilityRaw(skill);
				if (availability == SkillAvailability::Hide)
				{
					continue;
				}
				if (availability == SkillAvailability::Disable)
				{
					if (!fallback)
					{
						fallback = button;
					}
					continue;
				}
			}
			return button;
		}
		return fallback;
	}

}

uint64_t SkillUIManager::EnsurePanelId(SkillPanel& panel)
{
	if (!panel.Id)
	{
		panel.Id = this->NextPanelId++;
	}
	this->PanelsById[panel.Id] = &panel;
	return panel.Id;
}

uint64_t SkillUIManager::EnsureButtonId(SkillButton* button)
{
	if (!button)
	{
		return 0;
	}
	if (!button->ButtonId)
	{
		button->ButtonId = this->NextButtonId++;
	}
	this->ButtonsById[button->ButtonId] = button;
	return button->ButtonId;
}

void SkillUIManager::RefreshCostWatchers(const std::vector<TechnoClass*>& units)
{
	for (TechnoClass* unit : units)
	{
		SkillStatus* status = SkillStatus::From(unit);
		if (status)
		{
			status->UpdateCostWatchers();
		}
	}
}

void SkillUIManager::RemoveButtonSubscriptions(SkillButton* button, bool refreshWatchers)
{
	if (!button)
	{
		return;
	}
	std::vector<TechnoClass*> affectedUnits{};
	if (refreshWatchers && !button->SubscribedPairs.empty())
	{
		affectedUnits.reserve(button->SubscribedPairs.size());
	}
	for (const auto& [unitId, skillId] : button->SubscribedPairs)
	{
		if (refreshWatchers)
		{
			if (TechnoClass* unit = FindUnitById(unitId))
			{
				if (std::find(affectedUnits.begin(), affectedUnits.end(), unit) == affectedUnits.end())
				{
					affectedUnits.push_back(unit);
				}
			}
		}
		auto unitIt = this->Subscriptions.find(unitId);
		if (unitIt == this->Subscriptions.end())
		{
			continue;
		}
		auto skillIt = unitIt->second.find(skillId);
		if (skillIt == unitIt->second.end())
		{
			continue;
		}
		auto& refs = skillIt->second;
		refs.erase(std::remove_if(refs.begin(), refs.end(),
			[&](const SubscriptionRef& ref) { return ref.ButtonId == button->ButtonId; }),
			refs.end());
		if (refs.empty())
		{
			unitIt->second.erase(skillIt);
		}
		if (unitIt->second.empty())
		{
			this->Subscriptions.erase(unitIt);
		}
	}
	button->SubscribedPairs.clear();
	if (refreshWatchers)
	{
		for (TechnoClass* unit : this->ButtonUnits(button))
		{
			if (unit && std::find(affectedUnits.begin(), affectedUnits.end(), unit) == affectedUnits.end())
			{
				affectedUnits.push_back(unit);
			}
		}
		if (!affectedUnits.empty())
		{
			this->RefreshCostWatchers(affectedUnits);
		}
	}
}

void SkillUIManager::SyncButtonSubscriptions(SkillButton* button, bool refreshWatchers)
{
	if (!button)
	{
		return;
	}
	std::vector<TechnoClass*> affectedUnits{};
	if (refreshWatchers && !button->SubscribedPairs.empty())
	{
		affectedUnits.reserve(button->SubscribedPairs.size());
		for (const auto& [unitId, skillId] : button->SubscribedPairs)
		{
			(void)skillId;
			if (TechnoClass* unit = FindUnitById(unitId))
			{
				if (std::find(affectedUnits.begin(), affectedUnits.end(), unit) == affectedUnits.end())
				{
					affectedUnits.push_back(unit);
				}
			}
		}
	}

	this->RemoveButtonSubscriptions(button, false);
	SkillPanel* panel = button->GetPanel();
	if (!panel || !button->Button
		|| button->Button->Action != CommandAction::CastSkill
		|| !button->Button->SkillId)
	{
		if (refreshWatchers && !affectedUnits.empty())
		{
			this->RefreshCostWatchers(affectedUnits);
		}
		return;
	}

	this->EnsureButtonId(button);
	const uint64_t panelId = this->EnsurePanelId(*panel);
	const uint64_t skillId = button->Button->SkillId;
	const std::vector<TechnoClass*> currentUnits = this->ButtonUnits(button);
	button->SubscribedPairs.reserve(currentUnits.size());
	for (TechnoClass* unit : currentUnits)
	{
		if (!unit)
		{
			continue;
		}
		auto& refs = this->Subscriptions[unit->UniqueID][skillId];
		const bool exists = std::any_of(refs.begin(), refs.end(),
			[&](const SubscriptionRef& ref) { return ref.ButtonId == button->ButtonId; });
		if (!exists)
		{
			refs.push_back(SubscriptionRef{ panelId, button->ButtonId });
			button->SubscribedPairs.emplace_back(unit->UniqueID, skillId);
		}
		if (refreshWatchers
			&& std::find(affectedUnits.begin(), affectedUnits.end(), unit) == affectedUnits.end())
		{
			affectedUnits.push_back(unit);
		}
	}
	if (refreshWatchers && !affectedUnits.empty())
	{
		this->RefreshCostWatchers(affectedUnits);
	}
}

void SkillUIManager::RegisterPanelSubscriptions(SkillPanel& panel)
{
	if (!panel.Set)
	{
		return;
	}
	this->EnsurePanelId(panel);
	std::vector<TechnoClass*> affectedUnits{};
	auto collectAffected = [&](SkillButton* button)
	{
		if (!button)
		{
			return;
		}
		for (const auto& [unitId, skillId] : button->SubscribedPairs)
		{
			(void)skillId;
			if (TechnoClass* unit = FindUnitById(unitId))
			{
				if (std::find(affectedUnits.begin(), affectedUnits.end(), unit) == affectedUnits.end())
				{
					affectedUnits.push_back(unit);
				}
			}
		}
	};

	for (SkillButton* button : panel.Buttons)
	{
		collectAffected(button);
	}
	this->UnregisterPanelSubscriptions(panel, false);
	for (SkillButton* button : panel.Buttons)
	{
		this->SyncButtonSubscriptions(button, false);
		collectAffected(button);
	}
	if (!affectedUnits.empty())
	{
		this->RefreshCostWatchers(affectedUnits);
	}
}

void SkillUIManager::UnregisterPanelSubscriptions(SkillPanel& panel, bool refreshWatchers)
{
	if (!panel.Id)
	{
		return;
	}
	std::vector<TechnoClass*> units{};
	for (SkillButton* button : panel.Buttons)
	{
		if (!button)
		{
			continue;
		}
		if (refreshWatchers)
		{
			for (const auto& [unitId, skillId] : button->SubscribedPairs)
			{
				(void)skillId;
				if (TechnoClass* unit = FindUnitById(unitId))
				{
					if (std::find(units.begin(), units.end(), unit) == units.end())
					{
						units.push_back(unit);
					}
				}
			}
			for (TechnoClass* unit : this->ButtonUnits(button))
			{
				if (unit && std::find(units.begin(), units.end(), unit) == units.end())
				{
					units.push_back(unit);
				}
			}
		}
		this->RemoveButtonSubscriptions(button, false);
	}
	if (refreshWatchers && !units.empty())
	{
		this->RefreshCostWatchers(units);
	}
}

bool SkillUIManager::IsUnitReported(TechnoClass* unit)
{
	if (!unit)
	{
		return false;
	}
	auto unitIt = SkillUIManager::Instance.Subscriptions.find(unit->UniqueID);
	return unitIt != SkillUIManager::Instance.Subscriptions.end()
		&& !unitIt->second.empty();
}

bool SkillUIManager::ShouldReport(TechnoClass* unit, uint64_t skillId)
{
	if (!unit || !skillId)
	{
		return false;
	}
	auto unitIt = SkillUIManager::Instance.Subscriptions.find(unit->UniqueID);
	if (unitIt == SkillUIManager::Instance.Subscriptions.end())
	{
		return false;
	}
	auto skillIt = unitIt->second.find(skillId);
	return skillIt != unitIt->second.end() && !skillIt->second.empty();
}

void SkillUIManager::EnqueueReport(TechnoClass* unit, uint64_t skillId,
	int oldValue, int newValue, bool structural, const char* source,
	SkillUiChangeKind kind)
{
	if (!unit)
	{
		return;
	}
	const UnitKey key = SkillUIManager::MakeUnitKey(unit);
	for (SkillUiEvent& event : SkillUIManager::Instance.SkillUiEvents)
	{
		if (event.Type == SkillUiEventType::SkillReport
			&& event.Key == key && event.SkillId == skillId)
		{
			event.NewValue = newValue;
			event.Structural = event.Structural || structural;
			event.Source = source;
			const bool newMembership = kind == SkillUiChangeKind::SkillGrant
				|| kind == SkillUiChangeKind::SkillRevoke;
			const bool oldMembership = event.Kind == SkillUiChangeKind::SkillGrant
				|| event.Kind == SkillUiChangeKind::SkillRevoke;
			if (newMembership || !oldMembership)
			{
				event.Kind = kind;
			}
			return;
		}
	}
	SkillUiEvent event{};
	event.Type = SkillUiEventType::SkillReport;
	event.Key = key;
	event.UnitId = unit ? unit->UniqueID : 0;
	event.SkillId = skillId;
	event.OldValue = oldValue;
	event.NewValue = newValue;
	event.Structural = structural;
	event.Source = source;
	event.Kind = kind;
	SkillUIManager::Instance.SkillUiEvents.push_back(event);
}

namespace SkillUIDetail
{
SkillContribution BuildContribution(TechnoClass* unit, SkillStatus* status,
	uint64_t skillId, SkillRuntime* runtime, const SkillTypeData* data)
{
	SkillContribution contribution{};
	contribution.Unit = UnitKey(unit);
	contribution.SkillId = skillId;
	status->EvaluateUiVisibilityAndCast(data, *runtime,
		contribution.Visible, contribution.CanCast);
	contribution.AutoCast = runtime->AutoCastEnabled;
	contribution.Charges = status->GetEffectiveChargeCount(data, *runtime);
	contribution.EffectiveMaxCharges = status->GetEffectiveMaxCharges(data, *runtime);
	int blockingCooldown = 0;
	int rechargeRemain = 0;
	int rechargeDuration = 0;
	status->GetEffectiveClockState(data, *runtime,
		blockingCooldown, rechargeRemain, rechargeDuration);
	(void)blockingCooldown;
	contribution.ChargeRemain = std::max(0, rechargeRemain);
	contribution.ChargeDuration = std::max(0, rechargeDuration);
	const int frame = static_cast<int>(Unsorted::CurrentFrame);
	if (rechargeRemain > 0)
	{
		contribution.ChargeDeadline = frame + rechargeRemain;
	}
	contribution.Production = IsProductionSkill(data);
	if (contribution.Production)
	{
		contribution.Orders = status->GetProductionOrderCount(skillId);
		contribution.Active = status->IsProductionActive(skillId) ? 1 : 0;
		contribution.Held = status->IsProductionHeld(skillId) ? 1 : 0;
		contribution.NoFunds = status->IsProductionNoFunds(skillId) ? 1 : 0;
		contribution.Ready = status->GetProductionReadyCount(skillId);
		contribution.Progress = status->GetProductionProgress(skillId);
		contribution.ProductionDuration = status->GetProductionDuration(skillId);
		if (contribution.Active > 0
			&& contribution.ProductionDuration > contribution.Progress)
		{
			contribution.ProductionDeadline = frame
				+ contribution.ProductionDuration - contribution.Progress;
		}
	}
	return contribution;
}

}

static bool UnitBelongsToButtonPanel(SkillButton* button, TechnoClass* unit)
{
	if (!button || !button->GetPanel() || !unit)
	{
		return false;
	}
	if (!button->GetPanel()->Global
		&& !SkillUIManager::Instance.IsUnitSelected(unit))
	{
		return false;
	}
	auto group = SkillUIManager::Instance.Groups.find(button->GetPanel()->Group);
	return group != SkillUIManager::Instance.Groups.end()
		&& group->second.Members.find(SkillUIManager::MakeUnitKey(unit))
			!= group->second.Members.end();
}

void SkillUIManager::OnSkillChanged(TechnoClass* unit, uint64_t skillId,
	bool structural, SkillUiChangeKind kind)
{
	if (!unit)
	{
		return;
	}
	SkillUIManager::Instance.ClearClientCasterReservation(unit->UniqueID, skillId);
	if (!skillId)
	{
		if (structural)
		{
			SkillUIManager::Instance.RefreshGlobalForUnit(unit);
			SkillUIManager::Instance.RefreshLocalForUnit(unit);
		}
		return;
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (!status)
	{
		return;
	}
	if (!status->HasSkill(skillId))
	{
		std::vector<SkillButton*> buttons = SkillUIManager::Instance.ButtonsForSkill(skillId);
		if (!buttons.empty())
		{
			for (SkillButton* button : buttons)
			{
				if (!button || !button->Button || button->Button->SkillId != skillId)
				{
					continue;
				}
				SkillUIManager::Instance.ReindexButtonUnits(button);
				button->RemoveContribution(unit);
			}
		}
		if (SkillUIManager::Instance.Targeting
			|| SkillUIManager::Instance.PlacementMode)
		{
			const bool affectsTarget = skillId == 0
				|| skillId == SkillUIManager::Instance.TargetingSkill;
			if (affectsTarget)
			{
				auto& pool = SkillUIManager::Instance.TargetingPool;
				pool.erase(std::remove(pool.begin(), pool.end(), UnitKey(unit)), pool.end());
				if (!pool.empty())
				{
					SkillUIManager::Instance.RefreshTargetingCounters();
				}
			}
		}
		if (structural)
		{
			SkillUIManager::Instance.RefreshLocalForUnit(unit);
		}
		return;
	}
	SkillRuntime* runtime = status->GetRuntime(skillId);
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!runtime || !data)
	{
		return;
	}
	SkillContribution contribution = BuildContribution(unit, status, skillId, runtime, data);
	SkillUIManager::Instance.SyncRuntimeContribution(unit, skillId);

	int blockingCooldown = 0;
	int unusedRecharge = 0;
	int unusedDuration = 0;
	status->GetEffectiveClockState(data, *runtime,
		blockingCooldown, unusedRecharge, unusedDuration);
	const UnitKey unitKey = MakeUnitKey(unit);
	const int deadline = static_cast<int>(Unsorted::CurrentFrame)
		+ blockingCooldown;
	for (auto& [groupId, group] : SkillUIManager::Instance.Groups)
	{
		(void)groupId;
		if (group.Members.find(unitKey) == group.Members.end())
		{
			continue;
		}
		if (blockingCooldown > 0)
		{
			group.Cooldowns.Push(skillId, unitKey, deadline);
		}
		else
		{
			group.Cooldowns.Erase(skillId, unitKey);
		}
	}

	if (structural
		&& (kind == SkillUiChangeKind::SkillGrant
			|| kind == SkillUiChangeKind::SkillRevoke))
	{
		SkillUIManager::Instance.RefreshLocalForUnit(unit);
	}
	if (SkillUIManager::Instance.Targeting
		&& SkillUIManager::Instance.TargetingSkill == skillId)
	{
		auto& pool = SkillUIManager::Instance.TargetingPool;
		auto it = std::find(pool.begin(), pool.end(), UnitKey(unit));
		const bool stillHasSkill = status && status->HasSkill(skillId);
		if (!stillHasSkill && it != pool.end())
		{
			pool.erase(it);
		}
	}

	std::vector<SkillButton*> buttons{};
	if (structural)
	{
		buttons = SkillUIManager::Instance.ButtonsForSkill(skillId);
	}
	else
	{
		auto unitIt = SkillUIManager::Instance.Subscriptions.find(unit->UniqueID);
		if (unitIt != SkillUIManager::Instance.Subscriptions.end())
		{
			auto skillIt = unitIt->second.find(skillId);
			if (skillIt != unitIt->second.end())
			{
				for (const SubscriptionRef& ref : skillIt->second)
				{
					if (SkillUIManager::Instance.FindButtonById(ref.ButtonId)
						&& std::find(buttons.begin(), buttons.end(), SkillUIManager::Instance.FindButtonById(ref.ButtonId)) == buttons.end())
					{
						buttons.push_back(SkillUIManager::Instance.FindButtonById(ref.ButtonId));
					}
				}
			}
		}
	}
	buttons.erase(
		std::remove_if(buttons.begin(), buttons.end(),
			[&](SkillButton* button)
			{
				return !UnitBelongsToButtonPanel(button, unit);
			}),
		buttons.end());
	if (buttons.empty())
	{
		return;
	}
	for (SkillButton* button : buttons)
	{
		if (!button || !button->Button || button->Button->SkillId != skillId)
		{
			continue;
		}
		button->ApplyContribution(unit, &contribution);
	}

}

namespace SkillUIDetail
{
SkillAggregate BuildButtonAggregate(
	const ButtonRuntime& button, uint64_t skillId)
{
	SkillAggregate aggregate{};
	for (const auto& [key, contribution] : button.Contributions)
	{
		(void)key;
		if (contribution.SkillId != skillId)
		{
			continue;
		}
		aggregate.Visible = aggregate.Visible || contribution.Visible;
		aggregate.CanCast = aggregate.CanCast || contribution.CanCast;
		TechnoClass* contributionUnit = contribution.Unit.Resolve();
		if (contribution.CanCast && contributionUnit
			&& contributionUnit->IsOwnedByCurrentPlayer)
		{
			aggregate.OwnerCanCast = true;
		}
		if (contribution.Visible && contributionUnit
			&& contributionUnit->IsAlive && !contributionUnit->InLimbo)
		{
			aggregate.TotalCharges += contribution.Charges;
			aggregate.TotalMaxCharges += contribution.EffectiveMaxCharges;
		}
		const int inFlight = (contribution.Active > 0 || contribution.Held > 0
			|| contribution.NoFunds > 0) ? 1 : 0;
		aggregate.TotalOrders += contribution.Orders + inFlight;
		aggregate.TotalActive += contribution.Active;
		aggregate.TotalHeld += contribution.Held;
		aggregate.TotalNoFunds += contribution.NoFunds;
		aggregate.TotalReady += contribution.Ready;
		if (contribution.Visible && contribution.AutoCast)
		{
			++aggregate.TotalAutoCast;
		}
	}
	if (aggregate.TotalHeld > 0)
	{
		aggregate.ProdState = SkillProductionState::OnHoldManual;
	}
	else if (aggregate.TotalActive > 0)
	{
		aggregate.ProdState = SkillProductionState::Producing;
	}
	else if (aggregate.TotalNoFunds > 0)
	{
		aggregate.ProdState = SkillProductionState::OnHoldNoFunds;
	}
	else if (aggregate.TotalReady > 0)
	{
		aggregate.ProdState = SkillProductionState::Ready;
	}
	return aggregate;
}

}

void SkillUIManager::SyncRuntimeContribution(TechnoClass* unit, uint64_t skillId,
	bool markDirty)
{
	if (!markDirty || !unit || !skillId)
	{
		return;
	}
	const UnitKey key = MakeUnitKey(unit);
	for (auto& [groupId, group] : this->Groups)
	{
		(void)groupId;
		if (group.Members.find(key) != group.Members.end())
		{
			group.Dirty = true;
		}
	}
}

ButtonRuntime* SkillUIManager::EnsureButtonRuntime(const std::string& groupId,
	CommandButtonData* button)
{
	if (groupId.empty() || !button)
	{
		return nullptr;
	}
	auto group = this->Groups.find(groupId);
	if (group == this->Groups.end())
	{
		return nullptr;
	}
	for (ButtonRuntime& runtime : group->second.Buttons)
	{
		if (runtime.Button == button)
		{
			return &runtime;
		}
	}
	ButtonRuntime created{};
	created.SkillId = button->SkillId;
	created.Button = button;
	this->AnyButtonDirty = true;
	group->second.Buttons.push_back(std::move(created));
	return &group->second.Buttons.back();
}

const ButtonRuntime* SkillUIManager::FindButtonRuntime(
	const std::string& groupId, CommandButtonData* button) const
{
	if (groupId.empty() || !button)
	{
		return nullptr;
	}
	auto group = this->Groups.find(groupId);
	if (group == this->Groups.end())
	{
		return nullptr;
	}
	for (const ButtonRuntime& runtime : group->second.Buttons)
	{
		if (runtime.Button == button)
		{
			return &runtime;
		}
	}
	return nullptr;
}

void SkillUIManager::DetachReferences()
{
	// Registries are about to be cleared. Tear down every panel/button/reference
	// first so no UI object can read a dead CommandSetData/SkillTypeData.
	this->InitClear();
}

void SkillUIManager::InitClear()
{
	ClearSkillPreviewResourceCache();
	ClearPanelPaletteCache();
	ResetCustomCursorsCache();
	ClearLiveUnitIndex();
	ResetRangeCircleGeometryCache();
	this->RetiredUnits.clear();
	this->Input.OnScenarioClear();
	this->ClearAllClientCasterReservations();
	this->ResetTargetingState();
	SkillStatus::ClearReportCaches();
	this->ClearCurrentButton();
	OriginalSidebar::Reset();
	for (SkillPanel& panel : this->Panels)
	{
		this->ReleasePanelButtons(panel);
		if (panel.Bar)
		{
			SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen, false);
			GameDelete(panel.Bar);
			panel.Bar = nullptr;
		}
	}
	this->Panels.clear();
	this->PanelsById.clear();
	this->ButtonsById.clear();
	this->ActivePanels.clear();
	this->Subscriptions.clear();

	this->SkillUiEvents.clear();
	this->GroupPresets.clear();
	this->Groups.clear();
	this->GroupCreationOrder.clear();
	this->UnitCreationOrder.clear();
	this->NextUnitCreationOrder = 0;
	this->GlobalCarrierIndex.clear();
	this->DirtyGlobalGroups.clear();
	this->DirtyGlobalGroups.insert(this->GlobalAllGroupsKey);
	this->InvalidateMask = 0;
	this->GlobalSetsReady = false;
	this->AnyButtonDirty = false;
	this->HasUnitAnchoredPanels = false;
	this->DisplayedGroup.clear();
	this->DisplayPinned = false;
	this->Visible = false;
	this->SelectedUnits.clear();
	this->SelectedUnitIds.clear();
	this->LastSelectedCount = -1;
	this->ActiveOverrides.clear();
	this->DefaultPassengerSets.clear();
	this->DrawDefaultBackground = true;
}

void SkillUIManager::EnsureDynamicPanel(SkillPanel& panel)
{
	if (panel.Bar)
	{
		return;
	}
	const bool global = panel.Global;
	panel.Bar = GameCreate<SkillBar>(0, 0, 10, 10);
	if (panel.Bar)
	{
		panel.Bar->PanelId = this->EnsurePanelId(panel);
		panel.Bar->GlobalPanel = global;
		panel.Bar->SetUiHidden(true);
		SetGadgetInGScreen(panel.Bar, panel.Bar->InGScreen,
			panel.Presentation == SkillPanelPresentation::Screen);
	}
}

void SkillUIManager::InitIO()
{
	this->InitClear();

	INIBufferReader* reader = INI::GetSection(INI::Rules, "SkillUI");
	auto appendUniqueSets = [&](const std::vector<std::string>& list)
	{
		for (const std::string& item : list)
		{
			if (item.empty())
			{
				continue;
			}
			const bool exists = std::any_of(
				this->DefaultPassengerSets.begin(), this->DefaultPassengerSets.end(),
				[&](const std::string& existing)
				{
					return _stricmp(existing.c_str(), item.c_str()) == 0;
				});
			if (!exists)
			{
				this->DefaultPassengerSets.push_back(item);
			}
		}
	};
	if (General::Data())
	{
		appendUniqueSets(General::Data()->DefaultPassengerSets);
	}
	if (reader)
	{
		this->ButtonWidth = reader->Get("UI.ButtonWidth", this->ButtonWidth);
		this->ButtonHeight = reader->Get("UI.ButtonHeight", this->ButtonHeight);
		this->Spacing = reader->Get("UI.Spacing", this->Spacing);
		this->FocusKey = reader->Get("UI.FocusKey", this->FocusKey);
		bool drawDefaultBg = this->DrawDefaultBackground;
		if (reader->TryGet("UI.DrawBackground", drawDefaultBg)
			|| reader->TryGet("UI.SystemBackground", drawDefaultBg)
			|| reader->TryGet("UI.DefaultBackground", drawDefaultBg))
		{
			this->DrawDefaultBackground = drawDefaultBg;
		}
		appendUniqueSets(reader->GetList<std::string>("DefaultPassengerSet", std::vector<std::string>{}));
		appendUniqueSets(reader->GetList<std::string>("DefaultPassengerSets", std::vector<std::string>{}));
		appendUniqueSets(reader->GetList<std::string>("UI.PassengerSet", std::vector<std::string>{}));
		appendUniqueSets(reader->GetList<std::string>("UI.PassengerSets", std::vector<std::string>{}));
	}

	this->ButtonWidth = ClampInt(this->ButtonWidth, 16, 128);
	this->ButtonHeight = ClampInt(this->ButtonHeight, 16, 128);
	this->Spacing = ClampInt(this->Spacing, 0, 32);
	this->FocusKey = ClampInt(this->FocusKey, 1, 255);

	SkillValidate::ValidateLoadedRules(this->DefaultPassengerSets);
}

void SkillUIManager::RemoveUnit(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	UnindexLiveUnit(unit);
	const UnitKey removalKey = MakeUnitKey(unit);
	if (this->RetiredUnits.find(removalKey) != this->RetiredUnits.end())
	{
		return;
	}
	this->RetiredUnits.insert(removalKey);
	SkillStatus::OnObjectRemoved(unit);
	this->SkillUiEvents.erase(
		std::remove_if(this->SkillUiEvents.begin(), this->SkillUiEvents.end(),
			[&](const SkillUiEvent& event)
			{
				return event.Key == removalKey;
			}),
		this->SkillUiEvents.end());
	const bool tracked =
		this->Subscriptions.find(unit->UniqueID) != this->Subscriptions.end()
		|| this->IsUnitSelected(removalKey)
		|| std::find(this->TargetingPool.begin(), this->TargetingPool.end(), removalKey)
			!= this->TargetingPool.end()
		|| this->GlobalCarrierIndex.find(removalKey) != this->GlobalCarrierIndex.end()
		|| !this->ButtonsForUnit(unit).empty()
		|| std::any_of(this->Groups.begin(), this->Groups.end(),
			[&](const auto& entry)
			{
				return entry.second.Members.find(removalKey) != entry.second.Members.end();
			});
	if (!tracked)
	{
		this->UnitCreationOrder.erase(removalKey);
		return;
	}

	this->RemoveLocalUnit(unit);
	auto removeUnitKey = [&](std::vector<UnitKey>& units)
	{
		units.erase(std::remove(units.begin(), units.end(), removalKey), units.end());
	};
	const std::vector<SkillButton*> buttons = this->ButtonsForUnit(unit);
	if (!buttons.empty())
	{
		for (SkillButton* button : buttons)
		{
			if (!button)
			{
				continue;
			}
			button->RemoveContribution(unit);
			this->ReindexButtonUnits(button);
		}
	}

	this->Subscriptions.erase(unit->UniqueID);
	SkillUIManager::UnregisterGlobalUnit(unit);
	this->Invalidate(SkillInvalidateReason::LocalGroups);
	removeUnitKey(this->SelectedUnits);
	this->SelectedUnitIds.erase(removalKey.UniqueID);
	const bool hadTargetState = this->Targeting || this->PlacementMode;
	removeUnitKey(this->TargetingPool);
	if (hadTargetState && !this->TargetingPool.empty())
	{
		this->RefreshTargetingCounters();
	}
}

void SkillUIManager::Hide()
{
	this->CancelPendingForUnits();
	this->ResetTargetingState();
	this->Subscriptions.clear();
	this->SkillUiEvents.erase(
		std::remove_if(this->SkillUiEvents.begin(), this->SkillUiEvents.end(),
			[](const SkillUiEvent& event)
			{
				return event.Type == SkillUiEventType::SkillReport;
			}),
		this->SkillUiEvents.end());
	this->ActiveOverrides.clear();
	this->CommitPresentationState(true);
	OriginalSidebar::Invalidate();
}

bool SkillUIManager::IsGameplayMouseAllowed()
{
	return Game::IsActive
		&& IsGameWindowForeground()
		&& Make_Global<int>(0xA8ED8C) == 0
		&& !Make_Global<bool>(0xA8ED9C);
}

bool SkillUIManager::IsGameplayKeyboardAllowed()
{
	return IsGameplayMouseAllowed()
		&& !MessageListClass::Instance.IsEdit;
}

bool SkillInputSnapshot::IsKeyDownNow(int vk)
{
	return vk > 0 && vk < 256 && ((GetAsyncKeyState(vk) & 0x8000) != 0);
}

bool SkillInputSnapshot::IsRightMouseDownNow()
{
	return (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
}

bool SkillInputSnapshot::IsForceFireKeyDownNow()
{
	return (InputManagerClass::Instance && InputManagerClass::Instance->IsForceFireKeyPressed())
		|| ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
}

void SkillInputSnapshot::Reset()
{
	this->ResetAll();
}

void SkillInputSnapshot::SampleFrame(int focusVk)
{
	const bool mouseAllowed = SkillUIManager::IsGameplayMouseAllowed();
	const bool keyboardAllowed = mouseAllowed && !MessageListClass::Instance.IsEdit;
	SkillLogic::InputSnapshotCore::SampleFrame(
		focusVk, mouseAllowed, keyboardAllowed, &SkillInputSnapshot::IsKeyDownNow);
}

bool SkillInputSnapshot::ConsumeKeyPressed(int vk)
{
	return SkillLogic::InputSnapshotCore::ConsumeKeyPressed(
		vk, &SkillInputSnapshot::IsKeyDownNow);
}

bool SkillInputSnapshot::IsShiftHeld() const
{
	return this->InRenderTick ? this->ShiftDown : IsKeyDownNow(VK_SHIFT);
}

namespace SkillUIDetail
{
int CountContainerMembers(const TechnoClass* unit)
{
	if (!unit)
	{
		return 0;
	}
	int count = std::max(0, unit->Passengers.NumPassengers);
	if (const BuildingClass* bld = abstract_cast<const BuildingClass*>(unit))
	{
		count += std::max(0, bld->Occupants.Count);
	}
	return count;
}

bool IsPotentialContainerTechno(const TechnoClass* unit)
{
	if (!unit)
	{
		return false;
	}
	if (CountContainerMembers(unit) > 0)
	{
		return true;
	}
	if (const TechnoTypeClass* type = unit->GetTechnoType())
	{
		if (type->Passengers > 0)
		{
			return true;
		}
	}
	if (const BuildingClass* bld = abstract_cast<const BuildingClass*>(unit))
	{
		if (const BuildingTypeClass* bType = bld->Type)
		{
			if (bType->CanBeOccupied || bType->MaxNumberOccupants > 0
				|| bType->InfantryAbsorb || bType->UnitAbsorb)
			{
				return true;
			}
		}
	}
	return false;
}

const std::vector<std::string>& EffectiveDefaultPassengerSets()
{
	if (!SkillUIManager::Instance.DefaultPassengerSets.empty())
	{
		return SkillUIManager::Instance.DefaultPassengerSets;
	}
	static const std::vector<std::string> empty{};
	return General::Data() ? General::Data()->DefaultPassengerSets : empty;
}

bool UnitOwnsCommandSet(TechnoClass* unit, const CommandSetData* set)
{
	if (!unit || !set)
	{
		return false;
	}
	auto matches = [&](const std::string& id)
	{
		CommandSetData* candidate = CommandSetRegistry::GetOrRegister(id);
		return candidate && (candidate == set
			|| (!candidate->ID.empty() && candidate->ID == set->ID));
	};
	TechnoTypeExt* typeData =
		GetSkillTechnoTypeExt(unit->GetTechnoType());
	if (typeData)
	{
		for (const std::string& id : typeData->CommandSets)
		{
			if (matches(id))
			{
				return true;
			}
		}
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (status)
	{
		for (const std::string& id : status->GetGrantedCommandSets())
		{
			if (matches(id))
			{
				return true;
			}
		}
	}
	if (set->ShowPassengers && IsPotentialContainerTechno(unit))
	{
		for (const std::string& id : EffectiveDefaultPassengerSets())
		{
			if (matches(id))
			{
				return true;
			}
		}
	}
	return false;
}

bool UnitHasRevealSet(TechnoClass* unit)
{
	if (!unit)
	{
		return false;
	}
	auto reveals = [&](const std::string& id, bool requirePassengerSet)
	{
		CommandSetData* set = CommandSetRegistry::GetOrRegister(id);
		return set && set->RevealToAll && (!requirePassengerSet || set->ShowPassengers);
	};
	TechnoTypeExt* typeData =
		GetSkillTechnoTypeExt(unit->GetTechnoType());
	if (typeData)
	{
		for (const std::string& id : typeData->CommandSets)
		{
			if (reveals(id, false))
			{
				return true;
			}
		}
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (status)
	{
		for (const std::string& id : status->GetGrantedCommandSets())
		{
			if (reveals(id, false))
			{
				return true;
			}
		}
	}
	if (IsPotentialContainerTechno(unit))
	{
		for (const std::string& id : EffectiveDefaultPassengerSets())
		{
			if (reveals(id, true))
			{
				return true;
			}
		}
	}
	return false;
}

bool IsPanelUnit(TechnoClass* unit)
{
	return unit && unit->IsAlive && !unit->InLimbo
		&& unit->IsOwnedByCurrentPlayer;
}

bool IsLocalPanelUnit(TechnoClass* unit)
{
	return unit && unit->IsAlive && !unit->InLimbo
		&& (unit->IsOwnedByCurrentPlayer || UnitHasRevealSet(unit));
}

bool UnitMatchesSet(TechnoClass* unit, const CommandSetData* set)
{
	return unit && set && unit->IsAlive && !unit->InLimbo
		&& (unit->IsOwnedByCurrentPlayer
			|| (set->RevealToAll && UnitOwnsCommandSet(unit, set)));
}

bool UnitMatchesPanelSets(TechnoClass* unit,
	const std::vector<CommandSetData*>& sets)
{
	if (!unit || !unit->IsAlive || unit->InLimbo)
	{
		return false;
	}
	if (unit->IsOwnedByCurrentPlayer)
	{
		return true;
	}
	for (CommandSetData* set : sets)
	{
		if (set && set->RevealToAll && UnitOwnsCommandSet(unit, set))
		{
			return true;
		}
	}
	return false;
}

bool SetHasVisibleContribution(TechnoClass* unit, CommandSetData* set)
{
	if (!unit || !set)
	{
		return false;
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (!status)
	{
		return false;
	}
	if (set->Collector)
	{
		for (CommandButtonData* button : CommandSetRegistry::GetCollectorButtons(*set))
		{
			if (status->HasSkill(button->SkillId)
				&& IsCommandButtonVisible(button, status, true))
			{
				return true;
			}
		}
		return false;
	}
	auto visible = [&](const std::string& buttonId)
	{
		CommandButtonData* button = CommandSetRegistry::GetButton(buttonId);
		if (!button || !button->SkillId)
		{
			return false;
		}
		return status->GetRuntime(button->SkillId)
			&& status->IsVisible(button->SkillId);
	};
	for (const std::string& id : set->Buttons)
	{
		if (visible(id))
		{
			return true;
		}
	}
	for (const auto& [slot, ids] : set->SlotButtons)
	{
		(void)slot;
		for (const std::string& id : ids)
		{
			if (visible(id))
			{
				return true;
			}
		}
	}
	return false;
}

std::string NormalizeGroupId(const std::string& value)
{
	size_t begin = 0;
	while (begin < value.size() && (value[begin] == ' ' || value[begin] == '\t'))
	{
		++begin;
	}
	size_t end = value.size();
	while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t'))
	{
		--end;
	}
	return begin == end ? std::string("default") : value.substr(begin, end - begin);
}

}

namespace
{
	std::unordered_map<DWORD, TechnoClass*> g_LiveUnitsById{};
	int g_LastSyncedScenarioUniqueId = -1;
	bool g_LiveUnitIndexPopulated = false;
}

void SkillUIManager::IndexLiveUnit(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	const DWORD id = unit->UniqueID;
	if (id != 0 && id != static_cast<DWORD>(-1))
	{
		g_LiveUnitsById[id] = unit;
	}
}

void SkillUIManager::UnindexLiveUnit(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	const DWORD id = unit->UniqueID;
	if (id == 0 || id == static_cast<DWORD>(-1))
	{
		return;
	}
	auto it = g_LiveUnitsById.find(id);
	if (it != g_LiveUnitsById.end() && it->second == unit)
	{
		g_LiveUnitsById.erase(it);
	}
}

void SkillUIManager::ClearLiveUnitIndex()
{
	g_LiveUnitsById.clear();
	g_LastSyncedScenarioUniqueId = -1;
	g_LiveUnitIndexPopulated = false;
}

UnitKey SkillUIManager::MakeUnitKey(TechnoClass* unit)
{
	return UnitKey(unit ? unit->UniqueID : 0);
}

TechnoClass* SkillUIManager::FindUnitById(DWORD uniqueId)
{
	if (!uniqueId || uniqueId == static_cast<DWORD>(-1) || false)
	{
		return nullptr;
	}

	auto it = g_LiveUnitsById.find(uniqueId);
	if (it != g_LiveUnitsById.end())
	{
		TechnoClass* unit = it->second;
		if (unit && unit->UniqueID == uniqueId)
		{
			return unit;
		}
		g_LiveUnitsById.erase(it);
	}

	const int currentScenUid = ScenarioClass::Instance
		? ScenarioClass::Instance->UniqueID : -1;
	if (g_LiveUnitIndexPopulated && currentScenUid >= 0
		&& (currentScenUid == g_LastSyncedScenarioUniqueId
			|| static_cast<int>(uniqueId) <= g_LastSyncedScenarioUniqueId))
	{
		return nullptr;
	}

	g_LiveUnitsById.reserve(static_cast<size_t>(std::max(0, TechnoClass::Array.Count)));
	TechnoClass* found = nullptr;
	for (int i = 0; i < TechnoClass::Array.Count; ++i)
	{
		TechnoClass* unit = TechnoClass::Array.Items[i];
		if (!unit)
		{
			continue;
		}
		const DWORD id = unit->UniqueID;
		if (id != 0 && id != static_cast<DWORD>(-1))
		{
			g_LiveUnitsById[id] = unit;
			if (id == uniqueId)
			{
				found = unit;
			}
		}
	}
	g_LiveUnitIndexPopulated = true;
	g_LastSyncedScenarioUniqueId = currentScenUid;
	return found;
}

TechnoClass* UnitKey::Resolve() const
{
	return SkillUIManager::FindUnitById(this->UniqueID);
}

HouseClass* SkillUIManager::FindHouseById(DWORD uniqueId)
{
	if (!uniqueId || false)
	{
		return nullptr;
	}
	for (int i = 0; i < HouseClass::Array.Count; ++i)
	{
		HouseClass* house = HouseClass::Array.Items[i];
		if (house && house->UniqueID == uniqueId)
		{
			return house;
		}
	}
	return nullptr;
}

static void AddGroupPresetFromSet(GroupPreset& group, const CommandSetData* set);

GroupRuntime* SkillUIManager::FindOrCreateGroup(const std::string& groupId,
	bool global, CommandSetData* seedSet)
{
	const std::string normalized = NormalizeGroupId(groupId);
	auto runtime = this->Groups.find(normalized);
	if (runtime != this->Groups.end())
	{
		if (runtime->second.Global != global)
		{
			++this->GroupInvariantFailures;
			static std::set<std::string> reported{};
			const std::string reportKey = normalized
				+ (global ? "|global" : "|local");
			if (reported.insert(reportKey).second)
			{
				Debug::Log("[SkillUI] group scope conflict group=%s set=%s requested=%s\n",
					normalized.c_str(), seedSet ? seedSet->ID.c_str() : "",
					global ? "global" : "local");
			}
			return nullptr;
		}
		if (seedSet)
		{
			auto preset = this->GroupPresets.find(normalized);
			if (preset != this->GroupPresets.end())
			{
				AddGroupPresetFromSet(preset->second, seedSet);
			}
		}
		return &runtime->second;
	}

	auto preset = this->GroupPresets.find(normalized);
	if (preset == this->GroupPresets.end())
	{
		GroupPreset created{};
		created.GroupId = normalized;
		preset = this->GroupPresets.emplace(normalized, std::move(created)).first;
	}
	if (seedSet)
	{
		AddGroupPresetFromSet(preset->second, seedSet);
	}
	if (std::find(this->GroupCreationOrder.begin(), this->GroupCreationOrder.end(), normalized)
		== this->GroupCreationOrder.end())
	{
		this->GroupCreationOrder.push_back(normalized);
	}

	GroupRuntime created{};
	created.Global = global;
	created.PresetId = normalized;
	for (const ButtonPreset& button : preset->second.Buttons)
	{
		ButtonRuntime runtimeButton{};
		runtimeButton.SkillId = button.SkillId;
		runtimeButton.Button = button.Button;
		created.Buttons.push_back(std::move(runtimeButton));
	}
	if (!preset->second.Buttons.empty())
	{
		this->AnyButtonDirty = true;
	}
	auto inserted = this->Groups.emplace(normalized, std::move(created)).first;
	return &inserted->second;
}

std::vector<TechnoClass*> SkillUIManager::ActivePanelUnits() const
{
	std::vector<TechnoClass*> units{};
	if (this->DisplayedGroup.empty())
	{
		return units;
	}
	auto group = this->Groups.find(this->DisplayedGroup);
	if (group == this->Groups.end())
	{
		return units;
	}
	for (const UnitKey& key : group->second.MemberOrder)
	{
		auto member = group->second.Members.find(key);
		if (member != group->second.Members.end() && IsPanelUnit(key.Resolve()))
		{
			units.push_back(key.Resolve());
		}
	}
	return units;
}

TechnoClass* SkillUIManager::GroupFocus(const std::string& groupId) const
{
	if (groupId.empty())
	{
		return nullptr;
	}
	auto group = this->Groups.find(groupId);
	if (group == this->Groups.end())
	{
		return nullptr;
	}
	if (group->second.Focus.IsValid()
		&& group->second.Members.find(group->second.Focus)
			!= group->second.Members.end()
		&& IsPanelUnit(group->second.Focus.Resolve()))
	{
		return group->second.Focus.Resolve();
	}
	for (const UnitKey& key : group->second.MemberOrder)
	{
		if (group->second.Members.find(key) != group->second.Members.end()
			&& IsPanelUnit(key.Resolve()))
		{
			return key.Resolve();
		}
	}
	return nullptr;
}

TechnoClass* SkillUIManager::FirstSelectedGroupMember(
	const std::string& groupId) const
{
	if (groupId.empty())
	{
		return nullptr;
	}
	auto group = this->Groups.find(groupId);
	if (group == this->Groups.end())
	{
		return nullptr;
	}
	for (const UnitKey& key : this->SelectedUnits)
	{
		if (group->second.Members.find(key) == group->second.Members.end())
		{
			continue;
		}
		TechnoClass* unit = key.Resolve();
		if (IsPanelUnit(unit))
		{
			return unit;
		}
	}
	return nullptr;
}

TechnoClass* SkillUIManager::PanelRepresentative(
	const std::string& groupId) const
{
	auto group = this->Groups.find(groupId);
	if (group != this->Groups.end() && group->second.Global)
	{
		return this->GroupFocus(groupId);
	}
	if (TechnoClass* selected = this->FirstSelectedGroupMember(groupId))
	{
		return selected;
	}
	return this->GroupFocus(groupId);
}

TechnoClass* SkillUIManager::ActivePanelFocus() const
{
	return this->PanelRepresentative(this->DisplayedGroup);
}

std::vector<TechnoClass*> SkillUIManager::PanelUnitsForScope(
	const std::vector<TechnoClass*>& scope) const
{
	std::vector<TechnoClass*> units{};
	for (TechnoClass* unit : scope)
	{
		if (!IsLocalPanelUnit(unit))
		{
			continue;
		}
		SkillStatus* status = SkillStatus::From(unit);
		if (status && status->HasAnySkill())
		{
			units.push_back(unit);
		}
	}
	return units;
}

std::vector<TechnoClass*> SkillUIManager::PanelUnitsForScope(
	const std::vector<UnitKey>& scope) const
{
	return this->PanelUnitsForScope(ResolveUnitKeys(scope));
}

std::vector<TechnoClass*> SkillUIManager::PanelUnitsForRebuild() const
{
	return this->PanelUnitsForScope(this->SelectedUnits);
}

void SkillUIManager::AddUnitToGroup(GroupRuntime& group, TechnoClass* unit)
{
	const UnitKey key = MakeUnitKey(unit);
	if (!key.IsValid())
	{
		return;
	}
	if (group.Members.find(key) == group.Members.end())
	{
		UnitRuntime runtime{};
		runtime.Unit = key;
		group.Members.emplace(key, std::move(runtime));
		if (std::find(group.MemberOrder.begin(), group.MemberOrder.end(), key)
			== group.MemberOrder.end())
		{
			group.MemberOrder.push_back(key);
		}
	}
	if (!group.Focus.IsValid())
	{
		group.Focus = key;
	}

	SkillStatus* status = SkillStatus::From(unit);
	if (status)
	{
		for (const auto& [skillId, runtime] : status->GetRuntimes())
		{
			const SkillTypeData* data = runtime.Data
				? runtime.Data : SkillTypeRegistry::Get(skillId);
			int blockingCooldown = runtime.Cooldown;
			if (data)
			{
				int unusedRemain = 0;
				int unusedDur = 0;
				status->GetEffectiveClockState(data, runtime,
					blockingCooldown, unusedRemain, unusedDur);
			}
			if (blockingCooldown > 0)
			{
				const int deadline =
					static_cast<int>(Unsorted::CurrentFrame) + blockingCooldown;
				group.Cooldowns.Push(skillId, key, deadline);
			}
		}
	}
	group.Dirty = true;
}

void SkillUIManager::RecomputeGroupFocus(GroupRuntime& group)
{
	if (group.Focus.IsValid() && group.Members.find(group.Focus) != group.Members.end())
	{
		return;
	}
	group.Focus = UnitKey{};
	for (const UnitKey& key : group.MemberOrder)
	{
		if (group.Members.find(key) != group.Members.end())
		{
			group.Focus = key;
			return;
		}
	}
	if (!group.Members.empty())
	{
		group.Focus = group.Members.begin()->first;
	}
}

void SkillUIManager::SortGroupSets(GroupRuntime& group)
{
	std::stable_sort(group.Sets.begin(), group.Sets.end(),
		[](const CommandSetData* a, const CommandSetData* b)
		{
			return a && b && a->Priority > b->Priority;
		});
}

static void AddGroupPresetButton(GroupPreset& group, const CommandSetData* set,
	const std::string& buttonId, int slot)
{
	CommandButtonData* button = CommandSetRegistry::GetButton(buttonId);
	if (!button)
	{
		return;
	}
	const bool exists = std::any_of(group.Buttons.begin(), group.Buttons.end(),
		[&](const ButtonPreset& entry) { return entry.Button == button; });
	if (!exists)
	{
		group.Buttons.push_back(ButtonPreset{
			button->SkillId, button, set, {}, slot });
	}
}

static void AddGroupPresetFromSet(GroupPreset& group, const CommandSetData* set)
{
	if (!set)
	{
		return;
	}
	if (!group.BaseSet)
	{
		group.BaseSet = set;
	}
	else if (set != group.BaseSet
		&& std::find(group.AddSets.begin(), group.AddSets.end(), set)
			== group.AddSets.end())
	{
		group.AddSets.push_back(set);
	}
	group.Priority = std::max(group.Priority, set->Priority);

	for (size_t index = 0; index < set->Buttons.size(); ++index)
	{
		AddGroupPresetButton(group, set, set->Buttons[index],
			static_cast<int>(index));
	}
	for (const auto& [slot, ids] : set->SlotButtons)
	{
		if (ids.empty())
		{
			continue;
		}
		const bool exists = std::any_of(group.Buttons.begin(), group.Buttons.end(),
			[&](const ButtonPreset& entry)
			{
				return entry.Set == set && entry.Slot == slot
					&& !entry.ChoiceIds.empty();
			});
		if (!exists)
		{
			ButtonPreset preset{};
			preset.Set = set;
			preset.ChoiceIds = ids;
			preset.Slot = slot;
			group.Buttons.push_back(std::move(preset));
		}
	}
}

void SkillUIManager::RebuildGroupPresets()
{
	this->GroupPresets.clear();
	this->GroupCreationOrder.clear();
	this->Groups.clear();

	for (const auto& [id, setValue] : CommandSetRegistry::GetAllSets())
	{
		(void)id;
		const CommandSetData* set = &setValue;
		const std::string groupId = NormalizeGroupId(set->Group);
		auto [groupIt, inserted] = this->GroupPresets.try_emplace(groupId);
		GroupPreset& group = groupIt->second;
		if (inserted)
		{
			group.GroupId = groupId;
			this->GroupCreationOrder.push_back(groupId);
		}
		AddGroupPresetFromSet(group, set);
	}
}

void SkillUIManager::RegisterGlobalUnit(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	IndexLiveUnit(unit);
	const UnitKey key = MakeUnitKey(unit);
	if (SkillUIManager::Instance.UnitCreationOrder.find(key)
		== SkillUIManager::Instance.UnitCreationOrder.end())
	{
		SkillUIManager::Instance.UnitCreationOrder[key] =
			++SkillUIManager::Instance.NextUnitCreationOrder;
	}
	if (SkillUIManager::Instance.IsGlobalIndexReady())
	{
		SkillUIManager::Instance.RefreshGlobalForUnit(unit);
	}
}

void SkillUIManager::UnregisterGlobalUnit(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	const UnitKey key = MakeUnitKey(unit);
	if (SkillUIManager::Instance.IsGlobalIndexReady())
	{
		SkillUIManager::Instance.RefreshGlobalForUnit(unit, false);
	}
	else
	{
		SkillUIManager::Instance.GlobalCarrierIndex.erase(key);
	}
	SkillUIManager::Instance.UnitCreationOrder.erase(key);
}

void SkillUIManager::RebuildGlobalIndexForUnit(const UnitKey& key)
{
	this->GlobalCarrierIndex.erase(key);
	std::vector<std::string> groups{};
	for (const auto& [groupId, group] : this->Groups)
	{
		if (group.Global && group.Members.find(key) != group.Members.end())
		{
			groups.push_back(groupId);
		}
	}
	if (!groups.empty())
	{
		this->GlobalCarrierIndex[key] = std::move(groups);
	}
}

void SkillUIManager::RebuildGlobalIndex()
{
	this->GlobalCarrierIndex.clear();
	for (const auto& [groupId, group] : this->Groups)
	{
		if (!group.Global)
		{
			continue;
		}
		for (const auto& [key, runtime] : group.Members)
		{
			(void)runtime;
			this->GlobalCarrierIndex[key].push_back(groupId);
		}
	}
}

void SkillUIManager::RefreshGlobalForUnit(TechnoClass* unit, bool collect,
	int eligibleOverride)
{
	if (!unit || !this->IsGlobalIndexReady())
	{
		return;
	}
	const bool eligible = eligibleOverride >= 0
		? eligibleOverride != 0 : IsPanelUnit(unit);
	const UnitKey key = MakeUnitKey(unit);
	const bool indexed = this->GlobalCarrierIndex.find(key)
		!= this->GlobalCarrierIndex.end();
	if (!indexed && !eligible)
	{
		this->RemoveUnitFromGroupScope(unit, true);
		this->RebuildGlobalIndexForUnit(key);
		return;
	}
	for (const auto& [groupId, group] : this->Groups)
	{
		if (group.Global && group.Members.find(key) != group.Members.end())
		{
			this->Invalidate(SkillInvalidateReason::GlobalGroups, groupId);
		}
	}
	this->GlobalCarrierIndex.erase(key);

	this->RemoveUnitFromGroupScope(unit, true);

	if (collect && eligible)
	{
		this->CollectGroupsForUnits({ unit }, true);
	}
	for (const auto& [groupId, group] : this->Groups)
	{
		if (group.Global && group.Members.find(key) != group.Members.end())
		{
			this->Invalidate(SkillInvalidateReason::GlobalGroups, groupId);
		}
	}
	this->RebuildGlobalIndexForUnit(key);
}

void SkillUIManager::EnsureGlobalCarrierIndex()
{
	if (!this->GlobalSetsReady)
	{
		SkillIni::ForEachSection(SkillIni::Rules(), [&](const char* section)
		{
			if (!section || !*section)
			{
				return;
			}
			SkillIni::SectionReader reader(SkillIni::Rules(), section);
			if (reader.Get<bool>("UI.IsGlobal", false))
			{
				CommandSetRegistry::GetOrRegister(section);
			}
		});
		this->GlobalSetsReady = true;
		for (const std::string& id : EffectiveDefaultPassengerSets())
		{
			if (!id.empty())
			{
				CommandSetRegistry::GetOrRegister(id);
			}
		}
		this->RebuildGroupPresets();
	}

	if (!this->IsGlobalIndexReady())
	{
		this->GlobalCarrierIndex.clear();
		for (auto it = this->Groups.begin(); it != this->Groups.end();)
		{
			if (it->second.Global)
			{
				it = this->Groups.erase(it);
			}
			else
			{
				++it;
			}
		}
		if (true)
		{
			for (int i = 0; i < TechnoClass::Array.Count; ++i)
			{
				TechnoClass* unit = TechnoClass::Array.GetItem(i);
				if (IsPanelUnit(unit))
				{
					this->CollectGroupsForUnits({ unit }, true);
				}
			}
		}
		this->RebuildGlobalIndex();
		this->DirtyGlobalGroups.erase(this->GlobalAllGroupsKey);
	}
}

static int PanelGroupPriority(const SkillPanel* panel)
{
	if (!panel)
	{
		return 0;
	}
	auto preset = SkillUIManager::Instance.GroupPresets.find(panel->Group);
	if (preset != SkillUIManager::Instance.GroupPresets.end())
	{
		return preset->second.Priority;
	}
	return panel->Set ? panel->Set->Priority : 0;
}

static int PanelGroupCreationOrder(const SkillPanel* panel)
{
	if (!panel)
	{
		return std::numeric_limits<int>::max();
	}
	const auto& order = SkillUIManager::Instance.GroupCreationOrder;
	auto it = std::find(order.begin(), order.end(), panel->Group);
	return it == order.end()
		? std::numeric_limits<int>::max()
		: static_cast<int>(std::distance(order.begin(), it));
}

static std::vector<SkillPanel*> DisplayablePanels()
{
	std::vector<SkillPanel*> active{};
	for (SkillPanel& panel : SkillUIManager::Instance.Panels)
	{
		if (panel.Global || panel.IndependentLocal
			|| !panel.Set || !panel.Bar || panel.Buttons.empty())
		{
			continue;
		}
		active.push_back(&panel);
	}
	std::sort(active.begin(), active.end(),
		[](const SkillPanel* a, const SkillPanel* b)
		{
			const int aPriority = PanelGroupPriority(a);
			const int bPriority = PanelGroupPriority(b);
			if (aPriority != bPriority)
			{
				return aPriority > bPriority;
			}
			const int aOrder = PanelGroupCreationOrder(a);
			const int bOrder = PanelGroupCreationOrder(b);
			if (aOrder != bOrder)
			{
				return aOrder < bOrder;
			}
			return a->Group < b->Group;
		});
	return active;
}

void SkillUIManager::RemoveUnitFromGroupScope(TechnoClass* unit, bool global)
{
	if (!unit)
	{
		return;
	}
	const UnitKey key = MakeUnitKey(unit);
	for (auto it = this->Groups.begin(); it != this->Groups.end();)
	{
		GroupRuntime& group = it->second;
		if (group.Global != global || group.Members.find(key) == group.Members.end())
		{
			++it;
			continue;
		}
		group.Members.erase(key);
		for (ButtonRuntime& button : group.Buttons)
		{
			button.Contributions.erase(key);
			button.Aggregate = BuildButtonAggregate(button, button.SkillId);
		}
		group.Cooldowns.EraseUnit(key);
		group.MemberOrder.erase(
			std::remove(group.MemberOrder.begin(), group.MemberOrder.end(), key),
			group.MemberOrder.end());
		if (group.Focus == key)
		{
			group.Focus = UnitKey{};
		}
		this->RecomputeGroupFocus(group);
		group.Dirty = true;
		if (group.Members.empty() && !this->GroupHasVisibleButton(group))
		{
			it = this->Groups.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void SkillUIManager::AddLocalUnit(TechnoClass* unit)
{
	if (IsLocalPanelUnit(unit))
	{
		this->CollectGroupsForUnits({ unit }, false);
	}
}

void SkillUIManager::RemoveLocalUnit(TechnoClass* unit)
{
	this->RemoveUnitFromGroupScope(unit, false);
}

void SkillUIManager::SortLocalGroups()
{
	for (auto& [groupId, group] : this->Groups)
	{
		(void)groupId;
		if (!group.Global)
		{
			this->SortGroupSets(group);
		}
	}
}

void SkillUIManager::ApplyLocalSelectionDelta(
	const std::vector<TechnoClass*>& previous,
	const std::vector<TechnoClass*>& current)
{
	std::unordered_set<TechnoClass*> currentSet(current.begin(), current.end());
	std::unordered_set<TechnoClass*> previousSet(previous.begin(), previous.end());
	const bool singleSelectTransition = (previous.size() == 1) != (current.size() == 1);
	for (TechnoClass* unit : previous)
	{
		if (currentSet.find(unit) == currentSet.end())
		{
			this->RemoveLocalUnit(unit);
		}
		else if (singleSelectTransition)
		{
			this->RemoveLocalUnit(unit);
			this->AddLocalUnit(unit);
		}
	}
	for (TechnoClass* unit : current)
	{
		if (previousSet.find(unit) == previousSet.end())
		{
			this->AddLocalUnit(unit);
		}
	}
	this->SortLocalGroups();
	this->Invalidate(SkillInvalidateReason::LocalGroups);
}

void SkillUIManager::RefreshLocalForUnit(TechnoClass* unit, bool resetPinned)
{
	if (!this->IsUnitSelected(unit))
	{
		return;
	}
	if (!IsLocalPanelUnit(unit))
	{
		this->RemoveLocalUnit(unit);
		this->Invalidate(SkillInvalidateReason::LocalGroups);
		return;
	}
	this->RemoveLocalUnit(unit);
	this->AddLocalUnit(unit);
	this->SortLocalGroups();
	if (resetPinned)
	{
		this->DisplayPinned = false;
	}
	this->Invalidate(SkillInvalidateReason::LocalGroups);
}

bool SkillUIManager::CollectGroupsForUnits(
	const std::vector<TechnoClass*>& units, bool global,
	const std::set<std::string>* onlyGroups)
{
	bool any = false;
	auto acceptGroup = [&](const CommandSetData* set)
	{
		return set && (!onlyGroups
			|| onlyGroups->find(NormalizeGroupId(set->Group)) != onlyGroups->end());
	};
	auto tryAddSetForUnit = [&](TechnoClass* unit, CommandSetData* set, bool requirePassengerSet)
	{
		if (!set || set->IsGlobal != global || !acceptGroup(set))
		{
			return;
		}
		if (requirePassengerSet && !set->ShowPassengers)
		{
			return;
		}
		if (set->ShowPassengers)
		{
			if (global || this->SelectedUnits.size() != 1
				|| !this->IsUnitSelected(unit)
				|| CountContainerMembers(unit) <= 0)
			{
				return;
			}
		}
		if (!UnitMatchesSet(unit, set))
		{
			return;
		}
		if (global && !SetHasVisibleContribution(unit, set))
		{
			return;
		}
		GroupRuntime* group = this->FindOrCreateGroup(set->Group, global, set);
		if (!group)
		{
			return;
		}
		group->Global = global;
		if (std::find(group->Sets.begin(), group->Sets.end(), set)
			== group->Sets.end())
		{
			group->Sets.push_back(set);
		}
		this->AddUnitToGroup(*group, unit);
		any = true;
	};
	for (TechnoClass* unit : units)
	{
		if (global ? !IsPanelUnit(unit) : !IsLocalPanelUnit(unit))
		{
			continue;
		}
		TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(unit->GetTechnoType());
		if (typeData)
		{
			for (const std::string& id : typeData->CommandSets)
			{
				tryAddSetForUnit(unit, CommandSetRegistry::GetOrRegister(id), false);
			}
		}
		if (SkillStatus* status = SkillStatus::From(unit))
		{
			for (const std::string& id : status->GetGrantedCommandSets())
			{
				tryAddSetForUnit(unit, CommandSetRegistry::GetOrRegister(id), false);
			}
		}
		if (!global && IsPotentialContainerTechno(unit))
		{
			for (const std::string& id : EffectiveDefaultPassengerSets())
			{
				tryAddSetForUnit(unit, CommandSetRegistry::GetOrRegister(id), true);
			}
		}
	}
	return any;
}

void SkillUIManager::RebuildGroupsForUnits(
	const std::vector<TechnoClass*>& units, bool global,
	const std::set<std::string>* onlyGroups)
{
	auto acceptGroup = [&](const std::string& groupId)
	{
		return !onlyGroups || onlyGroups->find(groupId) != onlyGroups->end();
	};
	std::map<std::string, UnitKey> previousFocus{};
	for (const auto& [groupId, group] : this->Groups)
	{
		if (group.Global == global && acceptGroup(groupId) && group.Focus.IsValid())
		{
			previousFocus[groupId] = group.Focus;
		}
	}

	for (auto it = this->Groups.begin(); it != this->Groups.end();)
	{
		if (it->second.Global == global && acceptGroup(it->first))
		{
			it = this->Groups.erase(it);
		}
		else
		{
			++it;
		}
	}

	this->CollectGroupsForUnits(units, global, onlyGroups);
	if (!global)
	{
		for (const SkillSetOverride& entry : this->ActiveOverrides)
		{
			CommandSetData* set = CommandSetRegistry::GetOrRegister(entry.Id);
			if (!set || set->IsGlobal
				|| !acceptGroup(NormalizeGroupId(set->Group)))
			{
				continue;
			}
			GroupRuntime* group = this->FindOrCreateGroup(set->Group, false, set);
			if (!group)
			{
				continue;
			}
			group->Global = false;
			if (std::find(group->Sets.begin(), group->Sets.end(), set)
				== group->Sets.end())
			{
				group->Sets.push_back(set);
			}
			for (TechnoClass* unit : ResolveUnitKeys(entry.Units))
			{
				if (UnitMatchesSet(unit, set))
				{
					this->AddUnitToGroup(*group, unit);
				}
			}
		}
	}

	for (auto& [groupId, group] : this->Groups)
	{
		if (group.Global == global && acceptGroup(groupId))
		{
			this->SortGroupSets(group);
		}
	}
	for (auto& [groupId, group] : this->Groups)
	{
		if (!acceptGroup(groupId))
		{
			continue;
		}
		auto previous = previousFocus.find(groupId);
		if (previous != previousFocus.end()
			&& group.Members.find(previous->second) != group.Members.end())
		{
			group.Focus = previous->second;
		}
		else
		{
			this->RecomputeGroupFocus(group);
		}
	}
}

void SkillUIManager::RefreshDirtyButtons()
{
	if (!this->AnyButtonDirty)
	{
		return;
	}
	this->AnyButtonDirty = false;
	for (SkillPanel& panel : this->Panels)
	{
		for (SkillButton* button : panel.Buttons)
		{
			if (!button || !button->Button)
			{
				continue;
			}
			ButtonRuntime* runtime = button->Runtime();
			if (!runtime || !runtime->Dirty)
			{
				continue;
			}
			runtime->Aggregate = BuildButtonAggregate(
				*runtime, button->Button->SkillId);
			button->CastDisabled = !runtime->Aggregate.CanCast
				|| !runtime->Aggregate.OwnerCanCast;
			runtime->Dirty = false;
			if (button->SidebarSurface)
			{
				OriginalSidebar::MarkDirty();
			}
		}
	}
}

void SkillUIManager::MarkHouseConditionsDirty()
{
	this->Invalidate(SkillInvalidateReason::HouseConditions);
}

void SkillUIManager::Invalidate(SkillInvalidateReason reason,
	const std::string& groupId)
{
	switch (reason)
	{
	case SkillInvalidateReason::LocalGroups:
		this->InvalidateMask |= static_cast<uint8_t>(SkillInvalidateBit::Local);
		break;
	case SkillInvalidateReason::GlobalGroups:
		if (groupId.empty())
		{
			this->DirtyGlobalGroups.insert(this->GlobalAllGroupsKey);
		}
		else
		{
			this->DirtyGlobalGroups.insert(groupId);
		}
		break;
	case SkillInvalidateReason::HouseConditions:
		for (auto& [id, group] : this->Groups)
		{
			group.Dirty = true;
			if (group.Global)
			{
				this->DirtyGlobalGroups.insert(id);
			}
			else
			{
				this->InvalidateMask |= static_cast<uint8_t>(SkillInvalidateBit::Local);
			}
		}
		break;
	case SkillInvalidateReason::DisplayCycle:
		this->InvalidateMask |= static_cast<uint8_t>(SkillInvalidateBit::Display);
		break;
	case SkillInvalidateReason::All:
	default:
		this->InvalidateMask |= static_cast<uint8_t>(SkillInvalidateBit::Local)
			| static_cast<uint8_t>(SkillInvalidateBit::Display);
		this->DirtyGlobalGroups.insert(this->GlobalAllGroupsKey);
		break;
	}
}

void SkillUIManager::ApplyGroups(bool fullGlobalRefresh)
{
	std::unordered_set<std::string> active{};
	for (auto& [groupId, group] : this->Groups)
	{
		if (group.Members.empty())
		{
			continue;
		}
		const bool globalDirtyForGroup = fullGlobalRefresh
			|| this->DirtyGlobalGroups.find(groupId) != this->DirtyGlobalGroups.end();
		const bool dirty = (group.Global && globalDirtyForGroup) || group.Dirty;
		if (group.Dormant && !dirty)
		{
			continue;
		}
		SkillPanel* panel = nullptr;
		for (SkillPanel& existing : this->Panels)
		{
			if (existing.Group == groupId)
			{
				panel = &existing;
				break;
			}
		}
		if (!panel && dirty)
		{
			for (SkillPanel& existing : this->Panels)
			{
				if (!existing.Set && existing.Buttons.empty())
				{
					panel = &existing;
					break;
				}
			}
		}
		if (!panel && dirty)
		{
			const int usedPanels = static_cast<int>(std::count_if(
				this->Panels.begin(), this->Panels.end(),
				[](const SkillPanel& existing) { return existing.Set != nullptr; }));
			if (usedPanels < 32)
			{
				this->Panels.emplace_back();
				panel = &this->Panels.back();
			}
		}
		if (panel)
		{
			panel->Global = group.Global;
			if (panel->Bar)
			{
				panel->Bar->GlobalPanel = panel->Global;
			}
		}
		if (panel && panel->Group != groupId)
		{
			panel->Group = groupId;
			this->EnsureDynamicPanel(*panel);
		}
		if (!panel)
		{
			continue;
		}
		if (!dirty)
		{
			active.insert(groupId);
			continue;
		}
		if (group.Sets.empty())
		{
			group.Dormant = true;
			group.Dirty = false;
			continue;
		}

		std::vector<TechnoClass*> units{};
		units.reserve(group.Members.size());
		for (const UnitKey& key : group.MemberOrder)
		{
			auto member = group.Members.find(key);
			if (member != group.Members.end())
			{
				TechnoClass* resolved = member->second.Unit.Resolve();
				if (resolved && std::find(units.begin(), units.end(), resolved) == units.end())
				{
					units.push_back(resolved);
				}
			}
		}
		if (units.empty())
		{
			group.Dormant = true;
			group.Dirty = false;
			continue;
		}

		if (this->RefreshPanel(*panel, group.Sets, units))
		{
			if (!this->PanelHasVisibleButton(*panel))
			{
				group.Dormant = true;
				group.Dirty = false;
				this->ClearPanel(*panel);
				continue;
			}
			group.Dormant = false;
			group.Dirty = false;
			active.insert(groupId);
		}
		else
		{
			group.Dormant = true;
			group.Dirty = false;
		}
	}

	for (SkillPanel& panel : this->Panels)
	{
		if (!panel.Group.empty() && active.find(panel.Group) == active.end())
		{
			this->ClearPanel(panel);
		}
	}
	this->DirtyGlobalGroups.clear();
#ifdef _DEBUG
	if (!this->ValidateGroups())
	{
		++this->GroupInvariantFailures;
		static bool reported = false;
		if (!reported)
		{
			reported = true;
			Debug::Log("[SkillUI] group invariant failed groups=%d failures=%llu\n",
				static_cast<int>(this->Groups.size()),
				static_cast<unsigned long long>(this->GroupInvariantFailures));
		}
	}
#endif
	this->EnsureDisplayedGroup();
	this->RebuildActivePanels();
}

bool SkillUIManager::PanelHasVisibleButton(const SkillPanel& panel) const
{
	for (SkillButton* button : panel.Buttons)
	{
		if (!button || !button->Button)
		{
			continue;
		}
		if (button->Button->Action != CommandAction::CastSkill)
		{
			return true;
		}
		const ButtonRuntime* runtime = this->FindButtonRuntime(
			panel.Group, button->Button);
		if (runtime && runtime->Aggregate.Visible)
		{
			return true;
		}
	}
	return false;
}

bool SkillUIManager::GroupHasVisibleButton(const GroupRuntime& group) const
{
	for (const ButtonRuntime& button : group.Buttons)
	{
		if (button.Aggregate.Visible)
		{
			return true;
		}
	}
	return false;
}

bool SkillUIManager::ValidateGroups() const
{
	for (const auto& [groupId, group] : this->Groups)
	{
		if (group.PresetId.empty() || group.PresetId != groupId)
		{
			return false;
		}
		for (CommandSetData* set : group.Sets)
		{
			if (!set)
			{
				return false;
			}
		}
		std::set<UnitKey> ordered{};
		for (const UnitKey& key : group.MemberOrder)
		{
			if (!ordered.insert(key).second
				|| group.Members.find(key) == group.Members.end())
			{
				return false;
			}
		}
		if (group.Focus.IsValid()
			&& group.Members.find(group.Focus) == group.Members.end())
		{
			return false;
		}
		for (const auto& [key, runtime] : group.Members)
		{
			if (!key.Resolve() || runtime.Unit != key)
			{
				return false;
			}
		}
		for (const ButtonRuntime& button : group.Buttons)
		{
			for (const auto& [key, contribution] : button.Contributions)
			{
				(void)contribution;
				if (group.Members.find(key) == group.Members.end())
				{
					return false;
				}
			}
		}
		if (group.Global)
		{
			for (const auto& [key, runtime] : group.Members)
			{
				(void)runtime;
				auto index = this->GlobalCarrierIndex.find(key);
				if (index == this->GlobalCarrierIndex.end()
					|| std::find(index->second.begin(), index->second.end(), groupId)
						== index->second.end())
				{
					return false;
				}
			}
		}
	}
	return true;
}

void SkillUIManager::EnsureDisplayedGroup()
{
	const std::vector<SkillPanel*> active = DisplayablePanels();
	if (active.empty())
	{
		this->DisplayedGroup.clear();
		return;
	}
	SkillPanel* best = nullptr;
	for (SkillPanel* panel : active)
	{
		if (!panel)
		{
			continue;
		}
		if (!best || (panel->Set && best->Set
			&& panel->Set->Priority > best->Set->Priority))
		{
			best = panel;
		}
		if (this->DisplayPinned && panel->Group == this->DisplayedGroup)
		{
			return;
		}
	}
	if (best)
	{
		this->DisplayedGroup = best->Group;
	}
}

void SkillUIManager::CycleDisplayedGroup()
{
	const std::vector<SkillPanel*> active = DisplayablePanels();
	if (active.empty())
	{
		this->DisplayedGroup.clear();
		return;
	}
	size_t current = active.size();
	for (size_t i = 0; i < active.size(); ++i)
	{
		if (active[i]->Group == this->DisplayedGroup)
		{
			current = i;
			break;
		}
	}
	if (current == active.size())
	{
		this->EnsureDisplayedGroup();
		return;
	}
	const size_t next = (current + 1) % active.size();
	this->DisplayedGroup = active[next]->Group;
	this->DisplayPinned = true;
}

void SkillUIManager::NotifySelectionChanged()
{
	SkillUiEvent event{};
	event.Type = SkillUiEventType::SelectionChanged;
	for (auto it = SkillUIManager::Instance.SkillUiEvents.begin();
		it != SkillUIManager::Instance.SkillUiEvents.end();)
	{
		if (it->Type == SkillUiEventType::SelectionChanged)
		{
			it = SkillUIManager::Instance.SkillUiEvents.erase(it);
		}
		else
		{
			++it;
		}
	}
	SkillUIManager::Instance.SkillUiEvents.push_back(std::move(event));
}

void SkillUIManager::NotifyContainerMembersChanged(TechnoClass* container)
{
	if (!container || Unsorted::ScenarioInit > 0)
	{
		return;
	}
	SkillUIManager& mgr = SkillUIManager::Instance;
	if (mgr.SelectedUnits.size() != 1 || !mgr.IsUnitSelected(container))
	{
		return;
	}
	const UnitKey key = MakeUnitKey(container);
	if (!key.IsValid() || mgr.RetiredUnits.find(key) != mgr.RetiredUnits.end())
	{
		return;
	}
	for (const SkillUiEvent& queued : mgr.SkillUiEvents)
	{
		if (queued.Type == SkillUiEventType::ContainerMembersChanged
			&& queued.Key == key)
		{
			return;
		}
	}
	SkillUiEvent event{};
	event.Type = SkillUiEventType::ContainerMembersChanged;
	event.Key = key;
	event.UnitId = container->UniqueID;
	mgr.SkillUiEvents.push_back(std::move(event));
}

void SkillUIManager::NotifyUnitRemoved(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	SkillUIManager::Instance.RemoveUnit(unit);
}

void SkillUIManager::EnqueueSkillUiEvent(SkillUiEventType type, TechnoClass* unit,
	HouseClass* oldOwner, HouseClass* newOwner, int oldValue, int newValue)
{
	if (type != SkillUiEventType::SelectionChanged && !unit)
	{
		return;
	}
	const UnitKey key = MakeUnitKey(unit);
	if (SkillUIManager::Instance.RetiredUnits.find(key)
		!= SkillUIManager::Instance.RetiredUnits.end())
	{
		return;
	}
	if (type == SkillUiEventType::UnitLimboChanged)
	{
		for (SkillUiEvent& queued : SkillUIManager::Instance.SkillUiEvents)
		{
			if (queued.Type == type && queued.Key == key)
			{
				queued.NewValue = newValue;
				return;
			}
		}
	}
	SkillUiEvent event{};
	event.Type = type;
	event.Key = key;
	event.UnitId = unit ? unit->UniqueID : 0;
	event.HasOwner = oldOwner != nullptr || newOwner != nullptr;
	event.OldOwnerId = oldOwner ? oldOwner->UniqueID : 0;
	event.NewOwnerId = newOwner ? newOwner->UniqueID : 0;
	event.OldValue = oldValue;
	event.NewValue = newValue;
	SkillUIManager::Instance.SkillUiEvents.push_back(event);
}

void SkillUIManager::NotifyHouseTechChanged(HouseClass* house)
{
	if (!house || house != HouseClass::CurrentPlayer || Unsorted::ScenarioInit > 0)
	{
		return;
	}
	for (const SkillUiEvent& event : SkillUIManager::Instance.SkillUiEvents)
	{
		if (event.Type == SkillUiEventType::HouseTechChanged
			&& event.HouseId == house->UniqueID)
		{
			return;
		}
	}
	SkillUiEvent event{};
	event.Type = SkillUiEventType::HouseTechChanged;
	event.HouseId = house->UniqueID;
	SkillUIManager::Instance.SkillUiEvents.push_back(event);
}

void SkillUIManager::NotifyHouseInventoryChanged(HouseClass* house)
{
	if (!house || house != HouseClass::CurrentPlayer
		|| Unsorted::ScenarioInit > 0
		|| !SkillTypeRegistry::AnyUsesInventoryConditions())
	{
		return;
	}
	for (const SkillUiEvent& event : SkillUIManager::Instance.SkillUiEvents)
	{
		if (event.Type == SkillUiEventType::HouseInventoryChanged
			&& event.HouseId == house->UniqueID)
		{
			return;
		}
	}
	SkillUiEvent event{};
	event.Type = SkillUiEventType::HouseInventoryChanged;
	event.HouseId = house->UniqueID;
	SkillUIManager::Instance.SkillUiEvents.push_back(event);
}

bool SkillUIManager::UnitUsesAttachConditions(TechnoClass* unit) const
{
	if (!unit)
	{
		return false;
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (status)
	{
		for (const auto& [skillId, runtime] : status->GetRuntimes())
		{
			const SkillTypeData* data = runtime.Data ? runtime.Data : SkillTypeRegistry::Get(skillId);
			if (data && data->UsesAttachConditions)
			{
				return true;
			}
		}
		if (CommandSetRegistry::AnyButtonUsesAttachConditions()
			&& !status->GetGrantedCommandSets().empty())
		{
			return true;
		}
	}
	if (CommandSetRegistry::AnyButtonUsesAttachConditions())
	{
		TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(unit->GetTechnoType());
		if (typeData && !typeData->CommandSets.empty())
		{
			return true;
		}
	}
	return false;
}

bool SkillUIManager::UnitUsesVeterancyConditions(TechnoClass* unit) const
{
	SkillStatus* status = SkillStatus::From(unit);
	if (!status)
	{
		return false;
	}
	for (const auto& [skillId, runtime] : status->GetRuntimes())
	{
		const SkillTypeData* data = runtime.Data ? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (data && data->UsesVeterancyConditions)
		{
			return true;
		}
	}
	return false;
}

void SkillUIManager::NotifyUnitAvailabilityChanged(TechnoClass* unit,
	SkillAvailabilityChangeReason reason)
{
	if (!unit || Unsorted::ScenarioInit > 0)
	{
		return;
	}

	SkillUIManager& mgr = SkillUIManager::Instance;
	if (reason == SkillAvailabilityChangeReason::CommandSet)
	{
		mgr.RefreshGlobalForUnit(unit);
		mgr.RefreshLocalForUnit(unit, true);
		return;
	}

	const UnitKey key = MakeUnitKey(unit);
	if (mgr.RetiredUnits.find(key) != mgr.RetiredUnits.end())
	{
		return;
	}

	const bool isSelected = mgr.IsUnitSelected(key);
	const bool isTrackedGlobal = mgr.GlobalCarrierIndex.find(key) != mgr.GlobalCarrierIndex.end();
	if (!unit->IsOwnedByCurrentPlayer && !isSelected && !isTrackedGlobal)
	{
		return;
	}

	if (reason == SkillAvailabilityChangeReason::AttachEffect)
	{
		if (!mgr.UnitUsesAttachConditions(unit))
		{
			return;
		}
	}
	else if (reason == SkillAvailabilityChangeReason::Veterancy)
	{
		if (!mgr.UnitUsesVeterancyConditions(unit))
		{
			return;
		}
	}

	for (SkillUiEvent& queued : mgr.SkillUiEvents)
	{
		if (queued.Type == SkillUiEventType::UnitAvailabilityChanged
			&& queued.Key == key)
		{
			return;
		}
	}

	SkillUiEvent event{};
	event.Type = SkillUiEventType::UnitAvailabilityChanged;
	event.Key = key;
	event.UnitId = unit->UniqueID;
	event.OldValue = static_cast<int>(reason);
	mgr.SkillUiEvents.push_back(std::move(event));
}

void SkillUIManager::FlushSkillUiEvents()
{
	while (!this->SkillUiEvents.empty())
	{
		SkillUiEvent event = std::move(this->SkillUiEvents.front());
		this->SkillUiEvents.pop_front();
		if (event.Type != SkillUiEventType::SelectionChanged
			&& event.Key.IsValid()
			&& this->RetiredUnits.find(event.Key) != this->RetiredUnits.end())
		{
			continue;
		}
		switch (event.Type)
		{
		case SkillUiEventType::SelectionChanged:
			if (!event.HasSelection)
			{
				event.HasSelection = true;
				event.OldSelection.clear();
				for (TechnoClass* oldUnit : ResolveUnitKeys(this->SelectedUnits))
				{
					if (oldUnit)
					{
						event.OldSelection.push_back(oldUnit->UniqueID);
					}
				}
				event.NewSelection.clear();
				for (int i = 0; i < ObjectClass::CurrentObjects.Count; ++i)
				{
					TechnoClass* techno = abstract_cast<TechnoClass*>(
						ObjectClass::CurrentObjects.GetItem(i));
					if (techno && techno->IsAlive && !techno->InLimbo)
					{
						event.NewSelection.push_back(techno->UniqueID);
					}
				}
			}
			this->ApplySelectionFromEngine(&event);
			break;
		case SkillUiEventType::UnitOwnerChanged:
		{
			TechnoClass* eventUnit = FindUnitById(event.UnitId);
			if (!eventUnit)
			{
				break;
			}
			HouseClass* newOwner = FindHouseById(event.NewOwnerId);
			const bool eligible = event.HasOwner
				&& newOwner == HouseClass::CurrentPlayer;
			this->RefreshGlobalForUnit(eventUnit, true, eligible ? 1 : 0);
			if (eligible)
			{
				this->RefreshLocalForUnit(eventUnit);
			}
			else
			{
				this->RemoveLocalUnit(eventUnit);
				this->Invalidate(SkillInvalidateReason::LocalGroups);
			}
		}
			break;
		case SkillUiEventType::UnitLimboChanged:
		{
			TechnoClass* eventUnit = FindUnitById(event.UnitId);
			if (!eventUnit)
			{
				break;
			}
			if (event.NewValue != 0)
			{
				this->RefreshGlobalForUnit(eventUnit, false, 0);
				this->RemoveLocalUnit(eventUnit);
				this->Invalidate(SkillInvalidateReason::LocalGroups);
			}
			else
			{
				this->RefreshGlobalForUnit(eventUnit);
				this->RefreshLocalForUnit(eventUnit);
			}
			if (eventUnit->Owner == HouseClass::CurrentPlayer
				&& SkillTypeRegistry::AnyUsesInventoryConditions())
			{
				this->MarkHouseConditionsDirty();
			}
		}
			break;
		case SkillUiEventType::UnitAvailabilityChanged:
		{
			TechnoClass* eventUnit = FindUnitById(event.UnitId);
			if (!eventUnit)
			{
				break;
			}
			this->RefreshGlobalForUnit(eventUnit);
			this->RefreshLocalForUnit(eventUnit, false);
		}
			break;
		case SkillUiEventType::SkillReport:
		{
			TechnoClass* eventUnit = FindUnitById(event.UnitId);
			if (eventUnit && (event.Structural || ShouldReport(eventUnit, event.SkillId)))
			{
				OnSkillChanged(eventUnit, event.SkillId, event.Structural,
					event.Kind);
			}
		}
			break;
		case SkillUiEventType::HouseTechChanged:
		case SkillUiEventType::HouseInventoryChanged:
		{
			HouseClass* eventHouse = FindHouseById(event.HouseId);
			if (eventHouse && eventHouse != HouseClass::CurrentPlayer)
			{
				break;
			}
			this->MarkHouseConditionsDirty();
		}
			break;
		case SkillUiEventType::ContainerMembersChanged:
		{
			TechnoClass* eventUnit = FindUnitById(event.UnitId);
			if (!eventUnit)
			{
				break;
			}
			this->RefreshLocalForUnit(eventUnit, false);
		}
			break;
		}
	}
	this->RetiredUnits.clear();
}

void SkillUIManager::ApplySelectionFromEngine(const SkillUiEvent* payload)
{
	std::vector<TechnoClass*> currentUnits{};
	if (payload && payload->HasSelection)
	{
		currentUnits.reserve(payload->NewSelection.size());
		for (DWORD unitId : payload->NewSelection)
		{
			if (TechnoClass* unit = FindUnitById(unitId))
			{
				currentUnits.push_back(unit);
			}
		}
	}
	else
	{
		for (int i = 0; i < ObjectClass::CurrentObjects.Count; ++i)
		{
			TechnoClass* techno = abstract_cast<TechnoClass*>(
				ObjectClass::CurrentObjects.GetItem(i));
			if (!techno || !techno->IsAlive || techno->InLimbo)
			{
				continue;
			}
			currentUnits.push_back(techno);
			++SkillPerf::SelectionScanUnits;
		}
	}

	const int selectedNow = static_cast<int>(currentUnits.size());
	std::vector<UnitKey> currentKeys = MakeUnitKeys(currentUnits);
	if (currentKeys == this->SelectedUnits
		&& selectedNow == this->LastSelectedCount)
	{
		return;
	}

	TechnoClass* firstNow = currentUnits.empty() ? nullptr : currentUnits.front();
	this->LastSelectedCount = selectedNow;
	std::unordered_set<DWORD> nextIds{};
	nextIds.reserve(currentKeys.size());
	for (const UnitKey& key : currentKeys)
	{
		if (key.UniqueID != 0)
		{
			nextIds.insert(key.UniqueID);
		}
	}

	const std::vector<TechnoClass*> oldResolved = ResolveUnitKeys(this->SelectedUnits);
	bool onlyDeadRemoved = !this->SelectedUnits.empty() && !currentUnits.empty();
	for (TechnoClass* oldUnit : oldResolved)
	{
		if (oldUnit && nextIds.find(oldUnit->UniqueID) == nextIds.end()
			&& oldUnit->IsAlive && !oldUnit->InLimbo)
		{
			onlyDeadRemoved = false;
			break;
		}
	}
	if (onlyDeadRemoved)
	{
		for (TechnoClass* newUnit : currentUnits)
		{
			if (newUnit && !this->IsUnitSelected(newUnit->UniqueID))
			{
				onlyDeadRemoved = false;
				break;
			}
		}
	}

	std::vector<TechnoClass*> previousSelected{};
	if (payload && payload->HasSelection)
	{
		previousSelected.reserve(payload->OldSelection.size());
		for (DWORD unitId : payload->OldSelection)
		{
			if (TechnoClass* unit = FindUnitById(unitId))
			{
				previousSelected.push_back(unit);
			}
		}
	}
	else
	{
		previousSelected = oldResolved;
	}
	this->SelectedUnits = std::move(currentKeys);
	this->SelectedUnitIds = std::move(nextIds);
	const bool pruneDeadOnly = onlyDeadRemoved && firstNow;
	if (!pruneDeadOnly)
	{
		this->ActiveOverrides.clear();
		if (this->Targeting || this->PlacementMode)
		{
			this->CancelTargeting();
		}
	}
	this->ApplyLocalSelectionDelta(previousSelected, currentUnits);
}

void SkillUIManager::Update()
{
	InvalidateFrameResolvedClick();
	this->Input.SampleFrame(this->FocusKey);
#ifdef _DEBUG
	++SkillPerf::UIRenderTicks;
#endif
	this->FlushSkillUiEvents();
	const bool fullGlobalRefresh = !this->IsGlobalIndexReady();
	if (fullGlobalRefresh)
	{
		this->EnsureGlobalCarrierIndex();
	}
	const bool globalRefresh = fullGlobalRefresh || !this->DirtyGlobalGroups.empty();

	if (this->IsTargeting() && this->TargetingPool.empty())
	{
		this->CancelTargeting();
	}
	ProcessTargetingInput();
	if (this->PlacementMode)
	{
		const SkillTypeData* skill = SkillTypeRegistry::Get(this->PlacementSkill);
		MouseCursorType cursor = SkillCursorInRange(skill);
		bool haveCell = false;
		CellStruct cell{};
		if (WWMouseClass::Instance)
		{
			if (CellClass* targetCell =
				MapClass::Instance.TryGetCellAt(ResolveClickCellFromMouse()))
			{
				cell = targetCell->MapCoords;
				haveCell = true;
			}
		}
		TechnoClass* representative = !this->TargetingPool.empty()
			? this->TargetingPool.front().Resolve() : this->ActivePanelFocus();
		SkillStatus* status = SkillStatus::From(representative);
		if (!haveCell)
		{
			cursor = SkillCursorNoCast(skill);
		}
		else if (status && skill
			&& !status->IsInRangeForSkill(skill, cell, skill->Range, skill->MinRange))
		{
			cursor = SkillCursorOutOfRange(skill);
		}

		if (haveCell && skill && status
			&& !status->PollDesignators(this->PlacementSkill, cell))
		{
			cursor = SkillCursorNoCast(skill);
		}
		MouseClass::Instance.UpdateCursor(cursor, false);
	}
	else if (this->Targeting && (&MouseClass::Instance != nullptr))
	{
		const SkillTypeData* skill = SkillTypeRegistry::Get(this->TargetingSkill);
		MouseCursorType cursor = SkillCursorInRange(skill);
		const ResolvedClick& click = GetFrameResolvedClick();
		CellStruct hoverCell = ResolveClickCellFromMouse();
		if (skill && !skill->GlobalRange && skill->Range > 0
			&& skill->Type != SkillType::Self)
		{
			CellStruct targetCell = hoverCell;
			bool haveCell = MapClass::Instance.TryGetCellAt(targetCell) != nullptr;
			ObjectClass* hoverObject = nullptr;
			if (haveCell && (this->TargetingKind == 2 || this->TargetingKind == 3))
			{
				hoverObject = click.Object;
				if (!hoverObject)
				{
					if (CellClass* pCell = MapClass::Instance.GetCellAt(targetCell))
					{
						hoverObject = pCell->GetContent();
					}
				}
				if (hoverObject)
				{
					targetCell = CellClass::Coord2Cell(hoverObject->GetCoords());
				}
			}

			TechnoClass* caster = !this->TargetingPool.empty()
				? this->TargetingPool.front().Resolve() : this->ActivePanelFocus();
			SkillStatus* casterStatus = SkillStatus::From(caster);

			if (TechnoClass* hoverTechno = abstract_cast<TechnoClass*>(hoverObject))
			{
				hoverTechno->IsMouseHovering = true;
			}

			bool invalidTarget = false;
			if (this->TargetingKind == 2)
			{
				invalidTarget = !hoverObject || !casterStatus
					|| !casterStatus->IsValidTarget(this->TargetingSkill, hoverObject);
			}
			else if (this->TargetingKind == 3 && hoverObject)
			{
				TechnoClass* hoverTechno = abstract_cast<TechnoClass*>(hoverObject);
				if (!hoverTechno && skill && skill->AllowGround)
				{
					invalidTarget = false;
				}
				else
				{
					invalidTarget = !casterStatus
						|| !casterStatus->IsValidTarget(this->TargetingSkill, hoverObject);
				}
			}

			if (invalidTarget
				|| (haveCell && casterStatus && casterStatus->IsTooCloseForSkill(skill, targetCell, skill->MinRange)))
			{
				cursor = SkillCursorNoCast(skill);
			}
			else if (haveCell && casterStatus && !casterStatus->IsInRangeForSkill(skill, targetCell, skill->Range, skill->MinRange))
			{
				cursor = SkillCursorOutOfRange(skill);
			}
		}
		TechnoClass* representative = !this->TargetingPool.empty()
			? this->TargetingPool.front().Resolve() : this->ActivePanelFocus();
		SkillStatus* status = SkillStatus::From(representative);
		if (skill && status)
		{
			if (!status->PollDesignators(this->TargetingSkill, hoverCell))
			{
				cursor = SkillCursorNoCast(skill);
			}
		}
		MouseClass::Instance.UpdateCursor(cursor, false);
	}
	if (this->Input.FocusPressed)
	{
		this->Invalidate(SkillInvalidateReason::DisplayCycle);
	}

	const bool localApply =
		(this->InvalidateMask & static_cast<uint8_t>(SkillInvalidateBit::Local)) != 0;
	const bool displayCycle =
		(this->InvalidateMask & static_cast<uint8_t>(SkillInvalidateBit::Display)) != 0;
	this->InvalidateMask &= static_cast<uint8_t>(
		~static_cast<uint8_t>(SkillInvalidateBit::Local)
		& ~static_cast<uint8_t>(SkillInvalidateBit::Display));
	if (!localApply && !globalRefresh && !displayCycle)
	{
		this->RefreshDirtyButtons();
		this->UpdateUnitAnchoredPanels();
		return;
	}
	if (displayCycle)
	{
		this->CycleDisplayedGroup();
	}

	this->ApplyGroups(fullGlobalRefresh);
	this->RefreshDirtyButtons();
	this->RefreshActivePanelLayouts();
	this->UpdateUnitAnchoredPanels();
	OriginalSidebar::Rebuild();
	this->MarkSidebarLayoutClean();
	this->RefreshHoverButton();
}

const std::list<SkillPanel>& SkillUIManager::GetPanels() const
{
	return this->Panels;
}

SkillPanel* SkillUIManager::FindPanel(const std::string& group)
{
	for (SkillPanel& panel : this->Panels)
	{
		if (panel.Group == group)
		{
			return &panel;
		}
	}
	return nullptr;
}

void SkillUIManager::OnLoadGameStart()
{
	this->InitClear();
}

void SkillUIManager::OnLoadGameEnd()
{
	for (int i = 0; i < TechnoClass::Array.Count; ++i)
	{
		TechnoClass* unit = TechnoClass::Array.Items[i];
		if (!unit)
		{
			continue;
		}
		if (auto* pExt = TechnoExt::TryFetch(unit))
		{
			if (pExt->SkillState)
			{
				pExt->SkillState->BindOwner(unit);
				pExt->SkillState->RebindAfterLoad();
			}
		}
		SkillUIManager::IndexLiveUnit(unit);
		if (SkillStatus* status = SkillStatus::From(unit))
		{
			if (status->IsUiRelevantUnit())
			{
				SkillUIManager::RegisterGlobalUnit(unit);
			}
		}
	}
	this->DirtyGlobalGroups.insert(SkillUIManager::GlobalAllGroupsKey);
	this->Invalidate(SkillInvalidateReason::All);
	SkillUIManager::NotifySelectionChanged();
}

void SkillUIManager::OnGScreenRender()
{
#ifdef _DEBUG
	const auto uiStart = std::chrono::steady_clock::now();
#endif
	SkillUIManager::Instance.Update();
#ifdef _DEBUG
	SkillPerf::UIUpdateUs += static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::microseconds>(
			std::chrono::steady_clock::now() - uiStart).count());
#endif
	SkillUIManager::Instance.ProcessHotkeys();
	SkillUIManager::Instance.Input.EndFrame();
}

namespace SkillUiBus
{
	void IndexLiveUnit(TechnoClass* unit)
	{
		SkillUIManager::IndexLiveUnit(unit);
	}

	void UnindexLiveUnit(TechnoClass* unit)
	{
		SkillUIManager::UnindexLiveUnit(unit);
	}

	TechnoClass* FindUnitById(DWORD uniqueId)
	{
		return SkillUIManager::FindUnitById(uniqueId);
	}

	void RegisterRelevantUnit(TechnoClass* unit)
	{
		SkillUIManager::RegisterGlobalUnit(unit);
	}

	bool IsUnitObserved(TechnoClass* unit)
	{
		return SkillUIManager::IsUnitReported(unit);
	}

	bool IsSkillObserved(TechnoClass* unit, uint64_t skillId)
	{
		return SkillUIManager::ShouldReport(unit, skillId);
	}

	void ReportSkillChange(TechnoClass* unit, uint64_t skillId,
		SkillUiChangeKind kind, int oldValue, int newValue,
		const char* source, bool structural)
	{
		if (!unit)
		{
			return;
		}
		const bool subscribed = SkillUIManager::ShouldReport(unit, skillId);
		const bool selected = SkillUIManager::Instance.IsUnitSelected(unit);
		if (!subscribed && !selected)
		{
			if (structural)
			{
				SkillUIManager::Instance.RefreshGlobalForUnit(unit);
			}
			return;
		}
		if (structural)
		{
			SkillUIManager::Instance.RefreshGlobalForUnit(unit);
		}
		SkillUIManager::EnqueueReport(
			unit, skillId, oldValue, newValue, structural, source, kind);
	}

	void PublishUnitLimboChanged(TechnoClass* unit, bool wasLimbo, bool isLimbo,
		bool notifySelection)
	{
		SkillUIManager::EnqueueSkillUiEvent(
			SkillUiEventType::UnitLimboChanged, unit,
			nullptr, nullptr, wasLimbo ? 1 : 0, isLimbo ? 1 : 0);
		if (notifySelection)
		{
			SkillUIManager::NotifySelectionChanged();
		}
	}

	void PublishUnitAvailabilityChanged(TechnoClass* unit,
		SkillAvailabilityChangeReason reason)
	{
		SkillUIManager::NotifyUnitAvailabilityChanged(unit, reason);
	}

	void PublishHouseInventoryChanged(HouseClass* house)
	{
		SkillUIManager::NotifyHouseInventoryChanged(house);
	}

	void PublishHouseTechChanged(HouseClass* house)
	{
		SkillUIManager::NotifyHouseTechChanged(house);
	}

	void PublishContainerMembersChanged(TechnoClass* container)
	{
		SkillUIManager::NotifyContainerMembersChanged(container);
	}

	void RequestPlayerTargeting(uint64_t skillId, uint8_t targetKind,
		const std::vector<TechnoClass*>& casters)
	{
		SkillUIManager::RequestPlayerTargeting(skillId, targetKind, casters);
	}
}
