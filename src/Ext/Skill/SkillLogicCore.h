#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <span>
#include <string_view>

enum class PendingCastPhase : uint8_t
{
	None = 0,
	RangeApproach,
	EngineApproach,
	RangeMove,
	Retreating,
	Aiming,
	Windup,
	Channel,
	Cast
};

struct SkillReadyTicketBase
{
	uint64_t OwnerProductionId = 0;
	uint64_t BoundNextSkillId = 0;
	bool Consumed = false;

	bool HasPendingOwner() const noexcept
	{
		return this->OwnerProductionId != 0;
	}

	bool IsConsumed() const noexcept
	{
		return this->Consumed;
	}

	void BindOwner(uint64_t productionSkillId) noexcept
	{
		this->OwnerProductionId = productionSkillId;
		this->BoundNextSkillId = 0;
		this->Consumed = false;
	}

	bool TryConsumeOnce(uint64_t nextSkillId, bool hasFallbackReadyOwner,
		uint64_t& outOwnerProductionId) noexcept
	{
		outOwnerProductionId = 0;
		if (this->Consumed)
		{
			return false;
		}
		if (this->OwnerProductionId == 0 && !hasFallbackReadyOwner)
		{
			return false;
		}
		this->Consumed = true;
		this->BoundNextSkillId = nextSkillId;
		outOwnerProductionId = this->OwnerProductionId;
		this->OwnerProductionId = 0;
		return true;
	}

	void Reset() noexcept
	{
		this->OwnerProductionId = 0;
		this->BoundNextSkillId = 0;
		this->Consumed = false;
	}
};

namespace SkillLogic
{
	struct ChannelRuleSpec
	{
		int Cooldown = 0;
		int MaxCharges = 0;
		int ChargeTime = 0;
		bool IsProduction = false;
	};

	struct ChannelStateView
	{
		int Cooldown = 0;
		int ChargeCount = 0;
		int RechargeTimer = 0;
	};

	struct ChannelTickOutcome
	{
		bool CooldownExpired = false;
		bool ChargeGained = false;
		int OldCharges = 0;
		int NewCharges = 0;
		bool HadActiveWork = false;
	};

	struct ClockSummary
	{
		int BlockingCooldown = 0;
		int RechargeRemain = 0;
		int RechargeDuration = 0;
	};

	inline constexpr int ClampInt(int value, int minValue, int maxValue) noexcept
	{
		return value < minValue ? minValue : (value > maxValue ? maxValue : value);
	}

	inline constexpr bool IsChannelReady(
		const ChannelRuleSpec& spec, int cooldown, int chargeCount) noexcept
	{
		return cooldown <= 0 && !(spec.MaxCharges > 0 && chargeCount <= 0);
	}

	inline constexpr bool ChannelHasTimerWork(
		const ChannelRuleSpec& spec, int cooldown, int chargeCount, int rechargeTimer) noexcept
	{
		if (cooldown > 0 || rechargeTimer > 0)
		{
			return true;
		}
		return spec.MaxCharges > 0 && spec.ChargeTime > 0 && chargeCount < spec.MaxCharges;
	}

	inline ChannelTickOutcome TickChannel(
		const ChannelRuleSpec& spec, bool advanceAutoCast, bool autoCastEnabled,
		int& cooldown, int& chargeCount, int& rechargeTimer, int& autoCastTimer) noexcept
	{
		ChannelTickOutcome out{};
		if (cooldown > 0)
		{
			--cooldown;
			if (cooldown == 0)
			{
				out.CooldownExpired = true;
			}
		}

		if (spec.MaxCharges > 0)
		{
			if (chargeCount >= spec.MaxCharges)
			{
				rechargeTimer = 0;
			}
			else if (spec.ChargeTime > 0)
			{
				if (rechargeTimer > 0)
				{
					--rechargeTimer;
				}
				if (rechargeTimer <= 0)
				{
					out.OldCharges = chargeCount;
					++chargeCount;
					out.NewCharges = chargeCount;
					out.ChargeGained = true;
					rechargeTimer = chargeCount < spec.MaxCharges ? spec.ChargeTime : 0;
				}
			}
			else
			{
				rechargeTimer = 0;
			}
		}

		if (advanceAutoCast)
		{
			out.HadActiveWork = cooldown > 0
				|| autoCastEnabled
				|| (spec.MaxCharges > 0 && spec.ChargeTime > 0 && chargeCount < spec.MaxCharges);
			if (autoCastEnabled && autoCastTimer > 0)
			{
				--autoCastTimer;
			}
		}
		return out;
	}

	inline constexpr int ComputeEffectiveMaxCharges(
		const ChannelRuleSpec& spec, int instanceCount) noexcept
	{
		if (spec.IsProduction)
		{
			return spec.MaxCharges > 0 ? spec.MaxCharges : 0;
		}
		const int instances = instanceCount > 0 ? instanceCount : 1;
		if (spec.MaxCharges > 0)
		{
			return instances * spec.MaxCharges;
		}
		return instances > 1 ? instances : 0;
	}

	template <typename Accessor>
	inline int ComputeEffectiveChargeCount(
		const ChannelRuleSpec& spec, int channelCount, Accessor&& getChannel) noexcept
	{
		if (channelCount <= 0)
		{
			return 0;
		}
		if (spec.MaxCharges > 0)
		{
			int total = 0;
			for (int i = 0; i < channelCount; ++i)
			{
				total += std::max(0, getChannel(i).ChargeCount);
			}
			return total;
		}
		if (channelCount > 1 && !spec.IsProduction)
		{
			int ready = 0;
			for (int i = 0; i < channelCount; ++i)
			{
				if (getChannel(i).Cooldown <= 0)
				{
					++ready;
				}
			}
			return ready;
		}
		return getChannel(0).ChargeCount;
	}

	inline int ComputeEffectiveChargeCount(
		const ChannelRuleSpec& spec, std::span<const ChannelStateView> channels) noexcept
	{
		return ComputeEffectiveChargeCount(
			spec, static_cast<int>(channels.size()),
			[&](int i) noexcept -> const ChannelStateView& { return channels[static_cast<size_t>(i)]; });
	}

	template <typename Accessor>
	inline int FindFirstReadyChannel(
		const ChannelRuleSpec& spec, int channelCount, Accessor&& getChannel) noexcept
	{
		for (int i = 0; i < channelCount; ++i)
		{
			const ChannelStateView ch = getChannel(i);
			if (IsChannelReady(spec, ch.Cooldown, ch.ChargeCount))
			{
				return i;
			}
		}
		return -1;
	}

	inline int FindFirstReadyChannel(
		const ChannelRuleSpec& spec, std::span<const ChannelStateView> channels) noexcept
	{
		return FindFirstReadyChannel(
			spec, static_cast<int>(channels.size()),
			[&](int i) noexcept -> const ChannelStateView& { return channels[static_cast<size_t>(i)]; });
	}

	template <typename Accessor>
	inline ClockSummary ComputeEffectiveClockState(
		const ChannelRuleSpec& spec, int channelCount, Accessor&& getChannel) noexcept
	{
		ClockSummary summary{};
		if (channelCount <= 0)
		{
			return summary;
		}
		if (spec.IsProduction)
		{
			summary.BlockingCooldown = getChannel(0).Cooldown;
			return summary;
		}

		if (spec.MaxCharges > 0)
		{
			summary.RechargeDuration = std::max(1, spec.ChargeTime);
			int soonestRecharge = 0;
			for (int i = 0; i < channelCount; ++i)
			{
				const ChannelStateView ch = getChannel(i);
				if (ch.ChargeCount < spec.MaxCharges && ch.RechargeTimer > 0)
				{
					soonestRecharge = (soonestRecharge <= 0)
						? ch.RechargeTimer
						: std::min(soonestRecharge, ch.RechargeTimer);
				}
			}
			summary.RechargeRemain = soonestRecharge;

			if (FindFirstReadyChannel(spec, channelCount, getChannel) < 0)
			{
				int minBlock = 0;
				for (int i = 0; i < channelCount; ++i)
				{
					const ChannelStateView ch = getChannel(i);
					if (ch.ChargeCount > 0 && ch.Cooldown > 0)
					{
						minBlock = (minBlock <= 0)
							? ch.Cooldown
							: std::min(minBlock, ch.Cooldown);
					}
				}
				summary.BlockingCooldown = minBlock;
			}
			return summary;
		}

		if (channelCount > 1)
		{
			summary.RechargeDuration = std::max(1, spec.Cooldown);
			int soonestCooldown = 0;
			for (int i = 0; i < channelCount; ++i)
			{
				const int cd = getChannel(i).Cooldown;
				if (cd > 0)
				{
					soonestCooldown = (soonestCooldown <= 0)
						? cd
						: std::min(soonestCooldown, cd);
				}
			}
			summary.RechargeRemain = soonestCooldown;
			summary.BlockingCooldown = 0;
			return summary;
		}

		summary.BlockingCooldown = getChannel(0).Cooldown;
		return summary;
	}

	inline ClockSummary ComputeEffectiveClockState(
		const ChannelRuleSpec& spec, std::span<const ChannelStateView> channels) noexcept
	{
		return ComputeEffectiveClockState(
			spec, static_cast<int>(channels.size()),
			[&](int i) noexcept -> const ChannelStateView& { return channels[static_cast<size_t>(i)]; });
	}

	// --- PendingCastPhase pure transition rules ---

	enum class AimingStepAction : uint8_t
	{
		Retreat = 0,
		RepositionToRange,
		KeepAiming,
		ReadyToExecute
	};

	enum class RetreatingStepAction : uint8_t
	{
		ContinueRetreat = 0,
		WaitFinishMove,
		TransitionToRangeMove
	};

	inline constexpr bool IsChannelingPhase(
		PendingCastPhase phase, uint64_t pendingSkillId, uint64_t querySkillId) noexcept
	{
		return phase == PendingCastPhase::Channel
			&& (querySkillId == 0 || pendingSkillId == querySkillId);
	}

	inline constexpr PendingCastPhase SelectOutOfRangeApproachPhase(
		bool isTooClose, bool approachTargetFlag, uint8_t targetKind) noexcept
	{
		if (isTooClose)
		{
			return PendingCastPhase::Retreating;
		}
		if (approachTargetFlag && targetKind == 2)
		{
			return PendingCastPhase::EngineApproach;
		}
		return PendingCastPhase::RangeApproach;
	}

	inline constexpr AimingStepAction EvaluateAimingPhaseStep(
		bool isTooClose, bool isInRange, bool isAimingReady) noexcept
	{
		if (isTooClose)
		{
			return AimingStepAction::Retreat;
		}
		if (!isInRange)
		{
			return AimingStepAction::RepositionToRange;
		}
		return isAimingReady
			? AimingStepAction::ReadyToExecute
			: AimingStepAction::KeepAiming;
	}

	inline constexpr RetreatingStepAction EvaluateRetreatingPhaseStep(
		bool isTooClose, bool isStillMoving) noexcept
	{
		if (isTooClose)
		{
			return RetreatingStepAction::ContinueRetreat;
		}
		return isStillMoving
			? RetreatingStepAction::WaitFinishMove
			: RetreatingStepAction::TransitionToRangeMove;
	}

	// --- Per-frame input snapshot state machine (engine/Win32-independent) ---

	struct InputSnapshotCore
	{
		static constexpr int VkLButton = 0x01;
		static constexpr int VkRButton = 0x02;
		static constexpr int VkShift = 0x10;
		static constexpr int VkControl = 0x11;
		static constexpr int VkMenu = 0x12;
		static constexpr int VkEscape = 0x1B;

		bool MouseAllowed = false;
		bool KeyboardAllowed = false;
		bool PrevMouseAllowed = false;
		bool PrevKeyboardAllowed = false;
		bool JustEnabledKeyboard = false;
		bool InRenderTick = false;

		bool LeftDown = false;
		bool LeftPressed = false;
		bool RightDown = false;
		bool ShiftDown = false;
		bool CtrlDown = false;
		bool AltDown = false;
		bool EscDown = false;
		bool FocusDown = false;
		bool FocusPressed = false;
		bool TabDown[4]{};
		bool TabPressed[4]{};
		int LastActiveSidebarTab = -1;

		uint8_t KeyDown[256]{};
		uint8_t KeyObserved[256]{};
		uint8_t KeyFrameState[256]{}; // 0=unsampled, 1=up, 2=held, 3=rising-edge

		void ResetAll() noexcept
		{
			*this = InputSnapshotCore{};
		}

		// Called across scenario clear / savegame load: clears transient per-frame
		// edges without losing held-key history or LastActiveSidebarTab, and forces
		// the next active frame to sync hardware state without emitting fake edges.
		void OnScenarioClear() noexcept
		{
			this->MouseAllowed = false;
			this->KeyboardAllowed = false;
			this->PrevMouseAllowed = false;
			this->PrevKeyboardAllowed = false;
			this->JustEnabledKeyboard = false;
			this->InRenderTick = false;
			this->LeftPressed = false;
			this->EscDown = false;
			this->FocusPressed = false;
			for (int i = 0; i < 4; ++i)
			{
				this->TabPressed[i] = false;
			}
			std::fill(std::begin(this->KeyFrameState), std::end(this->KeyFrameState), uint8_t(0));
		}

		void EndFrame() noexcept
		{
			this->InRenderTick = false;
		}

		template <typename KeyQueryFn>
		void SampleFrame(int focusVk, bool mouseAllowed, bool keyboardAllowed, KeyQueryFn&& isKeyDown)
		{
			static constexpr int kTabKeys[4] = { 'Q', 'W', 'E', 'R' };

			const bool mouseJustEnabled = mouseAllowed && !this->PrevMouseAllowed;
			const bool keyboardJustEnabled = keyboardAllowed && !this->PrevKeyboardAllowed;

			this->InRenderTick = true;
			this->MouseAllowed = mouseAllowed;
			this->KeyboardAllowed = keyboardAllowed;
			this->PrevMouseAllowed = mouseAllowed;
			this->PrevKeyboardAllowed = keyboardAllowed;
			this->JustEnabledKeyboard = keyboardJustEnabled;

			const bool nowLeft = isKeyDown(VkLButton);
			this->LeftPressed = mouseAllowed && !mouseJustEnabled && nowLeft && !this->LeftDown;
			this->LeftDown = nowLeft;

			this->RightDown = isKeyDown(VkRButton);
			this->ShiftDown = isKeyDown(VkShift);
			this->CtrlDown = isKeyDown(VkControl);
			this->AltDown = isKeyDown(VkMenu);
			this->EscDown = keyboardAllowed && isKeyDown(VkEscape);

			const bool nowFocus = (focusVk > 0 && focusVk < 256) ? isKeyDown(focusVk) : false;
			this->FocusPressed = keyboardAllowed && !keyboardJustEnabled && nowFocus && !this->FocusDown;
			this->FocusDown = nowFocus;

			for (int tab = 0; tab < 4; ++tab)
			{
				const bool nowTab = isKeyDown(kTabKeys[tab]);
				this->TabPressed[tab] = keyboardAllowed && !keyboardJustEnabled
					&& nowTab && !this->TabDown[tab];
				this->TabDown[tab] = nowTab;
			}

			std::fill(std::begin(this->KeyFrameState), std::end(this->KeyFrameState), uint8_t(0));
			for (int vk = 1; vk < 256; ++vk)
			{
				if (this->KeyObserved[vk] != 0 || this->KeyDown[vk] != 0)
				{
					const bool down = isKeyDown(vk);
					const bool prev = (this->KeyDown[vk] != 0) || (keyboardJustEnabled && down);
					this->KeyDown[vk] = down ? 1 : 0;
					if (keyboardAllowed)
					{
						this->KeyFrameState[vk] = (down && !prev) ? 3 : (down ? 2 : 1);
					}
				}
			}
		}

		template <typename KeyQueryFn>
		bool ConsumeKeyPressed(int vk, KeyQueryFn&& isKeyDown)
		{
			if (vk <= 0 || vk >= 256)
			{
				return false;
			}
			this->KeyObserved[vk] = 1;
			if (!this->KeyboardAllowed)
			{
				this->KeyDown[vk] = isKeyDown(vk) ? 1 : 0;
				return false;
			}
			if (this->KeyFrameState[vk] == 0)
			{
				const bool down = isKeyDown(vk);
				const bool prev = (this->KeyDown[vk] != 0) || (this->JustEnabledKeyboard && down);
				this->KeyDown[vk] = down ? 1 : 0;
				this->KeyFrameState[vk] = (down && !prev) ? 3 : (down ? 2 : 1);
			}
			if (this->KeyFrameState[vk] == 3)
			{
				this->KeyFrameState[vk] = 2;
				return true;
			}
			return false;
		}
	};

	// --- Screen anchor & fixed-capacity grid geometry ---

	inline bool EqualsIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept
	{
		if (a.size() != b.size())
		{
			return false;
		}
		for (size_t i = 0; i < a.size(); ++i)
		{
			const unsigned char ca = static_cast<unsigned char>(a[i]);
			const unsigned char cb = static_cast<unsigned char>(b[i]);
			if (std::toupper(ca) != std::toupper(cb))
			{
				return false;
			}
		}
		return true;
	}

	inline bool ResolveScreenAnchorOrigin(
		std::string_view anchorName,
		int viewX, int viewY, int viewW, int viewH,
		int offsetX, int offsetY,
		int panelW, int panelH,
		int& outX, int& outY) noexcept
	{
		constexpr int TopAnchorOffsetY = 8;
		outX = viewX + offsetX;
		outY = viewY + offsetY;
		if (EqualsIgnoreCaseAscii(anchorName, "TOPLEFT"))
		{
			outY += TopAnchorOffsetY;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "TOPRIGHT"))
		{
			outX = viewX + viewW + offsetX - panelW;
			outY += TopAnchorOffsetY;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "BOTTOMLEFT"))
		{
			outY = viewY + viewH + offsetY - panelH;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "BOTTOMRIGHT"))
		{
			outX = viewX + viewW + offsetX - panelW;
			outY = viewY + viewH + offsetY - panelH;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "TOPCENTER"))
		{
			outX = viewX + (viewW - panelW) / 2 + offsetX;
			outY += TopAnchorOffsetY;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "BOTTOMCENTER"))
		{
			outX = viewX + (viewW - panelW) / 2 + offsetX;
			outY = viewY + viewH + offsetY - panelH;
			return true;
		}
		if (EqualsIgnoreCaseAscii(anchorName, "MIDDLELEFT")
			|| EqualsIgnoreCaseAscii(anchorName, "LEFTMIDDLE"))
		{
			outX = viewX + offsetX;
			outY = viewY + (viewH - panelH) / 2 + offsetY;
			return true;
		}
		return false;
	}

	// layoutKind: 0 = Horizontal, 1 = Vertical, 2 = Grid (matches CommandLayout).
	inline void ComputeFixedCapacityAnchorSpan(
		int maxCap, int activeCount, int layoutKind,
		int columnsCfg, int rowsCfg, int maxColumnsCfg, int maxRowsCfg,
		int buttonWidth, int buttonHeight, int spacing,
		int& outAnchorWidth, int& outAnchorHeight) noexcept
	{
		if (maxCap <= 0)
		{
			maxCap = std::max(1, columnsCfg > 0 ? columnsCfg : activeCount);
		}
		const int bw = ClampInt(buttonWidth, 16, 128);
		const int bh = ClampInt(buttonHeight, 16, 128);
		const int sp = ClampInt(spacing, 0, 32);

		int refCols = 1;
		int refRows = 1;
		if (layoutKind == 1)
		{
			refCols = 1;
			refRows = rowsCfg > 0 ? rowsCfg : maxCap;
		}
		else if (layoutKind == 0)
		{
			refCols = columnsCfg > 0 ? columnsCfg : maxCap;
			refRows = 1;
		}
		else
		{
			refCols = columnsCfg > 0 ? columnsCfg : maxCap;
			refCols = std::max(1, std::min(refCols, 32));
			refRows = rowsCfg > 0
				? rowsCfg
				: std::max(1, (maxCap + refCols - 1) / refCols);
		}
		refCols = std::max(1, std::min(refCols, 32));
		refRows = std::max(1, refRows);

		if (maxColumnsCfg > 0)
		{
			refCols = std::min(refCols, maxColumnsCfg);
		}
		if (maxRowsCfg > 0)
		{
			refRows = std::min(refRows, maxRowsCfg);
		}

		outAnchorWidth = std::max(0, refCols * (bw + sp) - sp);
		outAnchorHeight = std::max(0, refRows * (bh + sp) - sp);
	}
}
