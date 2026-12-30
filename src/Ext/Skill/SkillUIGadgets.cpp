#include "SkillUIInternal.h"

using namespace SkillUIDetail;

namespace
{
	constexpr int GadgetVtableSlots = 33;

	void** GetEngineGadgetVtable()
	{
		static void** cached = nullptr;
		if (!cached)
		{
			GadgetClass* probe = GameCreate<GadgetClass>(
				0, 0, 1, 1, static_cast<GadgetFlag>(0), false);
			if (probe)
			{
				cached = *reinterpret_cast<void***>(probe);
				GameDelete(probe);
			}
		}
		return cached;
	}

	void InstallSkillGadgetVtable(void* self, bool bar)
	{
		void** engine = GetEngineGadgetVtable();
		if (!engine || !self)
		{
			return;
		}

		static void* buttonVtable[GadgetVtableSlots]{};
		static void* barVtable[GadgetVtableSlots]{};
		static bool buttonReady = false;
		static bool barReady = false;

		void** table = bar ? barVtable : buttonVtable;
		bool& ready = bar ? barReady : buttonReady;
		void** own = *reinterpret_cast<void***>(self);

		if (!ready)
		{
			for (int i = 0; i < GadgetVtableSlots; ++i)
			{
				table[i] = engine[i];
			}
			ready = true;
		}

		table[0] = own[0];
		table[27] = own[27]; // Draw
		table[28] = own[28]; // OnMouseEnter
		table[29] = own[29]; // OnMouseLeave
		if (bar)
		{
			table[32] = own[32]; // Clicked
		}
		else
		{
			table[31] = own[31]; // Action
		}

		*reinterpret_cast<void***>(self) = table;
	}

	bool CallEngineGadgetAction(GadgetClass* self, GadgetFlag flags,
		DWORD* key, KeyModifier modifier)
	{
		void** engine = GetEngineGadgetVtable();
		if (!engine)
		{
			return false;
		}
		using ActionFn = bool(__thiscall*)(GadgetClass*, GadgetFlag, DWORD*, KeyModifier);
		return reinterpret_cast<ActionFn>(engine[31])(self, flags, key, modifier);
	}
}

SkillButton::~SkillButton()
{
	SkillUIManager::Instance.UnregisterButton(this);
	SkillUIManager::OnGadgetDestroyed(this);
}

SkillButton::SkillButton(int slot, int x, int y, int width, int height)
	: GadgetClass(x, y, width, height, static_cast<GadgetFlag>(static_cast<int>(GadgetFlag::LeftPress) | static_cast<int>(GadgetFlag::RightPress)), false)
	, Slot(slot)
{
	InstallSkillGadgetVtable(this, false);
}

void SkillButton::EnsureIcon()
{
	if (!this->Button)
	{
		return;
	}
	if (!this->Button->Icon.empty())
	{
		if (!this->Button->IconSHPLoaded)
		{
			this->Button->IconSHPLoaded = true;
			this->Button->IconSHP = FileSystem::LoadSHPFile(this->Button->Icon.c_str());
		}
	}
	else if (!this->Button->IconPCX.empty() && !this->Button->IconLoaded)
	{
		this->Button->IconLoaded = true;
		PCX::Instance.LoadFile(this->Button->IconPCX.c_str());
		this->Button->IconSurface = PCX::Instance.GetSurface(this->Button->IconPCX.c_str());
	}
}

bool SkillButton::HasOtherButtonContribution(TechnoClass* unit) const
{
	if (!unit || !this->Button || !this->GetPanel())
	{
		return false;
	}
	for (SkillButton* button : this->GetPanel()->Buttons)
	{
		if (!button || button == this || !button->Button)
		{
			continue;
		}
		if (button->Button->SkillId != this->Button->SkillId)
		{
			continue;
		}
		const ButtonRuntime* runtime = SkillUIManager::Instance.FindButtonRuntime(
			this->GetPanel()->Group, button->Button);
		if (runtime
			&& runtime->Contributions.find(SkillUIManager::MakeUnitKey(unit))
				!= runtime->Contributions.end())
		{
			return true;
		}
	}
	return false;
}

ButtonRuntime* SkillButton::Runtime()
{
	if (this->IsPassengerButton || !this->GetPanel() || !this->Button)
	{
		return nullptr;
	}
	return SkillUIManager::Instance.EnsureButtonRuntime(
		this->GetPanel()->Group, this->Button);
}

void SkillButton::RefreshAvailability(const std::vector<TechnoClass*>& units)
{
	this->EnsureIcon();
	ButtonRuntime* runtime = this->Runtime();
	if (!runtime)
	{
		this->CastDisabled = false;
		return;
	}

	runtime->Contributions.clear();

	if (this->Button->Action == CommandAction::CastSkill
		&& this->Button->SkillId && !units.empty())
	{
		const SkillTypeData* data = SkillTypeRegistry::Get(this->Button->SkillId);
		for (TechnoClass* unit : units)
		{
			if (!unit || !data)
			{
				continue;
			}
			SkillStatus* status = SkillStatus::From(unit);
			SkillRuntime* skillRuntime = status ? status->GetRuntime(this->Button->SkillId) : nullptr;
			if (skillRuntime)
			{
				runtime->Contributions[SkillUIManager::MakeUnitKey(unit)] = BuildContribution(
					unit, status, this->Button->SkillId, skillRuntime, data);
			}
		}
	}

	runtime->Aggregate = BuildButtonAggregate(*runtime, this->Button->SkillId);
	this->CastDisabled = !runtime->Aggregate.CanCast
		|| !runtime->Aggregate.OwnerCanCast;
	runtime->Dirty = false;
}

SkillClockState SkillButton::ComputeClock(
	const SkillAggregate* aggregate, const SkillTypeData* skill,
	const ButtonRuntime* runtimeOverride) const
{
	SkillClockState clock{};
	if (!skill || !this->Button)
	{
		return clock;
	}

	static const std::map<UnitKey, UnitContribution> emptyContributions{};
	SkillPanel* const panel = this->GetPanel();
	const ButtonRuntime* runtimeButton = runtimeOverride
		? runtimeOverride
		: (panel ? SkillUIManager::Instance.FindButtonRuntime(panel->Group, this->Button) : nullptr);
	const auto& contributions = runtimeButton
		? runtimeButton->Contributions : emptyContributions;
	if (contributions.empty())
	{
		return clock;
	}

	const int frame = static_cast<int>(Unsorted::CurrentFrame);
	const bool isProduction = IsProductionSkill(skill);
	const SkillProductionState prodState = aggregate
		? aggregate->ProdState : SkillProductionState::Idle;
	const bool productionBuilding = isProduction
		&& (prodState == SkillProductionState::Producing
			|| prodState == SkillProductionState::OnHoldManual
			|| prodState == SkillProductionState::OnHoldNoFunds);
	if (productionBuilding)
	{
		int liveRemain = -1;
		int liveDuration = 0;
		for (const auto& [unit, contribution] : contributions)
		{
			(void)unit;
			if (!contribution.Production
				|| (contribution.Active <= 0 && contribution.Held <= 0
					&& contribution.NoFunds <= 0 && contribution.Orders <= 0))
			{
				continue;
			}
			const int unitDuration = std::max(1, contribution.ProductionDuration);
			const int progress = std::clamp(
				contribution.Progress, 0, unitDuration);
			const int unitRemain = contribution.ProductionDeadline > 0
				? std::max(0, contribution.ProductionDeadline - frame)
				: std::clamp(unitDuration - progress, 0, unitDuration);
			if (liveRemain < 0 || unitRemain < liveRemain)
			{
				liveRemain = unitRemain;
				liveDuration = unitDuration;
			}
		}
		if (liveRemain >= 0)
		{
			clock.Remain = liveRemain;
			clock.Duration = liveDuration;
			clock.Production = true;
		}
		return clock;
	}

	int nextChargeRemain = -1;
	int nextChargeDuration = 0;
	int maxCooldown = -1;
	const CooldownView* cooldowns = nullptr;
	if (skill->Cooldown > 0 && panel && !panel->Group.empty())
	{
		auto group = SkillUIManager::Instance.Groups.find(panel->Group);
		if (group != SkillUIManager::Instance.Groups.end()
			&& !group->second.Cooldowns.Empty()
			&& group->second.Cooldowns.MaxDeadlineForSkill(this->Button->SkillId) > frame)
		{
			cooldowns = &group->second.Cooldowns;
		}
	}
	const bool checkCharges = (skill->MaxCharges > 0 && skill->ChargeTime > 0)
		|| (aggregate && aggregate->TotalMaxCharges > 0);
	if (!cooldowns && !checkCharges)
	{
		return clock;
	}
	for (const auto& [unit, contribution] : contributions)
	{
		if (cooldowns && contribution.Visible)
		{
			int deadline = 0;
			if (cooldowns->TryGetDeadline(this->Button->SkillId, unit, deadline))
			{
				maxCooldown = std::max(maxCooldown, std::max(0, deadline - frame));
			}
		}
		const int unitMaxCharges = contribution.EffectiveMaxCharges > 0
			? contribution.EffectiveMaxCharges : skill->MaxCharges;
		if (checkCharges && unitMaxCharges > 0 && contribution.Charges < unitMaxCharges)
		{
			const int remain = contribution.ChargeDeadline > 0
				? std::max(0, contribution.ChargeDeadline - frame)
				: std::max(0, contribution.ChargeRemain);
			if (remain > 0 && (nextChargeRemain < 0 || remain < nextChargeRemain))
			{
				nextChargeRemain = remain;
				nextChargeDuration = contribution.ChargeDuration > 0
					? contribution.ChargeDuration
					: (skill->ChargeTime > 0 ? skill->ChargeTime : skill->Cooldown);
			}
		}
	}
	if (nextChargeRemain > 0 && maxCooldown > 0)
	{
		if (nextChargeRemain <= maxCooldown)
		{
			clock.Remain = nextChargeRemain;
			clock.Duration = nextChargeDuration;
		}
		else
		{
			clock.Remain = maxCooldown;
			clock.Duration = skill->Cooldown;
		}
	}
	else if (nextChargeRemain > 0)
	{
		clock.Remain = nextChargeRemain;
		clock.Duration = nextChargeDuration;
	}
	else if (maxCooldown > 0)
	{
		clock.Remain = maxCooldown;
		clock.Duration = skill->Cooldown;
	}
	return clock;
}

void SkillButton::ApplyContribution(TechnoClass* unit,
	const SkillContribution* newValue)
{
	if (!unit || !this->Button || this->Button->Action != CommandAction::CastSkill
		|| !this->Button->SkillId)
	{
		return;
	}
	ButtonRuntime* runtime = this->Runtime();
	if (!runtime)
	{
		return;
	}
	const UnitKey key = SkillUIManager::MakeUnitKey(unit);
	if (newValue)
	{
		runtime->Contributions[key] = *newValue;
	}
	else
	{
		runtime->Contributions.erase(key);
	}
	runtime->Dirty = true;
	SkillUIManager::Instance.AnyButtonDirty = true;

	if (newValue || !this->HasOtherButtonContribution(unit))
	{
		SkillUIManager::Instance.SyncRuntimeContribution(unit,
			this->Button->SkillId);
	}
}

void SkillButton::RemoveContribution(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	ButtonRuntime* runtime = this->Runtime();
	if (!runtime)
	{
		return;
	}
	runtime->Contributions.erase(SkillUIManager::MakeUnitKey(unit));
	runtime->Dirty = true;
	SkillUIManager::Instance.AnyButtonDirty = true;
	if (this->Button && !this->HasOtherButtonContribution(unit))
	{
		SkillUIManager::Instance.SyncRuntimeContribution(unit,
			this->Button->SkillId);
	}
}

static SHPStruct* PanelCloakFallback()
{
	static SHPStruct* fallback = nullptr;
	static bool loaded = false;
	if (!loaded)
	{
		loaded = true;
		fallback = FileSystem::LoadSHPFile("gclock2.shp");
	}
	return fallback;
}

static SHPStruct* PanelDarkenFallback()
{
	static SHPStruct* fallback = nullptr;
	static bool loaded = false;
	if (!loaded)
	{
		loaded = true;
		fallback = FileSystem::LoadSHPFile("darken.shp");
	}
	return fallback;
}

static SHPStruct* EnsurePanelCloak(CommandSetData* set)
{
	if (!set)
	{
		return PanelCloakFallback();
	}
	if (!set->CloakLoaded)
	{
		set->CloakLoaded = true;
		set->CloakSHP = FileSystem::LoadSHPFile(set->Cloak.c_str());
	}
	return set->CloakSHP;
}

static SHPStruct* EnsurePanelDarken(CommandSetData* set)
{
	if (!set)
	{
		return PanelDarkenFallback();
	}
	if (!set->DarkenLoaded)
	{
		set->DarkenLoaded = true;
		set->DarkenSHP = FileSystem::LoadSHPFile(set->Darken.c_str());
	}
	return set->DarkenSHP;
}

static SHPStruct* LoadedPanelCloak(CommandSetData* set)
{
	return set ? set->CloakSHP : PanelCloakFallback();
}

static SHPStruct* LoadedPanelDarken(CommandSetData* set)
{
	return set ? set->DarkenSHP : PanelDarkenFallback();
}

static void DrawButtonClock(DSurface* surface, CommandSetData* set,
	int drawX, int drawY, int width, int height, int remainValue, int durationValue)
{
	SHPStruct* clockSHP = LoadedPanelCloak(set);
	if (!surface || !clockSHP || clockSHP->Frames <= 1)
	{
		return;
	}
	const int duration = std::max(1, durationValue);
	const int remain = std::clamp(remainValue < 0 ? 0 : remainValue, 0, duration);
	const float progress = 1.0f - static_cast<float>(remain) / static_cast<float>(duration);
	const int lastFrame = std::max(1, static_cast<int>(clockSHP->Frames) - 1);
	const int frame = std::clamp(
		1 + static_cast<int>(progress * static_cast<float>(lastFrame - 1)),
		1, lastFrame);
	Point2D location{ drawX, drawY };
	RectangleStruct bounds{ 0, 0, drawX + width, drawY + height };
	surface->DrawSHP(FileSystem::SIDEBAR_PAL, clockSHP, frame,
		&location, &bounds, BlitterFlags::bf_400 | BlitterFlags::TransLucent50,
		0, 0, ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
}

bool SkillButton::Draw(bool forced)
{
	const int drawX = this->SidebarSurface
		? this->X - DSurface::SidebarBounds.X
		: this->X - this->SurfaceOffsetX;
	const int drawY = this->SidebarSurface
		? this->Y
		: this->Y - this->SurfaceOffsetY;
	if (this->UiHidden || !this->LayoutVisible)
	{
		return false;
	}
	SkillPanel* const panel = this->GetPanel();
	if (panel && !panel->Global && !panel->IndependentLocal
		&& !SkillUIManager::Instance.DisplayedGroup.empty()
		&& panel->Group != SkillUIManager::Instance.DisplayedGroup)
	{
		return false;
	}
	if (!forced)
	{
		return false;
	}

	if ((!SkillUIManager::Instance.Visible && !this->GlobalPanel)
		|| !this->Button)
	{
		return false;
	}

	const bool cast = this->Button->Action == CommandAction::CastSkill;
	const uint64_t skillId = this->Button->SkillId;
	SkillTypeData* skill = nullptr;
	const ButtonRuntime* runtimeButton = nullptr;
	if (cast && panel)
	{
		runtimeButton = SkillUIManager::Instance.FindButtonRuntime(
			panel->Group, this->Button);
	}

	if (cast)
	{
		skill = SkillTypeRegistry::Get(skillId);
		if (!skill || !runtimeButton || runtimeButton->Contributions.empty()
			|| !runtimeButton->Aggregate.Visible)
		{
			return false;
		}
	}

	const SkillAggregate* aggregate = runtimeButton
		? &runtimeButton->Aggregate : nullptr;
	int totalCharges = aggregate ? aggregate->TotalCharges : 0;
	const bool hasChargeDisplay = cast && skill
		&& (skill->MaxCharges > 0 || (aggregate && aggregate->TotalMaxCharges > 0));
	const bool noCharges = hasChargeDisplay && totalCharges <= 0;
	const bool isProduction = cast && skill && IsProductionSkill(skill);
	SkillProductionState prodState = aggregate
		? aggregate->ProdState : SkillProductionState::Idle;
	const bool productionBuilding = isProduction
		&& (prodState == SkillProductionState::Producing
			|| prodState == SkillProductionState::OnHoldManual
			|| prodState == SkillProductionState::OnHoldNoFunds);
	int totalOrders = aggregate ? aggregate->TotalOrders : 0;
	int totalReady = aggregate ? aggregate->TotalReady : 0;
	DSurface* surface = this->SidebarSurface ? DSurface::Sidebar : DSurface::Composite;
	if (!surface)
	{
		return false;
	}
	RectangleStruct rect{ drawX, drawY, this->Width, this->Height };
	if (!this->Button->Background.empty() && !this->Button->BackgroundSHPLoaded)
	{
		this->Button->BackgroundSHPLoaded = true;
		this->Button->BackgroundSHP = FileSystem::LoadSHPFile(this->Button->Background.c_str());
	}
	if (this->Button->DrawBackground)
	{
		surface->FillRect(&rect, Drawing::RGB_To_Int(32, 32, 32));
	}
	if (this->Button->BackgroundSHP)
	{
		Point2D location{ drawX, drawY };
		RectangleStruct bounds = surface->GetRect();
		ConvertClass* bgPalette = this->Button->BackgroundPalette.empty()
			? FileSystem::CAMEO_PAL : LookupPanelPalette(this->Button->BackgroundPalette);
		surface->DrawSHP(bgPalette, this->Button->BackgroundSHP,
			this->Button->BackgroundFrame, &location, &bounds,
			BlitterFlags::bf_400, 0, 0, ZGradient::Ground, 1000,
			0, nullptr, 0, 0, 0);
	}
	if (this->Button->IconSHP)
	{
		Point2D location{ drawX, drawY };
		RectangleStruct bounds = surface->GetRect();
		surface->DrawSHP(FileSystem::CAMEO_PAL, this->Button->IconSHP,
			this->Button->IconFrame, &location, &bounds,
			BlitterFlags::bf_400, 0, 0, ZGradient::Ground, 1000,
			0, nullptr, 0, 0, 0);
	}
	else if (!this->Button->IconPCX.empty() && this->Button->IconSurface)
	{
		RectangleStruct iconRect{ drawX, drawY, this->Width, this->Height };
		PCX::Instance.BlitToSurface(&iconRect, surface, this->Button->IconSurface);
	}
	const bool castBlocked = cast && this->CastDisabled;
	if (noCharges || castBlocked)
	{
		CommandSetData* panelSet = panel ? panel->Set : nullptr;
		SHPStruct* darken = LoadedPanelDarken(panelSet);
		if (darken)
		{
			Point2D location{ drawX, drawY };
			RectangleStruct bounds{ 0, 0,
				drawX + this->Width, drawY + this->Height };
			surface->DrawSHP(FileSystem::SIDEBAR_PAL, darken, 0, &location, &bounds,
				BlitterFlags::bf_400 | BlitterFlags::Darken, 0, 0,
				ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
		}
	}
	const SkillClockState clock = this->ComputeClock(aggregate, skill, runtimeButton);

	if (clock.Remain > 0 || (clock.Production && clock.Remain >= 0))
	{
		DrawButtonClock(surface,
			panel ? panel->Set : nullptr,
			drawX, drawY, this->Width, this->Height,
			clock.Remain, clock.Duration);
	}

	if (isProduction)
	{
		const wchar_t* label = nullptr;
		COLORREF color = Drawing::RGB_To_Int(220, 220, 220);
		switch (prodState)
		{
		case SkillProductionState::OnHoldManual:
			label = L"HOLD";
			color = Drawing::RGB_To_Int(255, 220, 80);
			break;
		case SkillProductionState::OnHoldNoFunds:
			label = L"NO FUNDS";
			color = Drawing::RGB_To_Int(255, 80, 80);
			break;
		default:
			break;
		}
		if (label)
		{
			RectangleStruct fullBounds = surface->GetRect();
			Point2D labelPos{ drawX + 2, drawY + this->Height - 14 };
			surface->DrawText(label, &fullBounds, &labelPos, color, 0,
				TextPrintType::Point8 | TextPrintType::FullShadow);
		}
	}
	const bool frameBlocked = noCharges || castBlocked;
	const bool frameHighlighted = SkillUIManager::Instance.GetCurrentButton() == this;
	const bool drawFrame = !this->SidebarSurface
		|| (frameHighlighted && !frameBlocked);
	if (drawFrame)
	{
		surface->DrawRect(&rect, frameBlocked
			? Drawing::RGB_To_Int(90, 90, 90)
			: (frameHighlighted
				? Drawing::RGB_To_Int(240, 220, 120)
				: Drawing::RGB_To_Int(180, 180, 180)));
	}

	RectangleStruct bounds = surface->GetRect();
	wchar_t numberBuf[32]{};

	if (cast && clock.Remain > 0)
	{
		swprintf_s(numberBuf, L"%d", clock.Remain);
		Point2D cooldownPos{ drawX + 2, drawY + this->Height - 14 };
		surface->DrawText(numberBuf, &bounds, &cooldownPos,
			Drawing::RGB_To_Int(255, 220, 120), 0,
			TextPrintType::Point8 | TextPrintType::FullShadow);
	}

	if (hasChargeDisplay)
	{
		const int len = swprintf_s(numberBuf, L"x%d", totalCharges);
		const int boxWidth = 6 * std::max(1, len) + 4;
		RectangleStruct bg{ drawX + this->Width - boxWidth - 2, drawY + this->Height - 14, boxWidth, 12 };
		surface->FillRect(&bg, Drawing::RGB_To_Int(0, 0, 0));
		Point2D chargesPos{ bg.X + 2, bg.Y + 1 };
		const COLORREF chargeColor = noCharges
			? Drawing::RGB_To_Int(45, 45, 45)
			: Drawing::RGB_To_Int(80, 255, 80);
		surface->DrawText(numberBuf, &bounds, &chargesPos, chargeColor, 0,
			TextPrintType::Point8 | TextPrintType::FullShadow);
	}

	if (isProduction)
	{
		const int total = totalOrders;
		if (total > 1 || (total == 1 && !productionBuilding))
		{
			const int len = swprintf_s(numberBuf, L"%d", total);
			Point2D countPos{ drawX + this->Width - 14, drawY + 2 };
			const int countBoxWidth = 6 * std::max(1, len) + 4;
			RectangleStruct countBg{ countPos.X - 2, countPos.Y - 1,
				countBoxWidth, 12 };
			surface->FillRect(&countBg, Drawing::RGB_To_Int(0, 0, 0));
			surface->DrawText(numberBuf, &bounds, &countPos,
				Drawing::RGB_To_Int(255, 255, 0), 0,
				TextPrintType::Point8 | TextPrintType::FullShadow);
		}
		if (totalReady > 0)
		{
			const int len = swprintf_s(numberBuf, L"%d", totalReady);
			const int boxWidth = 6 * std::max(1, len) + 4;
			RectangleStruct bg{ drawX + 2, drawY + 5, boxWidth, 12 };
			surface->FillRect(&bg, Drawing::RGB_To_Int(0, 0, 0));
			Point2D readyPos{ bg.X + 2, drawY + 2 };
			surface->DrawText(numberBuf, &bounds, &readyPos,
				Drawing::RGB_To_Int(80, 255, 80), 0,
				TextPrintType::Point8 | TextPrintType::FullShadow);
		}
	}

	bool autoCastOn = cast && skill && skill->AutoCast
		&& aggregate && aggregate->TotalAutoCast > 0;
	if (autoCastOn)
	{
		RectangleStruct dot{ drawX + 4, drawY + this->Height - 8, 4, 4 };
		surface->FillRect(&dot, Drawing::RGB_To_Int(80, 255, 80));
	}

	if (this->IsPassengerButton)
	{
		if (TechnoClass* member = this->MemberKey.Resolve())
		{
			TechnoTypeClass* memberType = member->GetTechnoType();
			const int maxHp = memberType ? std::max(1, memberType->Strength) : 1;
			const int curHp = std::clamp(member->Health, 0, maxHp);
			const int barMaxW = std::max(4, this->Width - 6);
			const int barFillW = std::clamp(
				static_cast<int>((static_cast<long long>(barMaxW) * curHp + maxHp - 1) / maxHp),
				1, barMaxW);
			RectangleStruct barBg{ drawX + 3, drawY + this->Height - 6, barMaxW, 3 };
			surface->FillRect(&barBg, Drawing::RGB_To_Int(12, 12, 12));
			const double ratio = static_cast<double>(curHp) / static_cast<double>(maxHp);
			const COLORREF hpColor = ratio > 0.5
				? Drawing::RGB_To_Int(60, 235, 60)
				: (ratio > 0.25
					? Drawing::RGB_To_Int(245, 215, 50)
					: Drawing::RGB_To_Int(235, 55, 55));
			RectangleStruct barFill{ drawX + 3, drawY + this->Height - 6, barFillW, 3 };
			surface->FillRect(&barFill, hpColor);

			if (member->Veterancy.IsElite() || member->Veterancy.IsVeteran())
			{
				const bool elite = member->Veterancy.IsElite();
				const wchar_t* badge = elite ? L"**" : L"*";
				Point2D badgePos{ drawX + this->Width - (elite ? 15 : 9), drawY + 1 };
				surface->DrawText(badge, &bounds, &badgePos,
					elite ? Drawing::RGB_To_Int(255, 215, 60) : Drawing::RGB_To_Int(210, 225, 255),
					0, TextPrintType::Point8 | TextPrintType::FullShadow);
			}
		}
	}

	return true;
}
const wchar_t* SkillButton::GetTooltipText()
{
	if (this->IsPassengerButton)
	{
		this->DynamicTooltipText.clear();
		TechnoClass* member = this->MemberKey.Resolve();
		TechnoTypeClass* memberType = member ? member->GetTechnoType() : nullptr;
		if (!member || !memberType)
		{
			return L"";
		}
		if (memberType->UIName && *memberType->UIName)
		{
			this->DynamicTooltipText = memberType->UIName;
		}
		else if (memberType->Name[0] != '\0')
		{
			this->DynamicTooltipText = String2WString(memberType->Name);
		}
		else
		{
			this->DynamicTooltipText = String2WString(memberType->ID);
		}
		const int maxHp = std::max(1, memberType->Strength);
		const int curHp = std::clamp(member->Health, 0, maxHp);
		this->DynamicTooltipText += L" [" + std::to_wstring(curHp)
			+ L"/" + std::to_wstring(maxHp) + L"]";
		return this->DynamicTooltipText.c_str();
	}

	if (!this->Button)
	{
		return L"";
	}

	std::wstring text{};
	if (!this->Button->UIName.empty())
	{
		if (!this->Button->UITextLoaded)
		{
			this->Button->UITextLoaded = true;
			const wchar_t* csf = StringTable::LoadString(this->Button->UIName.c_str());
			if (csf && *csf && std::wcsncmp(csf, L"MISSING:", 8) != 0)
			{
				this->Button->UIText = csf;
			}
		}
		if (this->Button->UIText)
		{
			text = this->Button->UIText;
		}
	}

	if (text.empty())
	{
		std::string label = this->Button->Text;
		if (label.empty())
		{
			if (this->Button->Action == CommandAction::CastSkill && this->Button->SkillId != 0)
			{
				SkillTypeData* skill = SkillTypeRegistry::Get(this->Button->SkillId);
				if (skill)
				{
					label = skill->Name.empty() ? skill->ID : skill->Name;
				}
			}
			if (label.empty())
			{
				label = this->Button->ID;
			}
		}
		text = String2WString(label);
	}

	if (this->Button->Action == CommandAction::CastSkill && this->Button->SkillId != 0)
	{
		const SkillTypeData* skill = SkillTypeRegistry::Get(this->Button->SkillId);
		HouseClass* owner = nullptr;
		if (ButtonRuntime* runtime = this->Runtime())
		{
			for (const auto& [key, contribution] : runtime->Contributions)
			{
				(void)contribution;
				if (TechnoClass* unit = key.Resolve())
				{
					owner = unit->Owner;
					break;
				}
			}
		}
		const int moneyCost = ResolveSkillMoneyCost(skill, owner);
		if (moneyCost > 0)
		{
			if (!text.empty())
			{
				text += L"\n";
			}
			text += L"$" + std::to_wstring(moneyCost);
		}
	}

	this->Button->TooltipText = text;
	return this->Button->TooltipText.c_str();
}

void SkillButton::OnMouseEnter()
{
	SkillUIManager::Instance.SetCurrentButton(this);
	if (this->SidebarSurface)
	{
		OriginalSidebar::MarkDirty();
	}
	if (CCToolTip* toolTip = CCToolTip::Instance)
	{
		toolTip->SaveTimerDelay();
		toolTip->SetTimerDelay(0);
	}
	MouseClass* mouse = &MouseClass::Instance;
	mouse->UpdateCursor(MouseCursorType::Default, false);
}

void SkillButton::OnMouseLeave()
{
	SkillUIManager::Instance.ClearCurrentButton(this);
	if (this->SidebarSurface)
	{
		OriginalSidebar::MarkDirty();
	}
	if (CCToolTip* toolTip = CCToolTip::Instance)
	{
		toolTip->RestoreTimeDelay();
	}
	MouseClass* mouse = &MouseClass::Instance;
	mouse->UpdateCursor(MouseCursorType::Default, false);
}

bool SkillButton::Action(GadgetFlag flags, DWORD* pKey, KeyModifier modifier)
{
	if (!this->LayoutVisible)
	{
		return false;
	}
	if (this->SidebarSurface)
	{
		OriginalSidebar::MarkDirty();
	}
	if (!SkillUIManager::Instance.Visible
		&& !(this->GetPanel() && this->GetPanel()->Global))
	{
		return false;
	}
	if (this->GetPanel() && !this->GetPanel()->Global
		&& !this->GetPanel()->IndependentLocal
		&& !SkillUIManager::Instance.DisplayedGroup.empty()
		&& this->GetPanel()->Group != SkillUIManager::Instance.DisplayedGroup)
	{
		return false;
	}

	if (static_cast<int>(flags) & static_cast<int>(GadgetFlag::LeftPress))
	{
		const bool castButton = this->Button
			&& this->Button->Action == CommandAction::CastSkill;
		if (!castButton || !this->CastDisabled)
		{
			SkillUIManager::Instance.OnButtonClick(this);
		}
	}
	else if (static_cast<int>(flags) & static_cast<int>(GadgetFlag::RightPress))
	{
		SkillUIManager::Instance.OnButtonRightClick(this);
	}
	return CallEngineGadgetAction(this, flags, pKey, modifier);
}

SkillBar::~SkillBar()
{
	SkillUIManager::OnGadgetDestroyed(this);
}

SkillBar::SkillBar(int x, int y, int width, int height)
	: GadgetClass(x, y, width, height, static_cast<GadgetFlag>(0), false)
{
	InstallSkillGadgetVtable(this, true);
}

namespace SkillUIDetail
{
	std::map<std::string, ConvertClass*>& PanelPaletteCache()
	{
		static std::map<std::string, ConvertClass*> cache{};
		return cache;
	}

	void ClearPanelPaletteCache()
	{
		auto& cache = PanelPaletteCache();
		for (auto& [name, convert] : cache)
		{
			(void)name;
			if (convert && convert != FileSystem::PALETTE_PAL)
			{
				GameDelete(convert);
			}
		}
		cache.clear();
	}

	ConvertClass* LookupPanelPalette(const std::string& name)
	{
		if (name.empty())
		{
			return FileSystem::PALETTE_PAL;
		}
		auto it = PanelPaletteCache().find(name);
		return it == PanelPaletteCache().end()
			? FileSystem::PALETTE_PAL : it->second;
	}

	ConvertClass* GetPanelPalette(const std::string& name)
	{
		if (name.empty())
		{
			return FileSystem::PALETTE_PAL;
		}
		auto& cache = PanelPaletteCache();
		auto it = cache.find(name);
		if (it != cache.end())
		{
			return it->second;
		}
		BytePalette* raw = FileSystem::AllocatePalette(name.c_str());
		ConvertClass* convert = nullptr;
		if (raw)
		{
			convert = GameCreate<ConvertClass>(*raw, *raw, DSurface::Primary, 1, false);
			GameDelete(raw);
		}
		if (!convert)
		{
			convert = FileSystem::PALETTE_PAL;
		}
		cache[name] = convert;
		return convert;
	}

	void EnsurePanelAssets(CommandSetData* set)
	{
		if (set && !set->Background.empty() && !set->BackgroundLoaded)
		{
			set->BackgroundLoaded = true;
			set->BackgroundSHP = FileSystem::LoadSHPFile(set->Background.c_str());
		}
		EnsurePanelCloak(set);
		EnsurePanelDarken(set);
		if (set)
		{
			GetPanelPalette(set->Palette);
		}
		EnsurePanelCloak(nullptr);
		EnsurePanelDarken(nullptr);
	}

	void EnsurePanelAssets(const std::vector<CommandSetData*>& sets)
	{
		for (CommandSetData* set : sets)
		{
			EnsurePanelAssets(set);
		}
		EnsurePanelAssets(nullptr);
	}
}

bool SkillBar::Draw(bool forced)
{
	(void)forced;
	// GScreenClass::Input sets LogicalSurface (DSurface::Temp) to HiddenSurface
	// and calls Draw_Me(false) before TacticalMap overwrites CompositeSurface.
	// Only draw during the actual GScreenClass::Render pass.
	if (this->SidebarSurface || DSurface::Temp != DSurface::Composite)
	{
		return false;
	}
	if (!this->DrawBackground())
	{
		return false;
	}
	this->DrawButtons();
	return true;
}

bool SkillBar::DrawBackground()
{
	SkillPanel* panel = this->GetPanel();
	if (!panel || panel->Presentation != SkillPanelPresentation::Screen
		|| !panel->Set || panel->Buttons.empty())
	{
		return false;
	}
	const int drawX = this->SidebarSurface
		? this->X - DSurface::SidebarBounds.X
		: this->X - this->SurfaceOffsetX;
	const int drawY = this->SidebarSurface
		? this->Y
		: this->Y - this->SurfaceOffsetY;
	if (!panel->Global
		&& !panel->IndependentLocal
		&& !SkillUIManager::Instance.DisplayedGroup.empty()
		&& panel->Group != SkillUIManager::Instance.DisplayedGroup)
	{
		return false;
	}
	if (this->UiHidden || (!SkillUIManager::Instance.Visible && !this->GlobalPanel))
	{
		return false;
	}

#ifdef _DEBUG
	const auto drawStart = std::chrono::steady_clock::now();
#endif
	DSurface* surface = this->SidebarSurface ? DSurface::Sidebar : DSurface::Composite;
	RectangleStruct rect{ drawX, drawY, this->Width, this->Height };
	CommandSetData* set = panel->Set;
	bool drewBackground = false;
	if (set && set->BackgroundSHP)
	{
		Point2D location{ drawX, drawY };
		RectangleStruct bounds = surface->GetRect();
		surface->DrawSHP(LookupPanelPalette(set->Palette), set->BackgroundSHP, 0,
			&location, &bounds, BlitterFlags::bf_400, 0, 0,
			ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
		drewBackground = true;
	}
	const bool drawSystemBg = set && set->DrawBackgroundSpecified
		? set->DrawBackground
		: SkillUIManager::Instance.DrawDefaultBackground;
	if (!drewBackground && !this->SidebarSurface && drawSystemBg)
	{
		surface->FillRect(&rect, Drawing::RGB_To_Int(18, 18, 18));
		surface->DrawRect(&rect, Drawing::RGB_To_Int(80, 80, 80));
	}

#ifdef _DEBUG
	SkillPerf::DrawUs += static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::microseconds>(
			std::chrono::steady_clock::now() - drawStart).count());
#endif
	return true;
}

void SkillBar::DrawButtons()
{
	const std::vector<SkillButton*>* buttonList = this->GetPanel()
		? &this->GetPanel()->Buttons : nullptr;
	if (!buttonList)
	{
		return;
	}
	for (SkillButton* button : *buttonList)
	{
		if (button)
		{
			button->Draw(true);
		}
	}
}

bool SkillBar::Clicked(DWORD* pKey, GadgetFlag flags, int x, int y, KeyModifier modifier)
{
	return false;
}

void SkillUIManager::RefreshHoverButton()
{
	if (OriginalSidebar::UpdateHover())
	{
		return;
	}
	WWMouseClass* mouse = WWMouseClass::Instance;
	if (!mouse)
	{
		this->ClearCurrentButton();
		return;
	}
	Point2D point{};
	if (!mouse->GetCoords(&point))
	{
		this->ClearCurrentButton();
		return;
	}

	auto over = [&](SkillButton* button) -> bool
	{
		return button && button->Button && button->LayoutVisible && !button->UiHidden
			&& point.X >= button->X && point.X < button->X + button->Width
			&& point.Y >= button->Y && point.Y < button->Y + button->Height;
	};
	if (over(this->GetCurrentButton()))
	{
		return;
	}
	this->ClearCurrentButton();

	auto scan = [&](const std::vector<SkillButton*>& buttons)
	{
		if (this->GetCurrentButton())
		{
			return;
		}
		for (SkillButton* button : buttons)
		{
			if (over(button))
			{
				this->SetCurrentButton(button);
				return;
			}
		}
	};
	for (uint64_t panelId : this->ActivePanels)
	{
		SkillPanel* panel = this->FindPanelById(panelId);
		if (panel)
		{
			scan(panel->Buttons);
		}
	}

}

void SkillUIManager::OnGadgetDestroyed(GadgetClass* gadget)
{
	if (!gadget)
	{
		return;
	}
	ClearGadgetReferences(gadget);
	for (SkillPanel& panel : SkillUIManager::Instance.Panels)
	{
		if (panel.Bar == gadget)
		{

			panel.Bar = nullptr;
		}
		for (SkillButton*& button : panel.Buttons)
		{
			if (button == gadget)
			{

				button = nullptr;
			}
		}
	}
}


std::vector<SkillButton*> SkillUIManager::ButtonsForSkill(uint64_t skillId) const
{
	std::vector<SkillButton*> buttons{};
	for (const auto& [unit, skills] : this->Subscriptions)
	{
		auto it = skills.find(skillId);
		if (it == skills.end())
		{
			continue;
		}
		for (const SubscriptionRef& ref : it->second)
		{
			if (SkillUIManager::Instance.FindButtonById(ref.ButtonId)
				&& std::find(buttons.begin(), buttons.end(), SkillUIManager::Instance.FindButtonById(ref.ButtonId)) == buttons.end())
			{
				buttons.push_back(SkillUIManager::Instance.FindButtonById(ref.ButtonId));
			}
		}
	}
	return buttons;
}

std::vector<SkillButton*> SkillUIManager::ButtonsForUnit(TechnoClass* unit) const
{
	std::vector<SkillButton*> buttons{};
	if (!unit)
	{
		return buttons;
	}
	auto it = this->Subscriptions.find(unit->UniqueID);
	if (it == this->Subscriptions.end())
	{
		return buttons;
	}
	for (const auto& [skillId, refs] : it->second)
	{
		for (const SubscriptionRef& ref : refs)
		{
			SkillButton* found = this->FindButtonById(ref.ButtonId);
			if (found && std::find(buttons.begin(), buttons.end(), found) == buttons.end())
			{
				buttons.push_back(found);
			}
		}
	}
	return buttons;
}

std::vector<TechnoClass*> SkillUIManager::ButtonScope(SkillButton* button) const
{
	std::vector<TechnoClass*> units{};
	SkillPanel* panel = button ? button->GetPanel() : nullptr;
	if (!panel)
	{
		return units;
	}
	auto group = this->Groups.find(panel->Group);
	if (group != this->Groups.end())
	{
		units.reserve(group->second.Members.size());
		for (const UnitKey& key : group->second.MemberOrder)
		{
			auto member = group->second.Members.find(key);
			if (member != group->second.Members.end())
			{
				TechnoClass* resolved = member->second.Unit.Resolve();
				if (resolved && std::find(units.begin(), units.end(), resolved) == units.end())
				{
					units.push_back(resolved);
				}
			}
		}
		for (const auto& [key, entry] : group->second.Members)
		{
			(void)key;
			TechnoClass* resolved = entry.Unit.Resolve();
			if (resolved && std::find(units.begin(), units.end(), resolved) == units.end())
			{
				units.push_back(resolved);
			}
		}
	}
	if (units.empty() && !panel->Global)
	{
		return this->PanelUnitsForRebuild();
	}
	return units;
}

std::vector<TechnoClass*> SkillUIManager::ButtonUnits(SkillButton* button) const
{
	std::vector<TechnoClass*> units{};
	SkillPanel* panel = button ? button->GetPanel() : nullptr;
	if (!button || !button->Button || !panel)
	{
		return units;
	}
	if (button->Button->Action != CommandAction::CastSkill)
	{
		return units;
	}
	const ButtonRuntime* runtime = this->FindButtonRuntime(
		panel->Group, button->Button);
	if (runtime)
	{
		units.reserve(runtime->Contributions.size());
		for (const auto& [key, contribution] : runtime->Contributions)
		{
			(void)contribution;
			if (TechnoClass* resolved = key.Resolve())
			{
				units.push_back(resolved);
			}
		}
	}
	return units;
}

SkillPanel* SkillButton::GetPanel() const
{
	return SkillUIManager::Instance.FindPanelById(this->PanelId);
}

SkillPanel* SkillBar::GetPanel() const
{
	return SkillUIManager::Instance.FindPanelById(this->PanelId);
}

void SkillUIManager::RegisterButton(SkillButton* button)
{
	if (!button || !button->GetPanel())
	{
		return;
	}
	this->EnsureButtonId(button);
	this->SyncButtonSubscriptions(button);
}

SkillButton* SkillUIManager::GetCurrentButton() const
{
	SkillButton* button = this->FindButtonById(this->CurrentButtonId);
	if (!button || !button->Button || button->UiHidden || !button->LayoutVisible)
	{
		return nullptr;
	}
	return button;
}

void SkillUIManager::SetCurrentButton(SkillButton* button)
{
	if (button && (!button->Button || button->UiHidden || !button->LayoutVisible))
	{
		button = nullptr;
	}
	this->CurrentButtonId = button ? button->ButtonId : 0;
}

void SkillUIManager::ClearCurrentButton(SkillButton* button)
{
	if (!button)
	{
		this->CurrentButtonId = 0;
		return;
	}
	if (this->FindButtonById(this->CurrentButtonId) == button)
	{
		this->CurrentButtonId = 0;
	}
}

void SkillUIManager::ClearCurrentGadget(const GadgetClass* gadget)
{
	if (!gadget || !this->CurrentButtonId)
	{
		return;
	}
	if (static_cast<const GadgetClass*>(this->FindButtonById(this->CurrentButtonId)) == gadget)
	{
		this->CurrentButtonId = 0;
	}
}

SkillPanel* SkillUIManager::FindPanelById(uint64_t panelId) const
{
	if (!panelId)
	{
		return nullptr;
	}
	auto it = this->PanelsById.find(panelId);
	return it != this->PanelsById.end() ? it->second : nullptr;
}

SkillButton* SkillUIManager::FindButtonById(uint64_t buttonId) const
{
	if (!buttonId)
	{
		return nullptr;
	}
	auto it = this->ButtonsById.find(buttonId);
	return it != this->ButtonsById.end() ? it->second : nullptr;
}

void SkillUIManager::UnregisterButton(SkillButton* button)
{
	if (!button)
	{
		return;
	}
	this->RemoveButtonSubscriptions(button);
	if (button->ButtonId)
	{
		this->ButtonsById.erase(button->ButtonId);
	}
}

void SkillUIManager::ReindexButtonUnits(SkillButton* button)
{
	if (!button)
	{
		return;
	}
	this->SyncButtonSubscriptions(button);
}

void SkillUIManager::ReleasePanelButtons(SkillPanel& panel)
{
	std::vector<SkillButton*> buttons = std::move(panel.Buttons);
	panel.Buttons.clear();
	for (SkillButton* button : buttons)
	{
		if (!button)
		{
			continue;
		}
		if (auto group = this->Groups.find(panel.Group);
			group != this->Groups.end() && !button->IsPassengerButton && button->Button)
		{
			auto& runtimes = group->second.Buttons;
			runtimes.erase(
				std::remove_if(runtimes.begin(), runtimes.end(),
					[&](const ButtonRuntime& runtime)
					{
						return runtime.Button == button->Button;
					}),
				runtimes.end());
		}
		this->UnregisterButton(button);
		SetGadgetInGScreen(button, button->InGScreen, false);
		GameDelete(button);
	}
}

void SkillUIManager::ValidatePanelOwnership(const SkillPanel& panel) const
{
#ifdef _DEBUG
	if (!panel.Id)
	{
		return;
	}
	if (panel.Bar)
	{
		assert(panel.Bar->PanelId == panel.Id);
	}
	for (const SkillButton* button : panel.Buttons)
	{
		if (button)
		{
			assert(button->PanelId == panel.Id);
		}
	}
#endif
}
