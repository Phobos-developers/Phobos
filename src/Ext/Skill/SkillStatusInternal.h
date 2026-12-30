#pragma once

#include "SkillApi.h"
#include "SkillStatus.h"
#include "SkillUiBus.h"
#include <Ext/Skill/CommandUI.h>
#include <Ext/Skill/SkillAdapter.h>
#include <Ext/Skill/SkillPlacement.h>
#include <Utilities/GeneralUtils.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

#include <Helpers/Enumerators.h>

#include <AircraftClass.h>
#include <AnimClass.h>
#include <AnimTypeClass.h>
#include <BuildingClass.h>
#include <BuildingTypeClass.h>
#include <ConvertClass.h>
#include <FileSystem.h>
#include <FootClass.h>
#include <HouseClass.h>
#include <InfantryClass.h>
#include <LocomotionClass.h>
#include <MapClass.h>
#include <OverlayTypeClass.h>
#include <RulesClass.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <UnitClass.h>
#include <Unsorted.h>
#include <VocClass.h>
#include <VoxClass.h>

#include <Utilities/Debug.h>

namespace SkillStatusDetail
{
	extern std::unordered_map<const TechnoClass*, SkillStatus*> g_ActiveActionStatus;

	void StopFactoryDoorAnims(SkillStatus::FactoryDoorRuntime& runtime);

	inline TechnoClass* FindTechnoById(DWORD id)
	{
		return SkillUiBus::FindUnitById(id);
	}

	inline BuildingClass* FindBuildingById(DWORD id)
	{
		return abstract_cast<BuildingClass*>(SkillUiBus::FindUnitById(id));
	}

	inline bool IsFacingAligned(const DirStruct& current, const DirStruct& desired, int tolerance = 0x100)
	{
		int diff = static_cast<short>(current.Raw - desired.Raw);
		if (diff < 0)
		{
			diff = -diff;
		}
		if (diff > 0x8000)
		{
			diff = 0x10000 - diff;
		}
		return diff <= tolerance;
	}

	inline bool ContainsName(const std::vector<std::string>& names, const std::string& value)
	{
		for (const auto& name : names)
		{
			if (_stricmp(name.c_str(), value.c_str()) == 0)
			{
				return true;
			}
		}
		return false;
	}

	inline SkillLogic::ChannelRuleSpec MakeChannelRuleSpec(const SkillTypeData* data)
	{
		if (!data)
		{
			return {};
		}
		return SkillLogic::ChannelRuleSpec{
			data->Cooldown,
			data->MaxCharges,
			data->ChargeTime,
			IsProductionSkill(data)
		};
	}

	inline SkillLogic::ChannelStateView ReadChannelStateView(
		const SkillRuntime& runtime, int index) noexcept
	{
		const SkillRuntimeChannel& ch = runtime.Ch(index);
		return { ch.Cooldown, ch.ChargeCount, ch.RechargeTimer };
	}

	inline bool ChannelHasTimerWork(int cooldown, int chargeCount, int rechargeTimer,
		const SkillTypeData* data)
	{
		if (!data)
		{
			return cooldown > 0 || rechargeTimer > 0;
		}
		return SkillLogic::ChannelHasTimerWork(
			MakeChannelRuleSpec(data), cooldown, chargeCount, rechargeTimer);
	}

	inline bool RuntimeHasTimerWork(const SkillRuntime& runtime, const SkillTypeData* data)
	{
		for (int i = 0; i < runtime.InstanceCount(); ++i)
		{
			const SkillRuntimeChannel& ch = runtime.Ch(i);
			if (ChannelHasTimerWork(ch.Cooldown, ch.ChargeCount, ch.RechargeTimer, data))
			{
				return true;
			}
		}
		return false;
	}

	inline bool ChannelReady(const SkillTypeData* data, const SkillRuntimeChannel& ch)
	{
		return SkillLogic::IsChannelReady(
			MakeChannelRuleSpec(data), ch.Cooldown, ch.ChargeCount);
	}

	static_assert(offsetof(BuildingTypeClass, MuzzleFlash) == 0x1588,
		"BuildingTypeClass::MuzzleFlash offset must match gamemd.exe (0x1588)");

	inline int GetChannelSlotHint(const SkillRuntime& runtime, int channelIndex, const TechnoClass* owner = nullptr)
	{
		SkillChannelSource src = runtime.Source;
		DWORD srcUnitId = runtime.SourceUnitId;
		int hint = runtime.SlotHint >= 0 ? runtime.SlotHint : 0;
		if (channelIndex > 0)
		{
			if (channelIndex < runtime.InstanceCount())
			{
				const SkillRuntimeChannel& ch = runtime.Ch(channelIndex);
				src = ch.Source;
				srcUnitId = ch.SourceUnitId;
				hint = ch.SlotHint >= 0 ? ch.SlotHint : channelIndex;
			}
			else
			{
				hint = channelIndex;
			}
		}

		if (owner && srcUnitId != 0 && src == SkillChannelSource::Occupant)
		{
			if (const BuildingClass* bld = abstract_cast<const BuildingClass*>(owner))
			{
				for (int i = 0; i < bld->Occupants.Count; ++i)
				{
					if (const InfantryClass* occ = bld->Occupants.Items[i];
						occ && occ->UniqueID == srcUnitId)
					{
						return i;
					}
				}
			}
		}
		else if (owner && srcUnitId != 0 && src == SkillChannelSource::Passenger)
		{
			int index = 0;
			for (const FootClass* p = owner->Passengers.FirstPassenger; p;
				p = abstract_cast<FootClass*>(p->NextObject), ++index)
			{
				if (p->UniqueID == srcUnitId)
				{
					return index;
				}
			}
		}
		return hint;
	}

	inline int& ChannelAutoCastTimerRef(SkillRuntime& runtime, int channelIndex)
	{
		return runtime.Ch(channelIndex).AutoCastTimer;
	}

	inline SkillChannelSource GetChannelSource(const SkillRuntime& runtime, int channelIndex)
	{
		return channelIndex < runtime.InstanceCount()
			? runtime.Ch(channelIndex).Source
			: SkillChannelSource::Base;
	}

	inline Point2D ConvertPixelOffsetToLepton(const Point2D& pixel)
	{
		Point2D result{ 0, 0 };
		if (TacticalClass* tactical = TacticalClass::Instance)
		{
			using PixelToLeptonFn = Point2D*(__thiscall*)(
				TacticalClass*, Point2D*, const Point2D*);
			reinterpret_cast<PixelToLeptonFn>(0x6D2070)(tactical, &result, &pixel);
		}
		return result;
	}

	inline int GetBuildingOccupyRangeBonusCells(const BuildingClass* building)
	{
		if (!building || !building->Type)
		{
			return 0;
		}
		const int w = building->Type->GetFoundationWidth();
		const int h = building->Type->GetFoundationHeight(false);
		return std::max(0, std::min(w, h) / 2);
	}

	inline constexpr int64_t FixedScale = 1000;

	inline int64_t Quantize(double value)
	{
		return static_cast<int64_t>(std::llround(value * static_cast<double>(FixedScale)));
	}

	inline uint64_t IntegerSqrt(uint64_t value)
	{
		if (value < 2)
		{
			return value;
		}
		uint64_t x = value;
		uint64_t y = (x + 1) / 2;
		while (y < x)
		{
			x = y;
			y = (x + value / x) / 2;
		}
		return x;
	}

	inline bool HasAny(const std::vector<std::string>& required, const std::vector<std::string>& owned)
	{
		for (const auto& name : required)
		{
			if (ContainsName(owned, name))
			{
				return true;
			}
		}
		return false;
	}

	inline bool AllPresent(const std::vector<std::string>& required, const std::vector<std::string>& owned)
	{
		for (const auto& name : required)
		{
			if (!ContainsName(owned, name))
			{
				return false;
			}
		}
		return true;
	}

	inline bool NonePresent(const std::vector<std::string>& required, const std::vector<std::string>& owned)
	{
		for (const auto& name : required)
		{
			if (ContainsName(owned, name))
			{
				return false;
			}
		}
		return true;
	}
}
