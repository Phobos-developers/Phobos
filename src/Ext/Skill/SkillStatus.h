#pragma once

#include <map>
#include <deque>
#include <queue>

#include <TargetClass.h>

#include <Ext/Skill/SkillAdapter.h>
#include <Ext/Skill/SkillRuntime.h>
#include <Ext/Skill/SkillTypeData.h>
#include <Ext/Skill/SkillUiBus.h>

namespace SkillPerf
{
	extern uint64_t UIRenderTicks;
	extern uint64_t SelectionScanUnits;
	extern uint64_t StatusUpdateCalls;
	extern uint64_t StatusUpdateTicks;
	extern uint64_t PanelBuilds;

	extern uint64_t StatusUpdateUs;
	extern uint64_t UIUpdateUs;
	extern uint64_t DrawUs;
}

struct SkillUiChangeReport
{
	TechnoClass* Unit = nullptr;
	uint64_t SkillId = 0;
	SkillUiChangeKind Kind = SkillUiChangeKind::CooldownChange;
	int OldValue = 0;
	int NewValue = 0;
	int OldExpire = 0;
	int NewExpire = 0;
	bool Structural = false;
	std::string Source{};
};

namespace SkillUiReport
{
	extern uint64_t Emitted;
	extern uint64_t Unique;

	void Emit(TechnoClass* unit, uint64_t skillId, SkillUiChangeKind kind,
		int oldValue, int newValue, int oldExpire, int newExpire,
		bool structural, const char* source);
	void LogStats();
}
class AttachEffect;
class BuildingClass;
class BuildingTypeClass;

/// <summary>
/// 每个 Techno 身上的技能运行时组件。技能归属由 TechnoType 的 Skills= 决定。
/// </summary>
struct SkillStageRuntime
{
	int Timer = 0;
	std::vector<int> WeaponTimers{};
	std::vector<int> AttachTimers{};
	std::vector<int> RemoveTimers{};
	std::vector<int> SpawnTimers{};

	template <typename T>
	bool Serialize(T& stream)
	{
		return stream
			.Process(this->Timer)
			.Process(this->WeaponTimers)
			.Process(this->AttachTimers)
			.Process(this->RemoveTimers)
			.Process(this->SpawnTimers)
			.Success();
	}

	bool Load(ExStreamReader& stream, bool registerForChange)
	{
		return this->Serialize(stream);
	}

	bool Save(ExStreamWriter& stream) const
	{
		return const_cast<SkillStageRuntime*>(this)->Serialize(stream);
	}
};

struct SkillChannelingFilter
{
	std::vector<std::string> AffectTypes{};
	std::vector<std::string> NotAffectTypes{};
	std::vector<std::string> AffectMarks{};
	std::vector<std::string> NotAffectMarks{};
	bool KillAll = false;
};

enum class SkillEffectStackOperation : uint8_t
{
	Grant,
	Remove
};

struct SkillEffectStackEntry
{
	std::string OwnerInstanceId{};
	uint64_t Sequence = 0;
	uint64_t SkillId = 0;
	SkillEffectStackOperation Operation = SkillEffectStackOperation::Grant;

	template <typename T>
	bool Serialize(T& stream)
	{
		return stream
			.Process(this->OwnerInstanceId)
			.Process(this->Sequence)
			.Process(this->SkillId)
			.Process(this->Operation)
			.Success();
	}

	bool Load(ExStreamReader& stream, bool /*registerForChange*/ = false)
	{
		return this->Serialize(stream);
	}

	bool Save(ExStreamWriter& stream) const
	{
		return const_cast<SkillEffectStackEntry*>(this)->Serialize(stream);
	}
};

struct CommandSetEffectStackEntry
{
	std::string OwnerInstanceId{};
	uint64_t Sequence = 0;
	std::string CommandSet{};

	template <typename T>
	bool Serialize(T& stream)
	{
		return stream
			.Process(this->OwnerInstanceId)
			.Process(this->Sequence)
			.Process(this->CommandSet)
			.Success();
	}

	bool Load(ExStreamReader& stream, bool /*registerForChange*/ = false)
	{
		return this->Serialize(stream);
	}

	bool Save(ExStreamWriter& stream) const
	{
		return const_cast<CommandSetEffectStackEntry*>(this)->Serialize(stream);
	}
};

class HouseClass;
int ResolveSkillMoneyCost(const SkillTypeData* data, HouseClass* owner);

class SkillStatus
{
public:
	SkillStatus() = default;
	~SkillStatus() = default;

	TechnoClass* pTechno = nullptr;
	void BindOwner(TechnoClass* owner) noexcept { this->pTechno = owner; }

	void Awake();
	void OnUpdate();
	void Destroy();
	void Clean();
	void OnPut(CoordStruct* pCoords, DirType faceDir);
	void OnRemove();
	void RebindAfterLoad();

	static void PlayFailFeedback(const SkillTypeData* data);
	static SkillStatus* From(const TechnoClass* unit);
	static int TryGetSHPBodyFrame(TechnoClass* unit);
	static int TryGetInfantryActionFrame(InfantryClass* infantry);
	bool HasSkill(uint64_t skillId) const;
	bool HasAnySkill() const;
	bool IsUiRelevantUnit() const;
	void RefreshComponentActivity();
	void ReportUiChange(uint64_t skillId, SkillUiChangeKind kind, int oldValue, int newValue, const char* source, bool structural = false);
	void CheckCostReports(int availableMoney = -1);
	void UpdateCostWatchers();
	static void OnHealthChanged(TechnoClass* unit, int oldValue, int newValue);
	static void OnAmmoChanged(TechnoClass* unit, int oldValue, int newValue);
	static void OnMoneyChanged(HouseClass* house, int oldValue, int newValue);
	static void OnObjectRemoved(TechnoClass* unit);
	static void ClearReportCaches();
	static void OnLateLogicUpdate();
	SkillAvailability EvaluateAvailability(const SkillTypeData* data);
	SkillAvailability EvaluateAvailabilityRaw(const SkillTypeData* data);
	SkillRuntime* GetRuntime(uint64_t skillId);
	const std::map<uint64_t, SkillRuntime>& GetRuntimes() const;
	bool GrantSkill(const std::string& skill);
	bool GrantCommandSet(const std::string& commandSet);
	bool RevokeCommandSet(const std::string& commandSet);
	bool RevokeSkill(uint64_t skillId);
	bool RestoreSkill(uint64_t skillId, const SkillRuntime& runtime);
	void PushSkillEffectGrant(const std::string& ownerInstanceId, uint64_t skillId, bool remove);
	void PushCommandSetEffectGrant(const std::string& ownerInstanceId, const std::string& commandSet);
	void RemoveSkillEffectOperations(const std::string& ownerInstanceId);
	void SetSkillCooldown(uint64_t skillId, int cooldown);
	void SetSkillCharges(uint64_t skillId, int charges);
	bool AddSkillInstance(const std::string& skill,
		SkillChannelSource source = SkillChannelSource::Manual,
		DWORD sourceUnitId = 0, const std::string& sourceEffectId = {},
		int slotHint = -1);
	bool RemoveSkillInstancesBySourceUnit(DWORD sourceUnitId);
	void RemoveSkillInstancesByChannelSource(SkillChannelSource source);
	void SyncOccupantSkillInstances(BuildingClass* building);
	void SyncPassengerSkillInstances();
	void SyncContainerChannels(SkillChannelSource source,
		const std::vector<std::pair<TechnoClass*, int>>& members);
	// Rebuilds container-sourced channels from the real passenger/occupant lists
	// (used by code paths that edit the lists without Attach/Detach hooks).
	static void SyncContainerMembers(TechnoClass* container);
	// Event entry: a transported/garrisoned member's veterancy changed, so its
	// container must re-pick Passenger/Occupy Skills vs EliteSkills.
	static void OnMemberVeterancyChanged(TechnoClass* member);
	static void MarkContainerMembersDirty(TechnoClass* container);
	void ReconcileContainerMembers();
	// Set by container hooks; cleared by ReconcileContainerMembers on the next update.
	bool MembersDirty = false;
	static void OnContainerPassengerAttached(TechnoClass* container, FootClass* passenger);
	static void OnContainerPassengerDetached(TechnoClass* container, FootClass* passenger);
	static void OnContainerOccupantEntering(BuildingClass* building, InfantryClass* occupant);
	static bool EjectContainerMember(TechnoClass* container, TechnoClass* member, bool isOccupant);
	static bool OccupantSuppressesNativeFire(const BuildingClass* building,
		const InfantryClass* occupant);
	static bool BuildingHasAnyNativeFireOccupant(const BuildingClass* building);
	bool HasAnyOccupantSkillChannel() const;
	static bool BuildingHasAnyOccupantSkill(const BuildingClass* building);
	static bool CanOccupantSkillEngageTarget(BuildingClass* building,
		const SkillTypeData* data, AbstractClass* target, bool checkRange, bool forceFire);
	static bool CanAnyOccupantSkillEngage(BuildingClass* building,
		AbstractClass* target, bool checkRange, bool forceFire = false);
	static FireError EvaluateBuildingOccupantSkillCanFire(
		BuildingClass* building, AbstractClass* target, bool checkRange);
	static Action EvaluateBuildingOccupantWhatActionObject(
		BuildingClass* building, ObjectClass* object, bool disallowForce,
		Action currentAction, bool forceFireKeyPressed = false);
	static Action EvaluateBuildingOccupantWhatActionCell(
		BuildingClass* building, const CellStruct& cell, bool disallowForce,
		Action currentAction, bool forceFireKeyPressed = false);
	int GetEffectiveMaxCharges(const SkillTypeData* data, const SkillRuntime& runtime) const;
	int GetEffectiveChargeCount(const SkillTypeData* data, const SkillRuntime& runtime) const;
	void GetEffectiveClockState(const SkillTypeData* data, const SkillRuntime& runtime,
		int& outBlockingCooldown, int& outRechargeRemain, int& outRechargeDuration) const;
	int FindReadyChannelIndex(const SkillTypeData* data, const SkillRuntime& runtime) const;
	const std::vector<std::string>& GetGrantedCommandSets() const;

	/// <summary>UI/执行共用的可用性判定（冷却、充能、前置条件、当前可付代价）。</summary>
	bool CanCast(uint64_t skillId);
	bool CanCast(uint64_t skillId, SkillAvailability availability);
	void EvaluateUiVisibilityAndCast(const SkillTypeData* data, const SkillRuntime& runtime,
		bool& outVisible, bool& outCanCast);
	bool CanCastByDesignators(uint64_t skillId, const CellStruct& cell, bool force);
	bool PollDesignators(uint64_t skillId, const CellStruct& cell);

	/// <summary>按钮/Set 级 RequireAE/Mark 检查，不涉及技能本身。</summary>
	bool CheckRequirements(const std::vector<std::string>& requireAE, const std::vector<std::string>& requireMark, SkillRequireMode mode);
	bool CheckPrerequisites(const std::vector<std::vector<std::string>>& lists,
		const std::vector<std::string>& overrides,
		const std::vector<std::string>& negatives);
	bool CheckSkillPrerequisites(const SkillTypeData* data);

	/// <summary>前置条件失败时按 OnFail 决定按钮是否还显示。</summary>
	bool IsVisible(uint64_t skillId);

	/// <summary>按钮是否应标灰。</summary>
	bool IsDisabled(uint64_t skillId);

	/// <summary>同步事件收端/发端共用的执行入口。</summary>
	void ExecuteCast(uint64_t skillId, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast = false);

	/// <summary>目标确认入口：射程内直接施法，射程外先走到射程边缘。</summary>
	void RequestCast(uint64_t skillId, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast = false);

	bool HasPendingCast() const;
	bool IsChanneling(uint64_t skillId) const;
	bool KillChanneling(const SkillChannelingFilter& filter);
	bool IsAutoCastEnabled(uint64_t skillId);
	bool IsValidTarget(uint64_t skillId, AbstractClass* target);
	static bool IsLandAllowed(const SkillTypeData* data, const CellStruct& cell);
	bool IsCellAllowed(uint64_t skillId, const CellStruct& cell);
	bool ForceCast(uint64_t skillId, uint8_t targetKind, CellStruct cell, TargetClass target);
	bool ForceCastAttackTarget(uint64_t sourceSkillId);
	void SetAutoCastEnabled(uint64_t skillId, bool enabled);
	void CancelPendingCast(bool report = true, bool keepReadyContext = false);
	void ClearEngineTarget(bool guard);
	void ApplyStageTarget(const SkillTypeData* data, const SkillStageData& stage,
		uint8_t targetKind, TargetClass target, CellStruct cell);
	void OnNewOrder();
	void OnStopOrder();
	void OnOwnerChanged(HouseClass* oldOwner, HouseClass* newOwner);
	void LockChannel();
	struct ProductionRuntime;
	void StartProduction(uint64_t skillId);
	bool StartFactoryProduction(uint64_t skillId, const SkillTypeData* data, ProductionRuntime& prod);
	bool SpawnFactoryUnit(uint64_t skillId, const SkillTypeData* data,
		BuildingClass* factory, CellClass* spawnCell);
	void UpdateFactoryPendingSpawns();
	void UpdateFactoryUnitRuntimes();
	void UpdateFactoryRuntime();
	void StopFactoryProduction(uint64_t skillId);
	void TriggerFactoryDoor(BuildingClass* factory, uint64_t skillId, const SkillTypeData* data);
	void UpdateFactoryDoors();
	bool ShouldHideFactoryPart(TechnoClass* building, bool bib) const;
	void AddProductionOrder(uint64_t skillId, bool announce = true);
	void SuspendProduction(uint64_t skillId, bool manual);
	void ResumeProduction(uint64_t skillId);
	void CancelQueuedProduction(uint64_t skillId);
	void CancelProductionOrder(uint64_t skillId);
	void CancelProductionReady(uint64_t skillId);
	bool PlaceProductionAt(uint64_t skillId, const CellStruct& cell);
	void FinalizePlacedProduction(uint64_t skillId);
	bool CanSpawnAt(const SkillTypeData* data, const CellStruct& cell,
		bool previewTerrain = false);
	bool GrantTech(const std::string& tech, int amount = 1);
	bool RevokeTech(const std::string& tech, int amount = 1);
	bool RequestPlaceProduction(uint64_t skillId, const CellStruct& cell);
	uint64_t TakeReadyNextSkill(uint64_t productionSkillId);
	void SetPendingReadyProduction(uint64_t productionSkillId);
	void MarkReadyNextConsumed(uint64_t nextSkillId);
	SkillProductionState GetProductionState(uint64_t skillId) const;
	int GetProductionProgress(uint64_t skillId) const;
	int GetProductionDuration(uint64_t skillId) const;
	int GetProductionReadyCount(uint64_t skillId) const;
	int GetProductionOrderCount(uint64_t skillId) const;
	int GetProductionQueueRemainingTime(const std::string& queueName) const;
	bool HasPausedProduction(const std::string& queueName) const;
	bool IsProductionActive(uint64_t skillId) const;
	bool IsProductionHeld(uint64_t skillId) const;
	bool IsProductionNoFunds(uint64_t skillId) const;
	bool IsProductionPendingPlace(uint64_t skillId) const;
	bool HasProductionOrder(uint64_t skillId) const;
	bool IsProductionQueueBusy(const std::string& queueName) const;
	bool IsProductionQueueHeld(const std::string& queueName) const;
	void StartNextInQueue(const std::string& queueName);
	bool IsReadyNextBlocked(uint64_t nextSkillId) const;
	bool HasReadyNext(uint64_t nextSkillId) const;
	bool CanExecuteReadyNext(uint64_t nextSkillId) const;
	int GetReadyNextCount(uint64_t nextSkillId) const;
	int GetSHPBodyFrame(TechnoClass* unit) const;
	int GetInfantryActionFrame(InfantryClass* infantry) const;

	struct ProductionRuntime
	{
		SkillProductionState State = SkillProductionState::Idle;
		SkillProductionMode Mode = SkillProductionMode::Effect;
		SkillProductionPayment Payment = SkillProductionPayment::Upfront;
		int Progress = 0;
		int TotalSteps = 0;
		int TotalCost = 0;
		int Paid = 0;
		int Balance = 0;
		bool NonMoneyPaid = false;
		CellStruct PendingPlaceCell{};
		bool PendingPlace = false;
		uint64_t ReadyNextSkill = 0;
		int ReadyCount = 0;
		bool ProducingActive = false;

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->State)
				.Process(this->Mode)
				.Process(this->Payment)
				.Process(this->Progress)
				.Process(this->TotalSteps)
				.Process(this->TotalCost)
				.Process(this->Paid)
				.Process(this->Balance)
				.Process(this->NonMoneyPaid)
				.Process(this->PendingPlaceCell)
				.Process(this->PendingPlace)
				.Process(this->ReadyNextSkill)
				.Process(this->ReadyCount)
				.Process(this->ProducingActive)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool registerForChange)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<ProductionRuntime*>(this)->Serialize(stream);
		}
	};

	struct FactoryDoorRuntime
	{
		DWORD FactoryId = 0;
		uint64_t SkillId = 0;
		int Elapsed = 0;
		int Duration = 1;
		AnimClass* UnderAnim = nullptr;
		AnimClass* OverAnim = nullptr;
		bool Active = false;
	};

	struct FactoryPendingSpawn
	{
		uint64_t SkillId = 0;
		DWORD FactoryId = 0;
		CellStruct SpawnCell{};
		int Elapsed = 0;
		int Delay = 0;

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->SkillId)
				.Process(this->FactoryId)
				.Process(this->SpawnCell)
				.Process(this->Elapsed)
				.Process(this->Delay)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool registerForChange)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<FactoryPendingSpawn*>(this)->Serialize(stream);
		}
	};

	struct FactoryRuntime
	{
		uint64_t SkillId = 0;
		DWORD UnitId = 0;
		DWORD FactoryId = 0;
		int Elapsed = 0;
		int MoveTime = 0;
		bool MoveToExit = true;
		CoordStruct StartCoords{};
		CoordStruct TargetCoords{};
		int ArcHeight = 0;
		double ArcPeakPercent = 0.5;
		bool Active = false;

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->SkillId)
				.Process(this->UnitId)
				.Process(this->FactoryId)
				.Process(this->Elapsed)
				.Process(this->MoveTime)
				.Process(this->MoveToExit)
				.Process(this->StartCoords)
				.Process(this->TargetCoords)
				.Process(this->ArcHeight)
				.Process(this->ArcPeakPercent)
				.Process(this->Active)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool registerForChange)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<FactoryRuntime*>(this)->Serialize(stream);
		}
	};

	enum class CastQueueSource : uint8_t
	{
		Player = 0,
		Next = 1,
		Auto = 2
	};

	struct QueuedCast
	{
		uint64_t SkillId = 0;
		uint8_t Kind = 0;
		CellStruct Cell{};
		TargetClass Target{};
		bool AutoCast = false;
		CastQueueSource Source = CastQueueSource::Player;
		SkillNextTarget TargetMode = SkillNextTarget::Keep;
		int Delay = 0;
		int Remaining = 1;
		int Failures = 0;

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->SkillId)
				.Process(this->Kind)
				.Process(this->Cell)
				.Process(this->Target)
				.Process(this->AutoCast)
				.Process(this->Source)
				.Process(this->TargetMode)
				.Process(this->Delay)
				.Process(this->Remaining)
				.Process(this->Failures)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool /*registerForChange*/ = false)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<QueuedCast*>(this)->Serialize(stream);
		}
	};

	struct RecordedClickPoint
	{
		bool Valid = false;
		bool IsObject = false;
		TargetClass Target{};
		CellStruct Cell{};

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->Valid)
				.Process(this->IsObject)
				.Process(this->Target)
				.Process(this->Cell)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool registerForChange)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<RecordedClickPoint*>(this)->Serialize(stream);
		}
	};

	struct PendingCastData
	{
		PendingCastPhase Phase = PendingCastPhase::None;
		bool IssuingCommand = false;
		uint64_t SkillId = 0;
		uint8_t Kind = 0;
		CellStruct Cell{};
		TargetClass Target{};
		CellStruct MoveCell{};
		bool AutoCast = false;
		SkillCastContext Ctx{};
		SkillStageRuntime Windup{};
		SkillStageRuntime Cast{};
		SkillStageRuntime Channel{};

		bool IsActive() const noexcept
		{
			return this->Phase != PendingCastPhase::None;
		}
		__declspec(property(get = IsActive)) bool Active;

		template <typename T>
		bool Serialize(T& stream)
		{
			return stream
				.Process(this->Phase)
				.Process(this->IssuingCommand)
				.Process(this->SkillId)
				.Process(this->Kind)
				.Process(this->Cell)
				.Process(this->Target)
				.Process(this->MoveCell)
				.Process(this->AutoCast)
				.Process(this->Ctx)
				.Process(this->Windup)
				.Process(this->Cast)
				.Process(this->Channel)
				.Success();
		}

		bool Load(ExStreamReader& stream, bool registerForChange)
		{
			return this->Serialize(stream);
		}

		bool Save(ExStreamWriter& stream) const
		{
			return const_cast<PendingCastData*>(this)->Serialize(stream);
		}
	};

	int ActionElapsed = 0;
	int ActionStartFrame = 0;
	int ActionFramesPerFacing = 0;
	int ActionFacings = 0;
	int ActionCountFrames = 0;
	int ActionFacingMultiplier = 0;
	int ActionFrameRate = 1;
	bool ActionActive = false;
	bool ActionSHP = false;
	bool ActionLoop = false;
	bool ActionOneShot = false;
	int ActionOneShotTimer = 0;
	int ActionLoopTimer = 0;
	int ActionLoopInterval = 0;

	int LastKnownAmmo = -2;
	uint64_t LastDesignatorSkill = 0;
	CellStruct LastDesignatorCell{};
	int LastDesignatorFrame = -100000;
	bool LastDesignatorAllowed = true;
	bool Reported = false;
	mutable bool WorkCacheValid = false;
	mutable bool WorkCache = false;
	int AutoCastEnabledCount = 0;
	bool LastLimbo = false;
	bool IsLimboWatched = false;
	bool InfantryFacingLocked = false;
	int InfantryLockedFacingRaw = 0;
	std::map<uint64_t, SkillRuntime> Runtimes{};
	bool RuntimesInitialized = false;
	bool BusinessInitialized = false;
	std::vector<std::string> GrantedCommandSets{};
	std::map<uint64_t, ProductionRuntime> Productions{};
	std::map<DWORD, FactoryRuntime> FactoryRuntimes{};
	std::vector<FactoryPendingSpawn> FactoryPendingSpawns{};
	std::map<DWORD, FactoryDoorRuntime> FactoryDoors{};
	std::map<std::string, std::deque<uint64_t>> ProductionQueues{};
	PendingCastData Pending{};
	RecordedClickPoint RecordedPoint{};
	RecordedClickPoint ActiveRecordedPoint{};
	SkillReadyTicket ReadyTicket{};
	std::deque<QueuedCast> CastQueue{};
	std::map<uint64_t, int> CastQueueCursors{};
	uint64_t CastAdmissionSerial = 0;

#pragma region save/load
	template <typename T>
	bool Serialize(T& stream)
	{
		return stream
			.Process(this->RuntimesInitialized)
			.Process(this->BusinessInitialized)
			.Process(this->Runtimes)
			.Process(this->GrantedCommandSets)
			.Process(this->SkillEffectStacks)
			.Process(this->CommandSetEffectStacks)
			.Process(this->NextEffectStackSequence)
			.Process(this->Productions)
			.Process(this->ProductionQueues)
			.Process(this->Pending)
			.Process(this->RecordedPoint)
			.Process(this->ActiveRecordedPoint)
			.Process(this->InfantryFacingLocked)
			.Process(this->InfantryLockedFacingRaw)
			.Process(this->ReadyTicket)
			.Process(this->CastQueue)
			.Process(this->CastQueueCursors)
			.Process(this->FactoryPendingSpawns)
			.Process(this->FactoryRuntimes)
			.Process(this->ActionElapsed)
			.Process(this->ActionStartFrame)
			.Process(this->ActionFramesPerFacing)
			.Process(this->ActionFacings)
			.Process(this->ActionCountFrames)
			.Process(this->ActionFacingMultiplier)
			.Process(this->ActionFrameRate)
			.Process(this->ActionActive)
			.Process(this->ActionSHP)
			.Process(this->ActionLoop)
			.Process(this->ActionOneShot)
			.Process(this->ActionOneShotTimer)
			.Process(this->ActionLoopTimer)
			.Process(this->ActionLoopInterval)
			.Process(this->LastLimbo)
			.Success();
	}

	void CollectSavedSkillSections(std::vector<std::string>& outSections) const;
	void RegisterSavedDefinitions(const std::vector<std::string>& skillSections);

	bool Load(ExStreamReader& stream, bool /*registerForChange*/ = false)
	{
		std::vector<std::string> skillSections{};
		if (!stream.Process(skillSections).Success())
		{
			return false;
		}
		this->RegisterSavedDefinitions(skillSections);
		return this->Serialize(stream);
	}

	bool Save(ExStreamWriter& stream) const
	{
		std::vector<std::string> skillSections{};
		this->CollectSavedSkillSections(skillSections);
		if (!stream.Process(skillSections).Success())
		{
			return false;
		}
		return const_cast<SkillStatus*>(this)->Serialize(stream);
	}
#pragma endregion

public:
	void ClearRecordedClickPoint();
	bool IsInRange(const CellStruct& targetCell, int range, int minRange = 0);
	bool IsTooClose(const CellStruct& targetCell, int minRange);
	bool IsInRangeForSkill(const SkillTypeData* data, const CellStruct& targetCell,
		int range, int minRange = 0);
	bool IsTooCloseForSkill(const SkillTypeData* data, const CellStruct& targetCell,
		int minRange);
	bool GetRecordedPointCoords(CoordStruct& out) const;
	bool CanEnqueueCast(const SkillTypeData* data);
	bool EnqueueCast(uint64_t skillId, uint8_t kind, CellStruct cell, TargetClass target,
		bool autoCast, CastQueueSource source);
	int GetQueuedCastCount(uint64_t skillId = 0) const;
	int GetQueueCapacity(const SkillTypeData* data) const;

private:
	std::map<uint64_t, std::vector<SkillEffectStackEntry>> SkillEffectStacks{};
	std::map<std::string, std::vector<CommandSetEffectStackEntry>> CommandSetEffectStacks{};
	uint64_t NextEffectStackSequence = 1;

	SkillCastContext Ctx{};

	bool IsManualForceFireActive() const
	{
		return this->Ctx.ForceFire || (this->Pending.Active && this->Pending.Ctx.ForceFire);
	}

	void RecomputeSkillEffectStack(uint64_t skillId);
	void RecomputeCommandSetEffectStack(const std::string& commandSet);
	bool HasBaseSkill(uint64_t skillId);
	int CountBaseSkillInstances(uint64_t skillId);
	SkillRuntimeChannel MakeExtraChannel(const SkillTypeData* data,
		SkillChannelSource source, DWORD sourceUnitId,
		const std::string& sourceEffectId, int slotHint, int staggerIndex) const;
	bool ResolveAutoWeaponOrigin(const SkillEffectSettings& cfg,
		CoordStruct& outFireFLH, CoordStruct& outSourcePos) const;
	bool HasBaseCommandSet(const std::string& commandSet);
	void RebuildRuntimes();
	bool CheckPreconditions(const SkillTypeData* data);
	int ResolveMoneyCost(const SkillTypeData* data);
	bool CanPay(const SkillTypeData* data, bool includeMoney = true, int availableMoney = -1);
	bool Pay(const SkillTypeData* data, bool includeMoney = true, bool allowNegativeGrants = true);
	void ApplyDeferredProductionGrants(const SkillTypeData* data);
	bool ConsumeCharge(const SkillTypeData* data, const char* source);
	void EnsureBusinessInitialized();
	void RefreshCostAffordability(bool checkMoney, bool checkCounter,
		bool checkHealth, bool checkAmmo, const std::string& mark,
		int availableMoney, const char* source);
	AbstractClass* ResolveEffectTarget(const SkillTypeData* data, TargetClass target, CellStruct cell);
	void ApplyWeaponEffect(const SkillTypeData* data, WeaponTypeClass* weapon, TargetClass target, CellStruct cell,
		const SkillEffectSettings& settings);
	void ApplyAttachEffect(const SkillTypeData* data, const std::vector<std::string>& effects, TargetClass target, CellStruct cell,
		const SkillEffectSettings& settings);
	void ApplySpawnType(const SkillTypeData* data, const std::string& spawnType,
		const std::vector<std::string>& attachEffects, CellStruct cell, bool consumeReady,
		Mission forceMission, bool killOccupying, FoundationTerrainMode terrainMode);
	void InitSpawnTimers(const std::vector<SkillSpawnData>& spawns, std::vector<int>& timers);
	void TickSpawnTimers(const SkillTypeData* data, const std::vector<SkillSpawnData>& spawns,
		std::vector<int>& timers, CellStruct cell, bool consumeReady, bool killOccupying,
		FoundationTerrainMode terrainMode);
	void ApplySpawnEnd(const SkillTypeData* data, const std::vector<SkillSpawnData>& spawns,
		CellStruct cell, bool consumeReady, bool killOccupying,
		FoundationTerrainMode terrainMode);
	void ApplyBuildingEffect(const SkillTypeData* data, const SkillStageData& stage,
		TargetClass target, CellStruct cell);
	void ApplyEngineerBuildingEffect(BuildingClass* building, HouseClass* newOwner);
	void ApplyOwnershipTransfer(TechnoClass* subject, HouseClass* newOwner);
	void ApplyOwnerTransfer(const SkillTypeData* data, const SkillStageData& stage,
		TargetClass target, CellStruct cell);
	void ApplyTeleport(const SkillTypeData* data, const SkillStageData& stage, CellStruct cell);
	void ApplyGrantTechs(const SkillStageData& stage);
	void ApplyRemoveEffect(const std::string& effect);
	void ApplyRemoveEffectsEnd(const SkillStageData& stage);
	void QueueNext(const SkillTypeData* data, uint8_t targetKind, CellStruct cell,
		TargetClass target);
	int ReservedCharges(uint64_t skillId) const;
	SkillRuntime MakeRuntime(const SkillTypeData* data, int order) const;
	SkillRuntime* EnsureRuntime(const SkillTypeData* data);
	void ProcessNext();
	void ApplyStageHooks(const SkillTypeData* data, const SkillStageHooks& hooks, bool start, TargetClass target, CellStruct cell,
		const SkillEffectSettings& settings);
	void InitStageRuntime(const SkillTypeData* data, const SkillStageData& stage, SkillStageRuntime& runtime,
		TargetClass target, CellStruct cell);
	void TickStageRuntime(const SkillTypeData* data, const SkillStageData& stage,
		SkillStageRuntime& runtime, TargetClass target, CellStruct cell, bool consumeReady);
	void PlayEVA(const char* name);
	bool HasPendingWork() const;
	bool ScanPendingWork() const;
	void InvalidateWorkCache() const;
	void ProcessRuntimeRemaining(bool advanceAutoCastTimers = false);
	void RefreshLimboTimerWatcher();
	void ProcessPendingCast();
	void UpdateProductions();
	void ProcessAutoCast();
	bool IsValidTargetWithMarks(uint64_t skillId, AbstractClass* target,
		const std::vector<std::string>* marks);
	bool IsInRangeFrom(const CellStruct& targetCell, int range, int minRange,
		const CoordStruct& origin);
	bool IsTooCloseFrom(const CellStruct& targetCell, int minRange,
		const CoordStruct& origin);
	bool ResolveRecordedPointCoords(CoordStruct& out) const;
	bool IssueSimMoveTo(AbstractClass* destination);
	void MoveToRange(const CellStruct& targetCell, int range);
	void MoveAwayFromTarget(const CellStruct& targetCell, int minRange);
	bool StartEngineApproach(AbstractClass* target);
	void StartActionAnim(const SkillActionAnimData& action, bool shpOnly);
	void ApplyCommandLink(const SkillTypeData* data, const SkillStageData& stage,
		uint8_t targetKind, CellStruct cell, TargetClass target);
	void StartCast(const SkillTypeData* data, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast);
	void StartChannel(const SkillTypeData* data, uint8_t targetKind, CellStruct cell, TargetClass target, bool autoCast);
	void BeginStage(PendingCastPhase phase, const SkillTypeData* data, const SkillStageData& stage,
		SkillStageRuntime& runtime, uint8_t targetKind, CellStruct cell,
		TargetClass target, bool autoCast, bool hooksBeforePending);
	void StartStageAnim(const SkillStageData& stage, bool force);
	void LockInfantryFacing(uint8_t targetKind, TargetClass target, CellStruct cell);
	void HoldInfantryFacing();
	void ClearInfantryFacingLock();
	void FinishStage(const SkillTypeData* data, const SkillStageData& stage,
		CellStruct cell, TargetClass target, bool spawnConsume, bool hooksBeforeEffects);
	void StopActionAnim();
	bool IsAimingReady(const SkillTypeData* data, uint8_t targetKind, const CellStruct& cell, TargetClass target);
	void UpdateAim(const SkillTypeData* data, uint8_t targetKind, const CellStruct& cell, TargetClass target);
	void MarkReadyOwnerConsumed(uint64_t ownerProductionId, uint64_t nextSkillId);
};
