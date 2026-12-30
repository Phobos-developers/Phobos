#include "SkillUIInternal.h"

using namespace SkillUIDetail;

namespace SkillUIDetail
{
	struct SkillPreviewResourceCache
	{
		std::string FileName{};
		SHPStruct* PreviewImage = nullptr;
		bool PreviewAttempted = false;
		const BuildingTypeClass* BuildupType = nullptr;
		SHPStruct* BuildupImage = nullptr;
		bool BuildupAttempted = false;
	};

	SkillPreviewResourceCache g_SkillPreviewResources{};

	void ClearSkillPreviewResourceCache()
	{
		g_SkillPreviewResources = {};
	}

	SHPStruct* GetSkillPreviewImage(const SkillStageData* stage)
	{
		if (!stage)
		{
			return nullptr;
		}
		const std::string& previewName = !stage->PreviewShards.empty()
			? stage->PreviewShards : stage->PreviewSHP;
		if (previewName.empty())
		{
			return nullptr;
		}
		if (g_SkillPreviewResources.FileName != previewName)
		{
			g_SkillPreviewResources.FileName = previewName;
			g_SkillPreviewResources.PreviewImage = nullptr;
			g_SkillPreviewResources.PreviewAttempted = false;
		}
		if (!g_SkillPreviewResources.PreviewAttempted)
		{
			g_SkillPreviewResources.PreviewAttempted = true;
			g_SkillPreviewResources.PreviewImage = FileSystem::LoadSHPFile(
				g_SkillPreviewResources.FileName.c_str());
		}
		return g_SkillPreviewResources.PreviewImage;
	}

	SHPStruct* GetSkillBuildupImage(BuildingTypeClass* type)
	{
		if (!type)
		{
			return nullptr;
		}
		if (g_SkillPreviewResources.BuildupType != type)
		{
			g_SkillPreviewResources.BuildupType = type;
			g_SkillPreviewResources.BuildupImage = nullptr;
			g_SkillPreviewResources.BuildupAttempted = false;
		}
		if (!g_SkillPreviewResources.BuildupAttempted)
		{
			g_SkillPreviewResources.BuildupAttempted = true;
			g_SkillPreviewResources.BuildupImage = type->LoadBuildup();
		}
		return g_SkillPreviewResources.BuildupImage;
	}
	struct RangeCircleArc
	{
		CoordStruct Center{};
		double From = 0.0;
		double To = 0.0;
	};

	struct RangeCircleCache
	{
		uint64_t SkillId = 0;
		int Radius = 0;
		int Cooldown = 0;
		std::vector<CoordStruct> Centers{};
		std::vector<RangeCircleArc> Arcs{};
	};

	RangeCircleCache g_RangeCircleCache{};

	struct RangeCircleGeometryCache
	{
		int Radius = -1;
		std::vector<CoordStruct> Offsets{};
	};

	std::array<RangeCircleGeometryCache, 4> g_RangeCircleGeometry{};
	size_t g_RangeCircleGeometryNext = 0;

	const std::vector<CoordStruct>& GetRangeCircleOffsets(int radius)
	{
		for (const auto& entry : g_RangeCircleGeometry)
		{
			if (entry.Radius == radius && !entry.Offsets.empty())
			{
				return entry.Offsets;
			}
		}
		RangeCircleGeometryCache& slot = g_RangeCircleGeometry[g_RangeCircleGeometryNext];
		g_RangeCircleGeometryNext = (g_RangeCircleGeometryNext + 1) % g_RangeCircleGeometry.size();
		slot.Radius = radius;
		slot.Offsets.clear();
		slot.Offsets.reserve(97);
		const double twoPi = 2.0 * 3.14159265358979323846;
		for (int i = 0; i <= 96; ++i)
		{
			const double angle = twoPi * static_cast<double>(i) / 96;
			slot.Offsets.push_back(CoordStruct{
				static_cast<int>(std::cos(angle) * radius),
				static_cast<int>(std::sin(angle) * radius), 0 });
		}
		return slot.Offsets;
	}

	bool ClipOverlayLine(Point2D& start, Point2D& end, const RectangleStruct& rect)
	{
		if (rect.Width <= 0 || rect.Height <= 0)
		{
			return false;
		}
		const double xmin = rect.X;
		const double xmax = rect.X + rect.Width - 1;
		const double ymin = rect.Y;
		const double ymax = rect.Y + rect.Height - 1;
		double x0 = start.X;
		double y0 = start.Y;
		double x1 = end.X;
		double y1 = end.Y;
		double t0 = 0.0;
		double t1 = 1.0;
		const double dx = x1 - x0;
		const double dy = y1 - y0;
		auto clip = [&](double p, double q) -> bool
		{
			if (p == 0.0)
			{
				return q >= 0.0;
			}
			const double r = q / p;
			if (p < 0.0)
			{
				if (r > t1)
				{
					return false;
				}
				if (r > t0)
				{
					t0 = r;
				}
			}
			else
			{
				if (r < t0)
				{
					return false;
				}
				if (r < t1)
				{
					t1 = r;
				}
			}
			return true;
		};
		if (!clip(-dx, x0 - xmin) || !clip(dx, xmax - x0)
			|| !clip(-dy, y0 - ymin) || !clip(dy, ymax - y0))
		{
			return false;
		}
		start.X = static_cast<int>(std::lround(x0 + t0 * dx));
		start.Y = static_cast<int>(std::lround(y0 + t0 * dy));
		end.X = static_cast<int>(std::lround(x0 + t1 * dx));
		end.Y = static_cast<int>(std::lround(y0 + t1 * dy));
		return true;
	}

	BlitterFlags PreviewBlitterFlags(int opacity)
	{
		BlitterFlags flags = BlitterFlags::Centered
			| BlitterFlags::Nonzero | BlitterFlags::MultiPass;
		switch (opacity)
		{
		case 0:
			break;
		case 25:
			flags |= BlitterFlags::TransLucent25;
			break;
		case 50:
			flags |= BlitterFlags::TransLucent50;
			break;
		case 75:
		default:
			flags |= BlitterFlags::TransLucent75;
			break;
		}
		return flags;
	}
	void ResetRangeCircleGeometryCache()
	{
		g_RangeCircleGeometry = {};
		g_RangeCircleGeometryNext = 0;
	}
}

namespace
{
	void DrawFoundationBlockers(BuildingTypeClass* type, CellStruct origin,
		HouseClass* owner, TacticalClass* tactical, DSurface* surface, int previewZ,
		FoundationTerrainMode terrainMode)
	{
		(void)owner;
		if (!type || !tactical || !surface)
		{
			return;
		}

		FoundationPreview preview{};
		if (!PlacementManager::PreviewFoundation(
			type, CellClass::Cell2Coord(origin), nullptr, preview, terrainMode))
		{
			return;
		}

		const ColorStruct red{ 255, 0, 0 };
		const ColorStruct green{ 0, 255, 0 };
		const int cornerX[4] = { -128, 128, 128, -128 };
		const int cornerY[4] = { -128, -128, 128, 128 };

		for (const CellStruct& cell : preview.Cells)
		{
			CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
			if (!pCell)
			{
				continue;
			}
			const bool blocked = preview.BlockedCells.find(pCell) != preview.BlockedCells.end();
			ColorStruct color = blocked ? red : green;
			const CoordStruct base = CellClass::Cell2Coord(cell);

			Point2D pts[4];
			for (int k = 0; k < 4; ++k)
			{
				const CoordStruct corner{
					base.X + cornerX[k],
					base.Y + cornerY[k],
					previewZ };
				pts[k] = SkillCoordsToClient(tactical, corner);
			}

			int minY = pts[0].Y;
			int maxY = pts[0].Y;
			for (int k = 1; k < 4; ++k)
			{
				minY = std::min(minY, pts[k].Y);
				maxY = std::max(maxY, pts[k].Y);
			}

			for (int y = minY; y <= maxY; ++y)
			{
				int minCrossX = INT_MAX;
				int maxCrossX = INT_MIN;
				for (int k = 0; k < 4; ++k)
				{
					const int n = (k + 1) % 4;
					if ((pts[k].Y <= y && pts[n].Y > y)
						|| (pts[n].Y <= y && pts[k].Y > y))
					{
						const double t = static_cast<double>(y - pts[k].Y)
							/ static_cast<double>(pts[n].Y - pts[k].Y);
						const int crossX = static_cast<int>(
							pts[k].X + t * (pts[n].X - pts[k].X));
						minCrossX = std::min(minCrossX, crossX);
						maxCrossX = std::max(maxCrossX, crossX);
					}
				}
				if (minCrossX <= maxCrossX)
				{
					RectangleStruct row{
						minCrossX, y,
						std::max(1, maxCrossX - minCrossX), 1 };
					surface->FillRectTrans(&row, &color, 128);
				}
			}
		}
	}
}

namespace SkillUIDetail
{
	ResolvedClick g_FrameResolvedClick{};
	bool g_FrameResolvedClickValid = false;

void InvalidateFrameResolvedClick()
{
	g_FrameResolvedClickValid = false;
}

ResolvedClick ResolveClickFromMouse(TacticalClass* tactical, const Point2D& mouse)
{
	ResolvedClick result{};
	result.MousePoint = mouse;
	const RectangleStruct& view = DSurface::ViewBounds;
	Point2D src{ mouse.X - view.X, mouse.Y - view.Y };
	BYTE a5 = 0;
	BYTE a6 = 0;
	if ((&DisplayClass::Instance != nullptr)
		&& DisplayClass::Instance.ProcessClickCoords(
			&src, &result.Cell, &result.Location, &result.Object, &a5, &a6))
	{
		result.Valid = true;
		result.FromEngine = true;
		return result;
	}

	result.Location = tactical->ClientToCoords(mouse);
	result.Cell = CellClass::Coord2Cell(result.Location);
	result.Valid = true;
	return result;
}

const ResolvedClick& GetFrameResolvedClick()
{
	WWMouseClass* mouse = WWMouseClass::Instance;
	TacticalClass* tactical = TacticalClass::Instance;
	if (!mouse || !tactical)
	{
		g_FrameResolvedClick = {};
		g_FrameResolvedClickValid = false;
		return g_FrameResolvedClick;
	}
	Point2D mousePoint{};
	if (!mouse->GetCoords(&mousePoint))
	{
		g_FrameResolvedClick = {};
		g_FrameResolvedClickValid = false;
		return g_FrameResolvedClick;
	}
	if (!g_FrameResolvedClickValid
		|| g_FrameResolvedClick.MousePoint.X != mousePoint.X
		|| g_FrameResolvedClick.MousePoint.Y != mousePoint.Y)
	{
		g_FrameResolvedClick = ResolveClickFromMouse(tactical, mousePoint);
		g_FrameResolvedClickValid = true;
	}
	return g_FrameResolvedClick;
}

CellStruct ResolveClickCellFromMouse()
{
	const ResolvedClick& click = GetFrameResolvedClick();
	if (!click.Valid)
	{
		return CellStruct{};
	}
	if (click.FromEngine && MapClass::Instance.TryGetCellAt(click.Cell))
	{
		return click.Cell;
	}
	const CellStruct zoneCell = *reinterpret_cast<const CellStruct*>(0x88095Cu)
		+ *reinterpret_cast<const CellStruct*>(0x880960u);
	if (MapClass::Instance.TryGetCellAt(zoneCell))
	{
		return zoneCell;
	}
	return click.Cell;
}

}

void SkillUIManager::DrawPlacementPreview()
{	if (!this->PlacementMode && !this->Targeting)
	{
		return;
	}

	const uint64_t skillId = this->PlacementMode
		? this->PlacementSkill : this->TargetingSkill;
	const SkillTypeData* data = SkillTypeRegistry::Get(skillId);
	if (!data)
	{
		return;
	}
	TechnoClass* placementCaster = nullptr;
	for (const UnitKey& key : this->TargetingPool)
	{
		if (TechnoClass* unit = key.Resolve())
		{
			placementCaster = unit;
			break;
		}
	}
	if (!placementCaster)
	{
		placementCaster = this->ActivePanelFocus();
	}
	BuildingTypeClass* placementBuilding =
		ResolveSkillPlacementBuildingType(data, placementCaster);
	const SkillStageData* previewBuildingStage =
		ResolveSkillPreviewBuildingStage(data);
	TechnoTypeClass* previewType =
		ResolveSkillPreviewTechnoType(data, placementCaster);
	const SkillStageData* previewStage = nullptr;
	if (!previewBuildingStage)
	{
		if (!data->Cast.PreviewSHP.empty() || !data->Cast.PreviewShards.empty())
		{
			previewStage = &data->Cast;
		}
		else if (!data->Channel.PreviewSHP.empty() || !data->Channel.PreviewShards.empty())
		{
			previewStage = &data->Channel;
		}
		else if (!data->Windup.PreviewSHP.empty() || !data->Windup.PreviewShards.empty())
		{
			previewStage = &data->Windup;
		}
	}
	const FoundationTerrainMode previewTerrainMode = ResolveSkillPreviewTerrainMode(data);
	if (!previewType && !previewStage)
	{
		return;
	}
	if (!this->PlacementMode && data->SpawnType.empty() && !previewStage
		&& !previewType)
	{
		return;
	}
	BuildingTypeClass* type = placementBuilding
		? placementBuilding
		: (previewType && previewType->WhatAmI() == AbstractType::BuildingType
			? static_cast<BuildingTypeClass*>(previewType) : nullptr);
	bool customDrawn = false;
	if (previewStage)
	{
		SHPStruct* previewImage = GetSkillPreviewImage(previewStage);
		if (!previewImage)
		{
			return;
		}
		TacticalClass* tactical = TacticalClass::Instance;
		HouseClass* owner = HouseClass::CurrentPlayer;
		if (!tactical || !owner)
		{
			return;
		}
		const CellStruct cell = ResolveClickCellFromMouse();
		CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
		if (!pCell)
		{
			return;
		}

		const CellStruct placementOrigin = type
			? PlacementManager::GetBuildingAnchor(type, cell) : cell;
		const bool shardMode = !previewStage->PreviewShards.empty();
		const SkillPreviewOrigin originMode = previewStage->PreviewOrigin;
		const int facings = std::clamp(previewStage->PreviewFacings, 1, 128);
		const int animRate = std::max(1, previewStage->AnimRate);
		const int frames = std::max(1, static_cast<int>(previewImage->Frames));
		const int low = std::clamp(previewStage->PreviewLow, 0, frames - 1);
		const int high = std::clamp(previewStage->PreviewHigh, low, frames - 1);
		const int maxAnimLength = std::max(1, (frames - low) / facings);
		const int animLength = std::clamp(previewStage->PreviewAnimLength,
			1, maxAnimLength);

		CoordStruct mouseWorld = CellClass::Cell2Coord(cell,
			pCell->GetCellCoords().Z);
		CoordStruct originWorld = CellClass::Cell2Coord(placementOrigin,
			pCell->GetCellCoords().Z);
		bool hasDirection = false;
		if (originMode != SkillPreviewOrigin::Cursor)
		{
			TechnoClass* representative = nullptr;
			for (const UnitKey& key : this->TargetingPool)
			{
				if (TechnoClass* unit = key.Resolve())
				{
					representative = unit;
					break;
				}
			}
			if (!representative)
			{
				representative = this->ActivePanelFocus();
			}
			if (!representative || !representative->IsAlive
				|| representative->InLimbo)
			{
				return;
			}
			SkillStatus* status = SkillStatus::From(representative);
			if (originMode == SkillPreviewOrigin::Record)
			{
				if (!status || !status->GetRecordedPointCoords(originWorld))
				{
					originWorld = representative->GetCoords();
				}
			}
			else
			{
				originWorld = representative->GetCoords();
			}
			hasDirection = true;
		}

		if (type)
		{
			DrawFoundationBlockers(type, placementOrigin, owner, tactical,
				DSurface::Temp, pCell->GetCellCoords().Z,
				previewTerrainMode);
		}

		static const SHPStruct* animImage = nullptr;
		static int animFrame = 0;
		static int animTimer = 0;
		static int lastAnimLogicFrame = -1;
		const int currentLogicFrame = static_cast<int>(Unsorted::CurrentFrame);
		if (animImage != previewImage)
		{
			animImage = previewImage;
			animFrame = 0;
			animTimer = 0;
			lastAnimLogicFrame = currentLogicFrame;
		}
		const bool directional = hasDirection && facings > 1;
		const int animCount = directional ? animLength : (high - low + 1);
		if (currentLogicFrame != lastAnimLogicFrame)
		{
			const int delta = currentLogicFrame > lastAnimLogicFrame
				? (currentLogicFrame - lastAnimLogicFrame) : 1;
			lastAnimLogicFrame = currentLogicFrame;
			animTimer += delta;
			if (animTimer >= animRate)
			{
				const int steps = animTimer / animRate;
				animTimer %= animRate;
				animFrame = (animFrame + steps) % std::max(1, animCount);
			}
		}
		const int animStep = animFrame % std::max(1, animCount);

		int facing = 0;
		if (directional)
		{
			// Ares unit/custom facing convention:
			// highest = Int2Highest(Facings); offset = 1 << (highest - 3)
			// facing = TranslateFixedPoint(16, highest, Raw, offset)
			// For power-of-two counts this is round(Raw * Facings / 65536) + Facings/8.
			const DirStruct dir = Point2Dir(originWorld, mouseWorld);
			const long long scaled = static_cast<long long>(dir.Raw) * facings;
			const int directionIndex = static_cast<int>((scaled + 32768) / 65536) % facings;
			const int facingOffset = facings / 8;
			facing = (directionIndex + facingOffset) % facings;
		}
		int frame = low + animStep;
		if (directional)
		{
			frame = low + facing * animLength + animStep;
		}
		frame = std::clamp(frame, 0, frames - 1);

		ConvertClass* palette = previewStage->PreviewPalette.empty()
			? nullptr : GetPanelPalette(previewStage->PreviewPalette);
		if (!palette)
		{
			DynamicVectorClass<ColorScheme*>* palettes = previewType
				? previewType->Palette : nullptr;
			const int colorIndex = owner->ColorSchemeIndex;
			ColorScheme* scheme = palettes
				? palettes->Items[colorIndex] : ColorScheme::Array.Items[colorIndex];
			palette = scheme ? scheme->LightConvert : nullptr;
		}
		if (!palette)
		{
			return;
		}

		const BlitterFlags flags = PreviewBlitterFlags(previewStage->PreviewSHPOpacity);
		RectangleStruct rect = DSurface::Temp->GetRect();
		rect.Height -= 32;

		auto drawAt = [&](const CoordStruct& world)
		{
			Point2D point = SkillCoordsToClient(tactical, world);
			point.Y -= 15;
			DSurface::Temp->DrawSHP(palette, previewImage, frame, &point, &rect, flags,
				0, 0, ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
		};

		std::vector<CoordStruct> centers{};
		if (originMode == SkillPreviewOrigin::Cursor || !shardMode)
		{
			centers.push_back(originWorld);
		}
		else
		{
			const long long dx = static_cast<long long>(mouseWorld.X) - originWorld.X;
			const long long dy = static_cast<long long>(mouseWorld.Y) - originWorld.Y;
			const double distance = std::sqrt(static_cast<double>(dx * dx + dy * dy));
			const int step = std::max(1, previewStage->PreviewShardSpacing);
			int count = 1;
			if (distance > 0.0)
			{
				count = static_cast<int>(std::floor(
					distance / static_cast<double>(step))) + 1;
			}
			count = std::clamp(count, 1, 128);
			for (int i = 0; i < count; ++i)
			{
				const double t = distance > 0.0
					? std::min(1.0, (static_cast<double>(i * step)) / distance) : 0.0;
				CoordStruct center = originWorld;
				center.X += static_cast<int>(static_cast<double>(dx) * t);
				center.Y += static_cast<int>(static_cast<double>(dy) * t);
				centers.push_back(center);
			}
		}

		if (centers.empty())
		{
			return;
		}
		std::sort(centers.begin(), centers.end(),
			[](const CoordStruct& a, const CoordStruct& b) { return a.Y < b.Y; });
		for (const CoordStruct& center : centers)
		{
			drawAt(center);
		}
		customDrawn = true;
	}
	if (!type)
	{
		if (customDrawn)
		{
			return;
		}
		TechnoTypeClass* spawnType = previewType;
		if (!spawnType)
		{
			return;
		}
		SHPStruct* image = spawnType->GetImage();
		TacticalClass* tactical = TacticalClass::Instance;
		HouseClass* owner = HouseClass::CurrentPlayer;
		if (!tactical || !owner)
		{
			return;
		}
		const CellStruct cell = ResolveClickCellFromMouse();
		CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
		if (!pCell)
		{
			return;
		}
		int frame = 0;
		const BlitterFlags flags = PreviewBlitterFlags(
			data ? data->Cast.PreviewSHPOpacity : 75);
		RectangleStruct rect = DSurface::Temp->GetRect();
		rect.Height -= 32;
		Point2D point = SkillCoordsToClient(tactical,
			CellClass::Cell2Coord(cell, pCell->GetCellCoords().Z));
		point.Y -= 15;
		const int colorIndex = owner->ColorSchemeIndex;
		ConvertClass* palette = nullptr;
		DynamicVectorClass<ColorScheme*>* palettes = spawnType->Palette;
		ColorScheme* scheme = palettes
			? palettes->Items[colorIndex] : ColorScheme::Array.Items[colorIndex];
		palette = scheme ? scheme->LightConvert : nullptr;
		if (!palette)
		{
			return;
		}
		DSurface::Temp->DrawSHP(palette, image, frame, &point, &rect, flags,
			0, 0, ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
		return;
	}	if (!type)
	{
		return;
	}

	TacticalClass* tactical = TacticalClass::Instance;
	HouseClass* owner = HouseClass::CurrentPlayer;
	if (!tactical || !owner)
	{
		return;
	}

	const CellStruct cell = ResolveClickCellFromMouse();
	CellClass* pCell = MapClass::Instance.TryGetCellAt(cell);
	if (!pCell)
	{
		return;
	}

		if (customDrawn)
		{
			return;
		}
		const CellStruct origin = PlacementManager::GetBuildingAnchor(type, cell);
		DrawFoundationBlockers(type, origin, owner, tactical,
			DSurface::Temp, pCell->GetCellCoords().Z,
			previewTerrainMode);

SHPStruct* image = GetSkillBuildupImage(type);
	int frame = 0;
	if (image)
	{
		frame = std::max(0, static_cast<int>(image->Frames / 2) - 1);
	}
	else
	{
		image = type->GetImage();
	}
	if (!image)
	{
		return;
	}

	const int buildingOpacity = previewBuildingStage
		? previewBuildingStage->PreviewBuildingOpacity
		: (data ? data->Cast.PreviewBuildingOpacity : 75);
	const BlitterFlags flags = PreviewBlitterFlags(buildingOpacity);
	RectangleStruct rect = DSurface::Temp->GetRect();
	rect.Height -= 32;
	Point2D point = SkillCoordsToClient(tactical,
		CellClass::Cell2Coord(origin, pCell->GetCellCoords().Z));
	point.Y -= 15;

	const int colorIndex = owner->ColorSchemeIndex;
	DynamicVectorClass<ColorScheme*>* palettes = type->Palette;
	ColorScheme* scheme = palettes
		? palettes->Items[colorIndex] : ColorScheme::Array.Items[colorIndex];
	ConvertClass* palette = scheme ? scheme->LightConvert : nullptr;
	if (!palette)
	{
		return;
	}
	DSurface::Temp->DrawSHP(palette, image, frame, &point, &rect, flags,
		0, 0, ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
}
void SkillUIManager::DrawCastQueueLines()
{
	if (!this->Visible || (!this->Targeting && this->SelectedUnits.empty()))
	{
		return;
	}
	TacticalClass* tactical = TacticalClass::Instance;
	DSurface* surface = DSurface::Composite;
	if (!tactical || !surface)
	{
		return;
	}

	std::vector<TechnoClass*> units = this->Targeting
		? ResolveUnitKeys(this->TargetingPool) : ResolveUnitKeys(this->SelectedUnits);
	if (units.empty())
	{
		return;
	}
	std::vector<TechnoClass*> visited{};
	visited.reserve(units.size());
	const COLORREF color = Drawing::RGB_To_Int(0, 255, 0);

	for (TechnoClass* unit : units)
	{
		if (!unit || std::find(visited.begin(), visited.end(), unit) != visited.end())
		{
			continue;
		}
		visited.push_back(unit);
		SkillStatus* status = SkillStatus::From(unit);
		if (!status || (!status->Pending.Active && status->CastQueue.empty()))
		{
			continue;
		}

		std::vector<CellStruct> points{};
		if (status->Pending.Active && status->Pending.SkillId != 0
			&& status->Pending.Kind != 0)
		{
			const SkillTypeData* pendingSkill = SkillTypeRegistry::Get(status->Pending.SkillId);
			if (pendingSkill && pendingSkill->DrawIndicatorLine)
			{
				points.push_back(status->Pending.Cell);
			}
		}
		for (const SkillStatus::QueuedCast& queued : status->CastQueue)
		{
			if (queued.SkillId == 0 || queued.Kind == 0)
			{
				continue;
			}
			const SkillTypeData* queuedSkill = SkillTypeRegistry::Get(queued.SkillId);
			if (queuedSkill && queuedSkill->DrawIndicatorLine)
			{
				points.push_back(queued.Cell);
			}
		}
		if (points.empty())
		{
			continue;
		}

		const RectangleStruct& clipRect = DSurface::ViewBounds;
		CoordStruct start = unit->GetCoords();
		Point2D previous{};
		bool hasPrevious = false;
		auto emit = [&](const CoordStruct& world)
		{
			Point2D screen{};
			if (SkillTryCoordsToClient(tactical, world, screen))
			{
				if (hasPrevious)
				{
					Point2D a = previous;
					Point2D b = screen;
					if (ClipOverlayLine(a, b, clipRect))
					{
						surface->DrawLine(&a, &b, color);
					}
				}
				previous = screen;
				hasPrevious = true;
			}
			else
			{
				hasPrevious = false;
			}
		};

		emit(start);
		for (const CellStruct& cell : points)
		{
			emit(CellClass::Cell2Coord(cell));
		}
	}
}

void SkillUIManager::DrawRangeCircles()
{
	if (!this->Visible)
	{
		return;
	}

	const SkillTypeData* skill = nullptr;
	SkillButton* hoveredButton = nullptr;
	if (this->Targeting)
	{
		skill = SkillTypeRegistry::Get(this->TargetingSkill);
	}
	else
	{
		hoveredButton = this->GetCurrentButton();
		if (!hoveredButton || !hoveredButton->Button
			|| hoveredButton->Button->Action != CommandAction::CastSkill)
		{
			return;
		}
		skill = SkillTypeRegistry::Get(hoveredButton->Button->SkillId);
	}

	if (!skill || skill->Type == SkillType::Self || skill->GlobalRange)
	{
		return;
	}
	const bool wantRangeCircle = skill->RangeCircle && skill->Range > 0;
	const bool wantPreviewRange = this->Targeting && skill->PreviewRange > 0;
	if (!wantRangeCircle && !wantPreviewRange)
	{
		return;
	}

	std::vector<TechnoClass*> units{};
	if (wantRangeCircle)
	{
		if (this->Targeting)
		{
			units = ResolveUnitKeys(this->TargetingPool);
		}
		else if (hoveredButton)
		{
			for (TechnoClass* unit : this->ButtonUnits(hoveredButton))
			{
				SkillStatus* unitStatus = SkillStatus::From(unit);
				if (unitStatus && unitStatus->HasSkill(hoveredButton->Button->SkillId))
				{
					units.push_back(unit);
				}
			}
		}
	}

	TacticalClass* tactical = TacticalClass::Instance;
	DSurface* surface = DSurface::Composite;
	if (!tactical || !surface)
	{
		return;
	}
	RectangleStruct clipRect = surface->GetRect();
	clipRect.Height -= 34;

	auto drawClippedLine = [&](const Point2D& from, const Point2D& to, COLORREF color)
	{
		Point2D a = from;
		Point2D b = to;
		if (ClipOverlayLine(a, b, clipRect))
		{
			surface->DrawLine(&a, &b, color);
		}
	};

	const int fullSegments = 96;
	auto drawArc = [&](const CoordStruct& center, int radius, double from, double to, COLORREF color)
	{
		const double span = to - from;
		if (radius <= 0 || span <= 0.0)
		{
			return;
		}

		const int segments = std::max(2, static_cast<int>(std::ceil(fullSegments * span / (2.0 * 3.14159265358979323846))));
		Point2D previous{};
		bool hasPrevious = false;
		for (int i = 0; i <= segments; ++i)
		{
			const double angle = from + span * static_cast<double>(i) / segments;
			CoordStruct point = center;
			point.X += static_cast<int>(std::cos(angle) * radius);
			point.Y += static_cast<int>(std::sin(angle) * radius);

			Point2D screen{};
			if (SkillTryCoordsToClient(tactical, point, screen))
			{
				if (hasPrevious)
				{
					drawClippedLine(previous, screen, color);
				}
				previous = screen;
				hasPrevious = true;
			}
			else
			{
				hasPrevious = false;
			}
		}
	};

	auto drawCircle = [&](const CoordStruct& center, int radius, COLORREF color)
	{
		const auto& offsets = GetRangeCircleOffsets(radius);
		Point2D previous{};
		bool hasPrevious = false;
		for (const CoordStruct& offset : offsets)
		{
			CoordStruct point = center;
			point.X += offset.X;
			point.Y += offset.Y;
			Point2D screen{};
			if (SkillTryCoordsToClient(tactical, point, screen))
			{
				if (hasPrevious)
				{
					drawClippedLine(previous, screen, color);
				}
				previous = screen;
				hasPrevious = true;
			}
			else
			{
				hasPrevious = false;
			}
		}
	};

	const double twoPi = 2.0 * 3.14159265358979323846;
	if (skill->RangeCircle && skill->Range > 0 && !units.empty())
	{
		const int radius = skill->Range * 256;
		const double diameter = static_cast<double>(radius) * 2.0;
		const COLORREF color = Drawing::RGB_To_Int(255, 0, 0);

	std::set<std::pair<int, int>> uniqueCenters{};
	std::vector<CoordStruct> centers{};
	for (TechnoClass* unit : units)
	{
		if (!unit)
		{
			continue;
		}

		CoordStruct center = unit->GetCoords();
		if (skill->UseRecordedPointForRange)
		{
			if (SkillStatus* status = SkillStatus::From(unit))
			{
				status->GetRecordedPointCoords(center);
			}
		}
		if (uniqueCenters.insert({ center.X, center.Y }).second)
		{
			centers.push_back(center);
		}
	}

		if (!skill->RangeCircleCombine)
		{
			for (const CoordStruct& center : centers)
			{
				drawCircle(center, radius, color);
			}
		}
		else
		{
		RangeCircleCache& cache = g_RangeCircleCache;
		bool keyChanged = cache.SkillId != skill->Id || cache.Radius != radius
			|| cache.Centers.size() != centers.size();
		bool centersChanged = keyChanged;
		if (!centersChanged)
		{
			for (size_t i = 0; i < centers.size(); ++i)
			{
				const double dx = static_cast<double>(centers[i].X - cache.Centers[i].X);
				const double dy = static_cast<double>(centers[i].Y - cache.Centers[i].Y);
				if (dx * dx + dy * dy > 4.0)
				{
					centersChanged = true;
					break;
				}
			}
		}

		if (keyChanged || centersChanged || cache.Cooldown <= 0)
		{
			cache.SkillId = skill->Id;
			cache.Radius = radius;
			cache.Centers = centers;
			cache.Cooldown = 10;
			cache.Arcs.clear();

			if (centers.size() == 1)
			{
				cache.Arcs.push_back(RangeCircleArc{ centers.front(), 0.0, twoPi });
			}
			else if (centers.size() > 1)
			{
				std::vector<std::vector<size_t>> neighbors(centers.size());
				if (centers.size() <= 8)
				{
					for (size_t i = 0; i < centers.size(); ++i)
					{
						for (size_t j = 0; j < centers.size(); ++j)
						{
							if (i != j)
							{
								neighbors[i].push_back(j);
							}
						}
					}
				}
				else
				{
					const int bucketSize = std::max(1, static_cast<int>(diameter));
					std::map<std::pair<int, int>, std::vector<size_t>> grid{};
					auto bucketOf = [bucketSize](const CoordStruct& p)
					{
						return std::make_pair(
							static_cast<int>(std::floor(static_cast<double>(p.X) / bucketSize)),
							static_cast<int>(std::floor(static_cast<double>(p.Y) / bucketSize)));
					};
					for (size_t i = 0; i < centers.size(); ++i)
					{
						grid[bucketOf(centers[i])].push_back(i);
					}
					for (size_t i = 0; i < centers.size(); ++i)
					{
						const auto [bx, by] = bucketOf(centers[i]);
						for (int ox = -1; ox <= 1; ++ox)
						{
							for (int oy = -1; oy <= 1; ++oy)
							{
								auto it = grid.find({ bx + ox, by + oy });
								if (it == grid.end())
								{
									continue;
								}
								for (size_t j : it->second)
								{
									if (i != j)
									{
										neighbors[i].push_back(j);
									}
								}
							}
						}
					}
				}

				for (size_t i = 0; i < centers.size(); ++i)
				{
					const CoordStruct center = centers[i];
					std::vector<std::pair<double, double>> covered{};
					for (size_t j : neighbors[i])
					{
						const double dx = static_cast<double>(centers[j].X - center.X);
						const double dy = static_cast<double>(centers[j].Y - center.Y);
						const double distance = std::sqrt(dx * dx + dy * dy);
						if (distance < 1.0 || distance >= diameter)
						{
							continue;
						}

						const double ratio = std::clamp(distance / diameter, -1.0, 1.0);
						const double theta = std::atan2(dy, dx);
						const double alpha = std::acos(ratio);
						double start = theta - alpha;
						double end = theta + alpha;
						while (start < 0.0) { start += twoPi; end += twoPi; }
						while (start >= twoPi) { start -= twoPi; end -= twoPi; }
						if (end <= twoPi)
						{
							covered.emplace_back(start, end);
						}
						else
						{
							covered.emplace_back(start, twoPi);
							covered.emplace_back(0.0, end - twoPi);
						}
					}

					std::sort(covered.begin(), covered.end());
					std::vector<std::pair<double, double>> merged{};
					for (const auto& interval : covered)
					{
						if (merged.empty() || interval.first > merged.back().second)
						{
							merged.push_back(interval);
						}
						else if (interval.second > merged.back().second)
						{
							merged.back().second = interval.second;
						}
					}

					if (merged.size() == 1
						&& merged.front().first <= 1.0e-6
						&& merged.front().second >= twoPi - 1.0e-6)
					{
						continue;
					}

					double cursor = 0.0;
					for (const auto& interval : merged)
					{
						if (interval.first > cursor)
						{
							cache.Arcs.push_back(RangeCircleArc{ center, cursor, interval.first });
						}
						cursor = std::max(cursor, interval.second);
					}
					if (cursor < twoPi)
					{
						cache.Arcs.push_back(RangeCircleArc{ center, cursor, twoPi });
					}
				}
			}
		}
		else if (cache.Cooldown > 0)
		{
			--cache.Cooldown;
		}

		for (const RangeCircleArc& arc : cache.Arcs)
		{
			drawArc(arc.Center, radius, arc.From, arc.To, color);
		}
		}
	}

	if (this->Targeting && skill->PreviewRange > 0)
	{
		const CellStruct cell = ResolveClickCellFromMouse();
		if (MapClass::Instance.TryGetCellAt(cell))
		{
			const CoordStruct center = CellClass::Cell2Coord(cell);
			drawCircle(center, skill->PreviewRange * 256, Drawing::RGB_To_Int(255, 255, 0));
		}
	}
}

void SkillUIManager::RenderTacticalOverlays()
{
	this->DrawCastQueueLines();
	this->DrawRangeCircles();
	this->DrawPlacementPreview();
}
