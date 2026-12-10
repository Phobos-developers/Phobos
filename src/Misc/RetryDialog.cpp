#include <Helpers/Macro.h>
#include <WWMessageBox.h>
#include <LoadOptionsClass.h>
#include <ThemeClass.h>
#include <CCToolTip.h>
#include <GameOptionsClass.h>
#include <EvadeClass.h>
#include <Unsorted.h>

namespace RetryDialogFlag
{
	bool IsCalledFromRetryDialog = false;
}

// Use direct references instead of Imports:: reference objects to avoid the
// deprecated implicit conversion (C4996).
DEFINE_REFERENCE(Imports::FP_GetDlgItem const, GetDlgItem_Import, 0x7E14A8);
DEFINE_REFERENCE(Imports::FP_GetWindowRect const, GetWindowRect_Import, 0x7E13BC);
DEFINE_REFERENCE(Imports::FP_SetWindowPos const, SetWindowPos_Import, 0x7E13F0);

DEFINE_HOOK(0x686092, DoLose_RetryDialogForCampaigns, 0x7)
{
	enum { OK = 0x6860F6, Cancel = 0x6860EE, LoadGame = 0x686231 };

	while (true)
	{
		// WWMessageBox buttons look like below:
		// Button1
		// Button3
		// Button2
		// I prefer to put the loadgame to the center of them - secsome
		// Did you??? NO, YOU DIDN'T. Bruhhhh
		switch (WWMessageBox::Instance.Process(
			GameStrings::TXT_TO_REPLAY,
			"GUI:LOADGAME",
			GameStrings::TXT_CANCEL,
			GameStrings::TXT_OK))
		{
		case WWMessageBox::Result::Button3:
			return OK;

		default:
		case WWMessageBox::Result::Button2:
			return Cancel;

		case WWMessageBox::Result::Button1:
			auto pDialog = GameCreate<LoadOptionsClass>();
			RetryDialogFlag::IsCalledFromRetryDialog = true;
			const bool bIsAboutToLoad = pDialog->LoadDialog();
			RetryDialogFlag::IsCalledFromRetryDialog = false;
			GameDelete(pDialog);

			if (!bIsAboutToLoad)
				continue;

			break;
		}

		break;
	}

	EvadeClass::Instance.Do();

	if (CCToolTip::Instance)
		CCToolTip::Instance->SetState(GameOptionsClass::Instance.Tooltips);

	GScreenClass::Instance.Render();

	return LoadGame;
}

DEFINE_HOOK(0x558F4E, LoadOptionClass_Dialog_CenterListBox, 0x5)
{
	if (RetryDialogFlag::IsCalledFromRetryDialog)
	{
		GET(HWND, hListBox, EAX);
		GET(HWND, hDialog, EDI);

		HWND hLoadButton = GetDlgItem_Import(hDialog, 1039);

		// The coordinate space GetWindowRect returns in is not guaranteed: DirectDraw
		// wrappers such as cnc-ddraw may replace it, and do not necessarily do so in
		// the same way for every entry point. Subtracting the dialog origin cancels
		// the shared coordinate offset.
		// Dialog 0xB7 has no border or caption, so its window origin coincides
		// with its client origin.
		RECT buttonRect;
		RECT dialogRect;

		if (!GetWindowRect_Import(hLoadButton, &buttonRect))
			return 0;

		if (!GetWindowRect_Import(hDialog, &dialogRect))
			return 0;

		float scaleX = static_cast<float>(buttonRect.right - buttonRect.left) / 108;
		float scaleY = static_cast<float>(buttonRect.bottom - buttonRect.top) / 22;
		int X = (buttonRect.left - dialogRect.left) - static_cast<int>(346 * scaleX);
		int Y = (buttonRect.top - dialogRect.top) - static_cast<int>(44 * scaleY);

		SetWindowPos_Import(hListBox, NULL, X, Y, NULL, NULL, SWP_NOSIZE | SWP_NOZORDER);
	}

	return 0;
}
