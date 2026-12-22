#include "BombardTrajectory.h"

#include <Ext/Anim/Body.h>
#include <Ext/Bullet/Body.h>

std::unique_ptr<PhobosTrajectory> BombardTrajectoryType::CreateInstance(BulletClass* pBullet) const
{
	return std::make_unique<BombardTrajectory>(this, pBullet);
}

template<typename T>
void BombardTrajectoryType::Serialize(T& Stm)
{
	Stm
		.Process(this->Height)
		.Process(this->FallPercent)
		.Process(this->FallPercentShift)
		.Process(this->FallScatter_Max)
		.Process(this->FallScatter_Min)
		.Process(this->FallScatter_Linear)
		.Process(this->FallSpeed)
		.Process(this->FreeFallOnTarget)
		.Process(this->NoLaunch)
		.Process(this->TurningPointAnims)
		;
}

bool BombardTrajectoryType::Load(PhobosStreamReader& Stm, bool RegisterForChange)
{
	this->ActualTrajectoryType::Load(Stm, false);
	this->Serialize(Stm);
	return true;
}

bool BombardTrajectoryType::Save(PhobosStreamWriter& Stm) const
{
	this->ActualTrajectoryType::Save(Stm);
	const_cast<BombardTrajectoryType*>(this)->Serialize(Stm);
	return true;
}

void BombardTrajectoryType::Read(CCINIClass* const pINI, const char* pSection)
{
	this->PhobosTrajectoryType::Read(pINI, pSection);
	INI_EX exINI(pINI);

	// Actual
	this->RotateCoord.Read(exINI, pSection, "Trajectory.RotateCoord");
	this->OffsetCoord.Read(exINI, pSection, "Trajectory.OffsetCoord");
	this->AxisOfRotation.Read(exINI, pSection, "Trajectory.AxisOfRotation");
	this->LeadTimeMaximum.Read(exINI, pSection, "Trajectory.LeadTimeMaximum");
	this->LeadTimeCalculate.Read(exINI, pSection, "Trajectory.LeadTimeCalculate");
	this->EarlyDetonation.Read(exINI, pSection, "Trajectory.EarlyDetonation");
	this->DetonationHeight.Read(exINI, pSection, "Trajectory.DetonationHeight");
	this->DetonationDistance.Read(exINI, pSection, "Trajectory.DetonationDistance");
	this->TargetSnapDistance.Read(exINI, pSection, "Trajectory.TargetSnapDistance");

	// Bombard
	this->Height.Read(exINI, pSection, "Trajectory.Bombard.Height");
	this->Height = Math::max(0.0, this->Height);
	this->FallPercent.Read(exINI, pSection, "Trajectory.Bombard.FallPercent");
	this->FallPercentShift.Read(exINI, pSection, "Trajectory.Bombard.FallPercentShift");
	this->FallScatter_Max.Read(exINI, pSection, "Trajectory.Bombard.FallScatter.Max");
	this->FallScatter_Min.Read(exINI, pSection, "Trajectory.Bombard.FallScatter.Min");
	this->FallScatter_Linear.Read(exINI, pSection, "Trajectory.Bombard.FallScatter.Linear");
	this->FallSpeed.Read(exINI, pSection, "Trajectory.Bombard.FallSpeed");
	if (this->FallSpeed.isset()) this->FallSpeed = Math::max(0.001, this->FallSpeed);
	this->FreeFallOnTarget.Read(exINI, pSection, "Trajectory.Bombard.FreeFallOnTarget");
	this->NoLaunch.Read(exINI, pSection, "Trajectory.Bombard.NoLaunch");
	this->TurningPointAnims.Read(exINI, pSection, "Trajectory.Bombard.TurningPointAnims");
}

template<typename T>
void BombardTrajectory::Serialize(T& Stm)
{
	Stm
		.Process(this->Type)
		.Process(this->Height)
		.Process(this->FallPercent)
		.Process(this->IsFalling)
		.Process(this->ToFalling)
		.Process(this->InitialTargetCoord)
		.Process(this->RotateRadian)
		;
}

bool BombardTrajectory::Load(PhobosStreamReader& Stm, bool RegisterForChange)
{
	this->ActualTrajectory::Load(Stm, false);
	this->Serialize(Stm);
	return true;
}

bool BombardTrajectory::Save(PhobosStreamWriter& Stm) const
{
	this->ActualTrajectory::Save(Stm);
	const_cast<BombardTrajectory*>(this)->Serialize(Stm);
	return true;
}

void BombardTrajectory::OnUnlimbo()
{
	this->ActualTrajectory::OnUnlimbo();

	// Bombard
	const auto pBullet = this->Bullet;

	// use scaling since RandomRanged only support int
	this->FallPercent += ScenarioClass::Instance->Random.RandomRanged(0, static_cast<int>(200 * this->Type->FallPercentShift)) / 100.0;
	this->Height += std::lerp(pBullet->SourceCoords.Z, pBullet->TargetCoords.Z, std::clamp(this->FallPercent, 0.0, 1.0));

	// Record the initial target coordinates without offset
	this->InitialTargetCoord = pBullet->TargetCoords;

	// Special case: Set the target to the ground
	if (this->Type->DetonationDistance.Get() <= -BulletExt::Epsilon)
	{
		const auto pTarget = pBullet->Target;

		if (pTarget->AbstractFlags & AbstractFlags::Foot)
		{
			if (const auto pCell = MapClass::Instance.TryGetCellAt(pTarget->GetCoords()))
			{
				pBullet->Target = pCell;
				pBullet->TargetCoords = pCell->GetCoords();
			}
		}
	}

	// Waiting for launch trigger
	if (!BulletExt::Fetch(pBullet)->DispersedTrajectory)
		this->OpenFire();
}

bool BombardTrajectory::OnVelocityCheck()
{
	return this->BulletVelocityChange() || this->PhobosTrajectory::OnVelocityCheck();
}

TrajectoryCheckReturnType BombardTrajectory::OnDetonateUpdate(const CoordStruct& position)
{
	if (this->WaitStatus != TrajectoryWaitStatus::NowReady)
		return TrajectoryCheckReturnType::SkipGameCheck;
	else if (this->PhobosTrajectory::OnDetonateUpdate(position) == TrajectoryCheckReturnType::Detonate)
		return TrajectoryCheckReturnType::Detonate;

	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	this->RemainingDistance -= static_cast<int>(this->MovingSpeed);

	// Check the remaining travel distance of the bullet
	if (this->IsFalling && this->RemainingDistance < 0)
		return TrajectoryCheckReturnType::Detonate;

	// Close enough
	const double range = static_cast<double>(pType->DetonationDistance.Get());

	if (pBullet->TargetCoords.DistanceFromSquared(position) < range * range)
		return TrajectoryCheckReturnType::Detonate;

	// Height
	if (pType->DetonationHeight >= 0 && (pType->EarlyDetonation
		? ((position.Z - pBullet->SourceCoords.Z) > pType->DetonationHeight)
		: (this->IsFalling && (position.Z - pBullet->SourceCoords.Z) < pType->DetonationHeight)))
	{
		return TrajectoryCheckReturnType::Detonate;
	}

	return TrajectoryCheckReturnType::SkipGameCheck;
}

void BombardTrajectory::OpenFire()
{
	const auto pType = this->Type;

	// Wait, or launch immediately?
	if (!pType->NoLaunch || !pType->LeadTimeCalculate.Get(false) || !abstract_cast<FootClass*>(this->Bullet->Target))
		this->FireTrajectory();
	else
		this->WaitStatus = TrajectoryWaitStatus::JustUnlimbo;

	this->PhobosTrajectory::OpenFire();
}

void BombardTrajectory::FireTrajectory()
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	this->CalculateTargetCoords();

	if (!pType->NoLaunch)
	{
		const auto middleLocation = this->CalculateMiddleCoords();
		this->RemainingDistance += static_cast<int>(middleLocation.DistanceFrom(pBullet->SourceCoords));
		this->MovingVelocity = BulletExt::Coord2Vector(middleLocation - pBullet->SourceCoords);

		if (this->CalculateBulletVelocity(pType->Speed))
			BulletExt::Fetch(pBullet)->Status |= TrajectoryStatus::Detonate;

		// Rotate the selected angle
		if (std::abs(pType->RotateCoord) > BulletExt::Epsilon && this->CountOfBurst > 1)
			this->DisperseBurstSubstitution(this->RotateRadian);
	}
	else
	{
		const auto pBulletExt = BulletExt::Fetch(pBullet);
		this->ToFalling = true;
		this->IsFalling = true;
		auto middleLocation = CoordStruct::Empty;

		if (!pType->FreeFallOnTarget)
		{
			middleLocation = this->CalculateMiddleCoords();
			const double fallSpeed = pType->FallSpeed.Get(pType->Speed);
			this->RemainingDistance += static_cast<int>(pBullet->TargetCoords.DistanceFrom(middleLocation));
			this->MovingVelocity = BulletExt::Coord2Vector(pBullet->TargetCoords - middleLocation);

			if (this->CalculateBulletVelocity(fallSpeed))
				pBulletExt->Status |= TrajectoryStatus::Detonate;

			// Rotate the selected angle
			if (std::abs(pType->RotateCoord) > BulletExt::Epsilon && this->CountOfBurst > 1)
				this->DisperseBurstSubstitution(this->RotateRadian);
		}
		else
		{
			middleLocation = CoordStruct { pBullet->TargetCoords.X, pBullet->TargetCoords.Y, static_cast<int>(this->Height) };
			this->RemainingDistance += (middleLocation.Z - pBullet->TargetCoords.Z);
		}

		if (pBulletExt->LaserTrails.size())
		{
			for (const auto& pTrail : pBulletExt->LaserTrails)
				pTrail->LastLocation = middleLocation;
		}
		this->RefreshBulletLineTrail();

		pBullet->SetLocation(middleLocation);
		const auto pTechno = pBullet->Owner;
		const auto pOwner = pTechno ? pTechno->Owner : pBulletExt->FirerHouse;
		AnimExt::CreateRandomAnim(pType->TurningPointAnims, middleLocation, pTechno, pOwner, true);
	}
}

void BombardTrajectory::SetBulletNewTarget(AbstractClass* const pTarget)
{
	const auto pBullet = this->Bullet;
	pBullet->Target = pTarget;
	pBullet->TargetCoords = pTarget->GetCoords();

	if (this->Type->LeadTimeCalculate.Get(false) && !this->IsFalling)
		this->LastTargetCoord = pBullet->TargetCoords;
}

void BombardTrajectory::MultiplyBulletVelocity(const double ratio, const bool shouldDetonate)
{
	this->MovingVelocity *= ratio;
	this->MovingSpeed = this->MovingSpeed * ratio;

	// Only be truly detonated during the descent phase
	if (shouldDetonate && this->IsFalling)
		BulletExt::Fetch(this->Bullet)->Status |= TrajectoryStatus::Detonate;
}

CoordStruct BombardTrajectory::CalculateMiddleCoords()
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	const int length = ScenarioClass::Instance->Random.RandomRanged(pType->FallScatter_Min.Get(), pType->FallScatter_Max.Get());
	const double vectorX = (pBullet->TargetCoords.X - pBullet->SourceCoords.X) * this->FallPercent;
	const double vectorY = (pBullet->TargetCoords.Y - pBullet->SourceCoords.Y) * this->FallPercent;
	double scatterX = 0.0;
	double scatterY = 0.0;

	if (!pType->FallScatter_Linear)
	{
		const double angle = ScenarioClass::Instance->Random.RandomDouble() * Math::TwoPi;
		scatterX = length * Math::cos(angle);
		scatterY = length * Math::sin(angle);
	}
	else
	{
		const double vectorModule = Math::sqrt(vectorX * vectorX + vectorY * vectorY);

		if (vectorModule <= BulletExt::Epsilon)
		{
			scatterX = 0.0;
			scatterY = 0.0;
		}
		else
		{
			const double invVectorModule = 1.0 / vectorModule;
			scatterX = vectorY * invVectorModule * length;
			scatterY = vectorX * invVectorModule * length;

			if (ScenarioClass::Instance->Random.RandomRanged(0, 1))
				scatterX = -scatterX;
			else
				scatterY = -scatterY;
		}
	}

	return CoordStruct
		{
			pBullet->SourceCoords.X + static_cast<int>(vectorX + scatterX),
			pBullet->SourceCoords.Y + static_cast<int>(vectorY + scatterY),
			static_cast<int>(this->Height)
		};
}

void BombardTrajectory::CalculateTargetCoords()
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	auto& target = pBullet->TargetCoords;
	const auto& source = pBullet->SourceCoords;

	if (pType->NoLaunch)
		target += this->CalculateBulletLeadTime();

	// Calculate the orientation of the coordinate system
	this->RotateRadian = BulletExt::Get2DOpRadian(((target == source && pBullet->Owner) ? pBullet->Owner->GetCoords() : source), target);

	// Add the fixed offset value
	if (pType->OffsetCoord != CoordStruct::Empty)
		target += this->GetOnlyStableOffsetCoords(this->RotateRadian);

	// Add random offset value
	if (pBullet->Type->Inaccurate)
		target = this->GetInaccurateTargetCoords(target, BulletExt::GetScatterOffsets(pBullet, source, target));
}

CoordStruct BombardTrajectory::CalculateBulletLeadTime()
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;

	if (pType->LeadTimeCalculate.Get(false))
	{
		if (const auto pTarget = abstract_cast<FootClass*>(pBullet->Target))
		{
			const auto target = pTarget->GetCoords();
			const auto& source = pBullet->Location;

			// Solving trigonometric functions
			if (target != this->LastTargetCoord)
			{
				const auto extraOffsetCoord = target - this->LastTargetCoord;
				const auto targetSourceCoord = source - target;
				const auto lastSourceCoord = source - this->LastTargetCoord;

				if (pType->FreeFallOnTarget)
					return extraOffsetCoord * this->GetLeadTime(std::round(Math::sqrt(std::abs(2 * (this->Height - target.Z) / BulletTypeExt::GetAdjustedGravity(pBullet->Type)))));

				if (pType->NoLaunch)
					return extraOffsetCoord * this->GetLeadTime(std::round((this->Height - target.Z) / pType->FallSpeed.Get(pType->Speed)));

				const double distanceSquared = targetSourceCoord.MagnitudeSquared();
				const double targetSpeedSquared = extraOffsetCoord.MagnitudeSquared();

				const double crossFactor = lastSourceCoord.CrossProduct(targetSourceCoord).MagnitudeSquared();
				const double verticalDistanceSquared = crossFactor / targetSpeedSquared;

				const double horizonDistanceSquared = distanceSquared - verticalDistanceSquared;
				const double horizonDistance = Math::sqrt(horizonDistanceSquared);
				const double fallSpeed = pType->FallSpeed.Get(pType->Speed);

				// Calculate using vertical distance
				if (horizonDistance < BulletExt::Epsilon)
					return extraOffsetCoord * this->GetLeadTime(std::round(Math::sqrt(verticalDistanceSquared) / fallSpeed));

				const double targetSpeed = Math::sqrt(targetSpeedSquared);
				const double straightSpeedSquared = fallSpeed * fallSpeed;
				const double baseFactor = straightSpeedSquared - targetSpeedSquared;

				// When the target is moving away, provide an additional frame of correction
				const int extraTime = distanceSquared >= lastSourceCoord.MagnitudeSquared() ? 2 : 1;

				// Linear equation solving
				if (std::abs(baseFactor) < BulletExt::Epsilon)
					return extraOffsetCoord * this->GetLeadTime(static_cast<int>(distanceSquared / (2 * horizonDistance * targetSpeed)) + extraTime);

				const double squareFactor = baseFactor * verticalDistanceSquared + straightSpeedSquared * horizonDistanceSquared;

				// Is there a solution?
				if (squareFactor > BulletExt::Epsilon)
				{
					const double minusFactor = -(horizonDistance * targetSpeed);
					const double factor = Math::sqrt(squareFactor);
					const double invBaseFactor = 1.0 / baseFactor;
					const int travelTimeM = static_cast<int>((minusFactor - factor) * invBaseFactor);
					const int travelTimeP = static_cast<int>((minusFactor + factor) * invBaseFactor);

					if (travelTimeM > 0)
						return extraOffsetCoord * this->GetLeadTime((travelTimeP > 0 ? Math::min(travelTimeM, travelTimeP) : travelTimeM) + extraTime);
					else if (travelTimeP > 0)
						return extraOffsetCoord * this->GetLeadTime(travelTimeP + extraTime);
				}
			}
		}
	}

	return CoordStruct::Empty;
}

bool BombardTrajectory::BulletVelocityChange()
{
	if (!this->IsFalling)
	{
		if (this->ToFalling)
		{
			this->IsFalling = true;
			this->RemainingDistance = 1;
			const auto pBullet = this->Bullet;
			const auto pType = this->Type;
			const auto pTarget = pBullet->Target;
			auto middleLocation = CoordStruct::Empty;

			if (!pType->FreeFallOnTarget)
			{
				if (pType->LeadTimeCalculate.Get(false) && abstract_cast<FootClass*>(pTarget))
					pBullet->TargetCoords += pTarget->GetCoords() - this->InitialTargetCoord + this->CalculateBulletLeadTime();

				middleLocation = pBullet->Location;
				const double fallSpeed = pType->FallSpeed.Get(pType->Speed);
				this->MovingVelocity = BulletExt::Coord2Vector(pBullet->TargetCoords - middleLocation);

				if (this->CalculateBulletVelocity(fallSpeed))
					return true;

				// Rotate the selected angle
				if (std::abs(pType->RotateCoord) > BulletExt::Epsilon && this->CountOfBurst > 1)
					this->DisperseBurstSubstitution(this->RotateRadian);

				this->RemainingDistance += static_cast<int>(pBullet->TargetCoords.DistanceFrom(middleLocation));
			}
			else
			{
				if (pType->LeadTimeCalculate.Get(false) && abstract_cast<FootClass*>(pTarget))
					pBullet->TargetCoords += pTarget->GetCoords() - this->InitialTargetCoord + this->CalculateBulletLeadTime();

				middleLocation.X = pBullet->TargetCoords.X;
				middleLocation.Y = pBullet->TargetCoords.Y;
				middleLocation.Z = pBullet->Location.Z;

				this->MovingSpeed = 0;
				this->MovingVelocity = BulletVelocity::Empty;
				this->RemainingDistance += pBullet->Location.Z - MapClass::Instance.GetCellFloorHeight(middleLocation);
			}

			const auto pBulletExt = BulletExt::Fetch(pBullet);

			if (pBulletExt->LaserTrails.size())
			{
				for (const auto& pTrail : pBulletExt->LaserTrails)
					pTrail->LastLocation = middleLocation;
			}
			this->RefreshBulletLineTrail();

			pBullet->SetLocation(middleLocation);
			const auto pTechno = pBullet->Owner;
			const auto pOwner = pTechno ? pTechno->Owner : pBulletExt->FirerHouse;
			AnimExt::CreateRandomAnim(pType->TurningPointAnims, middleLocation, pTechno, pOwner, true);
		}
		else if (this->RemainingDistance < this->MovingSpeed)
		{
			this->ToFalling = true;
			const auto pTarget = this->Bullet->Target;

			if (this->Type->LeadTimeCalculate.Get(false) && abstract_cast<FootClass*>(pTarget))
				this->LastTargetCoord = pTarget->GetCoords();
		}
	}
	else if (this->Type->FreeFallOnTarget)
	{
		this->MovingSpeed += BulletTypeExt::GetAdjustedGravity(this->Bullet->Type);
		this->MovingVelocity.Z = -this->MovingSpeed;
	}

	return false;
}

void BombardTrajectory::RefreshBulletLineTrail()
{
	const auto pBullet = this->Bullet;

	if (const auto pLineTrailer = pBullet->LineTrailer)
	{
		pLineTrailer->~LineTrail(); // Should not use GameDelete(pLineTrailer);
		pBullet->LineTrailer = nullptr;
	}

	const auto pType = pBullet->Type;

	if (pType->UseLineTrail)
	{
		const auto pLineTrailer = GameCreate<LineTrail>();
		pBullet->LineTrailer = pLineTrailer;

		if (RulesClass::Instance->LineTrailColorOverride != ColorStruct { 0, 0, 0 })
			pLineTrailer->Color = RulesClass::Instance->LineTrailColorOverride;
		else
			pLineTrailer->Color = pType->LineTrailColor;

		pLineTrailer->SetDecrement(pType->LineTrailColorDecrement);
		pLineTrailer->Owner = pBullet;
	}
}
