#include "Body.h"

#include <GameOptionsClass.h>

#include <ranges>
#include <span>
#include <unordered_map>

std::unique_ptr<ScenarioLightingState> ScenarioLightingState::Load(PhobosStreamReader& stm)
{
	auto snapshot = std::make_unique<ScenarioLightingState>();
	if (!stm.Process(snapshot->HousePaletteTint)
		.Process(snapshot->CustomPaletteTints)
		.Process(snapshot->TerrainDrawers)
		.Process(snapshot->CellTerrainDrawers).Success())
		return {};

	return snapshot;
}

void ScenarioLightingState::Save(PhobosStreamWriter& stm)
{
	ScenarioLightingState snapshot;
	snapshot.CapturePaletteTints();
	snapshot.CaptureTerrainDrawers();
	stm.Process(snapshot.HousePaletteTint)
		.Process(snapshot.CustomPaletteTints)
		.Process(snapshot.TerrainDrawers)
		.Process(snapshot.CellTerrainDrawers);
}

void ScenarioLightingState::Restore()
{
	if (const auto snapshot = std::move(ScenarioExt::Global()->PendingLighting))
	{
		snapshot->RestoreTerrainDrawers();
		snapshot->RestorePaletteTints();
	}
}

inline auto CustomPaletteEntries()
{
	const auto table = ColorScheme::Library->Palettes;
	return std::span { table->Buckets, static_cast<size_t>(table->BucketCount) }
		| std::views::join
		| std::views::filter([](const auto& entry)
		{
			return entry.Key.Name[0] && entry.Value && entry.Value->Schemes;
		});
}

void ScenarioLightingState::CapturePaletteTints()
{
	const auto& houseSchemes = ColorScheme::Array;
	if (const auto lit = std::ranges::find_if(houseSchemes, [](const auto scheme) { return scheme->ShadeCount > 1; });
		lit != houseSchemes.end())
		this->HousePaletteTint = (*lit)->LightConvert->Color1;

	for (const auto& [key, node] : CustomPaletteEntries())
	{
		const auto& schemes = *node->Schemes;
		if (schemes.Count <= 1)
			continue;

		auto& saved = this->CustomPaletteTints.emplace_back();
		strcpy_s(saved.Key.Name, key.Name);
		saved.RGB = schemes[1]->LightConvert->Color1;
	}
}

void ScenarioLightingState::RestorePaletteTints() const
{
	if (this->HousePaletteTint.Red != -1)
	{
		for (const auto scheme : ColorScheme::Array)
			if (scheme->ShadeCount > 1)
				scheme->LightConvert->Color1 = this->HousePaletteTint;
	}

	if (this->CustomPaletteTints.empty())
		return;

	for (const auto& [key, node] : CustomPaletteEntries())
	{
		const auto saved = std::ranges::find(this->CustomPaletteTints, key, &PaletteTint::Key);
		if (saved == this->CustomPaletteTints.end())
			continue;

		const auto& schemes = *node->Schemes;
		for (int i = 1; i < schemes.Count; i += 2)
			schemes[i]->LightConvert->Color1 = saved->RGB;
	}
}

void ScenarioLightingState::CaptureTerrainDrawers()
{
	const auto& cells = MapClass::Instance.Cells;
	const auto& drawers = LightConvertClass::Array;
	const auto defaultDrawer = drawers.Count ? drawers[0] : nullptr;

	std::unordered_map<const LightConvertClass*, unsigned int> indices;
	const auto saveDrawer = [&](const LightConvertClass* drawer)
	{
		const auto [entry, inserted] = indices.try_emplace(drawer, static_cast<unsigned int>(this->TerrainDrawers.size() + 1));
		if (inserted)
		{
			const int flags = (drawer->Tinted ? TerrainDrawerState::Tinted : TerrainDrawerState::None)
				| (drawer == defaultDrawer ? TerrainDrawerState::DefaultDrawer : TerrainDrawerState::None);
			this->TerrainDrawers.push_back({ drawer->Color1, drawer->Color2, drawer->ShadeCount, flags });
		}
		return entry->second;
	};

	// Save the native default first, even if no cell is using it.
	if (defaultDrawer)
		saveDrawer(defaultDrawer);

	this->CellTerrainDrawers.clear();
	this->CellTerrainDrawers.reserve(cells.Capacity);
	for (const auto cell : std::span { cells.Items, static_cast<size_t>(cells.Capacity) })
		this->CellTerrainDrawers.push_back(cell && cell->LightConvert ? saveDrawer(cell->LightConvert) : 0);
}

void ScenarioLightingState::RestoreTerrainDrawers() const
{
	const auto& cells = MapClass::Instance.Cells;
	const auto states = std::span { this->TerrainDrawers };
	if (states.empty() || this->CellTerrainDrawers.size() != static_cast<size_t>(cells.Capacity))
		return;

	auto& drawers = LightConvertClass::Array;
	const auto defaultDrawer = drawers.Count ? drawers[0] : LightConvertClass::InitLightConvert(1000, 1000, 1000);

	std::vector<LightConvertClass*> restored;
	restored.reserve(states.size());

	// The engine's neutral-light lookup always uses Array[0].
	const size_t firstRegular = (states.front().Flags & TerrainDrawerState::DefaultDrawer) ? 1 : 0;
	if (firstRegular)
	{
		defaultDrawer->Color1 = states.front().NormalTint;
		restored.push_back(defaultDrawer);
	}

	for (const auto& state : states.subspan(firstRegular))
	{
		const auto regularDrawers = std::span { drawers.Items, static_cast<size_t>(drawers.Count) }.subspan(firstRegular);
		const auto match = std::ranges::find_if(regularDrawers, [&state](const auto drawer)
		{
			return drawer->ShadeCount == state.ShadeCount && drawer->Color1 == state.NormalTint;
		});
		if (match != regularDrawers.end())
		{
			restored.push_back(*match);
			continue;
		}

		const auto [red, green, blue] = state.NormalTint;
		const auto drawer = GameCreate<LightConvertClass>(&FileSystem::ISOx_PAL, &FileSystem::TEMPERAT_PAL,
			DSurface::Primary, red, green, blue, true, nullptr, state.ShadeCount);
		drawers.AddItem(drawer);
		// PostLoadGame rebuilds the active tint from the saved normal tint.
		drawer->Color1 = state.NormalTint;
		restored.push_back(drawer);
	}

	for (int i = 0; i < cells.Capacity; ++i)
	{
		const auto cell = cells.Items[i];
		const auto index = this->CellTerrainDrawers[i];
		if (!cell || cell->LightConvert || !index || index > restored.size())
			continue;

		if (const auto drawer = restored[index - 1])
		{
			// Reattach the drawer without recomputing the cell's saved lighting.
			cell->LightConvert = drawer;
			++drawer->RefCount;
		}
	}
}

bool __fastcall ScenarioLightingState::FreeUnusedTerrainDrawers(int, bool)
{
	// PendingCells holds raw drawer pointers without incrementing RefCount until committed.
	if (LightSourceClass::PendingCells.Count > 0)
		return false;

	auto& drawers = LightConvertClass::Array;
	// Keep Array[0]: it is the engine's permanent neutral (1000,1000,1000) terrain drawer.
	for (int i = drawers.Count - 1; i >= 1; --i)
	{
		if (const auto pDrawer = drawers[i]; pDrawer->RefCount <= 0)
		{
			delete pDrawer;
			drawers[i] = drawers[--drawers.Count];
		}
	}

	return false;
}

void ScenarioLightingState::ApplyRetint()
{
	// LightConvertClass / LightSourceClass store RGB tint in thousandths (1000 = 100% neutral, 2000 = 200% max),
	// whereas ScenarioClass::NormalLighting.Tint stores percentages (0..200).
	static constexpr int NeutralTint = 1000;
	static constexpr int MaxTint = 2000;
	static constexpr int TintPercentToMilli = 10;

	// CellClass::Intensity is a 16.16 fixed-point brightness multiplier (0x10000 = 1.0x).
	// Vanilla (0x544C80) normalizes the brightest RGB channel to 1000 and folds the scale into
	// intensity = maxCh * (65536 / 1000); values < 66 correspond to maxCh <= 1 (<= 0.1%) and snap to black.
	static constexpr int DefaultIntensity = 0x10000;
	static constexpr int MinNonZeroIntensity = 66;

	const auto adjustTileRGB = [](int& intensity, int& red, int& green, int& blue)
	{
		red = std::clamp(red, 0, MaxTint);
		green = std::clamp(green, 0, MaxTint);
		blue = std::clamp(blue, 0, MaxTint);
		intensity = DefaultIntensity;

		if (red == NeutralTint && green == NeutralTint && blue == NeutralTint)
			return;

		const int maxCh = std::max({ red, green, blue });
		intensity = static_cast<int>(maxCh * (static_cast<double>(DefaultIntensity) / NeutralTint));
		if (intensity < MinNonZeroIntensity)
		{
			intensity = 0;
			red = green = blue = NeutralTint;
			return;
		}

		const double inv = static_cast<double>(DefaultIntensity) / intensity;
		red = (red == maxCh) ? NeutralTint : static_cast<int>(red * inv);
		green = (green == maxCh) ? NeutralTint : static_cast<int>(green * inv);
		blue = (blue == maxCh) ? NeutralTint : static_cast<int>(blue * inv);
	};

	const auto acquireNormalDrawer = [](int red, int green, int blue)
	{
		auto* const pDrawer = LightConvertClass::InitLightConvert(red, green, blue);
		// Passing (-1, -1, -1, false) preserves Color1 while clearing active superweapon tint (Color2).
		if (pDrawer->Tinted)
			pDrawer->UpdateColors(-1, -1, -1, false);
		return pDrawer;
	};

	const auto& tint = ScenarioClass::Instance->NormalLighting.Tint;
	const int globalRed = TintPercentToMilli * tint.Red;
	const int globalGreen = TintPercentToMilli * tint.Green;
	const int globalBlue = TintPercentToMilli * tint.Blue;

	// 1. Update standard ColorScheme palettes and custom hash palettes.
	// Palettes store unlit UI (ShadeCount == 1, even indices) and map-lit (odd indices) scheme pairs.
	for (const auto pScheme : ColorScheme::Array)
		if (pScheme->ShadeCount > 1)
			pScheme->LightConvert->UpdateColors(globalRed, globalGreen, globalBlue, false);

	for (const auto& [key, node] : CustomPaletteEntries())
	{
		const auto& schemes = *node->Schemes;
		for (int i = 1; i < schemes.Count; i += 2)
			schemes[i]->LightConvert->UpdateColors(globalRed, globalGreen, globalBlue, false);
	}

	// 2. Drain any in-flight deferred light updates cleanly via the engine's own queue handler.
	if (LightSourceClass::PendingCells.Count > 0)
		LightSourceClass::UpdateLightConverts(0, true);

	// 3. Keep Array[0] neutral (1000,1000,1000) and exit any active SW tint before acquiring drawers.
	auto& drawers = LightConvertClass::Array;
	auto* const pDefault = drawers.Count > 0 ? drawers[0] : LightConvertClass::InitLightConvert(NeutralTint, NeutralTint, NeutralTint);
	if (pDefault->Color1 != TintStruct { NeutralTint, NeutralTint, NeutralTint })
		pDefault->UpdateColors(NeutralTint, NeutralTint, NeutralTint, false);
	else if (pDefault->Tinted)
		pDefault->UpdateColors(-1, -1, -1, false);

	// 4. Shared drawer & intensity for cells with no active light sources.
	int globalIntensity = DefaultIntensity;
	int globalNormR = globalRed;
	int globalNormG = globalGreen;
	int globalNormB = globalBlue;
	adjustTileRGB(globalIntensity, globalNormR, globalNormG, globalNormB);
	auto* const pGlobalDrawer = acquireNormalDrawer(globalNormR, globalNormG, globalNormB);

	// 5. Single-pass accumulation for cells covered by active light sources (mirrors LightSourceClass::Apply, 0x554B10).
	// MapClass::Cells is a flat 512x512 grid (MapClass::MaxCells = 0x40000) indexed as cy * 512 + cx,
	// so valid cell coordinates are [0, 511]. Distances are measured from each cell's lepton center.
	constexpr int MapGridWidth = 512;
	constexpr int MaxCellCoord = MapGridWidth - 1;
	constexpr int CellLeptons = Unsorted::LeptonsPerCell;
	constexpr int HalfCellLeptons = CellLeptons / 2;
	constexpr int64_t FalloffScale = 1000; // Linear distance falloff in thousandths [0..1000], matching vanilla.

	struct CellLightAccum
	{
		int Ambient { 0 };
		int Red { 0 };
		int Green { 0 };
		int Blue { 0 };
	};

	const auto& cells = MapClass::Instance.Cells;
	const int detailLevel = GameOptionsClass::Instance.DetailLevel;

	std::vector<int> cellSlots;
	std::vector<CellLightAccum> cellAccums;

	if (LightSourceClass::Array.Count > 0)
	{
		cellSlots.assign(cells.Capacity, -1);

		for (const auto pLight : LightSourceClass::Array)
		{
			if (!pLight->Activated || detailLevel < pLight->DetailLevel || pLight->LightVisibility <= 0)
				continue;

			const int vis = pLight->LightVisibility;
			const int centerX = pLight->Location.X / CellLeptons;
			const int centerY = pLight->Location.Y / CellLeptons;
			const int radius = vis / CellLeptons + 1;
			const int64_t visSq = static_cast<int64_t>(vis) * vis;

			const int minY = std::max(0, centerY - radius);
			const int maxY = std::min(MaxCellCoord, centerY + radius);
			const int minX = std::max(0, centerX - radius);
			const int maxX = std::min(MaxCellCoord, centerX + radius);

			for (int cy = minY; cy <= maxY; ++cy)
			{
				const int64_t worldDy = static_cast<int64_t>(cy * CellLeptons + HalfCellLeptons) - pLight->Location.Y;
				const int64_t dySq = worldDy * worldDy;
				if (dySq > visSq)
					continue;

				const int rowBase = cy * MapGridWidth;
				for (int cx = minX; cx <= maxX; ++cx)
				{
					const int cellIdx = cx + rowBase;
					if (!cells.Items[cellIdx])
						continue;

					const int64_t worldDx = static_cast<int64_t>(cx * CellLeptons + HalfCellLeptons) - pLight->Location.X;
					const int64_t distSq = worldDx * worldDx + dySq;
					if (distSq > visSq)
						continue;

					const int dist = static_cast<int>(std::sqrt(static_cast<double>(distSq)));
					if (dist > vis)
						continue;

					const int64_t factor = (FalloffScale * vis - FalloffScale * dist) / vis;
					int& slot = cellSlots[cellIdx];
					if (slot < 0)
					{
						slot = static_cast<int>(cellAccums.size());
						cellAccums.emplace_back();
					}

					auto& acc = cellAccums[slot];
					acc.Ambient += static_cast<int>((factor * pLight->LightIntensity) / FalloffScale);
					acc.Red += static_cast<int>((factor * pLight->LightTint.Red) / FalloffScale);
					acc.Green += static_cast<int>((factor * pLight->LightTint.Green) / FalloffScale);
					acc.Blue += static_cast<int>((factor * pLight->LightTint.Blue) / FalloffScale);
				}
			}
		}
	}

	// 6. Single pass over allocated map cells + reclaim unused drawers.
	const bool hasLitCells = !cellAccums.empty();
	for (int cellIdx = 0; cellIdx < cells.Capacity; ++cellIdx)
	{
		const auto pCell = cells.Items[cellIdx];
		if (!pCell)
			continue;

		if (hasLitCells && cellSlots[cellIdx] >= 0)
		{
			const auto& acc = cellAccums[cellSlots[cellIdx]];
			int intensity = DefaultIntensity;
			int r = globalRed + acc.Red;
			int g = globalGreen + acc.Green;
			int b = globalBlue + acc.Blue;
			adjustTileRGB(intensity, r, g, b);
			pCell->InitLightConvert(acquireNormalDrawer(r, g, b), intensity, acc.Ambient);
		}
		else
		{
			pCell->InitLightConvert(pGlobalDrawer, globalIntensity, 0);
		}

		pCell->UpdateCellLighting();
	}

	ScenarioLightingState::FreeUnusedTerrainDrawers(0, true);
	MapClass::Instance.MarkNeedsRedraw(GScreenClass::RedrawMode::Tactical);
}
