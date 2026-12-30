#include "SkillStatusInternal.h"

using namespace SkillStatusDetail;

namespace
{
	bool IsLiveAnim(AnimClass* pAnim)
	{
		if (!pAnim || false)
		{
			return false;
		}
		for (int i = 0; i < AnimClass::Array.Count; ++i)
		{
			if (AnimClass::Array.Items[i] == pAnim)
			{
				return true;
			}
		}
		return false;
	}

	CellClass* ResolveFactoryRallyCell(BuildingClass* factory)
	{
		if (!factory)
		{
			return nullptr;
		}
		AbstractClass* focus = factory->ArchiveTarget;
		CellClass* rallyCell = abstract_cast<CellClass*>(focus);
		if (!rallyCell && focus)
		{
			rallyCell = MapClass::Instance.TryGetCellAt(focus->GetCoords());
		}
		return rallyCell;
	}

	void ApplyFactoryAnimOwner(AnimClass* pAnim, BuildingClass* factory, CellClass* pCell)
	{
		if (!pAnim || !factory)
		{
			return;
		}
		pAnim->SetOwnerObject(factory);
		if (factory->Owner)
		{
			const int colorIndex = std::clamp(factory->Owner->ColorSchemeIndex, 0, 15);
			ColorScheme* scheme = ColorScheme::Array.Items[colorIndex];
			if (scheme && scheme->LightConvert)
			{
				pAnim->LightConvert = scheme->LightConvert;
				pAnim->LightConvertIndex = colorIndex;
			}
		}
		if (pCell)
		{
			pAnim->TintColor = std::clamp(
				static_cast<int>(pCell->Intensity_Normal), 0, 2000);
		}
	}

	void CreateCellAnim(BuildingClass* factory, CellClass* pCell,
		const std::string& animName)
	{
		if (!pCell || animName.empty())
		{
			return;
		}
		AnimTypeClass* animType = AnimTypeClass::Find(animName.c_str());
		if (!animType)
		{
			return;
		}
		AnimClass* pAnim = GameCreate<AnimClass>(animType,
			pCell->GetCoordsWithBridge(), 0, 1, 0x600, 0);
		ApplyFactoryAnimOwner(pAnim, factory, pCell);
	}

	void CreateRallyPointAnim(BuildingClass* factory, CellClass* rallyCell,
		const std::string& animName)
	{
		CreateCellAnim(factory, rallyCell, animName);
	}

	AnimClass* CreateFactoryDoorAnim(BuildingClass* factory, const FactoryAnimData& animData)
	{
		if (!factory || !animData.IsValid())
		{
			return nullptr;
		}
		const std::string& animName = (!factory->IsGreenHP() && !animData.AnimDamaged.empty())
			? animData.AnimDamaged : animData.Anim;
		AnimTypeClass* animType = AnimTypeClass::Find(animName.c_str());
		if (!animType)
		{
			return nullptr;
		}
		AnimClass* pAnim = GameCreate<AnimClass>(animType,
			factory->GetRenderCoords(), 0, 1, 0x600, animData.ZAdjust);
		if (pAnim)
		{
			pAnim->IsBuildingAnim = true;
			pAnim->ZAdjust = animData.ZAdjust;
			pAnim->YSortAdjust = animData.YSort;
			ApplyFactoryAnimOwner(pAnim, factory, factory->GetCell());
		}
		return pAnim;
	}

	void MarkFactoryDirty(BuildingClass* factory)
	{
		if (!factory || !factory->Type || !TacticalClass::Instance)
		{
			return;
		}
		RectangleStruct bounds{ -64, -96, 128, 128 };
		if (SHPStruct* image = factory->Type->GetImage())
		{
			bounds = image->GetFrameBounds(0);
		}
		const Point2D pos = SkillCoordsToClient(TacticalClass::Instance, factory->GetRenderCoords());
		const RectangleStruct area{ pos.X + bounds.X, pos.Y + bounds.Y,
			bounds.Width, bounds.Height };
		TacticalClass::Instance->RegisterDirtyArea(area, false);
	}
}

void SkillStatusDetail::StopFactoryDoorAnims(SkillStatus::FactoryDoorRuntime& runtime)
{
	if (IsLiveAnim(runtime.UnderAnim))
	{
		runtime.UnderAnim->UnInit();
	}
	runtime.UnderAnim = nullptr;
	if (IsLiveAnim(runtime.OverAnim))
	{
		runtime.OverAnim->UnInit();
	}
	runtime.OverAnim = nullptr;
}

SkillProductionState SkillStatus::GetProductionState(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end())
	{
		return SkillProductionState::Idle;
	}
	if (it->second.ReadyCount > 0)
	{
		return SkillProductionState::Ready;
	}
	if (it->second.State == SkillProductionState::OnHoldManual
		|| it->second.State == SkillProductionState::OnHoldNoFunds)
	{
		return it->second.State;
	}
	return it->second.ProducingActive
		? SkillProductionState::Producing : SkillProductionState::Idle;
}

int SkillStatus::GetProductionReadyCount(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it == this->Productions.end() ? 0 : it->second.ReadyCount;
}

bool SkillStatus::CanExecuteReadyNext(uint64_t nextSkillId) const
{
	bool linked = false;
	for (const auto& [productionId, prod] : this->Productions)
	{
		if (prod.ReadyNextSkill == nextSkillId)
		{
			linked = true;
			if (prod.ReadyCount > 0)
			{
				return true;
			}
		}
	}
	return !linked;
}

int SkillStatus::GetReadyNextCount(uint64_t nextSkillId) const
{
	int count = 0;
	for (const auto& [productionId, prod] : this->Productions)
	{
		if (prod.ReadyNextSkill == nextSkillId)
		{
			count += prod.ReadyCount;
		}
	}
	return count;
}
bool SkillStatus::HasReadyNext(uint64_t nextSkillId) const
{
	for (const auto& [productionId, prod] : this->Productions)
	{
		if (prod.ReadyNextSkill == nextSkillId && prod.ReadyCount > 0)
		{
			return true;
		}
	}
	return false;
}
bool SkillStatus::IsReadyNextBlocked(uint64_t nextSkillId) const
{
	bool referenced = false;
	for (const auto& [productionId, prod] : this->Productions)
	{
		if (prod.ReadyNextSkill != nextSkillId)
		{
			continue;
		}
		referenced = true;
		if (prod.ReadyCount > 0)
		{
			return false;
		}
	}
	return referenced;
}
bool SkillStatus::IsProductionNoFunds(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it != this->Productions.end()
		&& it->second.State == SkillProductionState::OnHoldNoFunds;
}

bool SkillStatus::IsProductionPendingPlace(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it != this->Productions.end() && it->second.PendingPlace;
}

bool SkillStatus::HasProductionOrder(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end())
	{
		return false;
	}
	return it->second.ProducingActive
		|| it->second.State == SkillProductionState::Producing
		|| it->second.State == SkillProductionState::OnHoldManual
		|| it->second.State == SkillProductionState::OnHoldNoFunds;
}
bool SkillStatus::IsProductionHeld(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it != this->Productions.end()
		&& it->second.State == SkillProductionState::OnHoldManual;
}
bool SkillStatus::IsProductionActive(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it != this->Productions.end() && it->second.ProducingActive;
}
bool SkillStatus::IsProductionQueueBusy(const std::string& queueName) const
{
	for (const auto& [skillId, prod] : this->Productions)
	{
		if (!prod.ProducingActive)
		{
			continue;
		}
		SkillTypeData* data = SkillTypeRegistry::Get(skillId);
		if (data && data->QueueName == queueName)
		{
			return true;
		}
	}
	return false;
}
bool SkillStatus::IsProductionQueueHeld(const std::string& queueName) const
{
	for (const auto& [skillId, prod] : this->Productions)
	{
		SkillTypeData* data = SkillTypeRegistry::Get(skillId);
		if (data && data->QueueName == queueName
			&& prod.State == SkillProductionState::OnHoldManual)
		{
			return true;
		}
	}
	return false;
}
void SkillStatus::StartNextInQueue(const std::string& queueName)
{
	if (this->IsProductionQueueBusy(queueName) || this->IsProductionQueueHeld(queueName))
	{
		return;
	}

	auto it = this->ProductionQueues.find(queueName);
	if (it == this->ProductionQueues.end())
	{
		return;
	}
	while (!it->second.empty())
	{
		const uint64_t nextProduction = it->second.front();
		it->second.pop_front();
		SkillTypeData* nextData = SkillTypeRegistry::Get(nextProduction);
		if (!nextData
			|| this->EvaluateAvailability(nextData) != SkillAvailability::Available
			|| !this->CheckPreconditions(nextData))
		{
			this->ReportUiChange(nextProduction, SkillUiChangeKind::QueueChange,
				1, 0, "queue-skip");
			continue;
		}
		this->StartProduction(nextProduction);
		if (this->HasProductionOrder(nextProduction))
		{
			break;
		}
	}
}
int SkillStatus::GetProductionOrderCount(uint64_t skillId) const
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return 0;
	}
	auto it = this->ProductionQueues.find(data->QueueName);
	if (it == this->ProductionQueues.end())
	{
		return 0;
	}
	int count = 0;
	for (uint64_t queued : it->second)
	{
		if (queued == skillId)
		{
			++count;
		}
	}
	return count;
}
int SkillStatus::GetProductionQueueRemainingTime(const std::string& queueName) const
{
	int remaining = 0;
	for (const auto& [skillId, prod] : this->Productions)
	{
		const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
		if (!data || data->QueueName != queueName || !prod.ProducingActive)
		{
			continue;
		}
		const int duration = prod.TotalSteps > 0
			? prod.TotalSteps : this->GetProductionDuration(skillId);
		remaining += std::max(0, duration - prod.Progress);
	}
	auto it = this->ProductionQueues.find(queueName);
	if (it == this->ProductionQueues.end())
	{
		return remaining;
	}
	for (uint64_t queued : it->second)
	{
		remaining += std::max(0, this->GetProductionDuration(queued));
	}
	return remaining;
}

static int ComputeProductionTotalSteps(const SkillTypeData* data, HouseClass* owner);

bool SkillStatus::HasPausedProduction(const std::string& queueName) const
{
	for (const auto& [skillId, prod] : this->Productions)
	{
		const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
		if (data && data->QueueName == queueName
			&& (prod.State == SkillProductionState::OnHoldManual
				|| prod.State == SkillProductionState::OnHoldNoFunds))
		{
			return true;
		}
	}
	return false;
}

int SkillStatus::GetProductionProgress(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	return it == this->Productions.end() ? 0 : it->second.Progress;
}

int SkillStatus::GetProductionDuration(uint64_t skillId) const
{
	auto it = this->Productions.find(skillId);
	if (it != this->Productions.end() && it->second.TotalSteps > 0
		&& it->second.State != SkillProductionState::Idle)
	{
		return it->second.TotalSteps;
	}
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	return ComputeProductionTotalSteps(data, nullptr);
}

void SkillStatus::PlayFailFeedback(const SkillTypeData* data)
{
	if (!data)
	{
		return;
	}
	if (!data->FailEva.empty())
	{
		VoxClass::Play(data->FailEva.c_str());
		return;
	}
	if (data->FailSound.empty())
	{
		return;
	}
	const int index = VocClass::FindIndex(data->FailSound.c_str());
	if (index >= 0)
	{
		VocClass::PlayGlobal(index, 0x2000, 1.0f);
	}
}

void SkillStatus::PlayEVA(const char* name)
{
	if (this->pTechno && this->pTechno->Owner
		&& this->pTechno->IsOwnedByCurrentPlayer)
	{
		VoxClass::Play(name);
	}
}
static int GetGlobalBuildingBuildTime(BuildingTypeClass* type, HouseClass* owner)
{
	(void)owner;
	if (!type)
	{
		return 0;
	}

	// Do not call into HouseClass::CalcProductionSpeed here; that method walks
	// live virtual production state and crashed when called outside the normal
	// factory update. Use the global build-time/speed rules instead.
	const double buildTime = RulesClass::Instance->Normal.BuildTime;
	const double buildSpeed = RulesClass::Instance->BuildSpeed;
	// Quantize both config doubles before any multiply/compare. BuildSpeed is
	// game minutes per 1000 credits; the result is a frame count.
	const int64_t buildTimeFixed = Quantize(buildTime);
	const int64_t buildSpeedFixed = Quantize(buildSpeed);
	const int64_t numerator = static_cast<int64_t>(type->Cost)
		* buildTimeFixed * buildSpeedFixed * 900;
	const int64_t denominator = 1000LL
		* static_cast<int64_t>(FixedScale) * static_cast<int64_t>(FixedScale);
	const int frames = static_cast<int>((numerator + denominator / 2) / denominator);


	return std::max(1, frames);
}

static int ComputeProductionTotalSteps(const SkillTypeData* data, HouseClass* owner)
{
	if (!data)
	{
		return 0;
	}
	int totalSteps = data->ProductionDuration;
	if (data->ProductionDurationGlobal)
	{
		if (!data->GlobalBuildTimeTypeResolved)
		{
			data->GlobalBuildTimeTypeResolved = true;
			BuildingTypeClass* outputType = nullptr;
			const std::string& directType = ResolveProductionBuildingType(data);
			if (!directType.empty())
			{
				outputType = BuildingTypeClass::Find(directType.c_str());
			}
			if (!outputType && !data->NextSkill.empty())
			{
				const SkillTypeData* next = SkillTypeRegistry::Get(data->GetNextSkillId());
				const std::string& nextType = ResolveProductionBuildingType(next);
				if (!nextType.empty())
				{
					outputType = BuildingTypeClass::Find(nextType.c_str());
				}
			}
			data->CachedGlobalBuildTimeType = outputType;
		}
		totalSteps = GetGlobalBuildingBuildTime(data->CachedGlobalBuildTimeType, owner);
	}
	if (data->ProductionBuildTimeMultiplier > 0.0f)
	{
		const int64_t multiplierFixed = Quantize(
			static_cast<double>(data->ProductionBuildTimeMultiplier));
		if (multiplierFixed > 0)
		{
			totalSteps = static_cast<int>(
				(static_cast<int64_t>(totalSteps) * multiplierFixed
					+ FixedScale / 2) / FixedScale);
		}
	}
	return std::max(1, totalSteps);
}

void SkillStatus::ApplyDeferredProductionGrants(const SkillTypeData* data)
{
	if (!data || !this->pTechno)
	{
		return;
	}
	const int moneyCost = this->ResolveMoneyCost(data);
	if (moneyCost < 0 && this->pTechno->Owner)
	{
		this->pTechno->Owner->TransactMoney(-moneyCost);
		this->ReportUiChange(data->Id, SkillUiChangeKind::CostGrant,
			0, -moneyCost, "prod-grant-money");
	}
	if (data->CostHealth < 0)
	{
		const int oldHealth = this->pTechno->Health;
		int newHealth = oldHealth - data->CostHealth;
		if (TechnoTypeClass* type = this->pTechno->GetTechnoType())
		{
			if (newHealth > type->Strength)
			{
				newHealth = type->Strength;
			}
		}
		this->pTechno->Health = newHealth;
		if (oldHealth != newHealth)
		{
			SkillStatus::OnHealthChanged(this->pTechno, oldHealth, newHealth);
		}
		this->ReportUiChange(data->Id, SkillUiChangeKind::CostGrant,
			0, -data->CostHealth, "prod-grant-health");
	}
}

void SkillStatus::StartProduction(uint64_t skillId)
{
	this->EnsureBusinessInitialized();
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !IsProductionSkill(data) || !this->pTechno)
	{
		return;
	}

	auto& prod = this->Productions[skillId];
	if (prod.State != SkillProductionState::Idle
		&& prod.State != SkillProductionState::Ready)
	{
		return;
	}

	if (!this->CheckPreconditions(data))
	{
		return;
	}

	if (!this->CanPay(data, false))
	{
		return;
	}

	const int resolvedCost = this->ResolveMoneyCost(data);
	prod.Mode = data->ProductionMode;
	prod.Payment = data->ProductionPayment;
	prod.TotalSteps = ComputeProductionTotalSteps(data, this->pTechno->Owner);
	prod.TotalCost = std::max(0, resolvedCost);
	prod.Progress = 0;
	prod.Paid = 0;
	prod.Balance = prod.TotalCost;
	prod.NonMoneyPaid = false;

	if (prod.Payment == SkillProductionPayment::Upfront)
	{
		if (!this->CanPay(data, true) || !this->Pay(data, true, false))
		{
			if (prod.TotalCost > 0 && this->Pay(data, false, false))
			{
				prod.NonMoneyPaid = true;
				prod.State = SkillProductionState::OnHoldNoFunds;
				prod.ProducingActive = false;
				this->ReportUiChange(skillId, SkillUiChangeKind::ProductionSuspend,
					1, 0, "upfront-no-funds", false);
			}
			return;
		}
		prod.Paid = prod.TotalCost;
		prod.Balance = 0;
		prod.NonMoneyPaid = true;
	}
	else
	{
		if (!this->Pay(data, false, false))
		{
			return;
		}
		prod.NonMoneyPaid = true;
	}

	prod.State = SkillProductionState::Producing;
	prod.ProducingActive = true;
	this->ReportUiChange(skillId, SkillUiChangeKind::ProductionStart,
		0, 1, "start-production", false);
}

void SkillStatus::AddProductionOrder(uint64_t skillId, bool announce)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}

	const bool firstOrder = this->GetProductionOrderCount(skillId) == 0
		&& !this->IsProductionActive(skillId)
		&& this->GetProductionReadyCount(skillId) == 0;

	if (this->EvaluateAvailability(data) != SkillAvailability::Available)
	{
		if (announce)
		{
		}
		return;
	}

	if (data->MaxCharges > 0)
	{
		SkillRuntime* runtime = this->GetRuntime(skillId);
		const int outstanding = this->GetProductionReadyCount(skillId)
			+ this->GetProductionOrderCount(skillId)
			+ (this->IsProductionActive(skillId) ? 1 : 0);

		if (!runtime || runtime->ChargeCount <= 0
			|| outstanding >= runtime->ChargeCount)
		{
			if (announce)
			{
			}
			return;
		}
	}

		auto& queue = this->ProductionQueues[data->QueueName];
	if (!queue.empty() || this->IsProductionQueueBusy(data->QueueName)
		|| this->IsProductionQueueHeld(data->QueueName))
	{
		queue.push_back(skillId);
		this->ReportUiChange(skillId, SkillUiChangeKind::QueueChange,
			0, 1, "queue-active");

		return;
	}
auto it = this->Productions.find(skillId);
	if (it == this->Productions.end())
	{
		this->StartProduction(skillId);
		if (firstOrder && this->IsProductionActive(skillId))
		{
			this->PlayEVA("EVA_Building");
		}
		return;
	}

	if (it->second.State == SkillProductionState::Idle
		|| (it->second.State == SkillProductionState::Ready && !it->second.ProducingActive))
	{
		this->StartProduction(skillId);
		if (firstOrder && this->IsProductionActive(skillId))
		{
			this->PlayEVA("EVA_Building");
		}
		return;
	}

	this->ProductionQueues[data->QueueName].push_back(skillId);
	this->ReportUiChange(skillId, SkillUiChangeKind::QueueChange,
		0, 1, "queue");

}
void SkillStatus::SuspendProduction(uint64_t skillId, bool manual)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end())
	{
		return;
	}
	auto& prod = it->second;
	if (prod.State == SkillProductionState::Producing || prod.ProducingActive)
	{
		prod.ProducingActive = false;
		prod.State = manual ? SkillProductionState::OnHoldManual
			: SkillProductionState::OnHoldNoFunds;
		this->ReportUiChange(skillId, SkillUiChangeKind::ProductionSuspend,
			1, 0, "suspend-production");
		if (manual)
		{
			this->PlayEVA("EVA_OnHold");
		}
	}
	else if (manual && prod.State == SkillProductionState::OnHoldNoFunds)
	{
		prod.State = SkillProductionState::OnHoldManual;
	}
}

void SkillStatus::ResumeProduction(uint64_t skillId)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end())
	{
		return;
	}
	if (it->second.State == SkillProductionState::OnHoldManual
		|| it->second.State == SkillProductionState::OnHoldNoFunds)
	{
		it->second.State = SkillProductionState::Producing;
		it->second.ProducingActive = true;
		this->ReportUiChange(skillId, SkillUiChangeKind::ProductionResume,
			0, 1, "resume-production");
	}
}

void SkillStatus::CancelQueuedProduction(uint64_t skillId)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}
	auto queueIt = this->ProductionQueues.find(data->QueueName);
	if (queueIt == this->ProductionQueues.end())
	{
		return;
	}
	auto queued = std::find(queueIt->second.rbegin(), queueIt->second.rend(), skillId);
	if (queued == queueIt->second.rend())
	{
		return;
	}
	queueIt->second.erase(std::next(queued).base());

	this->PlayEVA("EVA_Canceled");
	this->ReportUiChange(skillId, SkillUiChangeKind::QueueChange,
		1, 0, "cancel-queued");
	if (!this->IsProductionQueueBusy(data->QueueName))
	{
		this->StartNextInQueue(data->QueueName);
	}
}

void SkillStatus::CancelProductionOrder(uint64_t skillId)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end() || !this->HasProductionOrder(skillId))
	{
		return;
	}
	auto& prod = it->second;
	if (prod.Paid > 0 && this->pTechno && this->pTechno->Owner)
	{
		this->pTechno->Owner->GiveMoney(prod.Paid);
	}
	prod.State = prod.ReadyCount > 0
		? SkillProductionState::Ready : SkillProductionState::Idle;
	prod.Progress = 0;
	prod.Paid = 0;
	prod.Balance = prod.TotalCost;
	prod.ProducingActive = false;
	this->PlayEVA("EVA_Canceled");
	this->ReportUiChange(skillId, SkillUiChangeKind::ProductionCancel,
		1, 0, "cancel-order");
}

void SkillStatus::CancelProductionReady(uint64_t skillId)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end() || it->second.ReadyCount <= 0)
	{
		return;
	}
	auto& prod = it->second;
	const int oldReady = prod.ReadyCount;
	--prod.ReadyCount;
	this->ReportUiChange(skillId, SkillUiChangeKind::ProductionCancel,
		oldReady, prod.ReadyCount, "cancel-ready");
	if (prod.TotalCost > 0 && this->pTechno && this->pTechno->Owner)
	{
		this->pTechno->Owner->GiveMoney(prod.TotalCost);
	}
	if (prod.ReadyCount <= 0)
	{
		if (prod.State == SkillProductionState::Ready)
		{
			prod.State = SkillProductionState::Idle;
		}
	}
	this->PlayEVA("EVA_Canceled");
}
bool SkillStatus::RequestPlaceProduction(uint64_t skillId, const CellStruct& cell)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	auto it = this->Productions.find(skillId);
	if (!data || it == this->Productions.end()
		|| it->second.ReadyCount <= 0)
	{
		return false;
	}
	if (!this->CanCastByDesignators(skillId, cell, true))
	{
		return false;
	}

	if (data->Range <= 0
		|| this->IsInRangeForSkill(data, cell, data->Range, data->MinRange))
	{
		it->second.PendingPlace = false;
		return this->PlaceProductionAt(skillId, cell);
	}

	if (!abstract_cast<FootClass*>(this->pTechno))
	{
		it->second.PendingPlace = false;
		it->second.PendingPlaceCell = {};

		return false;
	}
	it->second.PendingPlaceCell = cell;
	it->second.PendingPlace = true;
	this->MoveToRange(cell, data->Range);

	return false;
}
uint64_t SkillStatus::TakeReadyNextSkill(uint64_t productionSkillId)
{
	auto it = this->Productions.find(productionSkillId);
	if (it == this->Productions.end()
		|| it->second.ReadyCount <= 0
		|| it->second.ReadyNextSkill == 0)
	{
		return 0;
	}

	return it->second.ReadyNextSkill;
}

void SkillStatus::SetPendingReadyProduction(uint64_t productionSkillId)
{
	this->ReadyTicket.BindOwner(productionSkillId);
}

void SkillStatus::MarkReadyOwnerConsumed(uint64_t ownerProductionId, uint64_t nextSkillId)
{
	if (nextSkillId == 0 && ownerProductionId == 0)
	{
		return;
	}

	auto consume = [&](uint64_t productionId, ProductionRuntime& prod)
	{
		--prod.ReadyCount;
		this->ReportUiChange(productionId, SkillUiChangeKind::ProductionPlace,
			prod.ReadyCount + 1, prod.ReadyCount, "consume-ready");
		if (SkillTypeData* productionData = SkillTypeRegistry::Get(productionId))
		{
			this->ConsumeCharge(productionData, "consume-ready");
		}
		if (prod.ReadyCount <= 0 && !prod.ProducingActive)
		{
			prod.State = SkillProductionState::Idle;
		}
	};

	if (ownerProductionId != 0)
	{
		auto it = this->Productions.find(ownerProductionId);
		if (it != this->Productions.end() && it->second.ReadyCount > 0
			&& (nextSkillId == 0 || it->second.ReadyNextSkill == nextSkillId))
		{
			consume(ownerProductionId, it->second);
			return;
		}
	}

	for (auto& [productionId, prod] : this->Productions)
	{
		if (prod.ReadyCount > 0 && prod.ReadyNextSkill == nextSkillId)
		{
			consume(productionId, prod);
			return;
		}
	}
}

void SkillStatus::MarkReadyNextConsumed(uint64_t nextSkillId)
{
	const uint64_t owner = this->ReadyTicket.OwnerProductionId;
	this->ReadyTicket.OwnerProductionId = 0;
	this->MarkReadyOwnerConsumed(owner, nextSkillId);
}
bool SkillStatus::PlaceProductionAt(uint64_t skillId, const CellStruct& cell)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end()
		|| it->second.ReadyCount <= 0
		|| !this->pTechno || !this->pTechno->Owner)
	{
		return false;
	}

	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!this->CanCastByDesignators(skillId, cell, true))
	{
		return false;
	}
	BuildingTypeClass* type = ResolveSkillPlacementBuildingType(data, this->pTechno);
	if (!type)
	{
		const std::string& buildingType = ResolveProductionBuildingType(data);
		type = buildingType.empty() ? nullptr : BuildingTypeClass::Find(buildingType.c_str());
	}
	if (!type)
	{
		return false;
	}

	const CellStruct placementCell = PlacementManager::GetBuildingAnchor(type, cell);

	// Use Kratos' own GiftBox building delivery path. TryPutTechno raises
	// Unsorted::ScenarioInit around Unlimbo and sets up the BuildingClass
	// construction mission exactly like a delivered building.
	CellClass* pCell = MapClass::Instance.TryGetCellAt(placementCell);
	if (!pCell)
	{
		CellStruct requested = placementCell;
		for (int radius = 0; radius <= 4 && !pCell; ++radius)
		{
			for (int dy = -radius; dy <= radius && !pCell; ++dy)
			{
				for (int dx = -radius; dx <= radius && !pCell; ++dx)
				{
					if (radius > 0 && std::abs(dx) != radius && std::abs(dy) != radius)
					{
						continue;
					}
					CellStruct candidate = placementCell + CellStruct{
						static_cast<short>(dx), static_cast<short>(dy) };
					pCell = MapClass::Instance.TryGetCellAt(candidate);
				}
			}
		}
	}
	if (!pCell)
	{

		return false;
	}


	const bool killOccupying = data->Cast.KillOccupying;
	FoundationPreview preview{};
	if (!PlacementManager::PreviewFoundation(
		type, pCell->GetCoordsWithBridge(), nullptr, preview,
		data->Cast.SpawnOnTerrains))
	{

		return false;
	}
	if (!preview.TerrainOrOverlayCells.empty()
		|| (!killOccupying && !preview.BuildingCells.empty()))
	{

		return false;
	}
	for (const CellStruct& footprintCell : preview.Cells)
	{
		if (!IsLandAllowed(data, footprintCell))
		{
			return false;
		}
	}

	// Actual placement is GiftBox PutBuilding; units are moved by ClearFoundation.
	CellStruct previewAnchor = pCell->MapCoords;
	bool deferred = false;
	TechnoClass* created = CreateAndPutTechno(
		type, this->pTechno->Owner, pCell->GetCoordsWithBridge(), pCell,
		false, killOccupying, nullptr, &deferred, &previewAnchor,
		false, data->Cast.PlacementWaitFrames);

	BuildingClass* building = abstract_cast<BuildingClass*>(created);
	if (!building)
	{
		return false;
	}

	if (!data->ProductionAttachEffects.empty())
	{
		SkillPhobosAE::Attach(building, data->ProductionAttachEffects,
			this->pTechno, this->pTechno->Owner);
	}

	if (deferred)
	{
		const bool callbackReady = PlacementManager::SetCallbacks(building,
			[this, skillId](BuildingClass*)
			{
				this->FinalizePlacedProduction(skillId);
			},
			[skillId](BuildingClass* failed)
			{
				if (failed && failed->InLimbo)
				{
					failed->UnInit();
				}
			}, this->pTechno);
		if (!callbackReady)
		{
			return false;
		}
		return true;
	}

	this->FinalizePlacedProduction(skillId);
	return true;
}

bool SkillStatus::StartFactoryProduction(uint64_t skillId, const SkillTypeData* data, ProductionRuntime& prod)
{
	auto fail = [&]() -> bool
	{
		prod.ProducingActive = false;
		prod.State = SkillProductionState::Idle;
		this->ReportUiChange(skillId, SkillUiChangeKind::QueueChange, 1, 0, "factory-failed");
		this->StartNextInQueue(data->QueueName);
		return false;
	};

	if (!data || !this->pTechno || !this->pTechno->Owner)
	{
		return fail();
	}
	BuildingClass* factory = abstract_cast<BuildingClass*>(this->pTechno);
	if (!factory || data->Factory.UnitType.empty())
	{
		return fail();
	}
	TechnoTypeClass* type = TechnoTypeClass::Find(data->Factory.UnitType.c_str());
	if (!type || type->WhatAmI() == AbstractType::BuildingType)
	{
		return fail();
	}

	const CellStruct spawn = factory->GetMapCoords() + data->Factory.SpawnCell;
	CellClass* spawnCell = MapClass::Instance.TryGetCellAt(spawn);
	if (!spawnCell)
	{
		return fail();
	}

	CreateCellAnim(factory, spawnCell, data->Factory.CreatePointAnim);

	if (data->Factory.SpawnInitialDelay > 0)
	{
		FactoryPendingSpawn pending{};
		pending.SkillId = skillId;
		pending.FactoryId = factory->UniqueID;
		pending.SpawnCell = spawn;
		pending.Delay = data->Factory.SpawnInitialDelay;
		this->FactoryPendingSpawns.push_back(pending);
		prod.ProducingActive = false;
		prod.State = SkillProductionState::Idle;
		this->StartNextInQueue(data->QueueName);
		return true;
	}

	if (!this->SpawnFactoryUnit(skillId, data, factory, spawnCell))
	{
		return fail();
	}

	prod.ProducingActive = false;
	prod.State = SkillProductionState::Idle;
	this->StartNextInQueue(data->QueueName);
	return true;
}

bool SkillStatus::SpawnFactoryUnit(uint64_t skillId, const SkillTypeData* data,
	BuildingClass* factory, CellClass* spawnCell)
{
	if (!data || !factory || !spawnCell)
	{
		return false;
	}
	TechnoTypeClass* type = TechnoTypeClass::Find(data->Factory.UnitType.c_str());
	if (!type || type->WhatAmI() == AbstractType::BuildingType)
	{
		return false;
	}

	CellClass* rallyCell = ResolveFactoryRallyCell(factory);
	const bool createAtRally = data->Factory.CreateAtRally && rallyCell;
	CellClass* placementCell = createAtRally ? rallyCell : spawnCell;

	CoordStruct spawnPos = placementCell->GetCoordsWithBridge();
	spawnPos.Z += data->Factory.SpawnHeight;

	TechnoClass* created = CreateAndPutTechno(type, factory->Owner,
		spawnPos, placementCell,
		true, false, nullptr, nullptr, nullptr, true, 0);
	FootClass* unit = abstract_cast<FootClass*>(created);
	if (!unit)
	{
		if (created)
		{
			created->UnInit();
		}
		return false;
	}

	if (data->Factory.SpawnFacing >= 0)
	{
		const DirStruct facing(static_cast<DirType>(
			static_cast<unsigned char>(data->Factory.SpawnFacing)));
		unit->PrimaryFacing.SetCurrent(facing);
		if (unit->HasTurret())
		{
			unit->SecondaryFacing.SetCurrent(facing);
		}
	}

	if (!data->Factory.AttachEffects.empty())
	{
		SkillPhobosAE::Attach(unit, data->Factory.AttachEffects,
			factory, factory->Owner);
	}

	if (createAtRally)
	{
		SetTechnoFocus(unit, factory->ArchiveTarget);

		this->TriggerFactoryDoor(factory, skillId, data);
		CreateRallyPointAnim(factory, rallyCell, data->Factory.RallyPointAnim);
		this->InvalidateWorkCache();
		this->PlayEVA("EVA_UnitReady");
		Debug::Log("[FactoryProduction] spawn-at-rally this=%p skill=%llu unit=%s factory=%s\n",
			this, static_cast<unsigned long long>(skillId), type->ID, factory->Type->ID);
		return true;
	}

	CoordStruct exitCoords = unit->GetCoords() + data->Factory.ExitFLH;
	const bool onBridge = unit->OnBridge;
	unit->Mark(MarkType::Up);
	unit->OnBridge = onBridge;
	unit->SetDestination(nullptr, false);
	unit->StopMoving();

	SkillFactoryDoor door = data->Factory.Door;
	if (door == SkillFactoryDoor::Auto)
	{
		door = type->JumpJet ? SkillFactoryDoor::Air : SkillFactoryDoor::Ground;
	}

	FactoryRuntime runtime{};
	runtime.SkillId = skillId;
	runtime.UnitId = unit->UniqueID;
	runtime.FactoryId = factory->UniqueID;
	runtime.Elapsed = 0;
	runtime.MoveTime = std::max(0, data->Factory.MoveTime);
	runtime.MoveToExit = data->Factory.MoveToExit;
	runtime.StartCoords = unit->GetCoords();
	runtime.TargetCoords = exitCoords;
	runtime.ArcHeight = data->Factory.ArcHeight;
	runtime.ArcPeakPercent = data->Factory.ArcPeakPercent / 100.0;
	if (runtime.ArcPeakPercent <= 0.0 || runtime.ArcPeakPercent >= 1.0)
	{
		runtime.ArcPeakPercent = 0.5;
	}
	runtime.Active = true;
	this->FactoryRuntimes[runtime.UnitId] = runtime;

	this->TriggerFactoryDoor(factory, skillId, data);
	this->InvalidateWorkCache();
	this->PlayEVA("EVA_UnitReady");
	Debug::Log("[FactoryProduction] spawn this=%p skill=%llu unit=%s factory=%s move=%d door=%d\n",
		this,
		static_cast<unsigned long long>(skillId), type->ID, factory->Type->ID,
		std::max(0, data->Factory.MoveTime), static_cast<int>(door));
	return true;
}

void SkillStatus::UpdateFactoryPendingSpawns()
{
	for (auto it = this->FactoryPendingSpawns.begin(); it != this->FactoryPendingSpawns.end();)
	{
		FactoryPendingSpawn& pending = *it;
		++pending.Elapsed;
		if (pending.Elapsed < pending.Delay)
		{
			++it;
			continue;
		}

		const SkillTypeData* data = SkillTypeRegistry::Get(pending.SkillId);
		BuildingClass* factory = FindBuildingById(pending.FactoryId);
		if (data && factory && factory->IsAlive && !factory->InLimbo)
		{
			CellClass* spawnCell = MapClass::Instance.TryGetCellAt(pending.SpawnCell);
			if (spawnCell)
			{
				this->SpawnFactoryUnit(pending.SkillId, data, factory, spawnCell);
			}
		}
		it = this->FactoryPendingSpawns.erase(it);
		this->InvalidateWorkCache();
	}
}

void SkillStatus::UpdateFactoryUnitRuntimes()
{
	for (auto it = this->FactoryRuntimes.begin(); it != this->FactoryRuntimes.end();)
	{
		FactoryRuntime& runtime = it->second;
		FootClass* unit = abstract_cast<FootClass*>(
			FindTechnoById(runtime.UnitId));
		BuildingClass* factory = FindBuildingById(runtime.FactoryId);
		if (!unit || !factory || !unit->IsAlive || unit->InLimbo
			|| !factory->IsAlive || factory->InLimbo)
		{
			if (factory)
			{
				factory->MarkForRedraw();
				MarkFactoryDirty(factory);
			}
			it = this->FactoryRuntimes.erase(it);
			this->InvalidateWorkCache();
			continue;
		}

		++runtime.Elapsed;
		const int duration = std::max(1, runtime.MoveTime);
		const int step = std::min(runtime.Elapsed, duration);
		const double t = static_cast<double>(step) / duration;
		const bool onBridge = unit->OnBridge;

		if (runtime.MoveToExit)
		{
			CoordStruct pos = runtime.StartCoords;
			pos.X += static_cast<int>((runtime.TargetCoords.X - runtime.StartCoords.X) * t);
			pos.Y += static_cast<int>((runtime.TargetCoords.Y - runtime.StartCoords.Y) * t);
			pos.Z += static_cast<int>((runtime.TargetCoords.Z - runtime.StartCoords.Z) * t);
			pos.Z += static_cast<int>(CalcSkillArcOffsetAt(
				runtime.ArcHeight, runtime.ArcPeakPercent, t));
			unit->SetLocation(pos);
			unit->OnBridge = onBridge;

			if (step < duration)
			{
				++it;
				continue;
			}

			unit->SetLocation(runtime.TargetCoords);
			unit->OnBridge = onBridge;
		}
		else if (step < duration)
		{
			++it;
			continue;
		}

		unit->Mark(MarkType::Down);

		AbstractClass* focus = factory->ArchiveTarget;
		CellClass* rallyCell = abstract_cast<CellClass*>(focus);
		if (!rallyCell && focus)
		{
			rallyCell = MapClass::Instance.TryGetCellAt(focus->GetCoords());
		}
		if (rallyCell)
		{
			SetTechnoFocus(unit, focus);
			unit->SetDestination(rallyCell, true);
			unit->QueueMission(Mission::Move, true);
		}
		if (const SkillTypeData* skillData = SkillTypeRegistry::Get(runtime.SkillId))
		{
			CreateRallyPointAnim(factory, rallyCell, skillData->Factory.RallyPointAnim);
		}

		factory->MarkForRedraw();
		MarkFactoryDirty(factory);
		it = this->FactoryRuntimes.erase(it);
		this->InvalidateWorkCache();
	}
}

void SkillStatus::StopFactoryProduction(uint64_t skillId)
{
	bool changed = false;
	for (auto it = this->FactoryRuntimes.begin(); it != this->FactoryRuntimes.end();)
	{
		if (it->second.SkillId != skillId)
		{
			++it;
			continue;
		}
		if (BuildingClass* factory = FindBuildingById(it->second.FactoryId))
		{
			factory->MarkForRedraw();
			MarkFactoryDirty(factory);
		}
		it = this->FactoryRuntimes.erase(it);
		changed = true;
	}
	if (changed)
	{
		this->InvalidateWorkCache();
	}
}

void SkillStatus::TriggerFactoryDoor(BuildingClass* factory, uint64_t skillId,
	const SkillTypeData* data)
{
	if (!factory || !data)
	{
		return;
	}

	FactoryDoorRuntime oldRuntime{};
	bool hadExisting = false;
	const DWORD factoryId = factory->UniqueID;
	auto existing = this->FactoryDoors.find(factoryId);
	if (existing != this->FactoryDoors.end())
	{
		oldRuntime = existing->second;
		hadExisting = true;
	}

	FactoryDoorRuntime runtime{};
	runtime.FactoryId = factoryId;
	runtime.SkillId = skillId;
	runtime.Elapsed = 0;
	runtime.Duration = std::max(1, data->Factory.DoorTime);
	runtime.Active = true;
	const SkillFactoryDoor door = data->Factory.Door == SkillFactoryDoor::Air
		? SkillFactoryDoor::Air : SkillFactoryDoor::Ground;
	if (door == SkillFactoryDoor::Air)
	{
		runtime.UnderAnim = CreateFactoryDoorAnim(factory, data->Factory.AirUnder);
		runtime.OverAnim = CreateFactoryDoorAnim(factory, data->Factory.AirOver);
	}
	else
	{
		runtime.UnderAnim = CreateFactoryDoorAnim(factory, data->Factory.GroundUnder);
		runtime.OverAnim = CreateFactoryDoorAnim(factory, data->Factory.GroundOver);
	}
	this->FactoryDoors[factoryId] = runtime;
	this->InvalidateWorkCache();
	this->RefreshComponentActivity();
	if (hadExisting)
	{
		StopFactoryDoorAnims(oldRuntime);
	}
	if (data->Factory.HideIdleAnim)
	{
		if (AnimClass* pIdle = factory->GetAnim(BuildingAnimSlot::Idle))
		{
			pIdle->Invisible = true;
		}
	}
	MarkFactoryDirty(factory);
}

void SkillStatus::UpdateFactoryDoors()
{
	for (auto it = this->FactoryDoors.begin(); it != this->FactoryDoors.end();)
	{
		FactoryDoorRuntime& runtime = it->second;
		BuildingClass* factory = FindBuildingById(runtime.FactoryId);
		if (!factory || !factory->IsAlive || factory->InLimbo || !runtime.Active)
		{
			StopFactoryDoorAnims(runtime);
			it = this->FactoryDoors.erase(it);
			this->InvalidateWorkCache();
			continue;
		}

		++runtime.Elapsed;
		if (runtime.Elapsed >= runtime.Duration)
		{
			StopFactoryDoorAnims(runtime);
			if (AnimClass* pIdle = factory->GetAnim(BuildingAnimSlot::Idle))
			{
				pIdle->Invisible = false;
			}
			factory->MarkForRedraw();
			MarkFactoryDirty(factory);
			it = this->FactoryDoors.erase(it);
			this->InvalidateWorkCache();
			continue;
		}
		MarkFactoryDirty(factory);
		++it;
	}
}

bool SkillStatus::ShouldHideFactoryPart(TechnoClass* building, bool bib) const
{
	if (!building)
	{
		return false;
	}
	auto it = this->FactoryDoors.find(building->UniqueID);
	if (it == this->FactoryDoors.end() || !it->second.Active)
	{
		return false;
	}
	const SkillTypeData* data = SkillTypeRegistry::Get(it->second.SkillId);
	if (data && (bib ? data->Factory.HideBib : data->Factory.HideBody))
	{
		return true;
	}
	return false;
}

void SkillStatus::FinalizePlacedProduction(uint64_t skillId)
{
	auto it = this->Productions.find(skillId);
	if (it == this->Productions.end() || it->second.ReadyCount <= 0)
	{
		return;
	}
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}
	--it->second.ReadyCount;
	if (data->MaxCharges > 0)
	{
		this->ConsumeCharge(data, "place-production");
	}
	if (it->second.ReadyCount > 0)
	{
		it->second.State = SkillProductionState::Ready;
	}
	else
	{
		it->second.ReadyNextSkill = 0;
		it->second.State = SkillProductionState::Idle;
	}
	it->second.Progress = 0;
	it->second.Paid = 0;
	it->second.Balance = it->second.TotalCost;
	this->ReportUiChange(skillId, SkillUiChangeKind::ProductionPlace,
		it->second.ReadyCount + 1, it->second.ReadyCount, "place");
}

void SkillStatus::UpdateFactoryRuntime()
{
	if (!this->FactoryDoors.empty())
	{
		this->UpdateFactoryDoors();
	}
	if (!this->FactoryPendingSpawns.empty())
	{
		this->UpdateFactoryPendingSpawns();
	}
	if (!this->FactoryRuntimes.empty())
	{
		this->UpdateFactoryUnitRuntimes();
	}
}

void SkillStatus::UpdateProductions()
{
	if (!this->pTechno)
	{
		return;
	}
	for (auto& [skillId, prod] : this->Productions)
	{
		SkillTypeData* data = SkillTypeRegistry::Get(skillId);
		if (!data)
		{
			continue;
		}

		if (prod.PendingPlace)
		{
			if (this->IsInRangeForSkill(data, prod.PendingPlaceCell, data->Range, data->MinRange))
			{
				prod.PendingPlace = false;
				this->PlaceProductionAt(skillId, prod.PendingPlaceCell);
			}
			continue;
		}


		if (prod.State == SkillProductionState::OnHoldNoFunds)
		{
			if (prod.Payment == SkillProductionPayment::Upfront)
			{
				const int need = std::max(0, prod.TotalCost - prod.Paid);
				if (need <= 0
					|| (this->pTechno->Owner && this->pTechno->Owner->CanTransactMoney(-need)))
				{
					if (need > 0 && this->pTechno->Owner)
					{
						this->pTechno->Owner->TransactMoney(-need);
					}
					prod.Paid += need;
					prod.Balance = 0;
					prod.State = SkillProductionState::Producing;
					prod.ProducingActive = true;
					this->ReportUiChange(skillId, SkillUiChangeKind::ProductionResume,
						0, 1, "auto-resume");
				}
			}
			else if (prod.Payment == SkillProductionPayment::PerStep && prod.TotalSteps > 0)
			{
				const int base = prod.TotalCost / prod.TotalSteps;
				const int rem = prod.TotalCost % prod.TotalSteps;
				const int step = base + (prod.Progress < rem ? 1 : 0);
				if (step <= 0 || (this->pTechno->Owner && this->pTechno->Owner->CanTransactMoney(-step)))
				{
					prod.State = SkillProductionState::Producing;
					prod.ProducingActive = true;
					this->ReportUiChange(skillId, SkillUiChangeKind::ProductionResume,
						0, 1, "auto-resume");
				}
			}
			continue;
		}

		if (!prod.ProducingActive)
		{
			continue;
		}

		if (prod.Payment == SkillProductionPayment::PerStep && prod.TotalSteps > 0)
		{
			const int base = prod.TotalCost / prod.TotalSteps;
			const int rem = prod.TotalCost % prod.TotalSteps;
			const int step = base + (prod.Progress < rem ? 1 : 0);
			if (step > 0)
			{
				if (!this->pTechno->Owner
					|| !this->pTechno->Owner->CanTransactMoney(-step))
				{
					prod.ProducingActive = false;
					prod.State = SkillProductionState::OnHoldNoFunds;
					this->ReportUiChange(skillId, SkillUiChangeKind::ProductionSuspend,
						1, 0, "no-funds");
					continue;
				}
				this->pTechno->Owner->TransactMoney(-step);
				prod.Paid += step;
				prod.Balance -= step;
			}
		}

		++prod.Progress;
		if (prod.Progress < prod.TotalSteps)
		{
			continue;
		}

		this->ApplyDeferredProductionGrants(data);

		if (data->Type == SkillType::Factory)
		{
			prod.ProducingActive = false;
			prod.State = SkillProductionState::Idle;
			prod.Progress = 0;
			prod.Paid = 0;
			prod.Balance = prod.TotalCost;
			this->StartFactoryProduction(skillId, data, prod);
			continue;
		}

		if (!data->NextSkill.empty())
		{
			const uint64_t nextId = data->GetNextSkillId();
			SkillTypeData* next = SkillTypeRegistry::Get(nextId);
			if (next && data->NextMode == SkillNextMode::Ready)
			{
				this->EnsureRuntime(next);
				prod.ProducingActive = false;
				prod.State = SkillProductionState::Ready;
				prod.ReadyNextSkill = nextId;
				const int oldReady = prod.ReadyCount;
				++prod.ReadyCount;
				this->ReportUiChange(skillId, SkillUiChangeKind::ProductionReady,
					oldReady, prod.ReadyCount, "ready");
							this->PlayEVA("EVA_ConstructionComplete");

								this->StartNextInQueue(data->QueueName);
				continue;
			}

			prod.ProducingActive = false;
			prod.State = SkillProductionState::Idle;
			this->PlayEVA("EVA_ConstructionComplete");
			// Production is only a gate; it must not lend its own auto-cast
			// state to the following skill. The next skill's own runtime
			// decides its targeting mode in ProcessNext.
			this->QueueNext(data, 0,
				CellClass::Coord2Cell(this->pTechno->GetCoords()),
				TargetClass(this->pTechno));

						this->StartNextInQueue(data->QueueName);
			continue;
		}
		if (prod.Mode == SkillProductionMode::Building)
		{
			prod.ProducingActive = false;
			prod.State = SkillProductionState::Ready;
			const int oldReady = prod.ReadyCount;
			++prod.ReadyCount;
			this->ReportUiChange(skillId, SkillUiChangeKind::ProductionReady,
				oldReady, prod.ReadyCount, "building-ready");
			this->PlayEVA("EVA_ConstructionComplete");
			this->StartNextInQueue(data->QueueName);
		}
		else
		{
			prod.ProducingActive = false;
			prod.State = SkillProductionState::Idle;
			this->ReportUiChange(skillId, SkillUiChangeKind::QueueChange,
				1, 0, "effect-complete");
			this->PlayEVA("EVA_ConstructionComplete");
			this->StartCast(data, 0,
				CellClass::Coord2Cell(this->pTechno->GetCoords()),
				TargetClass(this->pTechno), false);

			this->StartNextInQueue(data->QueueName);
		}
	}
}
