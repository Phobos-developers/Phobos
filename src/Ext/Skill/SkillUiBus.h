#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <Windows.h>

class HouseClass;
class TechnoClass;

enum class SkillUiChangeKind : uint8_t
{
	CooldownStart,
	CooldownExpire,
	CooldownChange,
	ChargeGain,
	ChargeSpend,
	ChargeChange,
	AutoCastToggle,
	ProductionStart,
	ProductionSuspend,
	ProductionResume,
	ProductionProgress,
	ProductionReady,
	ProductionCancel,
	ProductionPlace,
	QueueChange,
	PendingStart,
	PendingEnd,
	SkillGrant,
	SkillRevoke,
	RequirementChange,
	CostChange,
	CostGrant,
};

enum class SkillAvailabilityChangeReason : uint8_t
{
	AttachEffect,
	Veterancy,
	CommandSet
};

void SkillOwnerHook_Install(TechnoClass* unit);

namespace SkillUiBus
{
	void IndexLiveUnit(TechnoClass* unit);
	void UnindexLiveUnit(TechnoClass* unit);
	TechnoClass* FindUnitById(DWORD uniqueId);

	void RegisterRelevantUnit(TechnoClass* unit);

	bool IsUnitObserved(TechnoClass* unit);
	bool IsSkillObserved(TechnoClass* unit, uint64_t skillId);

	void ReportSkillChange(TechnoClass* unit, uint64_t skillId,
		SkillUiChangeKind kind, int oldValue, int newValue,
		const char* source, bool structural);

	void PublishUnitLimboChanged(TechnoClass* unit, bool wasLimbo, bool isLimbo,
		bool notifySelection = false);
	void PublishUnitAvailabilityChanged(TechnoClass* unit,
		SkillAvailabilityChangeReason reason);
	void PublishHouseInventoryChanged(HouseClass* house);
	void PublishHouseTechChanged(HouseClass* house);
	void PublishContainerMembersChanged(TechnoClass* container);

	void RequestPlayerTargeting(uint64_t skillId, uint8_t targetKind,
		const std::vector<TechnoClass*>& casters);
}
