#include "Body.h"

DEFINE_HOOK_AGAIN(0x6D9134, TacticalClass_RenderLayers_DrawBefore, 0x5)// BuildingClass
DEFINE_HOOK(0x6D9076, TacticalClass_RenderLayers_DrawBefore, 0x5)// FootClass
{
	GET(TechnoClass*, pTechno, ESI);

	if (pTechno->IsSelected && Phobos::Config::EnableSelectBox)
	{
		const auto pTypeExt = TechnoExt::Fetch(pTechno)->TypeExtData;

		if (!pTypeExt->HealthBar_Hide && !pTypeExt->HideSelectBox)
		{
			GET(Point2D*, pLocation, EAX);
			TechnoExt::DrawSelectBox(pTechno, pLocation, &DSurface::ViewBounds, true);
		}
	}

	return 0;
}

DEFINE_HOOK(0x6F5E37, TechnoClass_DrawExtras_DrawHealthBar, 0x6)
{
	enum { Permanent = 0x6F5E41 };

	GET(TechnoClass*, pThis, EBP);

	if (pThis && (pThis->IsMouseHovering || TechnoExt::Fetch(pThis)->TypeExtData->HealthBar_Permanent)
		&& !MapClass::Instance.IsLocationShrouded(pThis->GetCoords()))
	{
		return Permanent;
	}

	return 0;
}

DEFINE_HOOK(0x6F64A9, TechnoClass_DrawHealthBar_Hide, 0x5)
{
	enum { SkipDraw = 0x6F6AB6 };

	GET(TechnoClass*, pThis, ECX);

	const auto pTypeData = TechnoExt::Fetch(pThis)->TypeExtData;

	if (pTypeData->HealthBar_Hide)
		return SkipDraw;

	return 0;
}

DEFINE_HOOK(0x6F6637, TechnoClass_DrawHealthBar_HideBuildingsPips, 0x5)
{
	enum { SkipDrawPips = 0x6F677D };

	GET(TechnoClass*, pThis, ESI);

	const bool hidePips = TechnoExt::Fetch(pThis)->TypeExtData->HealthBar_HidePips;

	return hidePips ? SkipDrawPips : 0;
}

DEFINE_HOOK_AGAIN(0x6F6A58, TechnoClass_DrawHealthBar_PermanentPipScale, 0x6)	// DrawOther
DEFINE_HOOK(0x6F67E8, TechnoClass_DrawHealthBar_PermanentPipScale, 0xA)			// DrawBuilding
{
	enum { Permanent = 0x6F6AB6 };

	GET(TechnoClass*, pThis, ESI);

	const bool showPipScale = TechnoExt::Fetch(pThis)->TypeExtData->HealthBar_Permanent_PipScale;

	return !showPipScale && !pThis->IsMouseHovering && !pThis->IsSelected ? Permanent : 0;
}

DEFINE_HOOK(0x6F65D1, TechnoClass_DrawHealthBar_Buildings, 0x6)
{
	GET(BuildingClass*, pThis, ESI);
	GET(const int, length, EBX);
	GET_STACK(RectangleStruct*, pBound, STACK_OFFSET(0x4C, 0x8));

	const auto pExt = TechnoExt::Fetch(pThis);

	if (pThis->IsSelected && Phobos::Config::EnableSelectBox && !pExt->TypeExtData->HideSelectBox)
	{
		GET_STACK(Point2D*, pLocation, STACK_OFFSET(0x4C, 0x4));
		UNREFERENCED_PARAMETER(pLocation); // choom thought he was clever and recomputed the same shit again and again
		TechnoExt::DrawSelectBox(pThis, pLocation, pBound);
	}

	if (const auto pShieldData = pExt->Shield.get())
	{
		if (!pShieldData->IsBrokenAndNonRespawning())
			pShieldData->DrawShieldBar_Building(length, pBound);
	}

	TechnoExt::ProcessDigitalDisplays(pThis);

	return 0;
}

DEFINE_HOOK(0x6F683C, TechnoClass_DrawHealthBar_Units, 0x7)
{
	enum { SkipDrawPips = 0x6F6A58 };

	GET(FootClass*, pThis, ESI);
	GET_STACK(Point2D*, pLocation, STACK_OFFSET(0x4C, 0x4));
	GET_STACK(RectangleStruct*, pBound, STACK_OFFSET(0x4C, 0x8));

	const auto pExt = TechnoExt::Fetch(pThis);

	if (pThis->IsSelected && Phobos::Config::EnableSelectBox && !pExt->TypeExtData->HideSelectBox)
	{
		UNREFERENCED_PARAMETER(pLocation);
		TechnoExt::DrawSelectBox(pThis, pLocation, pBound);
	}

	if (const auto pShieldData = pExt->Shield.get())
	{
		if (!pShieldData->IsBrokenAndNonRespawning())
		{
			const bool isInfantry = pThis->WhatAmI() == AbstractType::Infantry;
			const int length = isInfantry ? 8 : 17;
			pShieldData->DrawShieldBar_Other(length, pBound, isInfantry);
		}
	}

	TechnoExt::ProcessDigitalDisplays(pThis);

	if (pExt->TypeExtData->HealthBar_HidePips)
	{
		R->EDI(pLocation);
		return SkipDrawPips;
	}

	return 0;
}

#pragma region ExtendedHealthBarDrawing

int GetPipCount(double healthPercent, int maxCount)
{
	if (maxCount <= 0)
		return 0;

	const double pipCount = healthPercent * maxCount;
	// floor(100 * N + 0.5) >= 25 can be derived into N >= 0.245, so floor(x) + (N >= 0.245) == floor(x + 0.755)
	return static_cast<int>(std::clamp(pipCount + 0.755, 0.0, static_cast<double>(maxCount)));

	// Original logic, which can be simplified to the logic above
	// int pipCount = (int)std::floor(healthPercent * maxCount);
	// const double healthPercentPerPip = 1.0 / maxCount;
	// const double lastPipHealthPercent = healthPercent - healthPercentPerPip * pipCount;
	// const int lastPipPercent = (int)(std::round(100 * (lastPipHealthPercent / healthPercentPerPip)));
}

BlitterFlags GetTranslucency(double healthPercent, int maxCount)
{
	if (maxCount <= 0)
		return BlitterFlags::None;

	const double pipCount = healthPercent * maxCount;

	if (pipCount >= maxCount)
		return BlitterFlags::None;

	// floor(100 * N + 0.5) >= 25 can be derived into N >= 0.245, so floor(x) + (N >= 0.245) == floor(x + 0.755)
	const double bound = pipCount + 0.755;
	const double pipFraction = bound - std::floor(bound);

	// Original logic, which can be simplified to the logic above
	// const double healthPercentPerPip = 1.0 / maxCount;
	// double pipHealthPercent = healthPercent - healthPercentPerPip * (GetPipCount(healthPercent, maxCount) - 1);
	// pipHealthPercent = std::clamp(pipHealthPercent, 0.0, healthPercentPerPip);
	// const int pipPercent = (int)(std::round(100 * (pipHealthPercent / healthPercentPerPip)));

	if (pipFraction >= 0.75)
		return BlitterFlags::None;

	if (pipFraction >= 0.5)
		return BlitterFlags::TransLucent25;

	if (pipFraction >= 0.25)
		return BlitterFlags::TransLucent50;

	return BlitterFlags::TransLucent75;
}

DEFINE_HOOK(0x6F6604, TechnoClass_DrawHealthBar_PipCount1, 0x6)
{
	if (!RulesExt::Global()->ExtendedHealthBarDrawing)
		return 0;

	GET(TechnoClass* const, pThis, ESI);
	GET(const int, maxCount, EBX);

	const int pipCount = GetPipCount(pThis->GetHealthPercentage(), maxCount);
	R->EBP(pipCount);
	R->Stack(STACK_OFFSET(0x4C, -0x3C), pipCount);
	return 0;
}

DEFINE_HOOK(0x6F69A7, TechnoClass_DrawHealthBar_PipCount2, 0xA)
{
	if (!RulesExt::Global()->ExtendedHealthBarDrawing)
		return 0;

	GET(TechnoClass* const, pThis, ESI);
	GET(const int, maxCount, EBX);

	const int pipCount = GetPipCount(pThis->GetHealthPercentage(), maxCount);
	R->Stack(STACK_OFFSET(0x4C, 0x4), pipCount);
	return 0;
}

DEFINE_HOOK(0x6F66A1, TechnoClass_DrawHealthBar_DrawPip1, 0x5)
{
	if (!RulesExt::Global()->ExtendedHealthBarDrawing)
		return 0;

	GET(TechnoClass* const, pThis, ESI);
	GET(const int, maxCount, EBX);
	GET_STACK(const int, pipIdx, STACK_OFFSET(0x74, -0x34));
	REF_STACK(BlitterFlags, flags, 0);

	if (pipIdx == 1)
		flags |= GetTranslucency(pThis->GetHealthPercentage(), maxCount);

	return 0;
}

DEFINE_HOOK(0x6F6A31, TechnoClass_DrawHealthBar_DrawPip2, 0x5)
{
	if (!RulesExt::Global()->ExtendedHealthBarDrawing)
		return 0;

	GET(TechnoClass* const, pThis, ESI);
	GET(const int, pipIdx, EBX);
	REF_STACK(BlitterFlags, flags, 0);

	const double healthPercent = pThis->GetHealthPercentage();
	const int maxCount = pThis->WhatAmI() == AbstractType::Infantry ? 8 : 17;

	if (pipIdx == GetPipCount(healthPercent, maxCount) - 1)
		flags |= GetTranslucency(healthPercent, maxCount);
	return 0;
}

#pragma endregion

DEFINE_HOOK(0x6F534E, TechnoClass_DrawExtras_Insignia, 0x5)
{
	enum { SkipGameCode = 0x6F5388 };

	GET(TechnoClass*, pThis, EBP);
	GET_STACK(Point2D*, pLocation, STACK_OFFSET(0x98, 0x4));
	GET(RectangleStruct*, pBounds, ESI);

	if (pThis->VisualCharacter(false, nullptr) != VisualType::Hidden)
	{
		if (RulesExt::Global()->DrawInsignia_OnlyOnSelected.Get() && !pThis->IsSelected && !pThis->IsMouseHovering)
			return SkipGameCode;
		else
			TechnoExt::DrawInsignia(pThis, pLocation, pBounds);
	}

	return SkipGameCode;
}

DEFINE_HOOK(0x709B2E, TechnoClass_DrawPips_Sizes, 0x5)
{
	GET(TechnoClass*, pThis, ECX);
	REF_STACK(int, pipWidth, STACK_OFFSET(0x74, -0x1C));

	Point2D size;
	const bool isBuilding = pThis->WhatAmI() == AbstractType::Building;
	auto const pType = pThis->GetTechnoType();

	if (pType->PipScale == PipScale::Ammo)
	{
		if (isBuilding)
			size = RulesExt::Global()->Pips_Ammo_Buildings_Size;
		else
			size = RulesExt::Global()->Pips_Ammo_Size;

		size = TechnoTypeExt::Fetch(pType)->AmmoPipSize.Get(size);
	}
	else
	{
		if (isBuilding)
			size = RulesExt::Global()->Pips_Generic_Buildings_Size;
		else
			size = RulesExt::Global()->Pips_Generic_Size;
	}

	pipWidth = size.X;
	R->ESI(size.Y);

	return 0;
}

DEFINE_HOOK(0x709B8B, TechnoClass_DrawPips_Spawns, 0x0)
{
	enum { SkipGameDrawing = 0x709C27 };

	GET(TechnoClass*, pThis, ECX);
	auto const pTypeExt = TechnoExt::Fetch(pThis)->TypeExtData;

	if (!pTypeExt->ShowSpawnsPips)
		return SkipGameDrawing;

	LEA_STACK(RectangleStruct*, offset, STACK_OFFSET(0x74, -0x24));
	GET_STACK(RectangleStruct*, rect, STACK_OFFSET(0x74, 0xC));
	GET_STACK(SHPStruct*, shape, STACK_OFFSET(0x74, -0x58));
	GET_STACK(const bool, isBuilding, STACK_OFFSET(0x74, -0x61));
	GET(const int, maxSpawnsCount, EBX);

	const int currentSpawnsCount = pThis->SpawnManager->CountDockedSpawns();
	auto const pipOffset = pTypeExt->SpawnsPipOffset.Get();
	Point2D position = { offset->X + pipOffset.X, offset->Y + pipOffset.Y };
	Point2D size;

	if (isBuilding)
		size = pTypeExt->SpawnsPipSize.Get(RulesExt::Global()->Pips_Generic_Buildings_Size);
	else
		size = pTypeExt->SpawnsPipSize.Get(RulesExt::Global()->Pips_Generic_Size);

	for (int i = 0; i < maxSpawnsCount; i++)
	{
		const int frame = i < currentSpawnsCount ? pTypeExt->SpawnsPipFrame : pTypeExt->EmptySpawnsPipFrame;

		DSurface::Temp->DrawSHP(FileSystem::PALETTE_PAL, shape, frame,
			&position, rect, BlitterFlags(0x600), 0, 0, ZGradient::Ground, 1000, 0, 0, 0, 0, 0);

		position.X += size.X;
		position.Y += size.Y;
	}

	return SkipGameDrawing;
}

DEFINE_HOOK(0x70A36E, TechnoClass_DrawPips_Ammo, 0x6)
{
	enum { SkipGameDrawing = 0x70A4EC };

	GET(TechnoClass*, pThis, ECX);
	LEA_STACK(RectangleStruct*, offset, STACK_OFFSET(0x74, -0x24));
	GET_STACK(RectangleStruct*, rect, STACK_OFFSET(0x74, 0xC));
	GET(const int, pipWrap, EBX);
	GET_STACK(const int, pipCount, STACK_OFFSET(0x74, -0x54));
	GET_STACK(const int, maxPips, STACK_OFFSET(0x74, -0x60));
	GET(const int, yOffset, ESI);

	auto const pTypeExt = TechnoExt::Fetch(pThis)->TypeExtData;
	auto const pipOffset = pTypeExt->AmmoPipOffset.Get();
	const int offsetWidth = offset->Width;
	Point2D position = { offset->X + pipOffset.X, offset->Y + pipOffset.Y };

	if (pipWrap > 0)
	{
		const int ammo = pThis->Ammo;
		const int levels = maxPips / pipWrap - 1;
		const int startFrame = pTypeExt->AmmoPipWrapStartFrame;

		for (int i = 0; i < pipWrap; i++)
		{
			int frame = startFrame;

			if (levels >= 0)
			{
				int counter = i + pipWrap * levels;
				int frameCounter = levels;
				bool calculateFrame = true;

				while (counter >= ammo)
				{
					frameCounter--;
					counter -= pipWrap;

					if (frameCounter < 0)
					{
						calculateFrame = false;
						break;
					}
				}

				if (calculateFrame)
					frame = frameCounter + frame + 1;
			}

			position.X += offsetWidth;
			position.Y += yOffset;

			DSurface::Temp->DrawSHP(FileSystem::PALETTE_PAL, FileSystem::PIPS2_SHP,
				frame, &position, rect, BlitterFlags(0x600), 0, 0, ZGradient::Ground, 1000, 0, 0, 0, 0, 0);
		}
	}
	else
	{
		const int ammoFrame = pTypeExt->AmmoPipFrame;
		const int emptyFrame = pTypeExt->EmptyAmmoPipFrame;

		for (int i = 0; i < maxPips; i++)
		{
			if (i >= pipCount && emptyFrame < 0)
				break;

			const int frame = i >= pipCount ? emptyFrame : ammoFrame;

			DSurface::Temp->DrawSHP(FileSystem::PALETTE_PAL, FileSystem::PIPS2_SHP,
				frame, &position, rect, BlitterFlags(0x600), 0, 0, ZGradient::Ground, 1000, 0, 0, 0, 0, 0);

			position.X += offsetWidth;
			position.Y += yOffset;
		}
	}

	return SkipGameDrawing;
}

DEFINE_HOOK(0x70A1F6, TechnoClass_DrawPips_Tiberium, 0x6)
{
	enum { SkipGameDrawing = 0x70A4EC };

	GET(TechnoClass*, pThis, ECX);
	LEA_STACK(RectangleStruct*, offset, STACK_OFFSET(0x74, -0x24));
	GET_STACK(RectangleStruct*, rect, STACK_OFFSET(0x74, 0xC));
	GET_STACK(SHPStruct*, shape, STACK_OFFSET(0x74, -0x58));
	GET_STACK(const int, maxPips, STACK_OFFSET(0x74, -0x60));
	GET(const int, yOffset, ESI);

	Point2D position = { offset->X, offset->Y };
	const int totalStorage = pThis->GetTechnoType()->Storage;

	std::vector<int> pipsToDraw;
	pipsToDraw.reserve(maxPips);

	bool isWeeder = false;
	auto const whatAmI = pThis->WhatAmI();

	switch (whatAmI)
	{
	case AbstractType::Building:
		isWeeder = static_cast<BuildingClass*>(pThis)->Type->Weeder;
		break;
	case AbstractType::Unit:
		isWeeder = static_cast<UnitClass*>(pThis)->Type->Weeder;
		break;
	default:
		break;
	}

	if (isWeeder)
	{
		const int fullWeedFrames = whatAmI == AbstractType::Building
			? static_cast<int>(pThis->Owner->GetWeedStoragePercentage() * maxPips + 0.5)
			: static_cast<int>(pThis->Tiberium.GetTotalAmount() / totalStorage * maxPips + 0.5);

		for (int i = 0; i < maxPips; i++)
		{
			if (i < fullWeedFrames)
				pipsToDraw.push_back(RulesExt::Global()->Pips_Tiberiums_WeedFrame);
			else
				pipsToDraw.push_back(RulesExt::Global()->Pips_Tiberiums_WeedEmptyFrame);
		}
	}
	else
	{
		const int count = TiberiumClass::Array.Count;
		std::vector<int> tiberiumPipCounts(count);

		for (size_t i = 0; i < tiberiumPipCounts.size(); i++)
		{
			tiberiumPipCounts[i] = static_cast<int>(pThis->Tiberium.GetAmount(i) / totalStorage * maxPips + 0.5);
		}

		auto const rawPipOrder = RulesExt::Global()->Pips_Tiberiums_DisplayOrder.empty() ? std::vector<int>{ 0, 2, 3, 1 } : RulesExt::Global()->Pips_Tiberiums_DisplayOrder;
		auto const& pipFrames = RulesExt::Global()->Pips_Tiberiums_Frames;
		int const emptyFrame = RulesExt::Global()->Pips_Tiberiums_EmptyFrame;

		std::vector<int> pipOrder;
		pipOrder.reserve(count);

		// First make a new vector, removing all the duplicate and invalid tiberiums
		for (int index : rawPipOrder)
		{
			if (std::find(pipOrder.begin(), pipOrder.end(), index) == pipOrder.end()
				&& index >= 0 && index < count)
			{
				pipOrder.push_back(index);
			}
		}

		// Then add any tiberium types that are missing
		for (int i = 0; i < count; i++)
		{
			if (std::find(pipOrder.begin(), pipOrder.end(), i) == pipOrder.end())
			{
				pipOrder.push_back(i);
			}
		}

		for (int i = 0; i < maxPips; i++)
		{
			for (const int index : pipOrder)
			{
				if (tiberiumPipCounts[index] > 0)
				{
					tiberiumPipCounts[index]--;

					if (static_cast<size_t>(index) >= pipFrames.size())
						pipsToDraw.push_back(index == 1 ? 5 : 2);
					else
						pipsToDraw.push_back(pipFrames.at(index));

					break;
				}
			}

			if (pipsToDraw.size() <= static_cast<size_t>(i))
				pipsToDraw.push_back(emptyFrame);
		}
	}

	const int offsetWidth = offset->Width;

	for (const int pip : pipsToDraw)
	{
		DSurface::Temp->DrawSHP(FileSystem::PALETTE_PAL, shape, pip,
			&position, rect, BlitterFlags::Centered | BlitterFlags::bf_400, 0, 0,
			ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);

		position.X += offsetWidth;
		position.Y += yOffset;
	}

	return SkipGameDrawing;
}

DEFINE_HOOK(0x70A4FB, TechnoClass_DrawPips_SelfHealGain, 0x5)
{
	enum { SkipGameDrawing = 0x70A6C0 };

	GET(TechnoClass*, pThis, ECX);
	GET_STACK(Point2D*, pLocation, STACK_OFFSET(0x74, 0x4));
	GET_STACK(RectangleStruct*, pBounds, STACK_OFFSET(0x74, 0xC));

	TechnoExt::DrawSelfHealPips(pThis, pLocation, pBounds);

	return SkipGameDrawing;
}
