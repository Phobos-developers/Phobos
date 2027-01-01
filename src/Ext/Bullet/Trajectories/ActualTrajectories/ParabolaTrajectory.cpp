#include "ParabolaTrajectory.h"

#include <Ext/Bullet/Body.h>
#include <Ext/WarheadType/Body.h>

namespace detail
{
	template <>
	inline bool read<ParabolaFireMode>(ParabolaFireMode& value, INI_EX& parser, const char* pSection, const char* pKey)
	{
		if (parser.ReadString(pSection, pKey))
		{
			static std::pair<const char*, ParabolaFireMode> FlagNames[] =
			{
				{"Speed", ParabolaFireMode::Speed},
				{"Height", ParabolaFireMode::Height},
				{"Angle", ParabolaFireMode::Angle},
				{"SpeedAndHeight", ParabolaFireMode::SpeedAndHeight},
				{"HeightAndAngle", ParabolaFireMode::HeightAndAngle},
				{"SpeedAndAngle", ParabolaFireMode::SpeedAndAngle},
			};
			for (auto [name, flag] : FlagNames)
			{
				if (_strcmpi(parser.value(), name) == 0)
				{
					value = flag;
					return true;
				}
			}
			Debug::INIParseFailed(pSection, pKey, parser.value(), "Expected a new parabola fire mode");
		}

		return false;
	}
}

std::unique_ptr<PhobosTrajectory> ParabolaTrajectoryType::CreateInstance(BulletClass* pBullet) const
{
	return std::make_unique<ParabolaTrajectory>(this, pBullet);
}

template<typename T>
void ParabolaTrajectoryType::Serialize(T& Stm)
{
	Stm
		.Process(this->OpenFireMode)
		.Process(this->ThrowHeight)
		.Process(this->LaunchAngle)
		.Process(this->DetonationAngle)
		.Process(this->BounceTimes)
		.Process(this->BounceOnTarget)
		.Process(this->BounceOnHouses)
		.Process(this->BounceDetonate)
		.Process(this->BounceAttenuation)
		.Process(this->BounceCoefficient)
		;
}

bool ParabolaTrajectoryType::Load(PhobosStreamReader& Stm, bool RegisterForChange)
{
	this->ActualTrajectoryType::Load(Stm, false);
	this->Serialize(Stm);
	return true;
}

bool ParabolaTrajectoryType::Save(PhobosStreamWriter& Stm) const
{
	this->ActualTrajectoryType::Save(Stm);
	const_cast<ParabolaTrajectoryType*>(this)->Serialize(Stm);
	return true;
}

void ParabolaTrajectoryType::Read(CCINIClass* const pINI, const char* pSection)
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

	// Parabola
	this->OpenFireMode.Read(exINI, pSection, "Trajectory.Parabola.OpenFireMode");
	this->ThrowHeight.Read(exINI, pSection, "Trajectory.Parabola.ThrowHeight");
	this->LaunchAngle.Read(exINI, pSection, "Trajectory.Parabola.LaunchAngle");
	this->DetonationAngle.Read(exINI, pSection, "Trajectory.Parabola.DetonationAngle");
	this->BounceTimes.Read(exINI, pSection, "Trajectory.Parabola.BounceTimes");
	this->BounceOnTarget.Read(exINI, pSection, "Trajectory.Parabola.BounceOnTarget");
	this->BounceOnHouses.Read(exINI, pSection, "Trajectory.Parabola.BounceOnHouses");
	this->BounceDetonate.Read(exINI, pSection, "Trajectory.Parabola.BounceDetonate");
	this->BounceAttenuation.Read(exINI, pSection, "Trajectory.Parabola.BounceAttenuation");
	this->BounceCoefficient.Read(exINI, pSection, "Trajectory.Parabola.BounceCoefficient");
}

template<typename T>
void ParabolaTrajectory::Serialize(T& Stm)
{
	Stm
		.Process(this->Type)
		.Process(this->ThrowHeight)
		.Process(this->BounceTimes)
		.Process(this->LastVelocity)
		;
}

bool ParabolaTrajectory::Load(PhobosStreamReader& Stm, bool RegisterForChange)
{
	this->ActualTrajectory::Load(Stm, false);
	this->Serialize(Stm);
	return true;
}

bool ParabolaTrajectory::Save(PhobosStreamWriter& Stm) const
{
	this->ActualTrajectory::Save(Stm);
	const_cast<ParabolaTrajectory*>(this)->Serialize(Stm);
	return true;
}

void ParabolaTrajectory::OnUnlimbo()
{
	this->ActualTrajectory::OnUnlimbo();

	// Parabola
	this->RemainingDistance = INT_MAX;
	const auto pBullet = this->Bullet;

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

bool ParabolaTrajectory::OnVelocityCheck()
{
	const auto pBullet = this->Bullet;

	// Affected by gravity
	this->MovingVelocity.Z -= BulletTypeExt::GetAdjustedGravity(pBullet->Type);
	this->MovingSpeed = this->MovingVelocity.Magnitude();

	// Adopting independent logic
	double ratio = 1.0;

	enum class VelocityCheckType : unsigned char
	{
		SkipCheck = 0,
		CanBounce = 1,
		Detonate = 2
	};

	VelocityCheckType velocityCheck = VelocityCheckType::SkipCheck;

	const auto pBulletExt = BulletExt::Fetch(pBullet);
	const auto pBulletTypeExt = pBulletExt->TypeExtData;
	const bool checkThrough = (!pBulletTypeExt->ThroughBuilding || !pBulletTypeExt->ThroughVehicles);
	const double velocity = BulletExt::Get2DVelocity(this->MovingVelocity);

	// Low speed with checkSubject was already done well
	if (velocity < Unsorted::LeptonsPerCell)
	{
		// Blocked by obstacles?
		if (checkThrough)
		{
			const auto pFirer = pBullet->Owner;
			const auto pOwner = pFirer ? pFirer->Owner : pBulletExt->FirerHouse;

			// Check for additional obstacles on the ground
			if (pBulletExt->CheckThroughAndSubjectInCell(MapClass::Instance.GetCellAt(pBullet->Location), pOwner))
			{
				if (velocity > PhobosTrajectory::LowSpeedOffset)
					ratio = (PhobosTrajectory::LowSpeedOffset / velocity);

				velocityCheck = VelocityCheckType::Detonate;
			}
		}

		// Check whether about to fall into the ground
		if (this->BounceTimes > 0 || std::abs(this->MovingVelocity.Z) > Unsorted::CellHeight)
		{
			const auto theTargetCoords = pBullet->Location + BulletExt::Vector2Coord(this->MovingVelocity);
			const int cellHeight = MapClass::Instance.GetCellFloorHeight(theTargetCoords);

			// Check whether the height of the ground is about to exceed the height of the projectile
			if (cellHeight >= theTargetCoords.Z)
			{
				// How much reduction is needed to calculate the velocity vector
				const double newRatio = std::abs((pBullet->Location.Z - cellHeight) / this->MovingVelocity.Z);

				// Only when the proportion is smaller, it needs to be recorded
				if (ratio > newRatio)
					ratio = newRatio;

				velocityCheck = VelocityCheckType::CanBounce;
			}
		}
	}
	else
	{
		// When in high speed, it's necessary to check each cell on the path that the next frame will pass through
		double locationDistance = 0.0;
		const auto pBulletType = pBullet->Type;

		// Anyway, at least check the ground
		const auto& theSourceCoords = pBullet->Location;
		const auto theTargetCoords = theSourceCoords + BulletExt::Vector2Coord(this->MovingVelocity);
		const auto pFirer = pBullet->Owner;
		const auto pOwner = pFirer ? pFirer->Owner : pBulletExt->FirerHouse;

		// No need to use these variables anymore
		{
			const auto pSourceCell = MapClass::Instance.GetCellAt(theSourceCoords);
			const auto pTargetCell = MapClass::Instance.GetCellAt(theTargetCoords);
			const auto sourceCell = pSourceCell->MapCoords;
			const auto targetCell = pTargetCell->MapCoords;
			const bool subjectToWCS = pBulletType->SubjectToWalls || pBulletType->SubjectToCliffs || pBulletTypeExt->SubjectToSolid;
			const bool checkLevel = !pBulletTypeExt->SubjectToLand.isset() && !pBulletTypeExt->SubjectToWater.isset();
			const auto cellDist = sourceCell - targetCell;
			const auto cellPace = CellStruct { static_cast<short>(std::abs(cellDist.X)), static_cast<short>(std::abs(cellDist.Y)) };

			// Take big steps as much as possible to reduce check times, just ensure that each cell is inspected
			auto largePace = static_cast<size_t>(Math::max(cellPace.X, cellPace.Y));
			const auto stepCoord = !largePace ? CoordStruct::Empty : (theTargetCoords - theSourceCoords) * (1.0 / largePace);
			auto curCoord = theSourceCoords;
			auto pCurCell = pSourceCell;
			auto pLastCell = MapClass::Instance.GetCellAt(pBullet->LastMapCoords);

			// Check one by one towards the direction of the next frame's position
			for (size_t i = 0; i < largePace; ++i)
			{
				if ((checkThrough && pBulletExt->CheckThroughAndSubjectInCell(pCurCell, pOwner)) // Blocked by obstacles?
					|| (subjectToWCS && TrajectoryHelper::GetObstacle(pSourceCell, pTargetCell, pLastCell, curCoord, pBulletType, pOwner)) // Impact on the wall/cliff/solid?
					|| (checkLevel ? (pBulletType->Level && pCurCell->IsOnFloor()) // Level or above land/water?
						: ((pCurCell->LandType == LandType::Water || pCurCell->LandType == LandType::Beach)
							? (pBulletTypeExt->SubjectToWater.Get(false) && pBulletTypeExt->SubjectToWater_Detonate)
							: (pBulletTypeExt->SubjectToLand.Get(false) && pBulletTypeExt->SubjectToLand_Detonate))))
				{
					locationDistance = BulletExt::Get2DDistance(curCoord, theSourceCoords);
					velocityCheck = VelocityCheckType::Detonate;
					break;
				}
				else if (curCoord.Z < MapClass::Instance.GetCellFloorHeight(curCoord)) // Below ground level?
				{
					locationDistance = BulletExt::Get2DDistance(curCoord, theSourceCoords);
					velocityCheck = VelocityCheckType::CanBounce;
					break;
				}

				// There are no obstacles, continue to check the next cell
				curCoord += stepCoord;
				pLastCell = pCurCell;
				pCurCell = MapClass::Instance.GetCellAt(curCoord);
			}
		}

		// Check whether ignore firestorm wall before searching
		if (!pBulletType->IgnoresFirestorm)
		{
			const auto fireStormCoords = MapClass::Instance.FindFirstFirestorm(theSourceCoords, theTargetCoords, pOwner);

			// Not empty when firestorm wall exists
			if (fireStormCoords != CoordStruct::Empty)
			{
				const double distance = BulletExt::Get2DDistance(fireStormCoords, theSourceCoords);

				// Only record when the ratio is smaller
				if (velocityCheck == VelocityCheckType::SkipCheck || distance < locationDistance)
				{
					locationDistance = distance;
					velocityCheck = VelocityCheckType::Detonate;
				}
			}
		}

		// Let the distance slightly exceed
		ratio = (locationDistance + PhobosTrajectory::LowSpeedOffset) / velocity;
	}

	// No need for change
	if (velocityCheck == VelocityCheckType::SkipCheck)
		return false;

	// Detonates itself in the next frame
	if (velocityCheck == VelocityCheckType::Detonate)
	{
		this->MultiplyBulletVelocity(ratio, true);
		return false;
	}

	// Bounce in the next frame
	this->LastVelocity = this->MovingVelocity;
	this->MultiplyBulletVelocity(ratio, false);
	return false;
}

TrajectoryCheckReturnType ParabolaTrajectory::OnDetonateUpdate(const CoordStruct& position)
{
	if (this->WaitStatus != TrajectoryWaitStatus::NowReady)
		return TrajectoryCheckReturnType::SkipGameCheck;
	else if (this->PhobosTrajectory::OnDetonateUpdate(position) == TrajectoryCheckReturnType::Detonate)
		return TrajectoryCheckReturnType::Detonate;

	const auto pBullet = this->Bullet;
	const auto pType = this->Type;

	// Close enough
	const double range = static_cast<double>(pType->DetonationDistance.Get());

	if (pBullet->TargetCoords.DistanceFromSquared(position) < range * range)
		return TrajectoryCheckReturnType::Detonate;

	// Height
	if (pType->DetonationHeight >= 0 && (pType->EarlyDetonation
		? ((position.Z - pBullet->SourceCoords.Z) > pType->DetonationHeight)
		: (this->MovingVelocity.Z < BulletExt::Epsilon && (position.Z - pBullet->SourceCoords.Z) < pType->DetonationHeight)))
	{
		return TrajectoryCheckReturnType::Detonate;
	}

	// Angle
	if (std::abs(pType->DetonationAngle) < BulletExt::Epsilon)
	{
		if (this->MovingVelocity.Z < BulletExt::Epsilon)
			return TrajectoryCheckReturnType::Detonate;
	}
	else if (std::abs(pType->DetonationAngle) < 90.0)
	{
		const double velocity = BulletExt::Get2DVelocity(this->MovingVelocity);

		if (velocity > BulletExt::Epsilon)
		{
			if ((this->MovingVelocity.Z / velocity) < Math::tan(pType->DetonationAngle * Math::Pi / 180.0))
				return TrajectoryCheckReturnType::Detonate;
		}
		else if (pType->DetonationAngle > BulletExt::Epsilon || this->MovingVelocity.Z < BulletExt::Epsilon)
		{
			return TrajectoryCheckReturnType::Detonate;
		}
	}

	const auto pCell = MapClass::Instance.TryGetCellAt(position);

	// Bounce
	if (!pCell || ((BulletExt::Fetch(pBullet)->Status & TrajectoryStatus::Bounce) && this->CalculateBulletVelocityAfterBounce(pCell, position)))
		return TrajectoryCheckReturnType::Detonate;

	return TrajectoryCheckReturnType::SkipGameCheck;
}

void ParabolaTrajectory::OnPreDetonate()
{
	const auto pBullet = this->Bullet;

	// If the speed is too fast, it may smash through the floor
	const int cellHeight = MapClass::Instance.GetCellFloorHeight(pBullet->Location);

	if (pBullet->Location.Z < cellHeight)
		pBullet->SetLocation(CoordStruct{ pBullet->Location.X, pBullet->Location.Y, cellHeight });

	this->ActualTrajectory::OnPreDetonate();
}

void ParabolaTrajectory::OpenFire()
{
	// Wait, or launch immediately?
	if (!this->Type->LeadTimeCalculate.Get(false) || !abstract_cast<FootClass*>(this->Bullet->Target))
		this->FireTrajectory();
	else
		this->WaitStatus = TrajectoryWaitStatus::JustUnlimbo;

	this->PhobosTrajectory::OpenFire();
}

void ParabolaTrajectory::FireTrajectory()
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	auto& target = pBullet->TargetCoords;
	auto& source = pBullet->SourceCoords;
	const auto pTarget = pBullet->Target;

	if (pTarget)
		target = pTarget->GetCoords();

	// Calculate the orientation of the coordinate system
	const double rotateRadian = BulletExt::Get2DOpRadian(((target == source && pBullet->Owner) ? pBullet->Owner->GetCoords() : source), target);

	// Add the fixed offset value
	if (pType->OffsetCoord != CoordStruct::Empty)
		target += this->GetOnlyStableOffsetCoords(rotateRadian);

	// Add random offset value
	if (pBullet->Type->Inaccurate)
		target = this->GetInaccurateTargetCoords(target, BulletExt::GetScatterOffsets(pBullet, source, target));

	// Non positive gravity is not accepted
	const double gravity = BulletTypeExt::GetAdjustedGravity(pBullet->Type);

	if (gravity <= BulletExt::Epsilon)
	{
		BulletExt::Fetch(pBullet)->Status |= TrajectoryStatus::Detonate;
		return;
	}

	// Calculate the firing velocity vector of the bullet
	if (pType->LeadTimeCalculate.Get(false) && abstract_cast<FootClass*>(pTarget) && pTarget->GetCoords() != this->LastTargetCoord)
		this->CalculateBulletVelocityLeadTime(source, gravity);
	else
		this->CalculateBulletVelocityRightNow(source, gravity);

	this->MovingSpeed = this->MovingVelocity.Magnitude();

	// Rotate the selected angle
	if (std::abs(pType->RotateCoord) > BulletExt::Epsilon && this->CountOfBurst > 1)
		this->DisperseBurstSubstitution(rotateRadian);
}

void ParabolaTrajectory::MultiplyBulletVelocity(const double ratio, const bool shouldDetonate)
{
	if (ratio < 1.0)
	{
		this->MovingVelocity *= ratio;
		this->MovingSpeed = this->MovingSpeed * ratio;
	}

	// Is it detonating or bouncing?
	BulletExt::Fetch(this->Bullet)->Status |= (shouldDetonate || this->BounceTimes <= 0) ? TrajectoryStatus::Detonate : TrajectoryStatus::Bounce;
}

void ParabolaTrajectory::CalculateBulletVelocityLeadTime(const CoordStruct& source, const double gravity)
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;
	const auto target = pBullet->Target->GetCoords();
	const auto offset = pBullet->TargetCoords - target;

	switch (pType->OpenFireMode)
	{
	case ParabolaFireMode::Height: // Fixed max height and aim at the target
	{
		// Step 1: Using Newton Iteration Method to determine the time of encounter between the projectile and the target
		const double meetTime = this->GetLeadTime(this->SearchFixedHeightMeetTime(source, target, offset, gravity));

		// Step 2: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 3: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 4: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = pBullet->TargetCoords.Z;
		const int maxHeight = destinationCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 5: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight)) + gravity / 2;

		// Step 6: Calculate the total time it takes for the projectile to meet the target using the heights of the ascending and descending phases
		const double invGravity = 1.0 / gravity;
		const double time = Math::sqrt(2 * (maxHeight - sourceHeight) * invGravity) + Math::sqrt(2 * (maxHeight - targetHeight) * invGravity);

		// Step 7: Calculate the horizontal component of the projectile velocity
		const double invTime = 1.0 / time;
		this->MovingVelocity.X = destinationCoords.X * invTime;
		this->MovingVelocity.Y = destinationCoords.Y * invTime;
		return;
	}
	case ParabolaFireMode::Angle: // Fixed fire angle and aim at the target
	{
		// Step 1: Read the appropriate fire angle
		double radian = pType->LaunchAngle * Math::Pi / 180.0;
		radian = (radian >= Math::HalfPi || radian <= -Math::HalfPi) ? (Math::HalfPi / 3) : radian;

		// Step 2: Using Newton Iteration Method to determine the time of encounter between the projectile and the target
		const double meetTime = this->GetLeadTime(this->SearchFixedAngleMeetTime(source, target, offset, radian, gravity));

		// Step 3: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 4: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 5: Recalculate the speed when time is limited
		if (pType->LeadTimeMaximum > 0)
		{
			this->CalculateBulletVelocityRightNow(source, gravity);
			return;
		}

		// Step 6: Calculate each horizontal component of the projectile velocity
		const double invMeetTime = 1.0 / meetTime;
		this->MovingVelocity.X = destinationCoords.X * invMeetTime;
		this->MovingVelocity.Y = destinationCoords.Y * invMeetTime;

		// Step 7: Calculate whole horizontal component of the projectile velocity
		const double horizontalDistance = BulletExt::Get2DDistance(destinationCoords);
		const double horizontalVelocity = horizontalDistance * invMeetTime;

		// Step 8: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = horizontalVelocity * Math::tan(radian) + gravity / 2;
		return;
	}
	case ParabolaFireMode::SpeedAndHeight: // Fixed horizontal speed and fixed max height
	{
		// Step 1: Calculate the time when the projectile meets the target directly using horizontal velocity
		const double meetTime = this->GetLeadTime(this->SolveFixedSpeedMeetTime(source, target, offset, pType->Speed));

		// Step 2: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 3: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 4: Calculate the ratio of horizontal velocity to horizontal distance
		const double horizontalDistance = BulletExt::Get2DDistance(destinationCoords);
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 5: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = destinationCoords.X * mult;
		this->MovingVelocity.Y = destinationCoords.Y * mult;

		// Step 6: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = sourceHeight + destinationCoords.Z;
		const int maxHeight = destinationCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 7: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight)) + gravity / 2;
		return;
	}
	case ParabolaFireMode::HeightAndAngle: // Fixed max height and fixed fire angle
	{
		// Step 1: Using Newton Iteration Method to determine the time of encounter between the projectile and the target
		const double meetTime = this->GetLeadTime(this->SearchFixedHeightMeetTime(source, target, offset, gravity));

		// Step 2: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 3: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 4: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = sourceHeight + destinationCoords.Z;
		const int maxHeight = destinationCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 5: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight)) + gravity / 2;

		// Step 6: Read the appropriate fire angle
		double radian = pType->LaunchAngle * Math::Pi / 180.0;
		radian = (radian >= Math::HalfPi || radian <= BulletExt::Epsilon) ? (Math::HalfPi / 3) : radian;

		// Step 7: Calculate the ratio of horizontal velocity to horizontal distance
		const double horizontalDistance = BulletExt::Get2DDistance(destinationCoords);
		const double mult = (this->MovingVelocity.Z / Math::tan(radian)) / horizontalDistance;

		// Step 8: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = destinationCoords.X * mult;
		this->MovingVelocity.Y = destinationCoords.Y * mult;
		return;
	}
	case ParabolaFireMode::SpeedAndAngle: // Fixed horizontal speed and fixed fire angle
	{
		// Step 1: Calculate the time when the projectile meets the target directly using horizontal velocity
		const double meetTime = this->GetLeadTime(this->SolveFixedSpeedMeetTime(source, target, offset, pType->Speed));

		// Step 2: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 3: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 4: Calculate the ratio of horizontal velocity to horizontal distance
		const double horizontalDistance = BulletExt::Get2DDistance(destinationCoords);
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 5: Calculate each horizontal component of the projectile velocity
		this->MovingVelocity.X = destinationCoords.X * mult;
		this->MovingVelocity.Y = destinationCoords.Y * mult;

		// Step 6: Calculate whole horizontal component of the projectile velocity
		const double horizontalVelocity = horizontalDistance * mult;

		// Step 7: Read the appropriate fire angle
		double radian = pType->LaunchAngle * Math::Pi / 180.0;
		radian = (radian >= Math::HalfPi || radian <= -Math::HalfPi) ? (Math::HalfPi / 3) : radian;

		// Step 8: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = horizontalVelocity * Math::tan(radian) + gravity / 2;
		return;
	}
	default: // Fixed horizontal speed and aim at the target
	{
		// Step 1: Calculate the time when the projectile meets the target directly using horizontal velocity
		const double meetTime = this->GetLeadTime(this->SolveFixedSpeedMeetTime(source, target, offset, pType->Speed));

		// Step 2: Substitute the time into the calculation of the attack coordinates
		pBullet->TargetCoords += (target - this->LastTargetCoord) * meetTime;
		const auto destinationCoords = pBullet->TargetCoords - source;

		// Step 3: Check if it is an unsolvable solution
		if (meetTime <= BulletExt::Epsilon || destinationCoords.MagnitudeSquared() <= BulletExt::EpsilonSquared)
			break;

		// Step 4: Calculate the ratio of horizontal velocity to horizontal distance
		const double horizontalDistance = BulletExt::Get2DDistance(destinationCoords);
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 5: Calculate the projectile velocity
		this->MovingVelocity.X = destinationCoords.X * mult;
		this->MovingVelocity.Y = destinationCoords.Y * mult;
		this->MovingVelocity.Z = destinationCoords.Z * mult + (gravity * horizontalDistance) / (2 * pType->Speed) + gravity / 2;
		return;
	}
	}

	// Reset target position
	pBullet->TargetCoords = target + offset;

	// Substitute into the no lead time algorithm
	this->CalculateBulletVelocityRightNow(source, gravity);
}

void ParabolaTrajectory::CalculateBulletVelocityRightNow(const CoordStruct& source, const double gravity)
{
	const auto pBullet = this->Bullet;
	const auto pType = this->Type;

	// Calculate horizontal distance
	const auto distanceCoords = pBullet->TargetCoords - source;
	const double distanceSq = distanceCoords.MagnitudeSquared();
	const double horizontalDistance = BulletExt::Get2DDistance(distanceCoords);

	if (distanceSq <= BulletExt::EpsilonSquared)
	{
		BulletExt::Fetch(pBullet)->Status |= TrajectoryStatus::Detonate;
		return;
	}

	switch (pType->OpenFireMode)
	{
	case ParabolaFireMode::Height: // Fixed max height and aim at the target
	{
		// Step 1: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = pBullet->TargetCoords.Z;
		const int maxHeight = distanceCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 2: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight));

		// Step 3: Calculate the total time it takes for the projectile to meet the target using the heights of the ascending and descending phases
		const double invGravity = 1.0 / gravity;
		const double time = Math::sqrt(2 * (maxHeight - sourceHeight) * invGravity) + Math::sqrt(2 * (maxHeight - targetHeight) * invGravity);

		// Step 4: Calculate the horizontal component of the projectile velocity
		const double invTime = 1.0 / time;
		this->MovingVelocity.X = distanceCoords.X * invTime;
		this->MovingVelocity.Y = distanceCoords.Y * invTime;
		break;
	}
	case ParabolaFireMode::Angle: // Fixed fire angle and aim at the target
	{
		// Step 1: Read the appropriate fire angle
		const double radian = pType->LaunchAngle * Math::Pi / 180.0;

		// Step 2: Find projectile velocity
		const auto velocity = this->SolveFixedAngleVelocity(horizontalDistance, distanceCoords.Z, radian, gravity);
		if (velocity < 0.0)
		{
			const auto& targetCoords = pBullet->TargetCoords;
			Debug::Log("Failed to solve fixed angle Parabola trajectory velocity: BulletType: [%s] - Source: %d,%d,%d - Target: %d,%d,%d - Angle: %.2f - Gravity: %.2f\n",
				pBullet->Type->get_ID(), source.X, source.Y, source.Z, targetCoords.X, targetCoords.Y, targetCoords.Z, pType->LaunchAngle, gravity);

			break;
		}

		// Step 3: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = velocity * Math::sin(radian);

		// Step 4: Calculate the ratio of horizontal velocity to horizontal distance
		const double mult = velocity * Math::cos(radian) / horizontalDistance;

		// Step 5: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = distanceCoords.X * mult;
		this->MovingVelocity.Y = distanceCoords.Y * mult;
		break;
	}
	case ParabolaFireMode::SpeedAndHeight: // Fixed horizontal speed and fixed max height
	{
		// Step 1: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = pBullet->TargetCoords.Z;
		const int maxHeight = distanceCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 2: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight));

		// Step 3: Calculate the ratio of horizontal velocity to horizontal distance
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 4: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = distanceCoords.X * mult;
		this->MovingVelocity.Y = distanceCoords.Y * mult;
		break;
	}
	case ParabolaFireMode::HeightAndAngle: // Fixed max height and fixed fire angle
	{
		// Step 1: Determine the maximum height that the projectile should reach
		const int sourceHeight = source.Z;
		const int targetHeight = pBullet->TargetCoords.Z;
		const int maxHeight = distanceCoords.Z > 0 ? this->ThrowHeight + targetHeight : this->ThrowHeight + sourceHeight;

		// Step 2: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = Math::sqrt(2 * gravity * (maxHeight - sourceHeight));

		// Step 3: Read the appropriate fire angle
		double radian = pType->LaunchAngle * Math::Pi / 180.0;
		radian = (radian >= Math::HalfPi || radian <= BulletExt::Epsilon) ? (Math::HalfPi / 3) : radian;

		// Step 4: Calculate the ratio of horizontal velocity to horizontal distance
		const double mult = (this->MovingVelocity.Z / Math::tan(radian)) / horizontalDistance;

		// Step 5: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = distanceCoords.X * mult;
		this->MovingVelocity.Y = distanceCoords.Y * mult;
		break;
	}
	case ParabolaFireMode::SpeedAndAngle: // Fixed horizontal speed and fixed fire angle
	{
		// Step 1: Calculate the ratio of horizontal velocity to horizontal distance
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 2: Calculate the horizontal component of the projectile velocity
		this->MovingVelocity.X = distanceCoords.X * mult;
		this->MovingVelocity.Y = distanceCoords.Y * mult;

		// Step 3: Read the appropriate fire angle
		double radian = pType->LaunchAngle * Math::Pi / 180.0;
		radian = (radian >= Math::HalfPi || radian <= -Math::HalfPi) ? (Math::HalfPi / 3) : radian;

		// Step 4: Calculate the vertical component of the projectile velocity
		this->MovingVelocity.Z = pType->Speed * Math::tan(radian);
		break;
	}
	default: // Fixed horizontal speed and aim at the target
	{
		// Step 1: Calculate the ratio of horizontal velocity to horizontal distance
		const double mult = horizontalDistance > BulletExt::Epsilon ? pType->Speed / horizontalDistance : 1.0;

		// Step 2: Calculate the projectile velocity
		this->MovingVelocity.X = distanceCoords.X * mult;
		this->MovingVelocity.Y = distanceCoords.Y * mult;
		this->MovingVelocity.Z = distanceCoords.Z * mult + (gravity * horizontalDistance) / (2 * pType->Speed);
		break;
	}
	}

	// Offset the gravity effect of the first time update
	this->MovingVelocity.Z += gravity / 2;
}

// May 17, 2026 - Starkku: Replaced the Newton iterative method root-finding
// algorithm with more stable and less failure-prone analytical solution.
// Ingame testing vs. old method suggested Newton method converged towards same solutions anyway
// but was more prone to failure with certain parameters f.ex extreme elevation difference.
double ParabolaTrajectory::SolveFixedAngleVelocity(double horizontalDistance, int verticalOffset, double radian, double gravity)
{
	constexpr double epsilon = 1e-6;

	// Invalid gravity.
	if (gravity <= epsilon)
		return -1.0;

	const double cosTheta = Math::cos(radian);

	// Reject near-vertical launch angle.
	if (std::abs(cosTheta) < epsilon)
		return -1.0;

	// Solve ballistic trajectory analytically:
	// z = x*tan(theta) - (g*x^2)/(2*v^2*cos^2(theta))
	//
	// Solving for v:
	// v = sqrt((g*x^2) / (2*cos^2(theta)*(x*tan(theta)-z)))
	const double tanTheta = Math::tan(radian);
	const double trajectoryTerm = horizontalDistance * tanTheta - verticalOffset;

	// No solution at this launch angle.
	if (trajectoryTerm <= epsilon)
		return -1.0;

	const double velocitySquared = (gravity * horizontalDistance * horizontalDistance) / (2.0 * cosTheta * cosTheta * trajectoryTerm);

	// Reject absurd velocity values.
	if (velocitySquared <= 0.0 || !std::isfinite(velocitySquared))
		return -1.0;

	return Math::sqrt(velocitySquared);
}

double ParabolaTrajectory::SolveFixedSpeedMeetTime(const CoordStruct& source, const CoordStruct& target, const CoordStruct& offset, const double horizontalSpeed)
{
	// Project all conditions onto a horizontal plane
	const Point2D targetSpeedCrd { target.X - this->LastTargetCoord.X, target.Y - this->LastTargetCoord.Y };
	const Point2D destinationCrd { target.X + offset.X - source.X, target.Y + offset.Y - source.Y };

	// Establishing a quadratic equation using time as a variable:
	// (destinationCrd + targetSpeedCrd * time).Magnitude() = horizontalSpeed * time
	// Solve this quadratic equation
	const double targetSpeedSq = targetSpeedCrd.MagnitudeSquared();
	const double destinationSq = destinationCrd.MagnitudeSquared();
	const double speedSq = horizontalSpeed * horizontalSpeed;
	const double divisor = targetSpeedSq - speedSq;
	const double invDivisor = 1.0 / divisor;
	const double factor = targetSpeedCrd * destinationCrd;
	const double cosTheta = factor / (Math::sqrt(targetSpeedSq * destinationSq) + BulletExt::Epsilon);

	// The target speed is too fast
	if (speedSq < (1.0 + 0.2 * Math::max(0.0, -cosTheta)) * targetSpeedSq)
		return -1.0;

	// Normal solving
	const double delta = factor * factor - divisor * destinationSq;

	// Check if there is no solution
	if (delta < BulletExt::Epsilon)
		return (delta >= -BulletExt::Epsilon) ? (-factor * invDivisor) + (factor > 0 ? 1.0 : 0) : -1.0;

	// Quadratic formula
	const double sqrtDelta = Math::sqrt(delta);
	const double timeP = (-factor + sqrtDelta) * invDivisor;
	const double timeM = (-factor - sqrtDelta) * invDivisor;

	// When the target is moving away, provide an additional frame of correction
	if (timeM > BulletExt::Epsilon)
		return ((timeP > BulletExt::Epsilon) ? Math::min(timeM, timeP) : timeM) + (factor > 0 ? 1.0 : 0);
	else if (timeP > BulletExt::Epsilon)
		return timeP + (factor > 0 ? 1.0 : 0);

	// Unsolvable
	return -1.0;
}

double ParabolaTrajectory::SearchFixedHeightMeetTime(const CoordStruct& source, const CoordStruct& target, const CoordStruct& offset, const double gravity)
{
	// Similar to method SearchVelocity, no further elaboration will be provided
	double meetTime = (this->ThrowHeight << 2) / gravity;

	for (int i = 0; i < ParabolaTrajectory::Attempts; ++i)
	{
		const double differential = this->CheckFixedHeightEquation(source, target, offset, meetTime, gravity);
		const double dDifferential = (this->CheckFixedHeightEquation(source, target, offset, (meetTime + ParabolaTrajectory::Delta), gravity) - differential) / ParabolaTrajectory::Delta;

		if (std::abs(dDifferential) < BulletExt::Epsilon)
			return meetTime;

		const double difference = differential / dDifferential;
		const double meetTimeNew = meetTime - difference;

		if (std::abs(difference) < 1.0)
			return meetTimeNew;

		meetTime = meetTimeNew;
	}

	return -1.0;
}

double ParabolaTrajectory::CheckFixedHeightEquation(const CoordStruct& source, const CoordStruct& target, const CoordStruct& offset, const double meetTime, const double gravity)
{
	// Calculate how high the target will reach during this period of time
	const int meetHeight = static_cast<int>((target.Z - this->LastTargetCoord.Z) * meetTime) + target.Z + offset.Z;

	// Calculate how high the projectile can fly during this period of time
	const int maxHeight = meetHeight > source.Z ? this->ThrowHeight + meetHeight : this->ThrowHeight + source.Z;

	// Calculate the difference between these two times
	const double invGravity = 1.0 / gravity;
	return Math::sqrt((maxHeight - source.Z) * 2 * invGravity) + Math::sqrt((maxHeight - meetHeight) * 2 * invGravity) - meetTime;
}

double ParabolaTrajectory::SearchFixedAngleMeetTime(const CoordStruct& source, const CoordStruct& target, const CoordStruct& offset, const double radian, const double gravity)
{
	// Similar to method SearchVelocity, no further elaboration will be provided
	double meetTime = 512 * Math::sin(radian) / gravity;
	const double tanRadian = Math::tan(radian);

	for (int i = 0; i < ParabolaTrajectory::Attempts; ++i)
	{
		const double differential = this->CheckFixedAngleEquation(source, target, offset, meetTime, tanRadian, gravity);
		const double dDifferential = (this->CheckFixedAngleEquation(source, target, offset, (meetTime + ParabolaTrajectory::Delta), tanRadian, gravity) - differential) / ParabolaTrajectory::Delta;

		if (std::abs(dDifferential) < BulletExt::Epsilon)
			return meetTime;

		const double difference = differential / dDifferential;
		const double meetTimeNew = meetTime - difference;

		if (std::abs(difference) < 1.0)
			return meetTimeNew;

		meetTime = meetTimeNew;
	}

	return -1.0;
}

double ParabolaTrajectory::CheckFixedAngleEquation(const CoordStruct& source, const CoordStruct& target, const CoordStruct& offset, const double meetTime, const double tanRadian, const double gravity)
{
	// Using the estimated time to obtain the predicted location of the target
	const auto distanceCoords = (target - this->LastTargetCoord) * meetTime + target + offset - source;

	// Calculate the horizontal distance between the target and the calculation
	const double horizontalDistance = BulletExt::Get2DDistance(distanceCoords);

	// Calculate the horizontal velocity
	const double horizontalVelocity = horizontalDistance / meetTime;

	// Calculate the vertical velocity
	const double verticalVelocity = horizontalVelocity * tanRadian;

	// Calculate the time of the rising phase
	const double invGravity = 1.0 / gravity;
	const double upTime = verticalVelocity * invGravity;

	// Calculate the maximum height that the projectile can reach
	const double maxHeight = 0.5 * verticalVelocity * upTime;

	// Calculate the time of the descent phase
	const double downTime = Math::sqrt(2 * (maxHeight - distanceCoords.Z) * invGravity);

	// Calculate the difference between the actual flight time of the projectile obtained and the initially estimated time
	return upTime + downTime - meetTime;
}

bool ParabolaTrajectory::CalculateBulletVelocityAfterBounce(CellClass* const pCell, const CoordStruct& position)
{
	const auto pType = this->Type;
	const bool alt = pCell->ContainsBridge() && (((pCell->Level + 4) * Unsorted::LevelHeight) <= position.Z);

	// Check can truely bounce on cell
	if (!EnumFunctions::IsCellEligible(pCell, pType->BounceOnTarget, false, alt))
		return true;

	// Check can truely bounce on techno
	const auto pBullet = this->Bullet;
	const auto pBulletExt = BulletExt::Fetch(pBullet);
	const auto pFirer = pBullet->Owner;
	const auto pOwner = pFirer ? pFirer->Owner : pBulletExt->FirerHouse;

	// Require all technos on the cell to meet the conditions
	if ((pType->BounceOnTarget & AffectedTarget::AllContents) || pType->BounceOnHouses != AffectedHouse::All)
	{
		for (auto pObject = (alt ? pCell->AltObject : pCell->FirstObject); pObject; pObject = pObject->NextObject)
		{
			if (const auto pTechno = abstract_cast<TechnoClass*, true>(pObject))
			{
				if (!EnumFunctions::CanTargetHouse(pType->BounceOnHouses, pOwner, pTechno->Owner))
					return true;
				else if (!EnumFunctions::IsTechnoEligible(pTechno, pType->BounceOnTarget))
					return true;
			}
		}
	}

	// Obtain information on which surface to bounce on
	const auto groundNormalVector = this->GetGroundNormalVector(pCell, position);

	// Bounce only occurs when the velocity is in different directions or the surface is not cliff
	if (this->LastVelocity * groundNormalVector > 0 && std::abs(groundNormalVector.Z) < BulletExt::Epsilon)
	{
		// Restore original velocity
		this->MovingVelocity = this->LastVelocity;
		this->MovingSpeed = this->MovingVelocity.Magnitude();
		return false;
	}

	// Record bouncing once
	--this->BounceTimes;
	pBulletExt->Status &= ~TrajectoryStatus::Bounce;

	// Calculate the velocity vector after bouncing
	this->MovingVelocity = (this->LastVelocity - groundNormalVector * (this->LastVelocity * groundNormalVector) * 2) * pType->BounceCoefficient;
	this->MovingSpeed = this->MovingVelocity.Magnitude();

	// Detonate an additional warhead when bouncing?
	if (pType->BounceDetonate)
		WarheadTypeExt::DetonateAt(pBullet->WH, position, pFirer, pBullet->Health, pOwner);

	// Calculate the attenuation damage after bouncing
	BulletExt::SetNewDamage(pBullet->Health, pType->BounceAttenuation);
	return false;
}

BulletVelocity ParabolaTrajectory::GetGroundNormalVector(CellClass* const pCell, const CoordStruct& position)
{
	if (const auto index = pCell->SlopeIndex)
	{
		Vector2D<double> factor { 0.0, 0.0 };

		if (index <= 4)
		{
			constexpr double horizontalCommonOffset = Unsorted::LevelHeight / ParabolaTrajectory::SqrtConstexpr(Unsorted::LevelHeight * Unsorted::LevelHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			constexpr double verticalCommonOffset = Unsorted::LeptonsPerCell / ParabolaTrajectory::SqrtConstexpr(Unsorted::LevelHeight * Unsorted::LevelHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			factor = Vector2D<double>{ horizontalCommonOffset, verticalCommonOffset };
		}
		else if (index <= 12)
		{
			constexpr double horizontalTiltOffset = Unsorted::LevelHeight / ParabolaTrajectory::SqrtConstexpr(2 * Unsorted::LevelHeight * Unsorted::LevelHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			constexpr double verticalTiltOffset = Unsorted::LeptonsPerCell / ParabolaTrajectory::SqrtConstexpr(2 * Unsorted::LevelHeight * Unsorted::LevelHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			factor = Vector2D<double>{ horizontalTiltOffset, verticalTiltOffset };
		}
		else
		{
			constexpr double horizontalSteepOffset = Unsorted::CellHeight / ParabolaTrajectory::SqrtConstexpr(2 * Unsorted::CellHeight * Unsorted::CellHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			constexpr double verticalSteepOffset = Unsorted::LeptonsPerCell / ParabolaTrajectory::SqrtConstexpr(2 * Unsorted::CellHeight * Unsorted::CellHeight + Unsorted::LeptonsPerCell * Unsorted::LeptonsPerCell);
			factor = Vector2D<double>{ horizontalSteepOffset, verticalSteepOffset };
		}

		switch (index)
		{
		case 1:
			return BulletVelocity{ -factor.X, 0.0, factor.Y };
		case 2:
			return BulletVelocity{ 0.0, -factor.X, factor.Y };
		case 3:
			return BulletVelocity{ factor.X, 0.0, factor.Y };
		case 4:
			return BulletVelocity{ 0.0, factor.X, factor.Y };
		case 5:
		case 9:
		case 13:
			return BulletVelocity{ -factor.X, -factor.X, factor.Y };
		case 6:
		case 10:
		case 14:
			return BulletVelocity{ factor.X, -factor.X, factor.Y };
		case 7:
		case 11:
		case 15:
			return BulletVelocity{ factor.X, factor.X, factor.Y };
		case 8:
		case 12:
		case 16:
			return BulletVelocity{ -factor.X, factor.X, factor.Y };
		default:
			return BulletVelocity{ 0.0, 0.0, 1.0 };
		}
	}

	constexpr double diagonalLeptonsPerCell = Unsorted::LeptonsPerCell * ParabolaTrajectory::SqrtConstexpr(2);
	const double horizontalVelocity = BulletExt::Get2DVelocity(this->LastVelocity);
	const auto velocity = BulletExt::Vector2Coord(horizontalVelocity > diagonalLeptonsPerCell ? this->LastVelocity * (diagonalLeptonsPerCell / horizontalVelocity) : this->LastVelocity);
	const int cellHeight = pCell->Level * Unsorted::LevelHeight;
	const int bulletHeight = position.Z;
	const int lastCellHeight = MapClass::Instance.GetCellFloorHeight(position - velocity);

	// Check if it has hit a cliff (384 -> (4 * Unsorted::LevelHeight - 32(error range)))
	if (bulletHeight < cellHeight && (cellHeight - lastCellHeight) > 384)
	{
		auto cell = pCell->MapCoords;
		const short reverseSgnX = static_cast<short>(this->LastVelocity.X > 0.0 ? -1 : 1);
		const short reverseSgnY = static_cast<short>(this->LastVelocity.Y > 0.0 ? -1 : 1);

		enum class CliffType : unsigned char
		{
			Type_1_1 = 0,
			Type_1_2 = 1,
			Type_2_1 = 2
		};

		CliffType cliffType = CliffType::Type_1_1;

		// Determine the shape of the cliff using 9 surrounding cells
		if (this->CheckBulletHitCliff(cell.X + reverseSgnX, cell.Y, bulletHeight, lastCellHeight))
		{
			if (!this->CheckBulletHitCliff(cell.X, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
			{
				if (!this->CheckBulletHitCliff(cell.X - reverseSgnX, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
					return BulletVelocity{ 0.0, static_cast<double>(reverseSgnY), 0.0 };

				cliffType = CliffType::Type_2_1;
			}
		}
		else
		{
			if (this->CheckBulletHitCliff(cell.X + reverseSgnX, cell.Y - reverseSgnY, bulletHeight, lastCellHeight))
			{
				if (this->CheckBulletHitCliff(cell.X, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
					cliffType = CliffType::Type_1_2;
				else if (!this->CheckBulletHitCliff(cell.X - reverseSgnX, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
					cliffType = CliffType::Type_2_1;
			}
			else
			{
				if (this->CheckBulletHitCliff(cell.X, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
					return BulletVelocity{ static_cast<double>(reverseSgnX), 0.0, 0.0 };
				else if (this->CheckBulletHitCliff(cell.X - reverseSgnX, cell.Y + reverseSgnY, bulletHeight, lastCellHeight))
					cliffType = CliffType::Type_1_2;
			}
		}

		constexpr double shortRightAngledEdge = 1 / ParabolaTrajectory::SqrtConstexpr(5);
		constexpr double longRightAngledEdge = 2 / ParabolaTrajectory::SqrtConstexpr(5);

		if (cliffType == CliffType::Type_1_2)
			return BulletVelocity{ longRightAngledEdge * reverseSgnX, shortRightAngledEdge * reverseSgnY, 0.0 };
		else if (cliffType == CliffType::Type_2_1)
			return BulletVelocity{ shortRightAngledEdge * reverseSgnX, longRightAngledEdge * reverseSgnY, 0.0 };

		constexpr double hypotenuse = 1 / ParabolaTrajectory::SqrtConstexpr(2);

		return BulletVelocity{ hypotenuse * reverseSgnX, hypotenuse * reverseSgnY, 0.0 };
	}

	// Just ordinary ground
	return BulletVelocity{ 0.0, 0.0, 1.0 };
}
