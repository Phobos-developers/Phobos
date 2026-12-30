#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <GeneralStructures.h>
#include <Ext/Skill/SkillTypeData.h>

class BSurface;
struct SHPStruct;

enum class CommandAction : int
{
	CastSkill = 0,
	OpenSet = 1,
	Back = 2,
	ChannelTogglePause = 3,
	ChannelCancel = 4,
	Cancel = 5,
	Nothing = 6,
	EjectPassenger = 7
};

enum class CommandAnchor : int
{
	Screen = 0,
	Unit = 1
};

enum class CommandStackMode : int
{
	Replace = 0,
	Add = 1
};

enum class CommandLayout : int
{
	Horizontal = 0,
	Vertical = 1,
	Grid = 2
};

inline constexpr const char* DefaultCommandGroup = "THISPANELISBLESSEDBYKENOSIS";

/// <summary>
/// CommandButton：按钮身份在按钮上，按钮绑定 Skill；技能本身不持有 PCX 图标。
/// </summary>
struct CommandButtonData
{
	std::string ID{};

	CommandAction Action = CommandAction::CastSkill;
	std::string Skill{};
	uint64_t SkillId = 0;
	std::string CommandSet{};
	std::vector<std::string> Tags{};
	int CollectPriority = 0;
	uint64_t RegistrationOrder = 0;

	std::string Icon{};
	int IconFrame = 0;
	SHPStruct* IconSHP = nullptr;
	bool IconSHPLoaded = false;

	std::string IconPCX{};
	BSurface* IconSurface = nullptr;
	bool IconLoaded = false;

	// Per-button background (drawn under the icon). DrawBackground=no also skips
	// the default dark button fill.
	std::string Background{};
	int BackgroundFrame = 0;
	std::string BackgroundPalette{};
	SHPStruct* BackgroundSHP = nullptr;
	bool BackgroundSHPLoaded = false;
	bool DrawBackground = true;

	std::string UIName{};
	const wchar_t* UIText = nullptr;
	bool UITextLoaded = false;

	std::string Text{};
	std::string Description{};
	std::wstring TooltipText{};
	std::string Hotkey{};
	int HotkeyVK = 0;

	std::vector<std::string> RequireAE{};
	std::vector<std::string> RequireMark{};
	SkillRequireMode RequireMode = SkillRequireMode::All;
	SkillOnFail OnFail = SkillOnFail::Hide;

	// -1 = follow Group's OriginalTab; 0..3 = force this Sidebar tab.
	int OverrideGoTo = -1;
};

/// <summary>
/// CommandSet：按钮列表 + 布局。单位类型用 CommandSets= 绑定顶层 Set。
/// </summary>
struct CommandSetData
{
	std::string ID{};

	bool IsGlobal = false;
	bool RevealToAll = false;
	bool Collector = false;
	bool ShowPassengers = false;
	std::vector<std::string> CollectTags{};
	bool OverrideOriginal = false;
	int OriginalTab = -1;
	int MaxRows = 0;
	int MaxColumns = 0;
	int ScrollMode = 0;
	int ScrollStep = 1;
	int Priority = 0;

	CommandAnchor Anchor = CommandAnchor::Screen;
	std::string ScreenAnchor{ "BottomRight" };
	int X = -8;
	int Y = -8;

	CommandLayout Layout = CommandLayout::Grid;
	int Columns = 0;
	int Rows = 0;
	int ButtonWidth = 60;
	int ButtonHeight = 48;
	int Spacing = 4;
	std::string Background{};
	bool DrawBackground = true;
	bool DrawBackgroundSpecified = false;
	std::string Palette{};
	SHPStruct* BackgroundSHP = nullptr;
	bool BackgroundLoaded = false;
	std::string Cloak{ "gclock2.shp" };
	std::string Darken{ "darken.shp" };
	SHPStruct* CloakSHP = nullptr;
	SHPStruct* DarkenSHP = nullptr;
	bool CloakLoaded = false;
	bool DarkenLoaded = false;

	std::string Group{};
	std::string GroupSection{};
	bool Combine = false;
	CommandStackMode StackMode = CommandStackMode::Replace;
	Point2D StackOffset{ 0, 0 };

	std::vector<std::string> Buttons{};
	std::map<int, std::vector<std::string>> SlotButtons{};
	mutable uint64_t CachedCollectorEpoch = 0;
	mutable std::vector<CommandButtonData*> CachedCollectedButtons{};
};

/// <summary>
/// 引用即注册：CommandSet/CommandButton 都不需要额外的类型列表。
/// </summary>
struct SkillGroupData
{
	std::string ID{};
	bool HasSection = false;
	bool OverrideOriginal = false;
	int OriginalTab = -1;
	int MaxRows = 0;
	int MaxColumns = 0;
	int ScrollMode = 0; // 0=None, 1=Rows, 2=Columns
	int ScrollStep = 1;
	bool HasNonGlobalMember = false;
};

class SkillGroupRegistry
{
public:
	static SkillGroupData* GetOrRegister(const std::string& id);
	static SkillGroupData* Find(const std::string& id);
	static const std::map<std::string, SkillGroupData>& GetAll();
	static void Clear();

private:
	inline static std::map<std::string, SkillGroupData> _groups{};
};

class CommandSetRegistry
{
public:
	static CommandSetData* GetOrRegister(const std::string& id);
	static CommandButtonData* GetButton(const std::string& id);
	static void EnsureAllButtonsRegistered();
	static const std::vector<CommandButtonData*>& GetCollectorButtons(const CommandSetData& collector);
	static const std::map<std::string, CommandSetData>& GetAllSets();
	static const std::map<std::string, CommandButtonData>& GetAllButtons();
	static bool AnyButtonUsesAttachConditions() { return _anyButtonUsesAttachConditions; }
	static void Clear();

private:
	inline static std::map<std::string, CommandSetData> _sets{};
	inline static std::map<std::string, CommandButtonData> _buttons{};
	inline static std::set<std::string> _invalidSets{};
	inline static std::set<std::string> _invalidButtons{};
	inline static std::unordered_map<std::string, std::vector<CommandButtonData*>> _buttonsByTag{};
	inline static std::vector<CommandButtonData*> _allCastButtons{};
	inline static uint64_t _nextButtonRegistrationOrder = 0;
	inline static uint64_t _buttonRegistryEpoch = 1;
	inline static bool _allButtonsRegistered = false;
	inline static bool _anyButtonUsesAttachConditions = false;
};
