#pragma once

#include <ColorScheme.h>
#include <vector>

class PhobosStreamReader;
class PhobosStreamWriter;

class ScenarioLightingState
{
public:
	static std::unique_ptr<ScenarioLightingState> Load(PhobosStreamReader& stm);
	static void Save(PhobosStreamWriter& stm);
	static void Restore();

	static void ApplyRetint();
	static bool __fastcall FreeUnusedTerrainDrawers(int timeBudgetMs, bool force);

private:
	struct PaletteTint
	{
		HashString Key;
		TintStruct RGB;
	};

	struct TerrainDrawerState
	{
		enum : int { None = 0, Tinted = 1, DefaultDrawer = 2 };

		TintStruct NormalTint;
		TintStruct EffectTint;
		int ShadeCount;
		int Flags; // Bit 0 is the previously serialized Tinted value.
	};

	TintStruct HousePaletteTint { -1, -1, -1 };
	std::vector<PaletteTint> CustomPaletteTints { };
	std::vector<TerrainDrawerState> TerrainDrawers { };
	std::vector<unsigned int> CellTerrainDrawers { };

	void CapturePaletteTints();
	void CaptureTerrainDrawers();
	void RestorePaletteTints() const;
	void RestoreTerrainDrawers() const;
};
