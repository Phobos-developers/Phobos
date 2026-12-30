#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/Ext/Skill/SkillLogicCore.h"
#include "../src/Ext/Skill/SkillValidateCore.h"

namespace
{
	int g_TotalAssertions = 0;
	int g_Failures = 0;

	void Expect(bool cond, const char* expr, int line)
	{
		++g_TotalAssertions;
		if (!cond)
		{
			++g_Failures;
			std::fprintf(stderr, "[FAIL] line %d: %s\n", line, expr);
		}
	}
}

#define EXPECT_TRUE(expr) Expect((expr), #expr, __LINE__)
#define EXPECT_EQ(a, b) Expect(((a) == (b)), #a " == " #b, __LINE__)

static void TestMultiInstanceUnchargedStacking()
{
	const SkillLogic::ChannelRuleSpec spec{ /*Cooldown=*/45, /*MaxCharges=*/0, /*ChargeTime=*/0, /*IsProduction=*/false };
	std::vector<SkillLogic::ChannelStateView> ch{
		{ 30, 0, 0 },
		{ 0,  0, 0 },
		{ 12, 0, 0 },
	};

	EXPECT_EQ(SkillLogic::ComputeEffectiveMaxCharges(spec, 3), 3);
	EXPECT_EQ(SkillLogic::ComputeEffectiveChargeCount(spec, ch), 1);
	EXPECT_EQ(SkillLogic::FindFirstReadyChannel(spec, ch), 1);

	const SkillLogic::ClockSummary clock = SkillLogic::ComputeEffectiveClockState(spec, ch);
	EXPECT_EQ(clock.BlockingCooldown, 0);
	EXPECT_EQ(clock.RechargeRemain, 12);
	EXPECT_EQ(clock.RechargeDuration, 45);

	// Verify zero-allocation accessor overload produces identical results without vector/span.
	const SkillLogic::ChannelStateView raw[3]{ { 30, 0, 0 }, { 0, 0, 0 }, { 12, 0, 0 } };
	auto acc = [&](int idx) noexcept { return raw[idx]; };
	EXPECT_EQ(SkillLogic::ComputeEffectiveChargeCount(spec, 3, acc), 1);
	EXPECT_EQ(SkillLogic::FindFirstReadyChannel(spec, 3, acc), 1);
	const SkillLogic::ClockSummary clockAcc = SkillLogic::ComputeEffectiveClockState(spec, 3, acc);
	EXPECT_EQ(clockAcc.RechargeRemain, 12);
}

static void TestMultiInstanceChargedSkillClockAndBlocking()
{
	const SkillLogic::ChannelRuleSpec spec{ /*Cooldown=*/20, /*MaxCharges=*/2, /*ChargeTime=*/60, /*IsProduction=*/false };
	std::vector<SkillLogic::ChannelStateView> ch{
		{ 15, 1, 40 },
		{ 8,  1, 25 },
	};

	EXPECT_EQ(SkillLogic::ComputeEffectiveMaxCharges(spec, 2), 4);
	EXPECT_EQ(SkillLogic::ComputeEffectiveChargeCount(spec, ch), 2);
	EXPECT_EQ(SkillLogic::FindFirstReadyChannel(spec, ch), -1);

	const SkillLogic::ClockSummary blocked = SkillLogic::ComputeEffectiveClockState(spec, ch);
	EXPECT_EQ(blocked.BlockingCooldown, 8);
	EXPECT_EQ(blocked.RechargeRemain, 25);
	EXPECT_EQ(blocked.RechargeDuration, 60);

	ch[1].Cooldown = 0;
	EXPECT_EQ(SkillLogic::FindFirstReadyChannel(spec, ch), 1);
	const SkillLogic::ClockSummary unblocked = SkillLogic::ComputeEffectiveClockState(spec, ch);
	EXPECT_EQ(unblocked.BlockingCooldown, 0);
	EXPECT_EQ(unblocked.RechargeRemain, 25);
}

static void TestChannelTickRechargeAndCooldown()
{
	const SkillLogic::ChannelRuleSpec spec{ /*Cooldown=*/2, /*MaxCharges=*/2, /*ChargeTime=*/3, /*IsProduction=*/false };
	int cd = 2;
	int charges = 0;
	int recharge = 2;
	int autoTimer = 5;

	auto t1 = SkillLogic::TickChannel(spec, true, true, cd, charges, recharge, autoTimer);
	EXPECT_TRUE(!t1.CooldownExpired);
	EXPECT_TRUE(!t1.ChargeGained);
	EXPECT_EQ(cd, 1);
	EXPECT_EQ(recharge, 1);
	EXPECT_EQ(autoTimer, 4);

	auto t2 = SkillLogic::TickChannel(spec, true, true, cd, charges, recharge, autoTimer);
	EXPECT_TRUE(t2.CooldownExpired);
	EXPECT_TRUE(t2.ChargeGained);
	EXPECT_EQ(t2.OldCharges, 0);
	EXPECT_EQ(t2.NewCharges, 1);
	EXPECT_EQ(charges, 1);
	EXPECT_EQ(recharge, 3);

	SkillLogic::TickChannel(spec, false, false, cd, charges, recharge, autoTimer);
	SkillLogic::TickChannel(spec, false, false, cd, charges, recharge, autoTimer);
	auto t5 = SkillLogic::TickChannel(spec, false, false, cd, charges, recharge, autoTimer);
	EXPECT_TRUE(t5.ChargeGained);
	EXPECT_EQ(charges, 2);
	EXPECT_EQ(recharge, 0);
	EXPECT_TRUE(!SkillLogic::ChannelHasTimerWork(spec, cd, charges, recharge));
}

static void TestReadyTicketInstantAndMultiStageLifecycle()
{
	SkillReadyTicketBase ticket{};
	uint64_t owner = 0;

	EXPECT_TRUE(!ticket.TryConsumeOnce(1001, false, owner));

	ticket.BindOwner(500);
	EXPECT_TRUE(ticket.HasPendingOwner());
	EXPECT_TRUE(!ticket.IsConsumed());

	EXPECT_TRUE(ticket.TryConsumeOnce(1001, false, owner));
	EXPECT_EQ(owner, 500ULL);
	EXPECT_TRUE(ticket.IsConsumed());

	EXPECT_TRUE(!ticket.TryConsumeOnce(1001, true, owner));

	ticket.Reset();
	EXPECT_TRUE(!ticket.IsConsumed());
	ticket.BindOwner(500);
	EXPECT_TRUE(ticket.TryConsumeOnce(1001, false, owner));
	EXPECT_EQ(owner, 500ULL);
}

static void TestScreenAnchorsAndFixedPassengerOriginInvariance()
{
	int originX1 = 0, originY1 = 0;
	int originX6 = 0, originY6 = 0;
	int spanW1 = 0, spanH1 = 0;
	int spanW6 = 0, spanH6 = 0;

	SkillLogic::ComputeFixedCapacityAnchorSpan(
		/*maxCap=*/6, /*activeCount=*/1, /*Grid=*/2,
		/*columnsCfg=*/3, /*rowsCfg=*/0, /*maxCols=*/0, /*maxRows=*/0,
		/*bw=*/60, /*bh=*/48, /*sp=*/4, spanW1, spanH1);
	SkillLogic::ComputeFixedCapacityAnchorSpan(
		/*maxCap=*/6, /*activeCount=*/6, /*Grid=*/2,
		/*columnsCfg=*/3, /*rowsCfg=*/0, /*maxCols=*/0, /*maxRows=*/0,
		/*bw=*/60, /*bh=*/48, /*sp=*/4, spanW6, spanH6);

	EXPECT_EQ(spanW1, 3 * 64 - 4);
	EXPECT_EQ(spanH1, 2 * 52 - 4);
	EXPECT_EQ(spanW1, spanW6);
	EXPECT_EQ(spanH1, spanH6);

	EXPECT_TRUE(SkillLogic::ResolveScreenAnchorOrigin(
		"BottomRight", 0, 0, 1280, 720, -8, -8, spanW1, spanH1, originX1, originY1));
	EXPECT_TRUE(SkillLogic::ResolveScreenAnchorOrigin(
		"bottomright", 0, 0, 1280, 720, -8, -8, spanW6, spanH6, originX6, originY6));
	EXPECT_EQ(originX1, 1280 - 8 - 188);
	EXPECT_EQ(originY1, 720 - 8 - 100);
	EXPECT_EQ(originX1, originX6);
	EXPECT_EQ(originY1, originY6);
}

static void TestPendingCastPhaseTransitions()
{
	// Out-of-range approach selection: MinRange retreat overrides EngineApproach and RangeApproach.
	EXPECT_EQ(SkillLogic::SelectOutOfRangeApproachPhase(true, true, 2), PendingCastPhase::Retreating);
	EXPECT_EQ(SkillLogic::SelectOutOfRangeApproachPhase(false, true, 2), PendingCastPhase::EngineApproach);
	EXPECT_EQ(SkillLogic::SelectOutOfRangeApproachPhase(false, true, 1), PendingCastPhase::RangeApproach);
	EXPECT_EQ(SkillLogic::SelectOutOfRangeApproachPhase(false, false, 2), PendingCastPhase::RangeApproach);

	// Aiming phase step evaluation.
	EXPECT_EQ(SkillLogic::EvaluateAimingPhaseStep(true, false, true),
		SkillLogic::AimingStepAction::Retreat);
	EXPECT_EQ(SkillLogic::EvaluateAimingPhaseStep(false, false, true),
		SkillLogic::AimingStepAction::RepositionToRange);
	EXPECT_EQ(SkillLogic::EvaluateAimingPhaseStep(false, true, false),
		SkillLogic::AimingStepAction::KeepAiming);
	EXPECT_EQ(SkillLogic::EvaluateAimingPhaseStep(false, true, true),
		SkillLogic::AimingStepAction::ReadyToExecute);

	// Retreating phase step evaluation.
	EXPECT_EQ(SkillLogic::EvaluateRetreatingPhaseStep(true, true),
		SkillLogic::RetreatingStepAction::ContinueRetreat);
	EXPECT_EQ(SkillLogic::EvaluateRetreatingPhaseStep(false, true),
		SkillLogic::RetreatingStepAction::WaitFinishMove);
	EXPECT_EQ(SkillLogic::EvaluateRetreatingPhaseStep(false, false),
		SkillLogic::RetreatingStepAction::TransitionToRangeMove);

	// Channeling query matches only PendingCastPhase::Channel and matching skillId (or wildcard 0).
	EXPECT_TRUE(SkillLogic::IsChannelingPhase(PendingCastPhase::Channel, 42ULL, 0ULL));
	EXPECT_TRUE(SkillLogic::IsChannelingPhase(PendingCastPhase::Channel, 42ULL, 42ULL));
	EXPECT_TRUE(!SkillLogic::IsChannelingPhase(PendingCastPhase::Channel, 42ULL, 99ULL));
	EXPECT_TRUE(!SkillLogic::IsChannelingPhase(PendingCastPhase::Windup, 42ULL, 42ULL));
}

static void TestInputSnapshotChatAndFocusReturn()
{
	std::array<bool, 256> hw{};
	auto query = [&](int vk) noexcept { return vk >= 0 && vk < 256 ? hw[static_cast<size_t>(vk)] : false; };
	constexpr int kFocusVk = 0xC0;

	SkillLogic::InputSnapshotCore input{};

	// Frame 1: enter normal gameplay with no keys pressed.
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));

	// Frame 2: press and release 'K' in-game (makes KeyObserved['K']=1, KeyDown['K']=0).
	hw['K'] = true;
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(input.ConsumeKeyPressed('K', query));
	// Second button sharing 'K' on the same frame must NOT also fire.
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));

	hw['K'] = false;
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));
	EXPECT_EQ(input.KeyDown['K'], uint8_t(0));

	// Frame 4: open chat (keyboardAllowed = false) and hold BOTH 'K' (previously observed),
	// 'M' (NEVER observed before!), 'Q' (sidebar tab), and FocusKey!
	hw['K'] = true;
	hw['M'] = true;
	hw['Q'] = true;
	hw[kFocusVk] = true;
	input.SampleFrame(kFocusVk, true, false, query);
	EXPECT_TRUE(!input.FocusPressed);
	EXPECT_TRUE(!input.TabPressed[0]);

	// Frame 5: close chat while 'K', 'M', 'Q', and FocusKey are STILL physically held!
	// None of them may produce a false rising edge!
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));
	EXPECT_TRUE(!input.ConsumeKeyPressed('M', query));
	EXPECT_TRUE(!input.TabPressed[0]);
	EXPECT_TRUE(!input.FocusPressed);

	// Frame 6: release 'K' and 'M', then press 'K' on Frame 7 -> fires cleanly!
	hw['K'] = false;
	hw['M'] = false;
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));

	hw['K'] = true;
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(input.ConsumeKeyPressed('K', query));
}

static void TestInputSnapshotScenarioClearAndLoad()
{
	std::array<bool, 256> hw{};
	auto query = [&](int vk) noexcept { return vk >= 0 && vk < 256 ? hw[static_cast<size_t>(vk)] : false; };
	constexpr int kFocusVk = 0xC0;

	SkillLogic::InputSnapshotCore input{};
	input.SampleFrame(kFocusVk, true, true, query);
	input.LastActiveSidebarTab = 2;

	// Player holds 'K', 'Q', FocusKey, and LMB across savegame load / scenario clear.
	hw['K'] = true;
	hw['Q'] = true;
	hw[kFocusVk] = true;
	hw[SkillLogic::InputSnapshotCore::VkLButton] = true;
	input.OnScenarioClear();

	// LastActiveSidebarTab must survive InitClear/OnScenarioClear.
	EXPECT_EQ(input.LastActiveSidebarTab, 2);

	// First rendered gameplay frame after load finishes: all held keys must sync as held,
	// producing ZERO fake rising edges!
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(!input.LeftPressed);
	EXPECT_TRUE(input.LeftDown);
	EXPECT_TRUE(!input.FocusPressed);
	EXPECT_TRUE(!input.TabPressed[0]);
	EXPECT_TRUE(!input.ConsumeKeyPressed('K', query));

	// Second frame after load: releasing and pressing LMB / 'Q' fires normally.
	hw[SkillLogic::InputSnapshotCore::VkLButton] = false;
	hw['Q'] = false;
	input.SampleFrame(kFocusVk, true, true, query);

	hw[SkillLogic::InputSnapshotCore::VkLButton] = true;
	hw['Q'] = true;
	input.SampleFrame(kFocusVk, true, true, query);
	EXPECT_TRUE(input.LeftPressed);
	EXPECT_TRUE(input.TabPressed[0]);
}

namespace
{
	struct MockRuleSource
	{
		std::set<std::string> RawSections{};
		std::map<std::string, SkillValidateCore::SkillSectionView> Skills{};
		std::map<std::string, SkillValidateCore::CommandSetSectionView> Sets{};
		std::map<std::string, SkillValidateCore::CommandButtonSectionView> Buttons{};
		std::vector<SkillValidateCore::TechnoRefsView> Technos{};
		std::set<std::string> TechnoTypes{};
		std::set<std::string> BuildingTypes{};
		mutable int ReadCount = 0;

		bool HasSection(const std::string& name) const
		{
			const std::string k = SkillValidateCore::CanonicalKey(name);
			return RawSections.count(k) > 0
				|| Skills.count(k) > 0
				|| Sets.count(k) > 0
				|| Buttons.count(k) > 0;
		}

		bool HasTechnoType(const std::string& id) const
		{
			const std::string k = SkillValidateCore::CanonicalKey(id);
			return TechnoTypes.count(k) > 0 || BuildingTypes.count(k) > 0;
		}

		bool HasBuildingType(const std::string& id) const
		{
			return BuildingTypes.count(SkillValidateCore::CanonicalKey(id)) > 0;
		}

		bool ReadSkillView(const std::string& name, SkillValidateCore::SkillSectionView& out) const
		{
			++ReadCount;
			auto it = Skills.find(SkillValidateCore::CanonicalKey(name));
			if (it == Skills.end())
			{
				return false;
			}
			out = it->second;
			return true;
		}

		bool ReadCommandSetView(const std::string& name, SkillValidateCore::CommandSetSectionView& out) const
		{
			++ReadCount;
			auto it = Sets.find(SkillValidateCore::CanonicalKey(name));
			if (it == Sets.end())
			{
				return false;
			}
			out = it->second;
			return true;
		}

		bool ReadCommandButtonView(const std::string& name, SkillValidateCore::CommandButtonSectionView& out) const
		{
			++ReadCount;
			auto it = Buttons.find(SkillValidateCore::CanonicalKey(name));
			if (it == Buttons.end())
			{
				return false;
			}
			out = it->second;
			return true;
		}

		template <typename Fn>
		void ForEachTechnoSection(Fn&& fn) const
		{
			for (const auto& t : Technos)
			{
				fn(t);
			}
		}
	};
}

static void TestRuleValidatorReadOnlyDedupAndCoverage()
{
	using namespace SkillValidateCore;
	MockRuleSource src{};
	src.TechnoTypes.insert("E1");
	src.TechnoTypes.insert("HTNK");
	src.BuildingTypes.insert("GAPOWR");

	// 1) SkillA <-> SkillB cycle + LegacyCastSpawnType missing ("GHOST_INF"):
	//    Must terminate cleanly and report "GHOST_INF" ONCE (never twice!).
	SkillSectionView skillA{};
	skillA.ID = "SkillA";
	skillA.NextSkill = "SkillB";
	skillA.LegacyCastSpawnType = "GHOST_INF";
	src.Skills["SKILLA"] = skillA;

	SkillSectionView skillB{};
	skillB.ID = "SkillB";
	skillB.NextSkill = "SkillA";
	// Cast.SpawnTypes overrides LegacyCastSpawnType when non-empty.
	skillB.Cast.SpawnTypes = { "E1" };
	skillB.LegacyCastSpawnType = "IGNORED_WHEN_LIST_SET";
	skillB.Cast.CommandLinkSkill = "MissingLinkedSkill";
	src.Skills["SKILLB"] = skillB;

	// 2) Production.BuildingType pointing to a non-building UnitType ("HTNK")
	//    and Factory.UnitType pointing to a nonexistent unit ("NO_SUCH_UNIT").
	SkillSectionView prodSkill{};
	prodSkill.ID = "ProdSkill";
	prodSkill.ProductionBuildingType = "HTNK";
	prodSkill.FactoryUnitType = "NO_SUCH_UNIT";
	src.Skills["PRODSKILL"] = prodSkill;

	// 3) CommandSet -> CommandButton -> ProdSkill + missing button section.
	CommandButtonSectionView btnOk{};
	btnOk.ID = "BtnProd";
	btnOk.Action = ButtonActionKind::CastSkill;
	btnOk.Skill = "ProdSkill";
	src.Buttons["BTNPROD"] = btnOk;

	CommandSetSectionView setMain{};
	setMain.ID = "SetMain";
	setMain.Buttons = { "BtnProd", "BtnMissing" };
	src.Sets["SETMAIN"] = setMain;

	TechnoRefsView unit{};
	unit.ID = "TESTUNIT";
	unit.Skills = { "SkillA" };
	unit.CommandSets = { "SetMain" };
	src.Technos.push_back(unit);

	std::vector<ValidationIssue> issues{};
	const int warnings = ValidateRuleGraph(src, { "MissingDefaultPassengerSet" },
		[&](const ValidationIssue& issue)
		{
			issues.push_back(issue);
		});

	// Expected warnings (6 total, zero duplicates):
	// 1. MissingDefaultPassengerSet (MissingCommandSetSection)
	// 2. GHOST_INF on SkillA (MissingSpawnTechnoType — emitted ONCE!)
	// 3. MissingLinkedSkill on SkillB (MissingSkillSection)
	// 4. BtnMissing on SetMain (MissingCommandButtonSection)
	// 5. HTNK on ProdSkill Production.BuildingType (MissingProductionBuildingType)
	// 6. NO_SUCH_UNIT on ProdSkill Factory.UnitType (MissingFactoryUnitType)
	EXPECT_EQ(warnings, 6);
	EXPECT_EQ(static_cast<int>(issues.size()), 6);

	int ghostInfCount = 0;
	int prodBldCount = 0;
	int factoryUnitCount = 0;
	int cmdLinkCount = 0;
	for (const ValidationIssue& is : issues)
	{
		if (is.Kind == IssueKind::MissingSpawnTechnoType && is.Target == "GHOST_INF") ++ghostInfCount;
		if (is.Kind == IssueKind::MissingProductionBuildingType && is.Target == "HTNK") ++prodBldCount;
		if (is.Kind == IssueKind::MissingFactoryUnitType && is.Target == "NO_SUCH_UNIT") ++factoryUnitCount;
		if (is.Kind == IssueKind::MissingSkillSection && is.Target == "MissingLinkedSkill") ++cmdLinkCount;
	}
	EXPECT_EQ(ghostInfCount, 1);
	EXPECT_EQ(prodBldCount, 1);
	EXPECT_EQ(factoryUnitCount, 1);
	EXPECT_EQ(cmdLinkCount, 1);
}

int main()
{
	auto runSuite = [](const char* name, void(*fn)())
	{
		const int before = g_TotalAssertions;
		const int failBefore = g_Failures;
		fn();
		const int ran = g_TotalAssertions - before;
		if (g_Failures == failBefore)
		{
			std::printf("  [PASS] %-48s (%d checks)\n", name, ran);
		}
		else
		{
			std::printf("  [FAIL] %-48s (%d/%d failed)\n",
				name, g_Failures - failBefore, ran);
		}
	};

	std::printf("=== Kratos SkillLogicCore Host Unit Tests ===\n");
	runSuite("MultiInstanceUnchargedStacking", &TestMultiInstanceUnchargedStacking);
	runSuite("MultiInstanceChargedSkillClockAndBlocking", &TestMultiInstanceChargedSkillClockAndBlocking);
	runSuite("ChannelTickRechargeAndCooldown", &TestChannelTickRechargeAndCooldown);
	runSuite("ReadyTicketInstantAndMultiStageLifecycle", &TestReadyTicketInstantAndMultiStageLifecycle);
	runSuite("ScreenAnchorsAndFixedPassengerOriginInvariance", &TestScreenAnchorsAndFixedPassengerOriginInvariance);
	runSuite("PendingCastPhaseTransitions", &TestPendingCastPhaseTransitions);
	runSuite("InputSnapshotChatAndFocusReturn", &TestInputSnapshotChatAndFocusReturn);
	runSuite("InputSnapshotScenarioClearAndLoad", &TestInputSnapshotScenarioClearAndLoad);
	runSuite("RuleValidatorReadOnlyDedupAndCoverage", &TestRuleValidatorReadOnlyDedupAndCoverage);

	if (g_Failures != 0)
	{
		std::fprintf(stderr, "---------------------------------------------\n");
		std::fprintf(stderr, "[SkillLogicTests] FAILED (%d/%d assertions failed)\n",
			g_Failures, g_TotalAssertions);
		return 1;
	}
	std::printf("---------------------------------------------\n");
	std::printf("[SkillLogicTests] ALL PASSED (%d assertions)\n", g_TotalAssertions);
	return 0;
}
