#pragma once

#include <cctype>
#include <string>
#include <unordered_set>
#include <vector>

namespace SkillValidateCore
{
	enum class ButtonActionKind : uint8_t
	{
		CastSkill = 0,
		OpenSet = 1,
		Other = 2
	};

	struct StageSectionView
	{
		std::string CommandLinkSkill{};
		std::vector<std::string> SpawnTypes{};
	};

	struct SkillSectionView
	{
		std::string ID{};
		std::string NextSkill{};
		std::string LegacyCastSpawnType{};
		std::string ProductionBuildingType{};
		std::string FactoryUnitType{};
		StageSectionView Windup{};
		StageSectionView Channel{};
		StageSectionView Cast{};
	};

	struct CommandButtonSectionView
	{
		std::string ID{};
		ButtonActionKind Action = ButtonActionKind::CastSkill;
		std::string Skill{};
		std::string CommandSet{};
	};

	struct CommandSetSectionView
	{
		std::string ID{};
		std::vector<std::string> Buttons{};
		std::vector<std::string> SlotButtons{};
	};

	struct TechnoRefsView
	{
		std::string ID{};
		std::vector<std::string> Skills{};
		std::vector<std::string> OccupySkills{};
		std::vector<std::string> OccupyEliteSkills{};
		std::vector<std::string> PassengerSkills{};
		std::vector<std::string> PassengerEliteSkills{};
		std::vector<std::string> CommandSets{};
	};

	enum class IssueKind : uint8_t
	{
		MissingSkillSection,
		InvalidSkillSection,
		MissingCommandSetSection,
		InvalidCommandSetSection,
		MissingCommandButtonSection,
		InvalidCommandButtonSection,
		EmptyButtonSkill,
		EmptyButtonCommandSet,
		MissingSpawnTechnoType,
		MissingProductionBuildingType,
		MissingFactoryUnitType
	};

	struct ValidationIssue
	{
		IssueKind Kind = IssueKind::MissingSkillSection;
		std::string ReferrerKind{};
		std::string ReferrerId{};
		std::string Target{};
	};

	inline std::string CanonicalKey(const std::string& raw)
	{
		size_t b = 0;
		while (b < raw.size() && (raw[b] == ' ' || raw[b] == '\t' || raw[b] == '\r' || raw[b] == '\n'))
		{
			++b;
		}
		size_t e = raw.size();
		while (e > b && (raw[e - 1] == ' ' || raw[e - 1] == '\t' || raw[e - 1] == '\r' || raw[e - 1] == '\n'))
		{
			--e;
		}
		std::string out{};
		out.reserve(e - b);
		for (size_t i = b; i < e; ++i)
		{
			out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(raw[i]))));
		}
		return out;
	}

	namespace Detail
	{
		template <typename RuleSource, typename IssueSink>
		void ValidateSkillNode(
			const RuleSource& src,
			const std::string& skillName,
			const char* referrerKind,
			const char* referrerId,
			std::unordered_set<std::string>& visitedSkills,
			IssueSink& emit,
			int& warnings)
		{
			const std::string key = CanonicalKey(skillName);
			if (key.empty())
			{
				return;
			}
			if (!src.HasSection(skillName))
			{
				emit(ValidationIssue{ IssueKind::MissingSkillSection, referrerKind, referrerId, skillName });
				++warnings;
				return;
			}
			if (!visitedSkills.insert(key).second)
			{
				return;
			}

			SkillSectionView skill{};
			if (!src.ReadSkillView(skillName, skill))
			{
				emit(ValidationIssue{ IssueKind::InvalidSkillSection, referrerKind, referrerId, skillName });
				++warnings;
				return;
			}

			if (!skill.NextSkill.empty())
			{
				ValidateSkillNode(src, skill.NextSkill, "Skill.Next", skill.ID.c_str(),
					visitedSkills, emit, warnings);
			}

			if (!skill.ProductionBuildingType.empty()
				&& !src.HasBuildingType(skill.ProductionBuildingType))
			{
				emit(ValidationIssue{
					IssueKind::MissingProductionBuildingType,
					"Skill.Production.BuildingType",
					skill.ID,
					skill.ProductionBuildingType });
				++warnings;
			}

			if (!skill.FactoryUnitType.empty()
				&& !src.HasTechnoType(skill.FactoryUnitType))
			{
				emit(ValidationIssue{
					IssueKind::MissingFactoryUnitType,
					"Skill.Factory.UnitType",
					skill.ID,
					skill.FactoryUnitType });
				++warnings;
			}

			const StageSectionView* stages[3] = { &skill.Windup, &skill.Channel, &skill.Cast };
			const char* stageTags[3] = { "Windup.SpawnTypes", "Channel.SpawnTypes", "Cast.SpawnTypes" };
			for (int i = 0; i < 3; ++i)
			{
				const StageSectionView& stage = *stages[i];
				if (!stage.CommandLinkSkill.empty())
				{
					ValidateSkillNode(src, stage.CommandLinkSkill,
						"CommandLink.Skill", skill.ID.c_str(),
						visitedSkills, emit, warnings);
				}
				for (const std::string& sp : stage.SpawnTypes)
				{
					if (!sp.empty() && !src.HasTechnoType(sp))
					{
						emit(ValidationIssue{
							IssueKind::MissingSpawnTechnoType,
							stageTags[i],
							skill.ID,
							sp });
						++warnings;
					}
				}
			}

			// SkillTypeData only synthesizes Cast.SpawnType into Cast.Spawns when
			// Cast.SpawnTypes is empty; mirror that rule so we never warn twice.
			if (skill.Cast.SpawnTypes.empty()
				&& !skill.LegacyCastSpawnType.empty()
				&& !src.HasTechnoType(skill.LegacyCastSpawnType))
			{
				emit(ValidationIssue{
					IssueKind::MissingSpawnTechnoType,
					"Cast.SpawnType",
					skill.ID,
					skill.LegacyCastSpawnType });
				++warnings;
			}
		}

		template <typename RuleSource, typename IssueSink>
		void ValidateSetNode(
			const RuleSource& src,
			const std::string& setName,
			const char* referrerKind,
			const char* referrerId,
			std::unordered_set<std::string>& visitedSets,
			std::unordered_set<std::string>& visitedButtons,
			std::unordered_set<std::string>& visitedSkills,
			IssueSink& emit,
			int& warnings);

		template <typename RuleSource, typename IssueSink>
		void ValidateButtonNode(
			const RuleSource& src,
			const std::string& btnName,
			const char* ownerSetId,
			std::unordered_set<std::string>& visitedSets,
			std::unordered_set<std::string>& visitedButtons,
			std::unordered_set<std::string>& visitedSkills,
			IssueSink& emit,
			int& warnings)
		{
			const std::string key = CanonicalKey(btnName);
			if (key.empty())
			{
				return;
			}
			if (!src.HasSection(btnName))
			{
				emit(ValidationIssue{
					IssueKind::MissingCommandButtonSection,
					"CommandSet",
					ownerSetId,
					btnName });
				++warnings;
				return;
			}
			if (!visitedButtons.insert(key).second)
			{
				return;
			}

			CommandButtonSectionView btn{};
			if (!src.ReadCommandButtonView(btnName, btn))
			{
				emit(ValidationIssue{
					IssueKind::InvalidCommandButtonSection,
					"CommandSet",
					ownerSetId,
					btnName });
				++warnings;
				return;
			}

			if (btn.Action == ButtonActionKind::CastSkill)
			{
				if (CanonicalKey(btn.Skill).empty())
				{
					emit(ValidationIssue{
						IssueKind::EmptyButtonSkill,
						"CommandButton",
						btn.ID,
						"" });
					++warnings;
				}
				else
				{
					ValidateSkillNode(src, btn.Skill, "CommandButton", btn.ID.c_str(),
						visitedSkills, emit, warnings);
				}
			}
			else if (btn.Action == ButtonActionKind::OpenSet)
			{
				if (CanonicalKey(btn.CommandSet).empty())
				{
					emit(ValidationIssue{
						IssueKind::EmptyButtonCommandSet,
						"CommandButton",
						btn.ID,
						"" });
					++warnings;
				}
				else
				{
					ValidateSetNode(src, btn.CommandSet, "CommandButton", btn.ID.c_str(),
						visitedSets, visitedButtons, visitedSkills, emit, warnings);
				}
			}
		}

		template <typename RuleSource, typename IssueSink>
		void ValidateSetNode(
			const RuleSource& src,
			const std::string& setName,
			const char* referrerKind,
			const char* referrerId,
			std::unordered_set<std::string>& visitedSets,
			std::unordered_set<std::string>& visitedButtons,
			std::unordered_set<std::string>& visitedSkills,
			IssueSink& emit,
			int& warnings)
		{
			const std::string key = CanonicalKey(setName);
			if (key.empty())
			{
				return;
			}
			if (!src.HasSection(setName))
			{
				emit(ValidationIssue{
					IssueKind::MissingCommandSetSection,
					referrerKind,
					referrerId,
					setName });
				++warnings;
				return;
			}
			if (!visitedSets.insert(key).second)
			{
				return;
			}

			CommandSetSectionView set{};
			if (!src.ReadCommandSetView(setName, set))
			{
				emit(ValidationIssue{
					IssueKind::InvalidCommandSetSection,
					referrerKind,
					referrerId,
					setName });
				++warnings;
				return;
			}

			for (const std::string& btnName : set.Buttons)
			{
				ValidateButtonNode(src, btnName, set.ID.c_str(),
					visitedSets, visitedButtons, visitedSkills, emit, warnings);
			}
			for (const std::string& btnName : set.SlotButtons)
			{
				ValidateButtonNode(src, btnName, set.ID.c_str(),
					visitedSets, visitedButtons, visitedSkills, emit, warnings);
			}
		}
	}

	template <typename RuleSource, typename IssueSink>
	int ValidateRuleGraph(
		const RuleSource& src,
		const std::vector<std::string>& defaultPassengerSets,
		IssueSink&& onIssue)
	{
		int warnings = 0;
		std::unordered_set<std::string> visitedSets{};
		std::unordered_set<std::string> visitedButtons{};
		std::unordered_set<std::string> visitedSkills{};

		for (const std::string& setName : defaultPassengerSets)
		{
			Detail::ValidateSetNode(src, setName, "SkillUI", "DefaultPassengerSets",
				visitedSets, visitedButtons, visitedSkills, onIssue, warnings);
		}

		src.ForEachTechnoSection([&](const TechnoRefsView& techno)
		{
			auto checkList = [&](const std::vector<std::string>& list, const char* tag)
			{
				for (const std::string& s : list)
				{
					Detail::ValidateSkillNode(src, s, tag, techno.ID.c_str(),
						visitedSkills, onIssue, warnings);
				}
			};
			checkList(techno.Skills, "TechnoType.Skills");
			checkList(techno.OccupySkills, "TechnoType.Occupy.Skills");
			checkList(techno.OccupyEliteSkills, "TechnoType.Occupy.EliteSkills");
			checkList(techno.PassengerSkills, "TechnoType.Passenger.Skills");
			checkList(techno.PassengerEliteSkills, "TechnoType.Passenger.EliteSkills");

			for (const std::string& setName : techno.CommandSets)
			{
				Detail::ValidateSetNode(src, setName, "TechnoType.UI.CommandSets", techno.ID.c_str(),
					visitedSets, visitedButtons, visitedSkills, onIssue, warnings);
			}
		});

		return warnings;
	}
}
