#include "SkillStatusInternal.h"

namespace SkillPerf
{
	uint64_t UIRenderTicks = 0;
	uint64_t SelectionScanUnits = 0;
	uint64_t StatusUpdateCalls = 0;
	uint64_t StatusUpdateTicks = 0;
	uint64_t PanelBuilds = 0;
	uint64_t StatusUpdateUs = 0;
	uint64_t UIUpdateUs = 0;
	uint64_t DrawUs = 0;
}

namespace SkillUiReport
{
	std::unordered_set<DWORD> MoneyWatchers;
	std::unordered_set<DWORD> LimboTimerWatchers;
}

namespace SkillStatusDetail
{
	std::unordered_map<const TechnoClass*, SkillStatus*> g_ActiveActionStatus{};
}

using namespace SkillStatusDetail;

void SkillStatus::EnsureBusinessInitialized()
{
	if (this->BusinessInitialized)
	{
		return;
	}
	// Do not latch the flag before the owning techno is bound: a later call
	// with pTechno set must still be able to build the base runtimes.
	if (!this->pTechno)
	{
		return;
	}
	this->BusinessInitialized = true;
	InitTechnoAmmoAndReload(this->pTechno);
	SkillUiBus::IndexLiveUnit(this->pTechno);
	this->RebuildRuntimes();
	if (this->pTechno && this->IsUiRelevantUnit())
	{
		SkillUiBus::RegisterRelevantUnit(this->pTechno);
	}
	if (this->pTechno && this->pTechno->Owner)
	{
		SkillUiBus::PublishHouseInventoryChanged(this->pTechno->Owner);
	}
	this->RefreshComponentActivity();
}

#include <unordered_map>
#include <unordered_set>

namespace
{
	bool TechnoHasTypeCommandSets(const TechnoClass* unit)
	{
		if (!unit || !unit->GetTechnoType())
		{
			return false;
		}
		TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(unit->GetTechnoType());
		return typeData && !typeData->CommandSets.empty();
	}
}

SkillStatus* SkillStatus::From(const TechnoClass* unit)
{
	if (!unit)
	{
		return nullptr;
	}
	TechnoExt* ext = TechnoExt::TryFetch(unit);
	return ext ? ext->GetOrCreateSkillStatus() : nullptr;
}

int SkillStatus::TryGetSHPBodyFrame(TechnoClass* unit)
{
	if (!unit || g_ActiveActionStatus.empty())
	{
		return -1;
	}
	const auto it = g_ActiveActionStatus.find(unit);
	return it != g_ActiveActionStatus.end() ? it->second->GetSHPBodyFrame(unit) : -1;
}

int SkillStatus::TryGetInfantryActionFrame(InfantryClass* infantry)
{
	if (!infantry || g_ActiveActionStatus.empty())
	{
		return -1;
	}
	const auto it = g_ActiveActionStatus.find(infantry);
	return it != g_ActiveActionStatus.end() ? it->second->GetInfantryActionFrame(infantry) : -1;
}

bool SkillStatus::IsUiRelevantUnit() const
{
	return !this->Runtimes.empty()
		|| !this->GrantedCommandSets.empty()
		|| TechnoHasTypeCommandSets(const_cast<SkillStatus*>(this)->pTechno);
}

void SkillStatus::RefreshComponentActivity()
{
	this->InvalidateWorkCache();
}

void SkillStatus::Awake()
{
	this->InvalidateWorkCache();
	this->LastLimbo = this->pTechno ? this->pTechno->InLimbo : false;
}

void SkillStatus::ProcessRuntimeRemaining(bool advanceAutoCastTimers)
{
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		SkillTypeData* data = runtime.Data ? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (!data)
		{
			continue;
		}
		const SkillLogic::ChannelRuleSpec spec = MakeChannelRuleSpec(data);
		const bool multiInstanceNoMaxCharges = !runtime.ExtraChannels.empty()
			&& spec.MaxCharges <= 0 && !spec.IsProduction;

		const int count = runtime.InstanceCount();
		for (int i = 0; i < count; ++i)
		{
			SkillRuntimeChannel& ch = runtime.Ch(i);
			const SkillLogic::ChannelTickOutcome out = SkillLogic::TickChannel(
				spec, advanceAutoCastTimers, runtime.AutoCastEnabled,
				ch.Cooldown, ch.ChargeCount, ch.RechargeTimer, ch.AutoCastTimer);
			if (out.CooldownExpired)
			{
				this->ReportUiChange(skillId,
					multiInstanceNoMaxCharges
						? SkillUiChangeKind::ChargeGain
						: SkillUiChangeKind::CooldownExpire,
					1, 0, "remaining");
			}
			if (out.ChargeGained)
			{
				this->ReportUiChange(skillId, SkillUiChangeKind::ChargeGain,
					out.OldCharges, out.NewCharges, "remaining");
			}
#ifdef _DEBUG
			if (out.HadActiveWork)
			{
				++SkillPerf::StatusUpdateTicks;
			}
#endif
		}
	}
}

void SkillStatus::RefreshLimboTimerWatcher()
{
	if (!this->pTechno)
	{
		return;
	}
	bool wantWatch = false;
	if (this->pTechno->InLimbo)
	{
		for (const auto& [skillId, runtime] : this->Runtimes)
		{
			const SkillTypeData* data = runtime.Data
				? runtime.Data : SkillTypeRegistry::Get(skillId);
			if (RuntimeHasTimerWork(runtime, data))
			{
				wantWatch = true;
				break;
			}
		}
	}
	if (wantWatch != this->IsLimboWatched)
	{
		this->IsLimboWatched = wantWatch;
		if (wantWatch)
		{
			SkillUiReport::LimboTimerWatchers.insert(this->pTechno->UniqueID);
		}
		else
		{
			SkillUiReport::LimboTimerWatchers.erase(this->pTechno->UniqueID);
		}
	}
}

bool SkillStatus::HasPendingWork() const
{
	if (this->WorkCacheValid)
	{
		return this->WorkCache;
	}
	this->WorkCache = this->ScanPendingWork();
	this->WorkCacheValid = true;
	return this->WorkCache;
}

void SkillStatus::InvalidateWorkCache() const
{
	this->WorkCacheValid = false;
}

bool SkillStatus::ScanPendingWork() const
{
	TechnoClass* ownerTechno = const_cast<SkillStatus*>(this)->pTechno;
	if (this->ActionActive || this->ActionOneShot
		|| this->Pending.Active
		|| !this->CastQueue.empty() || this->AutoCastEnabledCount > 0
		|| (ownerTechno && ownerTechno->Target != nullptr && this->HasAnyOccupantSkillChannel()))
	{
		return true;
	}
	for (const auto& [skillId, runtime] : this->Runtimes)
	{
		const SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (RuntimeHasTimerWork(runtime, data))
		{
			return true;
		}
	}
	for (const auto& [skillId, prod] : this->Productions)
	{
		if (prod.ProducingActive
			|| prod.State == SkillProductionState::OnHoldNoFunds
			|| prod.PendingPlace)
		{
			return true;
		}
	}
	for (const auto& [queueName, queue] : this->ProductionQueues)
	{
		if (!queue.empty() && !this->IsProductionQueueHeld(queueName))
		{
			return true;
		}
	}
	return false;
}

void SkillStatus::Destroy()
{
	if (this->pTechno)
	{
		SkillUiBus::UnindexLiveUnit(this->pTechno);
		SkillUiReport::MoneyWatchers.erase(this->pTechno->UniqueID);
		SkillUiReport::LimboTimerWatchers.erase(this->pTechno->UniqueID);
		g_ActiveActionStatus.erase(this->pTechno);
	}
	this->Clean();
}

void SkillStatus::OnUpdate()
{
	this->EnsureBusinessInitialized();
	if (this->MembersDirty)
	{
		this->ReconcileContainerMembers();
	}
#ifdef _DEBUG
	++SkillPerf::StatusUpdateCalls;
#endif

	// Units without any granted skill have no cooldown, charge, production,
	// pending cast, or UI report to tick. Skip the entire frame body.
	if (!this->HasAnySkill())
	{
		return;
	}

	if (this->pTechno)
	{
		const bool limbo = this->pTechno->InLimbo;
		if (limbo != this->LastLimbo)
		{
			const bool oldLimbo = this->LastLimbo;
			this->LastLimbo = limbo;
			SkillUiBus::PublishUnitLimboChanged(this->pTechno, oldLimbo, limbo, true);
		}
	}
	if (this->pTechno && this->Reported)
	{
		const int ammo = this->pTechno->Ammo;
		if (this->LastKnownAmmo == -2)
		{
			this->LastKnownAmmo = ammo;
		}
		else if (this->LastKnownAmmo != ammo)
		{
			const int oldAmmo = this->LastKnownAmmo;
			this->LastKnownAmmo = ammo;
			SkillStatus::OnAmmoChanged(this->pTechno, oldAmmo, ammo);
		}
	}
#ifdef _DEBUG
	const auto perfStart = std::chrono::steady_clock::now();
	auto perfFinish = [&]()
	{
		SkillPerf::StatusUpdateUs += static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - perfStart).count());
	};
#else
	auto perfFinish = []() {};
#endif
	if (this->pTechno && this->pTechno->InLimbo)
	{
		this->RefreshLimboTimerWatcher();
		perfFinish();
		return;
	}
	this->UpdateFactoryRuntime();

	if (!this->HasPendingWork())
	{
		if (this->IsLimboWatched)
		{
			this->RefreshLimboTimerWatcher();
		}
		perfFinish();
		return;
	}
	this->InvalidateWorkCache();
	this->HoldInfantryFacing();
	this->ProcessRuntimeRemaining(true);
	if (this->ActionActive)
	{
		++this->ActionElapsed;
	}

	if (this->Pending.Active && this->IsChanneling(this->Pending.SkillId))
	{
		this->LockChannel();
	}

	if (this->ActionOneShot)
	{
		if (--this->ActionOneShotTimer <= 0)
		{
			this->StopActionAnim();
		}
	}

	ProcessNext();
	UpdateProductions();
	ProcessPendingCast();
	ProcessAutoCast();
	this->RefreshLimboTimerWatcher();

	perfFinish();
}

SkillRuntime SkillStatus::MakeRuntime(const SkillTypeData* data, int order) const
{
	SkillRuntime runtime{};
	if (!data)
	{
		return runtime;
	}
	runtime.SkillId = data->Id;
	runtime.Data = const_cast<SkillTypeData*>(data);
	runtime.Order = order;
	runtime.Cooldown = std::max(0, data->InitialCooldown);
	TechnoClass* techno = const_cast<SkillStatus*>(this)->pTechno;
	const bool aiAutoCast = data->AutoCastForAI
		&& techno && techno->Owner
		&& !techno->Owner->IsControlledByHuman();
	runtime.AutoCastEnabled = aiAutoCast
		|| (data->AutoCast && data->AutoCastDefaultEnabled);
	if (runtime.AutoCastEnabled && techno && data->AutoCastInterval > 1)
	{
		runtime.AutoCastTimer = static_cast<int>(
			techno->UniqueID % static_cast<DWORD>(data->AutoCastInterval));
	}
	if (data->MaxCharges > 0)
	{
		runtime.ChargeCount = std::clamp(data->InitialCharges, 0, data->MaxCharges);
		runtime.RechargeTimer = runtime.ChargeCount < data->MaxCharges
			? data->ChargeTime : 0;
	}
	return runtime;
}

SkillRuntime* SkillStatus::EnsureRuntime(const SkillTypeData* data)
{
	if (!data)
	{
		return nullptr;
	}
	auto it = this->Runtimes.find(data->Id);
	if (it != this->Runtimes.end())
	{
		return &it->second;
	}
	auto inserted = this->Runtimes.emplace(
		data->Id, this->MakeRuntime(data, static_cast<int>(this->Runtimes.size())));
	if (inserted.second && inserted.first->second.AutoCastEnabled)
	{
		++this->AutoCastEnabledCount;
	}
	return &inserted.first->second;
}

SkillRuntimeChannel SkillStatus::MakeExtraChannel(const SkillTypeData* data,
	SkillChannelSource source, DWORD sourceUnitId,
	const std::string& sourceEffectId, int slotHint, int staggerIndex) const
{
	SkillRuntimeChannel channel{};
	channel.Source = source;
	channel.SourceUnitId = sourceUnitId;
	channel.SourceEffectId = sourceEffectId;
	channel.SlotHint = slotHint;
	if (!data)
	{
		return channel;
	}
	channel.Cooldown = std::max(0, data->InitialCooldown);
	TechnoClass* techno = const_cast<SkillStatus*>(this)->pTechno;
	if (data->AutoCastInterval > 1)
	{
		const DWORD baseSeed = sourceUnitId != 0
			? sourceUnitId
			: (techno ? techno->UniqueID : 0u);
		channel.AutoCastTimer = static_cast<int>(
			(baseSeed + static_cast<DWORD>(std::max(0, staggerIndex)) * 5u)
			% static_cast<DWORD>(data->AutoCastInterval));
	}
	if (data->MaxCharges > 0)
	{
		channel.ChargeCount = std::clamp(data->InitialCharges, 0, data->MaxCharges);
		channel.RechargeTimer = channel.ChargeCount < data->MaxCharges
			? data->ChargeTime : 0;
	}
	return channel;
}

int SkillStatus::GetEffectiveMaxCharges(const SkillTypeData* data,
	const SkillRuntime& runtime) const
{
	if (!data)
	{
		return 0;
	}
	return SkillLogic::ComputeEffectiveMaxCharges(
		MakeChannelRuleSpec(data), runtime.InstanceCount());
}

int SkillStatus::GetEffectiveChargeCount(const SkillTypeData* data,
	const SkillRuntime& runtime) const
{
	if (!data)
	{
		return 0;
	}
	return SkillLogic::ComputeEffectiveChargeCount(
		MakeChannelRuleSpec(data), runtime.InstanceCount(),
		[&](int i) noexcept { return ReadChannelStateView(runtime, i); });
}

void SkillStatus::GetEffectiveClockState(const SkillTypeData* data,
	const SkillRuntime& runtime, int& outBlockingCooldown,
	int& outRechargeRemain, int& outRechargeDuration) const
{
	if (!data)
	{
		outBlockingCooldown = runtime.Cooldown;
		outRechargeRemain = 0;
		outRechargeDuration = 0;
		return;
	}
	const SkillLogic::ClockSummary summary =
		SkillLogic::ComputeEffectiveClockState(
			MakeChannelRuleSpec(data), runtime.InstanceCount(),
			[&](int i) noexcept { return ReadChannelStateView(runtime, i); });
	outBlockingCooldown = summary.BlockingCooldown;
	outRechargeRemain = summary.RechargeRemain;
	outRechargeDuration = summary.RechargeDuration;
}

int SkillStatus::FindReadyChannelIndex(const SkillTypeData* data,
	const SkillRuntime& runtime) const
{
	if (!data)
	{
		return -1;
	}
	return SkillLogic::FindFirstReadyChannel(
		MakeChannelRuleSpec(data), runtime.InstanceCount(),
		[&](int i) noexcept { return ReadChannelStateView(runtime, i); });
}

int SkillStatus::ReservedCharges(uint64_t skillId) const
{
	int count = 0;
	for (const QueuedCast& queued : this->CastQueue)
	{
		if (queued.SkillId == skillId)
		{
			count += std::max(1, queued.Remaining);
		}
	}
	return count;
}

int SkillStatus::GetQueuedCastCount(uint64_t skillId) const
{
	int count = 0;
	for (const QueuedCast& queued : this->CastQueue)
	{
		if (skillId == 0 || queued.SkillId == skillId)
		{
			count += std::max(1, queued.Remaining);
		}
	}
	return count;
}

int SkillStatus::GetQueueCapacity(const SkillTypeData* data) const
{
	if (!data)
	{
		return 0;
	}
	return std::max(0, General::Data()->QueueLimit);
}

bool SkillStatus::CanEnqueueCast(const SkillTypeData* data)
{
	if (!data || !data->Queueable || !this->pTechno
		|| !this->pTechno->IsAlive || this->pTechno->InLimbo
		|| IsProductionSkill(data) || !this->HasSkill(data->Id))
	{
		return false;
	}
	const int capacity = this->GetQueueCapacity(data);
	if (capacity <= 0)
	{
		return false;
	}
	this->EnsureRuntime(data);
	if (!this->CanCast(data->Id))
	{
		return false;
	}
	const bool hasSpace = this->GetQueuedCastCount() < capacity;
	const bool canReplace = std::any_of(this->CastQueue.begin(), this->CastQueue.end(),
		[&](const QueuedCast& queued) { return queued.SkillId == data->Id; });
	return hasSpace || canReplace;
}

bool SkillStatus::EnqueueCast(uint64_t skillId, uint8_t kind, CellStruct cell,
	TargetClass target, bool autoCast, CastQueueSource source)
{
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !data->Queueable || !this->pTechno)
	{
		return false;
	}
	if (!this->CanEnqueueCast(data))
	{
		return false;
	}
	const int capacity = this->GetQueueCapacity(data);
	if (capacity <= 0)
	{
		return false;
	}
	this->EnsureRuntime(data);
	QueuedCast queued{};
	queued.SkillId = skillId;
	queued.Kind = kind;
	queued.Cell = cell;
	queued.Target = target;
	queued.AutoCast = autoCast;
	queued.Source = source;
	queued.TargetMode = data->NextTarget;
	queued.Delay = 0;
	queued.Remaining = 1;

	const bool hasSpace = this->GetQueuedCastCount() < capacity;
	if (hasSpace)
	{
		this->CastQueue.push_back(queued);
		this->CastQueueCursors[data->Id] = 0;
		this->InvalidateWorkCache();
		return true;
	}

	std::vector<size_t> matching{};
	for (size_t i = 0; i < this->CastQueue.size(); ++i)
	{
		if (this->CastQueue[i].SkillId == data->Id)
		{
			matching.push_back(i);
		}
	}
	if (matching.empty())
	{
		return false;
	}

	int& cursor = this->CastQueueCursors[data->Id];
	const size_t slot = matching[static_cast<size_t>(cursor) % matching.size()];
	this->CastQueue[slot] = queued;
	cursor = static_cast<int>((static_cast<size_t>(cursor) + 1) % matching.size());
	this->InvalidateWorkCache();
	return true;
}

void SkillStatus::QueueNext(const SkillTypeData* data, uint8_t targetKind,
	CellStruct cell, TargetClass target)
{
	if (!data || data->NextSkill.empty() || !this->pTechno)
	{
		return;
	}

	const uint64_t nextId = data->GetNextSkillId();
	SkillTypeData* next = SkillTypeRegistry::Get(nextId);
	if (!next)
	{
		return;
	}

	const int limit = General::Data()->QueueLimit;
	const int available = limit - this->GetQueuedCastCount();
	if (available <= 0)
	{
		return;
	}

	QueuedCast queued{};
	queued.SkillId = nextId;
	queued.Kind = targetKind;
	queued.Cell = cell;
	queued.Target = target;
	queued.AutoCast = true;
	queued.Source = CastQueueSource::Next;
	queued.TargetMode = data->NextTarget;
	queued.Delay = std::max(0, data->NextDelay);
	queued.Remaining = std::min(std::max(1, data->NextCount), available);
	this->CastQueue.push_back(queued);
	this->InvalidateWorkCache();
}

void SkillStatus::ProcessNext()
{
	if (this->CastQueue.empty() || this->Pending.Active)
	{
		return;
	}

	QueuedCast& front = this->CastQueue.front();
	if (front.Delay > 0)
	{
		--front.Delay;
		return;
	}

	SkillTypeData* next = SkillTypeRegistry::Get(front.SkillId);
	if (!next || !this->pTechno)
	{
		this->CastQueue.pop_front();
		return;
	}

	if (front.Kind == 2)
	{
		ObjectClass* target = front.Target.As_Object();
		if (!target || !target->IsAlive || target->InLimbo)
		{
			this->ClearEngineTarget(true);
			this->CastQueue.pop_front();
			return;
		}
	}

	this->EnsureRuntime(next);

	if (IsProductionSkill(next))
	{
		const uint64_t skillId = front.SkillId;
		this->CastQueue.pop_front();
		if (!this->HasProductionOrder(skillId) && this->GetProductionReadyCount(skillId) == 0)
		{
			this->StartProduction(skillId);
		}
		return;
	}

	if (!this->CanCast(front.SkillId))
	{
		if (next->MaxCharges > 0)
		{
			auto runtime = this->Runtimes.find(front.SkillId);
			if (runtime != this->Runtimes.end() && runtime->second.ChargeCount <= 0)
			{
				this->CastQueue.clear();
				this->InvalidateWorkCache();
			}
		}
		return;
	}

	QueuedCast queued = front;
	const uint64_t admissionBefore = this->CastAdmissionSerial;
	bool admitted = false;

	if (next->Type == SkillType::Self)
	{
		this->RequestCast(queued.SkillId, 0,
			CellClass::Coord2Cell(this->pTechno->GetCoords()),
			TargetClass(this->pTechno), queued.AutoCast);
	}

	else if (next->Type == SkillType::Target)
	{
		if (queued.TargetMode == SkillNextTarget::Self)
		{
			this->RequestCast(queued.SkillId, 2,
				CellClass::Coord2Cell(this->pTechno->GetCoords()),
				TargetClass(this->pTechno), queued.AutoCast);
		}
		else if (queued.TargetMode == SkillNextTarget::Retarget && queued.Source == CastQueueSource::Next)
		{
			SkillRuntime* nextRuntime = this->GetRuntime(queued.SkillId);
			if (nextRuntime && nextRuntime->AutoCastEnabled)
			{
				nextRuntime->AutoCastTimer = 0;
				admitted = true;
			}
			else
			{
				// Simulation pops deterministically on all peers; local UI opens
				// targeting only as a view side-effect on the owning client.
				admitted = true;
				if (this->pTechno->IsOwnedByCurrentPlayer)
				{
					std::vector<TechnoClass*> casters{ this->pTechno };
					SkillUiBus::RequestPlayerTargeting(
						queued.SkillId, next->AllowGround ? 3 : 2, casters);
				}
			}
		}
		else if (queued.Kind != 0)
		{
			this->RequestCast(queued.SkillId, queued.Kind, queued.Cell, queued.Target, queued.AutoCast);
		}
	}

	if (this->CastAdmissionSerial != admissionBefore || this->Pending.Active)
	{
		admitted = true;
	}
	if (admitted)
	{
		this->CastQueue.erase(this->CastQueue.begin());
		if (queued.Remaining > 1)
		{
			QueuedCast remaining = queued;
			--remaining.Remaining;
			this->CastQueue.push_front(remaining);
		}
	}
	else
	{
		this->CastQueue.clear();
		this->InvalidateWorkCache();
	}
}

void SkillStatus::OnPut(CoordStruct* pCoords, DirType faceDir)
{
	const bool wasLimbo = this->LastLimbo;
	this->EnsureBusinessInitialized();
	if (this->pTechno)
	{
		this->LastLimbo = false;
		this->RefreshLimboTimerWatcher();
		SkillUiBus::IndexLiveUnit(this->pTechno);
		if (this->IsUiRelevantUnit())
		{
			SkillUiBus::RegisterRelevantUnit(this->pTechno);
			SkillUiBus::PublishUnitLimboChanged(this->pTechno, wasLimbo, false, false);
		}
	}
	(void)pCoords;
	(void)faceDir;
}

void SkillStatus::OnRemove()
{
	if (this->pTechno)
	{
		SkillUiReport::MoneyWatchers.erase(this->pTechno->UniqueID);
		const bool wasLimbo = this->LastLimbo;
		this->LastLimbo = true;
		this->RefreshLimboTimerWatcher();
		if (this->IsUiRelevantUnit())
		{
			SkillUiBus::PublishUnitLimboChanged(this->pTechno, wasLimbo, true, false);
		}
	}
}

void SkillStatus::Clean()
{
	if (this->pTechno)
	{
		SkillUiReport::LimboTimerWatchers.erase(this->pTechno->UniqueID);
		g_ActiveActionStatus.erase(this->pTechno);
	}
	this->IsLimboWatched = false;
	this->InvalidateWorkCache();
	this->CancelPendingCast(false);

	this->Runtimes.clear();
	this->RuntimesInitialized = false;
	this->BusinessInitialized = false;
	this->GrantedCommandSets.clear();
	this->SkillEffectStacks.clear();
	this->CommandSetEffectStacks.clear();
	this->NextEffectStackSequence = 1;
	for (auto& [factoryId, runtime] : this->FactoryDoors)
	{
		if (BuildingClass* pFactory = FindBuildingById(factoryId))
		{
			if (AnimClass* pIdle = pFactory->GetAnim(BuildingAnimSlot::Idle))
			{
				pIdle->Invisible = false;
			}
		}
		StopFactoryDoorAnims(runtime);
	}
	this->FactoryDoors.clear();
	this->FactoryRuntimes.clear();
	this->FactoryPendingSpawns.clear();
	this->Productions.clear();
	this->ProductionQueues.clear();
	this->Pending = {};
	this->ReadyTicket.Reset();

	this->CastQueue.clear();
	this->CastQueueCursors.clear();

	this->ActionElapsed = 0;
	this->ActionStartFrame = 0;
	this->ActionFramesPerFacing = 0;
	this->ActionFacings = 0;
	this->ActionCountFrames = 0;
	this->ActionFacingMultiplier = 0;
	this->ActionFrameRate = 1;
	this->ActionActive = false;
	this->ActionSHP = false;
	this->ActionLoop = false;
	this->ActionOneShot = false;
	this->ActionOneShotTimer = 0;
	this->ActionLoopTimer = 0;
	this->ActionLoopInterval = 0;

	this->LastKnownAmmo = -2;
	this->Reported = false;
	this->AutoCastEnabledCount = 0;
	this->LastLimbo = false;
	this->Ctx = {};
}

void SkillStatus::RebuildRuntimes()
{
	this->InvalidateWorkCache();
	if (this->RuntimesInitialized)
	{
		return;
	}

	if (!this->pTechno || !this->pTechno->GetTechnoType())
	{
		return;
	}

	TechnoTypeExt* typeData = GetSkillTechnoTypeExt(this->pTechno->GetTechnoType());
	if (!typeData)
	{
		return;
	}
	this->RuntimesInitialized = true;

	int order = 0;
	int slotSeq = 0;
	for (const auto& id : typeData->Skills)
	{
		// Auto-registration: the first reference to a section loads and caches it.
		SkillTypeData* data = SkillTypeRegistry::GetOrRegister(id);
		if (!data)
		{
			continue;
		}

		const int slotHint = slotSeq++;
		auto existing = this->Runtimes.find(data->Id);
		if (existing == this->Runtimes.end())
		{
			SkillRuntime created = this->MakeRuntime(data, order++);
			created.Source = SkillChannelSource::Base;
			created.SlotHint = slotHint;
			this->Runtimes[data->Id] = std::move(created);
		}
		else
		{
			existing->second.ExtraChannels.push_back(this->MakeExtraChannel(
				data, SkillChannelSource::Base, 0, {}, slotHint,
				existing->second.InstanceCount()));
		}
	}
	this->AutoCastEnabledCount = 0;
	for (const auto& [skillId, runtime] : this->Runtimes)
	{
		if (runtime.AutoCastEnabled)
		{
			++this->AutoCastEnabledCount;
		}
	}
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	this->RefreshComponentActivity();
}

void SkillStatus::CollectSavedSkillSections(std::vector<std::string>& outSections) const
{
	outSections.clear();
	auto addId = [&](uint64_t id)
	{
		if (!id)
		{
			return;
		}
		if (const SkillTypeData* data = SkillTypeRegistry::Get(id))
		{
			if (!data->ID.empty()
				&& std::find(outSections.begin(), outSections.end(), data->ID) == outSections.end())
			{
				outSections.push_back(data->ID);
			}
			if (!data->NextSkill.empty()
				&& std::find(outSections.begin(), outSections.end(), data->NextSkill) == outSections.end())
			{
				outSections.push_back(data->NextSkill);
			}
		}
	};

	if (TechnoClass* techno = const_cast<SkillStatus*>(this)->pTechno)
	{
		if (TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(techno->GetTechnoType()))
		{
			for (const std::string& sec : typeData->Skills)
			{
				if (!sec.empty()
					&& std::find(outSections.begin(), outSections.end(), sec) == outSections.end())
				{
					outSections.push_back(sec);
				}
			}
		}
	}
	for (const auto& [skillId, runtime] : this->Runtimes)
	{
		(void)runtime;
		addId(skillId);
	}
	for (const auto& [skillId, prod] : this->Productions)
	{
		addId(skillId);
		addId(prod.ReadyNextSkill);
	}
	for (const auto& [skillId, stack] : this->SkillEffectStacks)
	{
		(void)stack;
		addId(skillId);
	}
	addId(this->Pending.SkillId);
	addId(this->ReadyTicket.OwnerProductionId);
	addId(this->ReadyTicket.BoundNextSkillId);
	for (const QueuedCast& queued : this->CastQueue)
	{
		addId(queued.SkillId);
	}
	for (const FactoryPendingSpawn& spawn : this->FactoryPendingSpawns)
	{
		addId(spawn.SkillId);
	}
	for (const auto& [unitId, factoryRuntime] : this->FactoryRuntimes)
	{
		(void)unitId;
		addId(factoryRuntime.SkillId);
	}
}

void SkillStatus::RegisterSavedDefinitions(const std::vector<std::string>& skillSections)
{
	for (const std::string& section : skillSections)
	{
		if (!section.empty())
		{
			SkillTypeRegistry::GetOrRegister(section);
		}
	}
}

void SkillStatus::RebindAfterLoad()
{
	this->InvalidateWorkCache();
	if (this->pTechno)
	{
		if (this->ActionActive)
		{
			g_ActiveActionStatus[this->pTechno] = this;
		}
		else
		{
			g_ActiveActionStatus.erase(this->pTechno);
		}
		SkillUiBus::IndexLiveUnit(this->pTechno);
		if (TechnoTypeExt* typeData =
			GetSkillTechnoTypeExt(this->pTechno->GetTechnoType()))
		{
			for (const std::string& skillName : typeData->Skills)
			{
				SkillTypeRegistry::GetOrRegister(skillName);
			}
			for (const std::string& setName : typeData->CommandSets)
			{
				CommandSetRegistry::GetOrRegister(setName);
			}
		}
	}
	for (const std::string& setName : this->GrantedCommandSets)
	{
		CommandSetRegistry::GetOrRegister(setName);
	}
	for (const auto& [setName, stack] : this->CommandSetEffectStacks)
	{
		(void)stack;
		CommandSetRegistry::GetOrRegister(setName);
	}
	// RuntimesInitialized / BusinessInitialized are serialized: a unit saved
	// before its first business init must still build its base skills on load.
	// Container channels are re-derived from the real member lists on first update.
	this->MembersDirty = true;
	this->AutoCastEnabledCount = 0;
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		runtime.Data = SkillTypeRegistry::Get(skillId);
		if (runtime.Data && !runtime.Data->NextSkill.empty())
		{
			SkillTypeRegistry::GetOrRegister(runtime.Data->NextSkill);
		}
		if (runtime.AutoCastEnabled)
		{
			++this->AutoCastEnabledCount;
		}
	}
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	this->RefreshComponentActivity();
}

bool SkillStatus::HasSkill(uint64_t skillId) const
{
	return this->Runtimes.find(skillId) != this->Runtimes.end();
}

bool SkillStatus::HasAnySkill() const
{
	return !this->Runtimes.empty();
}

void SkillStatus::ReportUiChange(uint64_t skillId, SkillUiChangeKind kind,
	int oldValue, int newValue, const char* source, bool structural)
{
	this->InvalidateWorkCache();
	SkillUiBus::ReportSkillChange(
		this->pTechno, skillId, kind, oldValue, newValue, source, structural);
}

void SkillStatus::RefreshCostAffordability(bool checkMoney, bool checkCounter,
	bool checkHealth, bool checkAmmo, const std::string& mark,
	int availableMoney, const char* source)
{
	if (!this->pTechno
		|| !SkillUiBus::IsUnitObserved(this->pTechno))
	{
		return;
	}
	if (availableMoney < 0 && this->pTechno->Owner)
	{
		availableMoney = this->pTechno->Owner->Available_Money();
	}
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		if (!SkillUiBus::IsSkillObserved(this->pTechno, skillId))
		{
			continue;
		}
		SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (!data)
		{
			continue;
		}
		bool relevant = false;
		if (checkMoney && data->CostMoney > 0)
		{
			relevant = true;
		}
		if (checkHealth && data->CostHealth > 0)
		{
			relevant = true;
		}
		if (checkAmmo && data->CostAmmo > 0)
		{
			relevant = true;
		}
		if (checkCounter)
		{
			bool usesMark = data->CostCounter == mark;
			for (const std::string& candidate : data->CostCounterMarks)
			{
				usesMark = usesMark || candidate == mark;
			}
			relevant = relevant || usesMark;
		}
		if (!relevant)
		{
			continue;
		}
		const int affordable = this->CanPay(data, true, availableMoney) ? 1 : 0;
		if (runtime.LastCostAffordable < 0)
		{
			runtime.LastCostAffordable = affordable;
			continue;
		}
		if (runtime.LastCostAffordable != affordable)
		{
			this->ReportUiChange(skillId, SkillUiChangeKind::CostChange,
				runtime.LastCostAffordable, affordable, source);
			runtime.LastCostAffordable = affordable;
		}
	}
}

void SkillStatus::CheckCostReports(int availableMoney)
{
	this->RefreshCostAffordability(true, false, true, true, std::string(),
		availableMoney, "cost");
}

void SkillStatus::OnLateLogicUpdate()
{
	if (SkillUiReport::LimboTimerWatchers.empty())
	{
		return;
	}
	std::vector<DWORD> watchedIds(
		SkillUiReport::LimboTimerWatchers.begin(),
		SkillUiReport::LimboTimerWatchers.end());
	for (DWORD id : watchedIds)
	{
		TechnoClass* unit = SkillUiBus::FindUnitById(id);
		if (!unit || !unit->InLimbo)
		{
			SkillUiReport::LimboTimerWatchers.erase(id);
			if (SkillStatus* status = SkillStatus::From(unit))
			{
				status->IsLimboWatched = false;
			}
			continue;
		}
		if (SkillStatus* status = SkillStatus::From(unit))
		{
			status->ProcessRuntimeRemaining();
			status->RefreshLimboTimerWatcher();
		}
		else
		{
			SkillUiReport::LimboTimerWatchers.erase(id);
		}
	}
}

void SkillStatus::ClearReportCaches()
{
	SkillUiReport::MoneyWatchers.clear();
	SkillUiReport::LimboTimerWatchers.clear();
	g_ActiveActionStatus.clear();
}

void SkillStatus::OnObjectRemoved(TechnoClass* unit)
{
	if (!unit)
	{
		return;
	}
	if (unit->Owner)
	{
		SkillUiBus::PublishHouseInventoryChanged(unit->Owner);
	}
	SkillUiReport::MoneyWatchers.erase(unit->UniqueID);
	SkillUiReport::LimboTimerWatchers.erase(unit->UniqueID);
	g_ActiveActionStatus.erase(unit);
}

void SkillStatus::OnHealthChanged(TechnoClass* unit, int oldValue, int newValue)
{
	if (!unit || oldValue == newValue)
	{
		return;
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (status && status->Reported)
	{
		status->RefreshCostAffordability(true, false, true, false, std::string(), -1, "health");
	}
}

void SkillStatus::OnAmmoChanged(TechnoClass* unit, int oldValue, int newValue)
{
	if (!unit || oldValue == newValue)
	{
		return;
	}
	SkillStatus* status = SkillStatus::From(unit);
	if (status && status->Reported)
	{
		status->LastKnownAmmo = newValue;
		status->RefreshCostAffordability(true, false, false, true, std::string(), -1, "ammo");
	}
}

void SkillStatus::OnMoneyChanged(HouseClass* house, int oldValue, int newValue)
{
	if (!house || oldValue == newValue || SkillUiReport::MoneyWatchers.empty()
		|| false)
	{
		return;
	}
	for (DWORD watcherId : SkillUiReport::MoneyWatchers)
	{
		TechnoClass* unit = FindTechnoById(watcherId);
		if (!unit || unit->Owner != house)
		{
			continue;
		}
		if (SkillStatus* status = SkillStatus::From(unit))
		{
			status->CheckCostReports(newValue);
		}
	}
}

void SkillStatus::UpdateCostWatchers()
{
	bool needsMoney = false;
	this->Reported = SkillUiBus::IsUnitObserved(this->pTechno);
	if (this->Reported)
	{
		for (const auto& [skillId, runtime] : this->Runtimes)
		{
			if (!SkillUiBus::IsSkillObserved(this->pTechno, skillId))
			{
				continue;
			}
			const SkillTypeData* data = runtime.Data
				? runtime.Data : SkillTypeRegistry::Get(skillId);
			if (data && data->CostMoney > 0)
			{
				needsMoney = true;
				break;
			}
		}
	}
	if (needsMoney)
	{
		SkillUiReport::MoneyWatchers.insert(this->pTechno->UniqueID);
	}
	else
	{
		SkillUiReport::MoneyWatchers.erase(this->pTechno->UniqueID);
	}
}

bool SkillStatus::GrantSkill(const std::string& skill)
{
	this->EnsureBusinessInitialized();
	SkillTypeData* data = SkillTypeRegistry::GetOrRegister(skill);
	if (!data)
	{
		return false;
	}
	if (this->Runtimes.find(data->Id) == this->Runtimes.end())
	{
		SkillRuntime runtime = this->MakeRuntime(
			data, static_cast<int>(this->Runtimes.size()));
		this->Runtimes[data->Id] = runtime;
		if (runtime.AutoCastEnabled)
		{
			++this->AutoCastEnabledCount;
		}
		this->RefreshComponentActivity();
		if (this->pTechno)
		{
			SkillUiBus::RegisterRelevantUnit(this->pTechno);
		}
		this->ReportUiChange(data->Id, SkillUiChangeKind::SkillGrant,
			0, 1, "grant-skill", true);
	}
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	return true;
}

bool SkillStatus::GrantCommandSet(const std::string& commandSet)
{
	if (commandSet.empty())
	{
		return false;
	}
	this->EnsureBusinessInitialized();
	CommandSetRegistry::GetOrRegister(commandSet);
	if (std::find(this->GrantedCommandSets.begin(), this->GrantedCommandSets.end(), commandSet)
		== this->GrantedCommandSets.end())
	{
		this->GrantedCommandSets.push_back(commandSet);
		this->RefreshComponentActivity();
		if (this->pTechno)
		{
			SkillUiBus::RegisterRelevantUnit(this->pTechno);
		}
		this->ReportUiChange(0, SkillUiChangeKind::RequirementChange,
			0, 1, "grant-command-set", true);
		SkillUiBus::PublishUnitAvailabilityChanged(this->pTechno,
			SkillAvailabilityChangeReason::CommandSet);
	}
	return true;
}

bool SkillStatus::RevokeCommandSet(const std::string& commandSet)
{
	const auto it = std::find(this->GrantedCommandSets.begin(), this->GrantedCommandSets.end(), commandSet);
	if (it == this->GrantedCommandSets.end())
	{
		return false;
	}
	this->GrantedCommandSets.erase(it);
	this->RefreshComponentActivity();
	this->ReportUiChange(0, SkillUiChangeKind::RequirementChange,
		1, 0, "revoke-command-set", true);
	SkillUiBus::PublishUnitAvailabilityChanged(this->pTechno,
		SkillAvailabilityChangeReason::CommandSet);
	return true;
}

bool SkillStatus::RevokeSkill(uint64_t skillId)
{
	this->EnsureBusinessInitialized();
	auto runtimeIt = this->Runtimes.find(skillId);
	const bool existed = runtimeIt != this->Runtimes.end();
	if (existed && runtimeIt->second.AutoCastEnabled
		&& this->AutoCastEnabledCount > 0)
	{
		--this->AutoCastEnabledCount;
	}
	if (existed)
	{
		this->Runtimes.erase(runtimeIt);
	}
	this->Productions.erase(skillId);
	for (auto it = this->ProductionQueues.begin(); it != this->ProductionQueues.end();)
	{
		auto& queue = it->second;
		queue.erase(std::remove(queue.begin(), queue.end(), skillId), queue.end());
		it = queue.empty() ? this->ProductionQueues.erase(it) : std::next(it);
	}
	if (this->Pending.Active && this->Pending.SkillId == skillId)
	{
		this->CancelPendingCast();
	}
	if (existed)
	{
		this->ReportUiChange(skillId, SkillUiChangeKind::SkillRevoke,
			1, 0, "revoke-skill", true);
	}
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	this->RefreshComponentActivity();
	return existed;
}

bool SkillStatus::RestoreSkill(uint64_t skillId, const SkillRuntime& runtime)
{
	this->EnsureBusinessInitialized();
	auto old = this->Runtimes.find(skillId);
	if (old != this->Runtimes.end() && old->second.AutoCastEnabled
		&& this->AutoCastEnabledCount > 0)
	{
		--this->AutoCastEnabledCount;
	}
	this->Runtimes[skillId] = runtime;
	if (SkillRuntime* restored = this->GetRuntime(skillId))
	{
		restored->Data = SkillTypeRegistry::Get(skillId);
	}
	if (runtime.AutoCastEnabled)
	{
		++this->AutoCastEnabledCount;
	}
	this->RefreshComponentActivity();
	if (this->pTechno)
	{
		SkillUiBus::RegisterRelevantUnit(this->pTechno);
	}
	this->ReportUiChange(skillId, SkillUiChangeKind::SkillGrant,
		0, 1, "restore-skill", true);
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	return true;
}

int SkillStatus::CountBaseSkillInstances(uint64_t skillId)
{
	if (!this->pTechno || !this->pTechno->GetTechnoType())
	{
		return 0;
	}
	TechnoTypeExt* typeData =
		GetSkillTechnoTypeExt(this->pTechno->GetTechnoType());
	if (!typeData)
	{
		return 0;
	}
	int count = 0;
	for (const std::string& id : typeData->Skills)
	{
		if (SkillTypeRegistry::GetId(id) == skillId)
		{
			++count;
		}
	}
	return count;
}

bool SkillStatus::HasBaseSkill(uint64_t skillId)
{
	return this->CountBaseSkillInstances(skillId) > 0;
}

bool SkillStatus::AddSkillInstance(const std::string& skill,
	SkillChannelSource source, DWORD sourceUnitId,
	const std::string& sourceEffectId, int slotHint)
{
	this->EnsureBusinessInitialized();
	SkillTypeData* data = SkillTypeRegistry::GetOrRegister(skill);
	if (!data)
	{
		return false;
	}

	const int resolvedSlot = slotHint >= 0
		? slotHint : static_cast<int>(this->Runtimes.size());
	auto it = this->Runtimes.find(data->Id);
	if (it == this->Runtimes.end())
	{
		SkillRuntime runtime = this->MakeRuntime(
			data, static_cast<int>(this->Runtimes.size()));
		runtime.Source = source;
		runtime.SourceUnitId = sourceUnitId;
		runtime.SourceEffectId = sourceEffectId;
		runtime.SlotHint = resolvedSlot;
		if (sourceUnitId != 0 && data->AutoCastInterval > 1)
		{
			runtime.AutoCastTimer = static_cast<int>(
				sourceUnitId % static_cast<DWORD>(data->AutoCastInterval));
		}
		const bool autoOn = runtime.AutoCastEnabled;
		this->Runtimes[data->Id] = std::move(runtime);
		if (autoOn)
		{
			++this->AutoCastEnabledCount;
		}
		this->InvalidateWorkCache();
		this->RefreshComponentActivity();
		if (this->pTechno)
		{
			SkillUiBus::RegisterRelevantUnit(this->pTechno);
		}
		this->ReportUiChange(data->Id, SkillUiChangeKind::SkillGrant,
			0, 1, "add-skill-instance", true);
	}
	else
	{
		SkillRuntime& runtime = it->second;
		const int oldCount = runtime.InstanceCount();
		runtime.ExtraChannels.push_back(this->MakeExtraChannel(
			data, source, sourceUnitId, sourceEffectId,
			slotHint >= 0 ? slotHint : oldCount, oldCount));
		this->InvalidateWorkCache();
		this->RefreshComponentActivity();
		this->ReportUiChange(data->Id, SkillUiChangeKind::ChargeGain,
			oldCount, runtime.InstanceCount(), "stack-skill-instance", false);
	}
	this->UpdateCostWatchers();
	this->RefreshLimboTimerWatcher();
	return true;
}

bool SkillStatus::RemoveSkillInstancesBySourceUnit(DWORD sourceUnitId)
{
	if (!sourceUnitId || this->Runtimes.empty())
	{
		return false;
	}
	bool changed = false;
	std::vector<uint64_t> toRevoke{};
	std::vector<uint64_t> toRefresh{};
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		const size_t beforeExtra = runtime.ExtraChannels.size();
		runtime.ExtraChannels.erase(
			std::remove_if(runtime.ExtraChannels.begin(), runtime.ExtraChannels.end(),
				[sourceUnitId](const SkillRuntimeChannel& ch)
				{
					return ch.SourceUnitId == sourceUnitId;
				}),
			runtime.ExtraChannels.end());
		bool touched = runtime.ExtraChannels.size() != beforeExtra;
		if (runtime.SourceUnitId == sourceUnitId)
		{
			touched = true;
			if (!runtime.ExtraChannels.empty())
			{
				const SkillRuntimeChannel promoted = runtime.ExtraChannels.front();
				runtime.ExtraChannels.erase(runtime.ExtraChannels.begin());
				runtime.Source = promoted.Source;
				runtime.SourceUnitId = promoted.SourceUnitId;
				runtime.SourceEffectId = promoted.SourceEffectId;
				runtime.SlotHint = promoted.SlotHint;
				runtime.Cooldown = promoted.Cooldown;
				runtime.ChargeCount = promoted.ChargeCount;
				runtime.RechargeTimer = promoted.RechargeTimer;
				runtime.AutoCastTimer = promoted.AutoCastTimer;
				toRefresh.push_back(skillId);
			}
			else
			{
				toRevoke.push_back(skillId);
			}
		}
		else if (touched)
		{
			toRefresh.push_back(skillId);
		}
		changed = changed || touched;
	}
	for (uint64_t skillId : toRevoke)
	{
		this->RevokeSkill(skillId);
	}
	for (uint64_t skillId : toRefresh)
	{
		this->ReportUiChange(skillId, SkillUiChangeKind::ChargeChange,
			1, 0, "remove-unit-skill-instance", false);
	}
	if (changed)
	{
		this->InvalidateWorkCache();
		this->UpdateCostWatchers();
		this->RefreshLimboTimerWatcher();
		this->RefreshComponentActivity();
	}
	return changed;
}

void SkillStatus::RemoveSkillInstancesByChannelSource(SkillChannelSource source)
{
	if (this->Runtimes.empty())
	{
		return;
	}
	std::vector<uint64_t> toRevoke{};
	std::vector<uint64_t> toRefresh{};
	bool changed = false;
	for (auto& [skillId, runtime] : this->Runtimes)
	{
		const size_t beforeExtra = runtime.ExtraChannels.size();
		runtime.ExtraChannels.erase(
			std::remove_if(runtime.ExtraChannels.begin(), runtime.ExtraChannels.end(),
				[source](const SkillRuntimeChannel& ch)
				{
					return ch.Source == source;
				}),
			runtime.ExtraChannels.end());
		bool touched = runtime.ExtraChannels.size() != beforeExtra;
		if (runtime.Source == source)
		{
			touched = true;
			if (!runtime.ExtraChannels.empty())
			{
				const SkillRuntimeChannel promoted = runtime.ExtraChannels.front();
				runtime.ExtraChannels.erase(runtime.ExtraChannels.begin());
				runtime.Source = promoted.Source;
				runtime.SourceUnitId = promoted.SourceUnitId;
				runtime.SourceEffectId = promoted.SourceEffectId;
				runtime.SlotHint = promoted.SlotHint;
				runtime.Cooldown = promoted.Cooldown;
				runtime.ChargeCount = promoted.ChargeCount;
				runtime.RechargeTimer = promoted.RechargeTimer;
				runtime.AutoCastTimer = promoted.AutoCastTimer;
				toRefresh.push_back(skillId);
			}
			else
			{
				toRevoke.push_back(skillId);
			}
		}
		else if (touched)
		{
			toRefresh.push_back(skillId);
		}
		changed = changed || touched;
	}
	for (uint64_t skillId : toRevoke)
	{
		this->RevokeSkill(skillId);
	}
	for (uint64_t skillId : toRefresh)
	{
		this->ReportUiChange(skillId, SkillUiChangeKind::ChargeChange,
			1, 0, "remove-source-skill-instance", false);
	}
	if (changed)
	{
		this->InvalidateWorkCache();
		this->UpdateCostWatchers();
		this->RefreshLimboTimerWatcher();
		this->RefreshComponentActivity();
	}
}

bool SkillStatus::HasBaseCommandSet(const std::string& commandSet)
{
	if (!this->pTechno || !this->pTechno->GetTechnoType())
	{
		return false;
	}
	TechnoTypeExt* typeData = GetSkillTechnoTypeExt(this->pTechno->GetTechnoType());
	if (!typeData)
	{
		return false;
	}
	for (const std::string& id : typeData->CommandSets)
	{
		if (uppercase(id) == uppercase(commandSet))
		{
			return true;
		}
	}
	return false;
}

void SkillStatus::RecomputeSkillEffectStack(uint64_t skillId)
{
	int expectedBase = this->CountBaseSkillInstances(skillId);
	std::vector<std::string> activeEffectGrants{};
	const auto stack = this->SkillEffectStacks.find(skillId);
	if (stack != this->SkillEffectStacks.end())
	{
		for (const SkillEffectStackEntry& entry : stack->second)
		{
			if (entry.Operation == SkillEffectStackOperation::Remove)
			{
				expectedBase = 0;
				activeEffectGrants.clear();
			}
			else
			{
				activeEffectGrants.push_back(entry.OwnerInstanceId);
			}
		}
	}

	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}

	SkillRuntime* runtime = this->GetRuntime(skillId);
	if (!runtime)
	{
		for (int i = 0; i < expectedBase; ++i)
		{
			this->AddSkillInstance(data->ID, SkillChannelSource::Base, 0, {}, i);
		}
		int slotIdx = expectedBase;
		for (const std::string& effectOwner : activeEffectGrants)
		{
			this->AddSkillInstance(data->ID, SkillChannelSource::Effect, 0, effectOwner, slotIdx++);
		}
		return;
	}

	std::vector<SkillRuntimeChannel> kept{};
	auto toChannel = [](const SkillRuntime& rt) -> SkillRuntimeChannel
	{
		SkillRuntimeChannel ch{};
		ch.Source = rt.Source;
		ch.SourceUnitId = rt.SourceUnitId;
		ch.SourceEffectId = rt.SourceEffectId;
		ch.SlotHint = rt.SlotHint;
		ch.Cooldown = rt.Cooldown;
		ch.ChargeCount = rt.ChargeCount;
		ch.RechargeTimer = rt.RechargeTimer;
		ch.AutoCastTimer = rt.AutoCastTimer;
		return ch;
	};
	std::vector<SkillRuntimeChannel> allChannels{};
	allChannels.reserve(static_cast<size_t>(runtime->InstanceCount()));
	allChannels.push_back(toChannel(*runtime));
	for (const SkillRuntimeChannel& extra : runtime->ExtraChannels)
	{
		allChannels.push_back(extra);
	}

	int keptBase = 0;
	std::vector<std::string> remainingEffects = activeEffectGrants;
	for (const SkillRuntimeChannel& ch : allChannels)
	{
		if (ch.Source == SkillChannelSource::Base)
		{
			if (keptBase < expectedBase)
			{
				kept.push_back(ch);
				++keptBase;
			}
		}
		else if (ch.Source == SkillChannelSource::Effect)
		{
			auto match = std::find(remainingEffects.begin(), remainingEffects.end(),
				ch.SourceEffectId);
			if (match != remainingEffects.end())
			{
				kept.push_back(ch);
				remainingEffects.erase(match);
			}
		}
		else
		{
			kept.push_back(ch);
		}
	}

	while (keptBase < expectedBase)
	{
		kept.push_back(this->MakeExtraChannel(
			data, SkillChannelSource::Base, 0, {},
			static_cast<int>(kept.size()), static_cast<int>(kept.size())));
		++keptBase;
	}
	for (const std::string& effectOwner : remainingEffects)
	{
		kept.push_back(this->MakeExtraChannel(
			data, SkillChannelSource::Effect, 0, effectOwner,
			static_cast<int>(kept.size()), static_cast<int>(kept.size())));
	}

	if (kept.empty())
	{
		this->RevokeSkill(skillId);
		return;
	}

	const int oldCount = runtime->InstanceCount();
	const SkillRuntimeChannel& first = kept.front();
	runtime->Source = first.Source;
	runtime->SourceUnitId = first.SourceUnitId;
	runtime->SourceEffectId = first.SourceEffectId;
	runtime->SlotHint = first.SlotHint;
	runtime->Cooldown = first.Cooldown;
	runtime->ChargeCount = first.ChargeCount;
	runtime->RechargeTimer = first.RechargeTimer;
	runtime->AutoCastTimer = first.AutoCastTimer;
	runtime->ExtraChannels.assign(kept.begin() + 1, kept.end());

	const int newCount = runtime->InstanceCount();
	if (newCount != oldCount)
	{
		this->InvalidateWorkCache();
		this->UpdateCostWatchers();
		this->RefreshLimboTimerWatcher();
		this->RefreshComponentActivity();
		this->ReportUiChange(skillId,
			newCount > oldCount ? SkillUiChangeKind::ChargeGain : SkillUiChangeKind::ChargeChange,
			oldCount, newCount, "recompute-skill-stack", false);
	}
}

void SkillStatus::RecomputeCommandSetEffectStack(const std::string& commandSet)
{
	const std::string key = uppercase(commandSet);
	const auto stack = this->CommandSetEffectStacks.find(key);
	const bool hasTemporaryGrant = stack != this->CommandSetEffectStacks.end()
		&& !stack->second.empty();
	const bool expectedDynamic = hasTemporaryGrant && !this->HasBaseCommandSet(commandSet);
	const bool currentDynamic = std::find(this->GrantedCommandSets.begin(),
		this->GrantedCommandSets.end(), commandSet) != this->GrantedCommandSets.end();
	if (expectedDynamic == currentDynamic)
	{
		return;
	}
	if (expectedDynamic)
	{
		this->GrantCommandSet(commandSet);
	}
	else
	{
		this->RevokeCommandSet(commandSet);
	}
}

void SkillStatus::PushSkillEffectGrant(const std::string& ownerInstanceId, uint64_t skillId, bool remove)
{
	if (ownerInstanceId.empty() || skillId == 0)
	{
		return;
	}
	this->EnsureBusinessInitialized();
	SkillEffectStackEntry entry{};
	entry.OwnerInstanceId = ownerInstanceId;
	entry.Sequence = this->NextEffectStackSequence++;
	entry.SkillId = skillId;
	entry.Operation = remove ? SkillEffectStackOperation::Remove : SkillEffectStackOperation::Grant;
	this->SkillEffectStacks[skillId].push_back(std::move(entry));
	this->RecomputeSkillEffectStack(skillId);
}

void SkillStatus::PushCommandSetEffectGrant(const std::string& ownerInstanceId, const std::string& commandSet)
{
	if (ownerInstanceId.empty() || commandSet.empty())
	{
		return;
	}
	this->EnsureBusinessInitialized();
	// The stack key is case-insensitive, but the command set ID passed to
	// Grant/Revoke must keep the INI section's original spelling.
	CommandSetData* data = CommandSetRegistry::GetOrRegister(commandSet);
	const std::string actual = data ? data->ID : commandSet;
	const std::string key = uppercase(actual);
	CommandSetEffectStackEntry entry{};
	entry.OwnerInstanceId = ownerInstanceId;
	entry.Sequence = this->NextEffectStackSequence++;
	entry.CommandSet = actual;
	this->CommandSetEffectStacks[key].push_back(std::move(entry));
	this->RecomputeCommandSetEffectStack(actual);
}

void SkillStatus::RemoveSkillEffectOperations(const std::string& ownerInstanceId)
{
	if (ownerInstanceId.empty())
	{
		return;
	}
	std::vector<uint64_t> affectedSkills{};
	for (auto it = this->SkillEffectStacks.begin(); it != this->SkillEffectStacks.end();)
	{
		auto& entries = it->second;
		const size_t oldSize = entries.size();
		entries.erase(std::remove_if(entries.begin(), entries.end(),
			[&](const SkillEffectStackEntry& entry)
			{
				return entry.OwnerInstanceId == ownerInstanceId;
			}), entries.end());
		if (entries.size() != oldSize)
		{
			affectedSkills.push_back(it->first);
		}
		it = entries.empty() ? this->SkillEffectStacks.erase(it) : std::next(it);
	}
	std::set<std::string> affectedCommandSets{};
	for (auto it = this->CommandSetEffectStacks.begin(); it != this->CommandSetEffectStacks.end();)
	{
		auto& entries = it->second;
		for (const CommandSetEffectStackEntry& entry : entries)
		{
			if (entry.OwnerInstanceId == ownerInstanceId && !entry.CommandSet.empty())
			{
				affectedCommandSets.insert(entry.CommandSet);
			}
		}
		entries.erase(std::remove_if(entries.begin(), entries.end(),
			[&](const CommandSetEffectStackEntry& entry)
			{
				return entry.OwnerInstanceId == ownerInstanceId;
			}), entries.end());
		it = entries.empty() ? this->CommandSetEffectStacks.erase(it) : std::next(it);
	}
	for (uint64_t skillId : affectedSkills)
	{
		this->RecomputeSkillEffectStack(skillId);
	}
	for (const std::string& commandSet : affectedCommandSets)
	{
		this->RecomputeCommandSetEffectStack(commandSet);
	}
}

void SkillStatus::SetSkillCooldown(uint64_t skillId, int cooldown)
{
	this->EnsureBusinessInitialized();
	SkillRuntime* runtime = this->GetRuntime(skillId);
	if (runtime)
	{
		const int oldValue = runtime->Cooldown;
		const int newValue = std::max(0, cooldown);
		runtime->Cooldown = newValue;
		for (SkillRuntimeChannel& extra : runtime->ExtraChannels)
		{
			extra.Cooldown = newValue;
		}
		if (oldValue != newValue)
		{
			const SkillUiChangeKind kind = newValue <= 0
				? SkillUiChangeKind::CooldownExpire
				: (oldValue <= 0 ? SkillUiChangeKind::CooldownStart
					: SkillUiChangeKind::CooldownChange);
			this->ReportUiChange(skillId, kind, oldValue, newValue, "set-cooldown");
		}
	}
	this->RefreshLimboTimerWatcher();
}

void SkillStatus::SetSkillCharges(uint64_t skillId, int charges)
{
	this->EnsureBusinessInitialized();
	SkillRuntime* runtime = this->GetRuntime(skillId);
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (runtime && data)
	{
		const int maxCharges = std::max(0, data->MaxCharges);
		const int oldValue = this->GetEffectiveChargeCount(data, *runtime);
		const int newCharges = std::clamp(charges, 0, maxCharges);
		auto applyChannel = [&](int& channelCharges, int& channelRecharge)
		{
			channelCharges = newCharges;
			if (newCharges < maxCharges)
			{
				if (channelRecharge <= 0)
				{
					channelRecharge = data->ChargeTime;
				}
			}
			else
			{
				channelRecharge = 0;
			}
		};
		applyChannel(runtime->ChargeCount, runtime->RechargeTimer);
		for (SkillRuntimeChannel& extra : runtime->ExtraChannels)
		{
			applyChannel(extra.ChargeCount, extra.RechargeTimer);
		}
		const int newValue = this->GetEffectiveChargeCount(data, *runtime);
		if (oldValue != newValue)
		{
			this->ReportUiChange(skillId,
				newValue > oldValue ? SkillUiChangeKind::ChargeGain
					: SkillUiChangeKind::ChargeSpend,
				oldValue, newValue, "set-charges");
		}
	}
	this->RefreshLimboTimerWatcher();
}

const std::vector<std::string>& SkillStatus::GetGrantedCommandSets() const
{
	return this->GrantedCommandSets;
}

SkillRuntime* SkillStatus::GetRuntime(uint64_t skillId)
{
	auto it = this->Runtimes.find(skillId);
	return it == this->Runtimes.end() ? nullptr : &it->second;
}

const std::map<uint64_t, SkillRuntime>& SkillStatus::GetRuntimes() const
{
	return this->Runtimes;
}

bool SkillStatus::CheckRequirements(const std::vector<std::string>& requireAE, const std::vector<std::string>& requireMark, SkillRequireMode mode)
{
	if (requireAE.empty() && requireMark.empty())
	{
		return true;
	}
	if (!this->pTechno)
	{
		return false;
	}

	if (mode == SkillRequireMode::Any)
	{
		std::vector<std::string> names{};
		std::vector<std::string> marks{};
		SkillPhobosAE::GetAENames(this->pTechno, names);
		SkillPhobosAE::GetMarks(this->pTechno, marks);
		return HasAny(requireAE, names) || HasAny(requireMark, marks);
	}

	if (!requireAE.empty())
	{
		std::vector<std::string> names{};
		SkillPhobosAE::GetAENames(this->pTechno, names);
		if (!AllPresent(requireAE, names))
		{
			return false;
		}
	}

	if (!requireMark.empty())
	{
		std::vector<std::string> marks{};
		SkillPhobosAE::GetMarks(this->pTechno, marks);
		if (!AllPresent(requireMark, marks))
		{
			return false;
		}
	}

	return true;
}

bool SkillStatus::CheckPreconditions(const SkillTypeData* data)
{
	if (!data)
	{
		return false;
	}

	return this->CheckRequirements(data->RequireAE, data->RequireMark, data->RequireMode);
}

bool SkillStatus::CheckPrerequisites(
	const std::vector<std::vector<std::string>>& lists,
	const std::vector<std::string>& overrides,
	const std::vector<std::string>& negatives)
{
	if (!this->pTechno || !this->pTechno->Owner)
	{
		return false;
	}
	HouseClass* house = this->pTechno->Owner;
	if (lists.empty() && overrides.empty() && negatives.empty())
	{
		return true;
	}
	RulesClass* rules = RulesClass::Instance;
	if (!rules)
	{
		return false;
	}
	auto ownsSpecific = [&](BuildingTypeClass* type) -> bool
	{
		if (!type || !house)
		{
			return false;
		}
		if (type->PowersUpBuilding[0])
		{
			BuildingTypeClass* core = BuildingTypeClass::Find(type->PowersUpBuilding);
			if (!core || house->CountOwnedNow(core) <= 0)
			{
				return false;
			}
			for (BuildingClass* building : house->Buildings)
			{
				if (!building || building->Type != core)
				{
					continue;
				}
				for (BuildingTypeClass* upgrade : building->Upgrades)
				{
					if (upgrade == type)
					{
						return true;
					}
				}
			}
			return false;
		}
		return house->CountOwnedNow(type) > 0;
	};
	auto ownsGeneric = [&](int generic) -> bool
	{
		const TypeList<int>* types = nullptr;
		switch (generic)
		{
		case -1: types = &rules->PrerequisitePower; break;
		case -2: types = &rules->PrerequisiteFactory; break;
		case -3: types = &rules->PrerequisiteBarracks; break;
		case -4: types = &rules->PrerequisiteRadar; break;
		case -5: types = &rules->PrerequisiteTech; break;
		case -6: types = &rules->PrerequisiteProc; break;
		default: return false;
		}
		if (types)
		{
			for (int index : *types)
			{
				if (index >= 0 && index < BuildingTypeClass::Array.Count
					&& ownsSpecific(BuildingTypeClass::Array.Items[index]))
				{
					return true;
				}
			}
		}
		if (generic == -6 && rules->PrerequisiteProcAlternate
			&& house->CountOwnedNow(rules->PrerequisiteProcAlternate) > 0)
		{
			return true;
		}
		return false;
	};
	auto ownsName = [&](const std::string& name) -> bool
	{
		const std::string key = uppercase(name);
		if (BuildingTypeClass* type = BuildingTypeClass::Find(key.c_str()))
		{
			return ownsSpecific(type);
		}
		static const std::map<std::string, int> generics{
			{"POWER", -1}, {"FACTORY", -2}, {"BARRACKS", -3},
			{"RADAR", -4}, {"TECH", -5}, {"PROC", -6}};
		auto it = generics.find(key);
		return it != generics.end() && ownsGeneric(it->second);
	};
	auto ownsAny = [&](const std::vector<std::string>& items) -> bool
	{
		for (const std::string& item : items)
		{
			if (ownsName(item))
			{
				return true;
			}
		}
		return false;
	};

	// Same order as Ares: Negative forbids first, Override bypasses the lists.
	if (ownsAny(negatives))
	{
		return false;
	}
	if (ownsAny(overrides))
	{
		return true;
	}
	if (lists.empty())
	{
		return true;
	}
	for (const auto& list : lists)
	{
		bool all = true;
		for (const std::string& item : list)
		{
			if (!ownsName(item))
			{
				all = false;
				break;
			}
		}
		if (all)
		{
			return true;
		}
	}
	return false;
}

bool SkillStatus::CheckSkillPrerequisites(const SkillTypeData* data)
{
	if (!data)
	{
		return false;
	}
	if (!data->HasPrerequisites)
	{
		return true;
	}
	if (!this->pTechno || !this->pTechno->Owner)
	{
		return false;
	}
	HouseClass* house = this->pTechno->Owner;
	RulesClass* rules = RulesClass::Instance;
	if (!rules)
	{
		return false;
	}

	auto ownsSpecific = [&](BuildingTypeClass* type, BuildingTypeClass* coreHint) -> bool
	{
		if (!type)
		{
			return false;
		}
		if (type->PowersUpBuilding[0])
		{
			BuildingTypeClass* core = coreHint
				? coreHint : BuildingTypeClass::Find(type->PowersUpBuilding);
			if (!core || house->CountOwnedNow(core) <= 0)
			{
				return false;
			}
			for (BuildingClass* building : house->Buildings)
			{
				if (!building || building->Type != core)
				{
					continue;
				}
				for (BuildingTypeClass* upgrade : building->Upgrades)
				{
					if (upgrade == type)
					{
						return true;
					}
				}
			}
			return false;
		}
		return house->CountOwnedNow(type) > 0;
	};

	auto ownsGeneric = [&](int generic) -> bool
	{
		const TypeList<int>* types = nullptr;
		switch (generic)
		{
		case -1: types = &rules->PrerequisitePower; break;
		case -2: types = &rules->PrerequisiteFactory; break;
		case -3: types = &rules->PrerequisiteBarracks; break;
		case -4: types = &rules->PrerequisiteRadar; break;
		case -5: types = &rules->PrerequisiteTech; break;
		case -6: types = &rules->PrerequisiteProc; break;
		default: return false;
		}
		if (types)
		{
			for (int index : *types)
			{
				if (index >= 0 && index < BuildingTypeClass::Array.Count
					&& ownsSpecific(BuildingTypeClass::Array.Items[index], nullptr))
				{
					return true;
				}
			}
		}
		if (generic == -6 && rules->PrerequisiteProcAlternate
			&& house->CountOwnedNow(rules->PrerequisiteProcAlternate) > 0)
		{
			return true;
		}
		return false;
	};

	auto ownsParsed = [&](const SkillPrerequisiteItem& item) -> bool
	{
		if (!item.Resolved)
		{
			item.Resolved = true;
			item.Type = BuildingTypeClass::Find(item.UpperName.c_str());
			if (item.Type && item.Type->PowersUpBuilding[0])
			{
				item.CoreType = BuildingTypeClass::Find(item.Type->PowersUpBuilding);
			}
		}
		if (item.Type)
		{
			return ownsSpecific(item.Type, item.CoreType);
		}
		return item.Generic < 0 && ownsGeneric(item.Generic);
	};

	auto ownsAny = [&](const std::vector<SkillPrerequisiteItem>& items) -> bool
	{
		for (const SkillPrerequisiteItem& item : items)
		{
			if (ownsParsed(item))
			{
				return true;
			}
		}
		return false;
	};

	if (ownsAny(data->ParsedPrerequisiteNegatives))
	{
		return false;
	}
	if (ownsAny(data->ParsedPrerequisiteOverrides))
	{
		return true;
	}
	if (data->ParsedPrerequisiteLists.empty())
	{
		return true;
	}
	for (const auto& list : data->ParsedPrerequisiteLists)
	{
		if (list.empty())
		{
			return true;
		}
		bool all = true;
		for (const SkillPrerequisiteItem& item : list)
		{
			if (!ownsParsed(item))
			{
				all = false;
				break;
			}
		}
		if (all)
		{
			return true;
		}
	}
	return false;
}

int ResolveSkillMoneyCost(const SkillTypeData* data, HouseClass* owner)
{
	if (!data)
	{
		return 0;
	}
	if (!data->CostDynamic)
	{
		return data->CostMoney;
	}

	if (!data->DynamicCostTypeResolved)
	{
		data->DynamicCostTypeResolved = true;
		const SkillTypeData* output = data;
		std::string typeName = ResolveProductionBuildingType(output);
		if (typeName.empty() && !data->NextSkill.empty())
		{
			if (const SkillTypeData* next = SkillTypeRegistry::Get(data->GetNextSkillId()))
			{
				output = next;
				typeName = ResolveProductionBuildingType(output);
			}
		}
		data->CachedDynamicCostType = typeName.empty()
			? nullptr : TechnoTypeClass::Find(typeName.c_str());
	}

	TechnoTypeClass* type = data->CachedDynamicCostType;
	if (!type)
	{
		return data->CostMoney;
	}

	int cost = std::max(0, type->GetCost());
	if (owner)
	{
		switch (type->WhatAmI())
		{
		case AbstractType::Infantry:
			cost = static_cast<int>(std::lround(cost * owner->CostInfantryMult));
			break;
		case AbstractType::Unit:
			cost = static_cast<int>(std::lround(cost * owner->CostUnitsMult));
			break;
		case AbstractType::Aircraft:
			cost = static_cast<int>(std::lround(cost * owner->CostAircraftMult));
			break;
		case AbstractType::Building:
			cost = static_cast<int>(std::lround(cost * owner->CostBuildingsMult));
			break;
		default:
			break;
		}
	}
	return std::max(0, cost);
}

int SkillStatus::ResolveMoneyCost(const SkillTypeData* data)
{
	return ResolveSkillMoneyCost(data, this->pTechno ? this->pTechno->Owner : nullptr);
}

bool SkillStatus::CanPay(const SkillTypeData* data, bool includeMoney, int availableMoney)
{
	if (!data || !this->pTechno)
	{
		return false;
	}

	const int moneyCost = this->ResolveMoneyCost(data);
	if (includeMoney && moneyCost > 0)
	{
		if (availableMoney >= 0)
		{
			if (availableMoney < moneyCost)
			{
				return false;
			}
		}
		else
		{
			HouseClass* owner = this->pTechno->Owner;
			if (!owner || !owner->CanTransactMoney(-moneyCost))
			{
				return false;
			}
		}
	}

	if (data->CostHealth > 0 && this->pTechno->Health <= data->CostHealth)
	{
		return false;
	}

	if (data->CostAmmo > 0)
	{
		TechnoTypeClass* type = this->pTechno->GetTechnoType();
		if (!type || type->Ammo <= 0)
		{
			return false;
		}

		const int currentAmmo = this->pTechno->Ammo < 0
			? (type->InitialAmmo == -1 ? type->Ammo : std::clamp(type->InitialAmmo, 0, type->Ammo))
			: this->pTechno->Ammo;
		if (currentAmmo < data->CostAmmo)
		{
			return false;
		}
	}

	return true;
}

bool SkillStatus::ConsumeCharge(const SkillTypeData* data, const char* source)
{
	if (!data || data->MaxCharges <= 0)
	{
		return false;
	}
	SkillRuntime* runtime = this->GetRuntime(data->Id);
	if (!runtime)
	{
		return false;
	}
	int* targetCharges = nullptr;
	int* targetRecharge = nullptr;
	if (runtime->ChargeCount > 0)
	{
		targetCharges = &runtime->ChargeCount;
		targetRecharge = &runtime->RechargeTimer;
	}
	else
	{
		for (SkillRuntimeChannel& extra : runtime->ExtraChannels)
		{
			if (extra.ChargeCount > 0)
			{
				targetCharges = &extra.ChargeCount;
				targetRecharge = &extra.RechargeTimer;
				break;
			}
		}
	}
	if (!targetCharges || !targetRecharge)
	{
		return false;
	}
	const int oldTotal = this->GetEffectiveChargeCount(data, *runtime);
	--(*targetCharges);
	if (*targetCharges >= data->MaxCharges)
	{
		*targetRecharge = 0;
	}
	else if (*targetRecharge <= 0)
	{
		*targetRecharge = data->ChargeTime;
	}
	this->ReportUiChange(data->Id, SkillUiChangeKind::ChargeSpend,
		oldTotal, this->GetEffectiveChargeCount(data, *runtime),
		source ? source : "consume-charge");
	return true;
}

bool SkillStatus::Pay(const SkillTypeData* data, bool includeMoney, bool allowNegativeGrants)
{
	if (!data || !this->pTechno)
	{
		return false;
	}

	SkillRuntime* runtime = this->GetRuntime(data->Id);
	if (!runtime)
	{
		return false;
	}

	if (!this->CanPay(data, includeMoney))
	{
		return false;
	}

	const bool isProd = IsProductionSkill(data);
	int chosenChannel = 0;
	if (!isProd)
	{
		if (this->Ctx.Channel >= 0
			&& this->Ctx.Channel < runtime->InstanceCount())
		{
			const int cIdx = this->Ctx.Channel;
			if (!ChannelReady(data, runtime->Ch(cIdx)))
			{
				return false;
			}
			chosenChannel = cIdx;
		}
		else
		{
			chosenChannel = this->FindReadyChannelIndex(data, *runtime);
			if (chosenChannel < 0)
			{
				return false;
			}
		}
	}
	else if (data->MaxCharges > 0 && this->GetEffectiveChargeCount(data, *runtime) <= 0)
	{
		return false;
	}

	const int moneyCost = this->ResolveMoneyCost(data);
	if (includeMoney && (moneyCost > 0 || (allowNegativeGrants && moneyCost < 0)))
	{
		HouseClass* owner = this->pTechno->Owner;
		if (!owner)
		{
			return false;
		}
		if (moneyCost > 0 && !owner->CanTransactMoney(-moneyCost))
		{
			return false;
		}
		owner->TransactMoney(-moneyCost);
		if (moneyCost < 0)
		{
			this->ReportUiChange(data->Id, SkillUiChangeKind::CostGrant,
				0, -moneyCost, "cost-grant-money");
		}
	}

	if (data->CostHealth > 0 || (allowNegativeGrants && data->CostHealth < 0))
	{
		const int oldHealth = this->pTechno->Health;
		int newHealth = oldHealth - data->CostHealth;
		TechnoTypeClass* type = this->pTechno->GetTechnoType();
		if (data->CostHealth < 0 && type && newHealth > type->Strength)
		{
			newHealth = type->Strength;
		}
		if (newHealth < 0)
		{
			newHealth = 0;
		}
		this->pTechno->Health = newHealth;
		if (oldHealth != newHealth)
		{
			SkillStatus::OnHealthChanged(this->pTechno, oldHealth, newHealth);
		}
		if (data->CostHealth < 0)
		{
			this->ReportUiChange(data->Id, SkillUiChangeKind::CostGrant,
				0, -data->CostHealth, "cost-grant-health");
		}
	}

	if (data->CostAmmo > 0)
	{
		InitTechnoAmmoAndReload(this->pTechno);
		SetTechnoAmmo(this->pTechno, this->pTechno->Ammo - data->CostAmmo);
	}

	SkillRuntimeChannel& chosen = runtime->Ch(chosenChannel);
	int* chCooldownPtr = &chosen.Cooldown;
	int* chChargesPtr = &chosen.ChargeCount;
	int* chRechargePtr = &chosen.RechargeTimer;

	this->Ctx.Slot = GetChannelSlotHint(*runtime, chosenChannel, this->pTechno);
	if (this->Pending.Active && this->Pending.SkillId == data->Id)
	{
		this->Pending.Ctx.Slot = this->Ctx.Slot;
	}

	if (data->MaxCharges > 0 && !isProd)
	{
		if (*chChargesPtr <= 0)
		{
			return false;
		}
		const int oldTotal = this->GetEffectiveChargeCount(data, *runtime);
		--(*chChargesPtr);
		if (*chChargesPtr >= data->MaxCharges)
		{
			*chRechargePtr = 0;
		}
		else if (*chRechargePtr <= 0)
		{
			*chRechargePtr = data->ChargeTime;
		}
		this->ReportUiChange(data->Id, SkillUiChangeKind::ChargeSpend,
			oldTotal, this->GetEffectiveChargeCount(data, *runtime), "pay-charge");
	}

	const int oldEffectiveCharges = this->GetEffectiveChargeCount(data, *runtime);
	*chCooldownPtr = std::max(0, data->Cooldown);
	if (*chCooldownPtr > 0)
	{
		if (!runtime->ExtraChannels.empty() && data->MaxCharges <= 0 && !isProd)
		{
			this->ReportUiChange(data->Id, SkillUiChangeKind::ChargeSpend,
				oldEffectiveCharges, this->GetEffectiveChargeCount(data, *runtime),
				"pay-instance-cooldown");
		}
		else
		{
			this->ReportUiChange(data->Id, SkillUiChangeKind::CooldownStart,
				0, *chCooldownPtr, "pay-cooldown");
		}
	}
	if (data->CostHealth != 0 || data->CostAmmo > 0
		|| this->ResolveMoneyCost(data) != 0)
	{
		this->ReportUiChange(data->Id, SkillUiChangeKind::CostChange,
			0, 0, "pay-cost");
	}
	return true;
}

SkillAvailability SkillStatus::EvaluateAvailabilityRaw(const SkillTypeData* data)
{
	if (!data || !this->pTechno || !this->pTechno->Owner)
	{
		return data ? data->DefaultAvailability : SkillAvailability::Available;
	}
	if (data->HasPrerequisites && !this->CheckSkillPrerequisites(data))
	{
		return SkillAvailability::Hide;
	}
	if (!data->HasAvailabilityConditions)
	{
		return data->DefaultAvailability;
	}

	HouseClass* house = this->pTechno->Owner;
	std::vector<std::string> names{};
	std::vector<std::string> marks{};
	if (data->UsesAttachEffectAvailability || data->UsesMarkAvailability)
	{
		if (data->UsesAttachEffectAvailability)
		{
			SkillPhobosAE::GetAENames(this->pTechno, names);
		}
		if (data->UsesMarkAvailability)
		{
			SkillPhobosAE::GetMarks(this->pTechno, marks);
		}
	}

	const int rank = static_cast<int>(this->pTechno->Veterancy.GetRemainingLevel());
	HouseTech* houseTech = data->UsesTechAvailability ? HouseTech::Get(house) : nullptr;
	auto techStack = [&](const std::string& name) -> int
	{
		return houseTech ? houseTech->GetTechStack(name) : 0;
	};

	auto countOwned = [&](TechnoTypeClass* type) -> int
	{
		if (!type)
		{
			return 0;
		}
		switch (type->WhatAmI())
		{
		case AbstractType::BuildingType:
			return house->CountOwnedAndPresent(static_cast<BuildingTypeClass*>(type));
		case AbstractType::UnitType:
			return house->CountOwnedAndPresent(static_cast<UnitTypeClass*>(type));
		case AbstractType::InfantryType:
			return house->CountOwnedAndPresent(static_cast<InfantryTypeClass*>(type));
		case AbstractType::AircraftType:
			return house->CountOwnedAndPresent(static_cast<AircraftTypeClass*>(type));
		default:
			return 0;
		}
	};
	auto prereq = [&](const std::vector<TechnoTypeClass*>& types, bool wantPresent) -> bool
	{
		for (TechnoTypeClass* type : types)
		{
			int count = 0;
			if (type)
			{
				switch (type->WhatAmI())
				{
				case AbstractType::BuildingType:
					count = house->CountOwnedNow(static_cast<BuildingTypeClass*>(type));
					break;
				case AbstractType::UnitType:
					count = house->CountOwnedNow(static_cast<UnitTypeClass*>(type));
					break;
				case AbstractType::InfantryType:
					count = house->CountOwnedNow(static_cast<InfantryTypeClass*>(type));
					break;
				case AbstractType::AircraftType:
					count = house->CountOwnedNow(static_cast<AircraftTypeClass*>(type));
					break;
				default:
					break;
				}
			}
			const bool owned = count > 0;
			if (wantPresent != owned)
			{
				return false;
			}
		}
		return true;
	};

	auto matches = [&](const SkillAvailabilityConditions& cond) -> bool
	{
		if (cond.Empty())
		{
			return false;
		}
		if (cond.UsesInventory())
		{
			cond.EnsureTypesResolved();
		}
		bool result = false;
		if (!cond.WithTechs.empty())
		{
			bool all = true;
			for (size_t i = 0; i < cond.WithTechs.size(); ++i)
			{
				const int threshold = i < cond.WithTechStacks.size()
					? std::max(1, cond.WithTechStacks[i]) : 1;
				all = all && techStack(cond.WithTechs[i]) >= threshold;
			}
			result = result || all;
		}
		if (!cond.WithoutTechs.empty())
		{
			bool none = true;
			for (size_t i = 0; i < cond.WithoutTechs.size(); ++i)
			{
				const int threshold = i < cond.WithoutTechStacks.size()
					? std::max(1, cond.WithoutTechStacks[i]) : 1;
				none = none && techStack(cond.WithoutTechs[i]) < threshold;
			}
			result = result || none;
		}
		if (!cond.WithPrerequisites.empty()) result = result || prereq(cond.ResolvedWithPrerequisites, true);
		if (!cond.WithoutPrerequisites.empty()) result = result || prereq(cond.ResolvedWithoutPrerequisites, false);
				if (!cond.WithOwnedTypeCounts.empty())
		{
			bool all = true;
			for (const SkillOwnedTypeCount& req : cond.WithOwnedTypeCounts)
			{
				all = all && countOwned(req.Resolved) >= req.Minimum;
			}
			result = result || all;
		}
		if (!cond.WithoutOwnedTypeCounts.empty())
		{
			bool all = true;
			for (const SkillOwnedTypeCount& req : cond.WithoutOwnedTypeCounts)
			{
				all = all && countOwned(req.Resolved) < req.Minimum;
			}
			result = result || all;
		}
		if (!cond.WithAttachEffects.empty()) result = result || AllPresent(cond.WithAttachEffects, names);
		if (!cond.WithoutAttachEffects.empty()) result = result || NonePresent(cond.WithoutAttachEffects, names);
		if (!cond.WithMarks.empty()) result = result || AllPresent(cond.WithMarks, marks);
		if (!cond.WithoutMarks.empty()) result = result || NonePresent(cond.WithoutMarks, marks);
		if (cond.BelowVeteran && rank >= 0 && rank < static_cast<int>(Rank::Veteran)) result = true;
		if (cond.BelowElite && rank >= 0 && rank < static_cast<int>(Rank::Elite)) result = true;
		return result;
	};

	const bool hideMatch = matches(data->HideConditions);
	const bool disableMatch = matches(data->DisableConditions);
	const bool enableMatch = matches(data->EnableConditions);
	if (hideMatch)
	{
		return SkillAvailability::Hide;
	}
	if (disableMatch)
	{
		return SkillAvailability::Disable;
	}
	if (enableMatch)
	{
		return SkillAvailability::Available;
	}
	return data->DefaultAvailability;
}

SkillAvailability SkillStatus::EvaluateAvailability(const SkillTypeData* data)
{
	return this->EvaluateAvailabilityRaw(data);
}

bool SkillStatus::CanCastByDesignators(uint64_t skillId, const CellStruct& cell, bool force)
{
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || !this->pTechno || !this->pTechno->Owner)
	{
		return false;
	}

	const bool needDesignator = data->HasDesignatorRange && data->DesignatorRange >= 0;
	const bool needInhibitor = data->HasInhibitorRange && data->InhibitorRange >= 0;
	const bool needAdjacent = data->HasAdjacentRange && data->AdjacentRange >= 0;
	if (!needDesignator && !needInhibitor && !needAdjacent)
	{
		return true;
	}

	const unsigned int designatorRange = needDesignator
		? static_cast<unsigned int>(data->DesignatorRange) : 0u;
	const unsigned int inhibitorRange = needInhibitor
		? static_cast<unsigned int>(data->InhibitorRange) : 0u;
	const int frame = static_cast<int>(Unsorted::CurrentFrame);
	if (this->LastDesignatorSkill == skillId
		&& this->LastDesignatorCell == cell
		&& ((!force && frame - this->LastDesignatorFrame < 15)
			|| this->LastDesignatorFrame == frame))
	{
		return this->LastDesignatorAllowed;
	}

	auto matchesType = [](const std::vector<std::string>& types, TechnoClass* unit)
	{
		if (!unit)
		{
			return false;
		}
		TechnoTypeClass* unitType = unit->GetTechnoType();
		if (!unitType)
		{
			return false;
		}
		const char* id = unitType->ID;
		for (const std::string& type : types)
		{
			if (std::strcmp(id, type.c_str()) == 0)
			{
				return true;
			}
		}
		return false;
	};

	auto validBase = [](TechnoClass* unit)
	{
		return unit && unit->IsAlive && unit->Health > 0
			&& !unit->InLimbo && !unit->Deactivated;
	};

	auto houseMatches = [&](TechnoClass* unit,
		const std::vector<SkillHouseFilter>& filters)
	{
		if (!unit || !unit->Owner)
		{
			return false;
		}
		HouseClass* owner = this->pTechno->Owner;
		HouseClass* target = unit->Owner;
		for (SkillHouseFilter filter : filters)
		{
			switch (filter)
			{
			case SkillHouseFilter::Owner:
				if (target == owner) return true;
				break;
			case SkillHouseFilter::Allies:
				if (owner->IsAlliedWith(target)) return true;
				break;
			case SkillHouseFilter::Team:
				if (target != owner && owner->IsAlliedWith(target)) return true;
				break;
			case SkillHouseFilter::Enemy:
				if (!owner->IsAlliedWith(target) && !target->IsNeutral()) return true;
				break;
			case SkillHouseFilter::Neutral:
				if (target->IsNeutral()) return true;
				break;
			}
		}
		return false;
	};

	auto cellHas = [&](int range, bool inhibitor)
	{
		for (CellSpreadEnumerator it(static_cast<size_t>(range)); it; ++it)
		{
			const CellStruct search = cell + *it;
			CellClass* pCell = MapClass::Instance.TryGetCellAt(search);
			if (!pCell)
			{
				continue;
			}
			for (NextObject object(pCell->GetContent()); object; ++object)
			{
				TechnoClass* unit = abstract_cast<TechnoClass*>(*object);
				if (!validBase(unit))
				{
					continue;
				}
				if (!inhibitor)
				{
					if (!houseMatches(unit, data->DesignatorHouses))
					{
						continue;
					}
					if (!data->AnyDesignator && !matchesType(data->Designators, unit))
					{
						continue;
					}
					return true;
				}
				if (!houseMatches(unit, data->InhibitorHouses))
				{
					continue;
				}
				if (BuildingClass* building = abstract_cast<BuildingClass*>(unit))
				{
					if (!building->IsPowerOnline())
					{
						continue;
					}
				}
				if (!data->AnyInhibitor && !matchesType(data->Inhibitors, unit))
				{
					continue;
				}
				return true;
			}
		}
		return false;
	};

	auto hasBaseNormal = [&]()
	{
		if (!this->pTechno || !this->pTechno->Owner)
		{
			return false;
		}
		const int range = data->AdjacentRange;
		const int minX = cell.X - range;
		const int maxX = cell.X + range;
		const int minY = cell.Y - range;
		const int maxY = cell.Y + range;
		for (int i = 0; i < this->pTechno->Owner->Buildings.Count; ++i)
		{
			BuildingClass* bld = this->pTechno->Owner->Buildings.Items[i];
			if (!bld || !validBase(bld) || !bld->Type || !bld->Type->BaseNormal)
			{
				continue;
			}
			const CellStruct anchor = bld->GetMapCoords();
			if (const CellStruct* fd = bld->Type->FoundationData)
			{
				for (const CellStruct* p = fd; p->X != 0x7FFF || p->Y != 0x7FFF; ++p)
				{
					const int fx = anchor.X + p->X;
					const int fy = anchor.Y + p->Y;
					if (fx >= minX && fx <= maxX && fy >= minY && fy <= maxY)
					{
						return true;
					}
				}
			}
			else if (anchor.X >= minX && anchor.X <= maxX && anchor.Y >= minY && anchor.Y <= maxY)
			{
				return true;
			}
		}
		return false;
	};

	bool allowed = true;
	if (needDesignator)
	{
		if (!data->AnyDesignator && data->Designators.empty())
		{
			allowed = false;
		}
		else
		{
			allowed = cellHas(static_cast<int>(designatorRange), false);
		}
	}
	if (allowed && needInhibitor)
	{
		if (!data->AnyInhibitor && data->Inhibitors.empty())
		{
			allowed = false;
		}
		else
		{
			allowed = !cellHas(static_cast<int>(inhibitorRange), true);
		}
	}
	if (allowed && needAdjacent)
	{
		allowed = hasBaseNormal();
	}

	this->LastDesignatorSkill = skillId;
	this->LastDesignatorCell = cell;
	this->LastDesignatorFrame = frame;
	this->LastDesignatorAllowed = allowed;
	return allowed;
}

bool SkillStatus::PollDesignators(uint64_t skillId, const CellStruct& cell)
{
	return this->CanCastByDesignators(skillId, cell, false);
}

bool SkillStatus::CanCast(uint64_t skillId)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return false;
	}
	return this->CanCast(skillId, this->EvaluateAvailabilityRaw(data));
}

bool SkillStatus::CanCast(uint64_t skillId, SkillAvailability availability)
{
	if (!this->pTechno || !this->pTechno->IsAlive || this->pTechno->InLimbo)
	{
		return false;
	}

	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return false;
	}

	if (IsProductionSkill(data) && this->GetProductionReadyCount(skillId) > 0)
	{
		return true;
	}
	if (availability != SkillAvailability::Available)
	{
		return false;
	}

	if (IsProductionSkill(data))
	{
		return this->CheckPreconditions(data) && this->CanPay(data);
	}

	auto it = this->Runtimes.find(skillId);
	if (it == this->Runtimes.end())
	{
		return false;
	}

	const SkillRuntime& runtime = it->second;
	if (!IsProductionSkill(data) && this->FindReadyChannelIndex(data, runtime) < 0)
	{
		return false;
	}
	return this->CheckPreconditions(data) && this->CanPay(data);
}

void SkillStatus::EvaluateUiVisibilityAndCast(const SkillTypeData* data,
	const SkillRuntime& runtime, bool& outVisible, bool& outCanCast)
{
	outVisible = false;
	outCanCast = false;
	if (!data || !this->pTechno || !this->pTechno->IsAlive || this->pTechno->InLimbo)
	{
		return;
	}
	const SkillAvailability availability = this->EvaluateAvailabilityRaw(data);
	if (availability == SkillAvailability::Hide)
	{
		return;
	}
	const bool preconditionsOk = this->CheckPreconditions(data);
	if (!preconditionsOk && data->OnFail == SkillOnFail::Hide)
	{
		return;
	}
	outVisible = true;
	const bool isProduction = IsProductionSkill(data);
	if (isProduction && this->GetProductionReadyCount(data->Id) > 0)
	{
		outCanCast = true;
		return;
	}
	if (!preconditionsOk || availability != SkillAvailability::Available)
	{
		return;
	}
	if (!isProduction && this->FindReadyChannelIndex(data, runtime) < 0)
	{
		return;
	}
	outCanCast = this->CanPay(data);
}

bool SkillStatus::IsVisible(uint64_t skillId)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data || this->Runtimes.find(skillId) == this->Runtimes.end())
	{
		return false;
	}
	if (!this->CheckPreconditions(data) && data->OnFail == SkillOnFail::Hide)
	{
		return false;
	}
	return true;
}

bool SkillStatus::IsDisabled(uint64_t skillId)
{
	SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return true;
	}
	if (!this->CheckPreconditions(data) && data->OnFail == SkillOnFail::Disable)
	{
		return true;
	}
	return !this->CanCast(skillId);
}

namespace SkillApi
{
	void OnLateLogicUpdate()
	{
		SkillStatus::OnLateLogicUpdate();
	}

	void OnHealthChanged(TechnoClass* unit, int oldValue, int newValue)
	{
		SkillStatus::OnHealthChanged(unit, oldValue, newValue);
	}

	void OnAmmoChanged(TechnoClass* unit, int oldValue, int newValue)
	{
		SkillStatus::OnAmmoChanged(unit, oldValue, newValue);
	}

	void OnMoneyChanged(HouseClass* house, int oldValue, int newValue)
	{
		SkillStatus::OnMoneyChanged(house, oldValue, newValue);
	}

	void SyncContainerMembers(TechnoClass* container)
	{
		SkillStatus::SyncContainerMembers(container);
	}

	void OnMemberVeterancyChanged(TechnoClass* member)
	{
		SkillStatus::OnMemberVeterancyChanged(member);
	}

	int TryGetSHPBodyFrame(TechnoClass* unit)
	{
		return SkillStatus::TryGetSHPBodyFrame(unit);
	}

	int TryGetInfantryActionFrame(InfantryClass* infantry)
	{
		return SkillStatus::TryGetInfantryActionFrame(infantry);
	}
}
