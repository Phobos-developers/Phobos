#include "Body.h"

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
	const auto table = SchemeLibrary::Instance->Palettes;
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
