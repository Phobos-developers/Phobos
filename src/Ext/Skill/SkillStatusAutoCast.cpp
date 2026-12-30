#include "SkillStatusInternal.h"

using namespace SkillStatusDetail;

void SkillStatus::ProcessAutoCast()
{
	if (!this->pTechno)
	{
		return;
	}

	BuildingClass* const asBuilding = abstract_cast<BuildingClass*>(this->pTechno);
	const bool hasManualBuildingAttack = asBuilding
		&& asBuilding->Occupants.Count > 0
		&& asBuilding->Target != nullptr
		&& asBuilding->CurrentMission == Mission::Attack
		&& this->HasAnyOccupantSkillChannel();
	if (this->AutoCastEnabledCount <= 0 && !hasManualBuildingAttack)
	{
		return;
	}

	const CoordStruct myPos = asBuilding
		? asBuilding->GetCenterCoords() : this->pTechno->GetCoords();
	const CellStruct myCell = CellClass::Coord2Cell(myPos);
	TechnoClass* const focusedTarget = abstract_cast<TechnoClass*>(this->pTechno->Target);

	std::vector<uint64_t> autoCastSkillIds{};
	autoCastSkillIds.reserve(this->Runtimes.size());
	for (const auto& entry : this->Runtimes)
	{
		autoCastSkillIds.push_back(entry.first);
	}

	// Casting can synchronously grant/revoke skills (AE SkillEffect) and rebuild
	// ExtraChannels, so iterate a snapshot and re-validate after every cast.
	for (const uint64_t skillId : autoCastSkillIds)
	{
		auto runtimeIt = this->Runtimes.find(skillId);
		if (runtimeIt == this->Runtimes.end())
		{
			continue;
		}
		SkillRuntime& runtime = runtimeIt->second;
		SkillTypeData* data = runtime.Data
			? runtime.Data : SkillTypeRegistry::Get(skillId);
		if (!data)
		{
			continue;
		}
		const bool runtimeHasOccupantChannel = asBuilding && (
			runtime.Source == SkillChannelSource::Occupant
			|| std::any_of(runtime.ExtraChannels.begin(), runtime.ExtraChannels.end(),
				[](const SkillRuntimeChannel& ch) { return ch.Source == SkillChannelSource::Occupant; }));
		if (!runtime.AutoCastEnabled && !(hasManualBuildingAttack && runtimeHasOccupantChannel))
		{
			continue;
		}

		if (IsProductionSkill(data))
		{
			if (this->Pending.Active)
			{
				continue;
			}
			if (runtime.AutoCastTimer <= 0)
			{
				runtime.AutoCastTimer = std::max(1, data->AutoCastInterval);
				if (!this->HasProductionOrder(skillId)
					&& this->GetProductionOrderCount(skillId) == 0
					&& this->GetProductionReadyCount(skillId) == 0
					&& !this->IsProductionQueueBusy(data->QueueName)
					&& !this->IsProductionQueueHeld(data->QueueName))
				{
					this->AddProductionOrder(skillId, false);
				}
			}
			continue;
		}

		const bool isInstantNonBlocking =
			data->Windup.Duration <= 0
			&& !data->Channel.Infinite && data->Channel.Duration <= 0
			&& data->Cast.Duration <= 0
			&& (data->Type == SkillType::Self
				|| (asBuilding && !this->pTechno->HasTurret())
				|| data->GetAimSettings().Weapon.OmniFire);

		const int channelCount = runtime.InstanceCount();
		if (this->Pending.Active && (!isInstantNonBlocking || channelCount <= 1))
		{
			if (!asBuilding || !isInstantNonBlocking)
			{
				continue;
			}
		}

		const SkillAvailability availability = this->EvaluateAvailabilityRaw(data);
		if (availability != SkillAvailability::Available
			|| !this->CheckPreconditions(data))
		{
			continue;
		}

		for (int chIdx = 0; chIdx < runtime.InstanceCount(); ++chIdx)
		{
			const bool isOccupantChannel = asBuilding
				&& GetChannelSource(runtime, chIdx) == SkillChannelSource::Occupant;
			const bool manualAttackForChannel = hasManualBuildingAttack && isOccupantChannel;
			if (!runtime.AutoCastEnabled && !manualAttackForChannel)
			{
				continue;
			}

			const int chCooldown = runtime.Ch(chIdx).Cooldown;
			int& chTimer = runtime.Ch(chIdx).AutoCastTimer;
			const int chCharges = runtime.Ch(chIdx).ChargeCount;

			if (!manualAttackForChannel)
			{
				if (chTimer > 0)
				{
					continue;
				}
				chTimer = std::max(1, data->AutoCastInterval);
			}

			if (chCooldown > 0 || (data->MaxCharges > 0 && chCharges <= 0)
				|| !this->CanPay(data))
			{
				continue;
			}

			if (this->Pending.Active && !isInstantNonBlocking)
			{
				return;
			}

			// Direct manual attack command on garrisoned building (`MISSION_ATTACK` + `TarCom`):
			// supports enemy units, Ctrl force-fire on allies/neutrals/trees, and Ctrl ground cells!
			if (manualAttackForChannel && data->Type == SkillType::Target
				&& CanOccupantSkillEngageTarget(asBuilding, data, asBuilding->Target, true, true))
			{
				AbstractClass* manualTarget = asBuilding->Target;
				const CoordStruct manualCoords = manualTarget->GetCoords();
				const CellStruct manualCell = CellClass::Coord2Cell(manualCoords);
				const uint8_t manualKind = abstract_cast<ObjectClass*>(manualTarget) ? 2 : 1;
				{
					SkillCastContextScope castScope(this->Ctx, SkillCastContext{
						chIdx, GetChannelSlotHint(runtime, chIdx, this->pTechno), true });
					this->ExecuteCast(skillId, manualKind, manualCell, TargetClass(manualTarget), true);
				}
				if (this->GetRuntime(skillId) != &runtime)
				{
					break;
				}
				if (chIdx < runtime.InstanceCount())
				{
					ChannelAutoCastTimerRef(runtime, chIdx) = std::max(1, data->AutoCastInterval);
				}
				if (this->Pending.Active && !isInstantNonBlocking)
				{
					return;
				}
				continue;
			}
			if (!runtime.AutoCastEnabled)
			{
				continue;
			}

			if (data->Type == SkillType::Self)
			{
				{
					SkillCastContextScope castScope(this->Ctx, SkillCastContext{
						chIdx, GetChannelSlotHint(runtime, chIdx, this->pTechno), false });
					this->ExecuteCast(skillId, 0, myCell, TargetClass(), true);
				}
				if (this->GetRuntime(skillId) != &runtime)
				{
					break;
				}
				if (this->Pending.Active && !isInstantNonBlocking)
				{
					return;
				}
				continue;
			}

			if (!data->HasBuildingEffect() && !data->AllowAir && !data->AllowGroundTarget)
			{
				break;
			}

			if (data->GlobalRange)
			{
				break;
			}

			const bool aiAutoCast = data->AutoCastForAI
				&& this->pTechno && this->pTechno->Owner
				&& !this->pTechno->Owner->IsControlledByHuman();
			int range = aiAutoCast ? data->Range
				: (data->AutoCastRange != 0 ? data->AutoCastRange : data->Range);
			if (range == 0)
			{
				break;
			}
			if (range > 0 && asBuilding
				&& GetChannelSource(runtime, chIdx) == SkillChannelSource::Occupant)
			{
				range += GetBuildingOccupyRangeBonusCells(asBuilding);
			}

			TechnoClass* bestTarget = nullptr;
			long long bestDistance = 0;
			const bool unlimitedRange = range < 0;
			const long long maxRange = static_cast<long long>(range) * 256;
			const long long minRange = static_cast<long long>(data->MinRange) * 256;
			const bool autoCastMarks = data->AutoCastTargetFilter.HasMarks();
			const bool targetMarks = data->Type == SkillType::Target
				&& data->TargetFilter.HasMarks();
			const bool shareMarks = autoCastMarks && targetMarks;
			std::vector<std::string> marksBuffer{};
			auto considerTarget = [&](TechnoClass* target)
			{
				if (!target || target == this->pTechno || !target->IsAlive || target->InLimbo)
				{
					return;
				}

				if (data->HasBuildingEffect())
				{
					if (!abstract_cast<BuildingClass*>(target))
					{
						return;
					}
				}
				else
				{
					const bool airborne = target->IsInAir();
					if ((airborne && !data->AllowAir) || (!airborne && !data->AllowGroundTarget))
					{
						return;
					}
				}

				if (!data->AutoCastTargetFilter.CanAffectHouse(this->pTechno->Owner, target->Owner)
					|| !data->AutoCastTargetFilter.CanAffectType(target))
				{
					return;
				}
				const CoordStruct targetPos = target->GetCoords();
				const long long dx = static_cast<long long>(targetPos.X) - myPos.X;
				const long long dy = static_cast<long long>(targetPos.Y) - myPos.Y;
				const long long distance = dx * dx + dy * dy;
				if (!unlimitedRange && distance > maxRange * maxRange)
				{
					return;
				}
				if (data->MinRange > 0 && distance < minRange * minRange)
				{
					return;
				}
				if (bestTarget && distance >= bestDistance)
				{
					return;
				}
				if (autoCastMarks)
				{
					marksBuffer.clear();
					SkillPhobosAE::GetMarks(target, marksBuffer);
					if (!data->AutoCastTargetFilter.OnMark(marksBuffer))
					{
						return;
					}
				}
				if (data->Type == SkillType::Target
					&& !this->IsValidTargetWithMarks(skillId, target,
						shareMarks ? &marksBuffer : nullptr))
				{
					return;
				}

				if (!bestTarget || distance < bestDistance)
				{
					bestTarget = target;
					bestDistance = distance;
				}
			};

			if (focusedTarget)
			{
				considerTarget(focusedTarget);
			}

			if (!bestTarget)
			{
				if (unlimitedRange)
				{
					if (true)
					{
						for (int i = 0; i < TechnoClass::Array.Count; ++i)
						{
							considerTarget(TechnoClass::Array.GetItem(i));
						}
					}
				}
				else
				{
					for (CellSpreadEnumerator it(static_cast<size_t>(range)); it; ++it)
					{
						CellStruct cell = myCell;
						cell.X = static_cast<short>(myCell.X + (*it).X);
						cell.Y = static_cast<short>(myCell.Y + (*it).Y);
						CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
						if (!pCell)
						{
							continue;
						}

						for (ObjectClass* object = pCell->FirstObject; object; object = object->NextObject)
						{
							considerTarget(abstract_cast<TechnoClass*>(object));
						}
					}
				}
			}

			if (bestTarget)
			{
				const CellStruct targetCell = CellClass::Coord2Cell(bestTarget->GetCoords());
				{
					SkillCastContextScope castScope(this->Ctx, SkillCastContext{
						chIdx, GetChannelSlotHint(runtime, chIdx, this->pTechno), false });
					if (isInstantNonBlocking && (channelCount > 1 || asBuilding))
					{
						this->ExecuteCast(skillId, 2, targetCell, TargetClass(bestTarget), true);
					}
					else
					{
						this->RequestCast(skillId, 2, targetCell, TargetClass(bestTarget), true);
					}
				}
				if (this->GetRuntime(skillId) != &runtime)
				{
					break;
				}
				if (this->Pending.Active && !isInstantNonBlocking)
				{
					return;
				}
			}
		}
	}
}
