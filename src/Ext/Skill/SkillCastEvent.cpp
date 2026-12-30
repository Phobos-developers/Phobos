#include "SkillCastEvent.h"

#include <cstring>

#include <Unsorted.h>
#include <Ext/Event/Body.h>
#include <Ext/Skill/SkillStatus.h>
#include <Utilities/Debug.h>

namespace
{
	template <typename TPayload>
	bool RaisePhobosSkillEvent(EventTypeExt type, HouseClass* house, const TPayload& payload)
	{
		if (!house)
		{
			return false;
		}
		static_assert(sizeof(TPayload) <= sizeof(EventExt::DataBuffer));
		EventExt ev{};
		ev.Type = type;
		ev.IsExecuted = false;
		ev.HouseIndex = static_cast<char>(house->ArrayIndex);
		ev.Frame = static_cast<uint32_t>(Unsorted::CurrentFrame);
		std::memcpy(ev.DataBuffer, &payload, sizeof(TPayload));
		return ev.AddEvent();
	}

	HouseClass* ResolveEventHouse(const EventExt* pEvent)
	{
		if (!pEvent)
		{
			return nullptr;
		}
		const int idx = static_cast<int>(pEvent->HouseIndex);
		if (idx < 0 || idx >= HouseClass::Array.Count)
		{
			return nullptr;
		}
		return HouseClass::Array.Items[idx];
	}
}

namespace SkillCastEvent
{
	void Raise(TechnoClass* caster, uint64_t skillId, TargetKind kind,
		CellStruct cell, AbstractClass* target)
	{
		if (!caster)
		{
			return;
		}
		std::vector<TechnoClass*> one{ caster };
		EnqueueBatch(one, skillId, kind, cell, target);
	}

	bool EnqueueBatch(const std::vector<TechnoClass*>& casters, uint64_t skillId,
		TargetKind kind, CellStruct cell, AbstractClass* target, bool queue)
	{
		if (skillId == 0 || casters.empty())
		{
			return false;
		}
		bool anyQueued = false;
		size_t index = 0;
		while (index < casters.size())
		{
			EventData data{};
			data.SkillId = skillId;
			data.Kind = static_cast<uint8_t>(kind);
			data.Queue = queue ? 1 : 0;
			data.Cell = cell;
			if (target)
			{
				data.Target = TargetClass(target);
			}

			while (index < casters.size() && data.Count < MaxCasters)
			{
				TechnoClass* caster = casters[index++];
				if (!caster)
				{
					continue;
				}
				data.Casters[data.Count++] = TargetClass(caster);
			}
			if (data.Count == 0)
			{
				break;
			}
			HouseClass* house = nullptr;
			for (uint8_t i = 0; i < data.Count && !house; ++i)
			{
				TechnoClass* candidate = data.Casters[i].As_Techno();
				if (candidate && candidate->Owner)
				{
					house = candidate->Owner;
				}
			}
			if (!house)
			{
				continue;
			}
			anyQueued = RaisePhobosSkillEvent(EventTypeExt::SkillCast, house, data) || anyQueued;
		}
		return anyQueued;
	}

	void Respond(EventExt* pEvent)
	{
		if (!pEvent)
		{
			return;
		}
		auto* data = reinterpret_cast<EventData*>(pEvent->DataBuffer);
		const uint8_t count = data->Count > MaxCasters ? MaxCasters : data->Count;
		for (uint8_t i = 0; i < count; ++i)
		{
			TechnoClass* caster = data->Casters[i].As_Techno();
			if (!caster || !caster->IsAlive || caster->InLimbo)
			{
				continue;
			}
			SkillStatus* status = SkillStatus::From(caster);
			if (!status)
			{
				continue;
			}
			if (data->Queue)
			{
				status->EnqueueCast(data->SkillId, data->Kind, data->Cell, data->Target,
					false, SkillStatus::CastQueueSource::Player);
			}
			else
			{
				status->RequestCast(data->SkillId, data->Kind, data->Cell, data->Target);
			}
		}
	}
}

namespace SkillCommandEvent
{
	namespace
	{
		void ApplyCommand(SkillStatus* status, const EventData* data)
		{
			if (!status || !data)
			{
				return;
			}

			switch (static_cast<Command>(data->CommandKind))
			{
			case Command::AutoCastToggle:
				status->SetAutoCastEnabled(data->SkillId, data->Enabled != 0);
				break;
			case Command::ProductionAdd:
				status->AddProductionOrder(data->SkillId, false);
				break;
			case Command::ProductionSuspend:
				status->SuspendProduction(data->SkillId, true);
				break;
			case Command::ProductionResume:
				status->ResumeProduction(data->SkillId);
				break;
			case Command::ProductionCancelQueue:
				status->CancelQueuedProduction(data->SkillId);
				break;
			case Command::ProductionCancelOrder:
				status->CancelProductionOrder(data->SkillId);
				break;
			case Command::ProductionCancelReady:
				status->CancelProductionReady(data->SkillId);
				break;
			case Command::PlaceProduction:
				status->RequestPlaceProduction(data->SkillId, data->Cell);
				break;
			case Command::ProductionReadySelect:
				status->SetPendingReadyProduction(data->SkillId);
				break;
			case Command::CancelPending:
				status->CancelPendingCast();
				break;
			default:
				break;
			}
		}
	}

	bool Raise(TechnoClass* caster, uint64_t skillId, Command command,
		CellStruct cell, bool enabled)
	{
		if (!caster)
		{
			return false;
		}
		std::vector<TechnoClass*> one{ caster };
		return EnqueueBatch(one, skillId, command, cell, enabled);
	}

	bool RaiseEjectContainerMember(TechnoClass* container, TechnoClass* member,
		bool isOccupant)
	{
		if (!container || !member || !container->Owner)
		{
			return false;
		}
		EventData data{};
		data.Count = 2;
		data.Casters[0] = TargetClass(container);
		data.Casters[1] = TargetClass(member);
		data.SkillId = 0;
		data.CommandKind = static_cast<uint8_t>(Command::EjectContainerMember);
		data.Enabled = isOccupant ? 1 : 0;
		return RaisePhobosSkillEvent(EventTypeExt::SkillCommand, container->Owner, data);
	}

	bool EnqueueBatch(const std::vector<TechnoClass*>& casters, uint64_t skillId,
		Command command, CellStruct cell, bool enabled)
	{
		if (skillId == 0 && command != Command::CancelPending)
		{
			return false;
		}
		bool anyQueued = false;
		size_t index = 0;
		while (index < casters.size())
		{
			EventData data{};
			data.SkillId = skillId;
			data.CommandKind = static_cast<uint8_t>(command);
			data.Enabled = enabled ? 1 : 0;
			data.Cell = cell;

			while (index < casters.size() && data.Count < MaxCasters)
			{
				TechnoClass* caster = casters[index++];
				if (!caster)
				{
					continue;
				}
				data.Casters[data.Count++] = TargetClass(caster);
			}
			if (data.Count == 0)
			{
				break;
			}
			HouseClass* house = nullptr;
			for (uint8_t i = 0; i < data.Count && !house; ++i)
			{
				TechnoClass* candidate = data.Casters[i].As_Techno();
				if (candidate && candidate->Owner)
				{
					house = candidate->Owner;
				}
			}
			if (!house)
			{
				continue;
			}
			anyQueued = RaisePhobosSkillEvent(EventTypeExt::SkillCommand, house, data) || anyQueued;
		}
		return anyQueued;
	}

	void Respond(EventExt* pEvent)
	{
		if (!pEvent)
		{
			return;
		}
		auto* data = reinterpret_cast<EventData*>(pEvent->DataBuffer);
		if (static_cast<Command>(data->CommandKind) == Command::EjectContainerMember)
		{
			if (data->Count < 2)
			{
				return;
			}
			HouseClass* eventHouse = ResolveEventHouse(pEvent);
			TechnoClass* container = data->Casters[0].As_Techno();
			TechnoClass* member = data->Casters[1].As_Techno();
			if (!container || !member || !container->IsAlive || container->InLimbo
				|| !member->IsAlive
				|| (eventHouse && container->Owner != eventHouse))
			{
				return;
			}
			SkillStatus::EjectContainerMember(container, member, data->Enabled != 0);
			return;
		}
		const uint8_t count = data->Count > MaxCasters ? MaxCasters : data->Count;
		for (uint8_t i = 0; i < count; ++i)
		{
			TechnoClass* caster = data->Casters[i].As_Techno();
			if (!caster || !caster->IsAlive || caster->InLimbo)
			{
				continue;
			}
			ApplyCommand(SkillStatus::From(caster), data);
		}
	}
}
