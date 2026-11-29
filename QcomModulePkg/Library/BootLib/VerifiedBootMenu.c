/* Copyright (c) 2016-2020, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 * * Redistributions of source code must retain the above copyright
 *  notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following
 * disclaimer in the documentation and/or other materials provided
 *  with the distribution.
 *   * Neither the name of The Linux Foundation nor the names of its
 * contributors may be used to endorse or promote products derived
 * from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DeviceInfo.h>
#include <Library/DrawUI.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MenuKeysDetection.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UnlockMenu.h>
#include <Library/UpdateDeviceTree.h>
#include <Library/VerifiedBoot.h>
#include <Library/VerifiedBootMenu.h>
#include <Library/BootLinux.h>
#include <Protocol/EFIVerifiedBoot.h>
#include <Uefi.h>

#if VERIFIED_BOOT || VERIFIED_BOOT_2
#define VERIFIED_BOOT_OPTION_NUM 5
#define FINGERPRINT_ID_BYTES 4
STATIC OPTION_MENU_INFO gMenuInfo;

typedef struct {
  UINT32 Color;
  CONST CHAR8 *Message;
  CONST CHAR8 *Prompt;
} WARNING_SCREEN_INFO;

STATIC CONST WARNING_SCREEN_INFO mWarningScreens[] = {
        [DISPLAY_MENU_YELLOW] = {FASTBOOT_COLOR_YELLOW,
                                 "Your device has loaded a different operating "
                                 "system.",
                                 "Press power button to pause"},
        [DISPLAY_MENU_ORANGE] = {FASTBOOT_COLOR_ORANGE,
                                 "The bootloader is unlocked and software "
                                 "integrity cannot be guaranteed. Any data "
                                 "stored on the device may be available to "
                                 "attackers. Do not store any sensitive data "
                                 "on the device.",
                                 "Press power button to pause"},
        [DISPLAY_MENU_RED] = {FASTBOOT_COLOR_ALERT,
                              "Your device is corrupt. It can't be trusted and "
                              "will not boot.",
                              NULL},
        [DISPLAY_MENU_EIO] = {FASTBOOT_COLOR_ALERT,
                              "Your device is corrupt. It can't be trusted and "
                              "may not work properly.",
                              "Press power button to continue"},
};

STATIC MENU_MSG_INFO mNoticeMsgInfo = {
    {""}, COMMON_FACTOR, BGR_WHITE, BGR_BLACK, COMMON, 0, NOACTION};

STATIC MENU_MSG_INFO mOptionMenuMsgInfo[] = {
    {{"Options menu:\n"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"\nPress volume key to select, and press power key to select\n\n"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     COMMON,
     0,
     NOACTION},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"Power off"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     POWEROFF},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"Restart"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"Recovery"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"Fastboot"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
    {{"Back to previous page"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     BACK},
    {{"____________________"},
     COMMON_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     LINEATION,
     0,
     NOACTION},
};

/**
Convert UINT8 array to a CHAR8 hex array.
The caller of the function should allocate memory properly.
Size of target should be at least twice than the source size (len).

@param[out]     *target    Pointer to the output array
@param[in]      *source    Pointer to the source array
@param[in]      len        Size of the source array

**/
STATIC VOID
GetHexString (CHAR8 *Target, UINT8 *Source, UINTN Len)
{

  UINTN TargetIndex = 0;
  UINTN SourceIndex = 0;
  UINTN TargetLen = Len * 2;
  CHAR8 HexBuf[3];
  for (TargetIndex = 0; TargetIndex < TargetLen;
       TargetIndex = TargetIndex + 2) {
    AsciiSPrint (HexBuf, sizeof (HexBuf), "%02x", Source[SourceIndex]);
    gBS->CopyMem (Target + TargetIndex, HexBuf, 2);
    SourceIndex++;
  }
}

/**
Draw the verified boot option menu
@param[out] OptionMenuInfo    The option info
@retval     EFI_SUCCESS       The entry point is executed successfully.
@retval     other             Some error occurs when executing this entry point.
 **/
EFI_STATUS
VerifiedBootOptionMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINT32 Location = 0;
  UINT32 Height = 0;
  UINT32 i = 0;
  UINT32 j = 0;

  /* Clear the screen before launch the verified boot option menu */
  gST->ConOut->ClearScreen (gST->ConOut);
  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));

  OptionMenuInfo->Info.MsgInfo = mOptionMenuMsgInfo;
  for (i = 0; i < ARRAY_SIZE (mOptionMenuMsgInfo); i++) {
    if (OptionMenuInfo->Info.MsgInfo[i].Attribute == OPTION_ITEM) {
      if (j < VERIFIED_BOOT_OPTION_NUM) {
        OptionMenuInfo->Info.OptionItems[j] = i;
        j++;
      }
    }
    OptionMenuInfo->Info.MsgInfo[i].Location = Location;
    Status = DrawMenu (&OptionMenuInfo->Info.MsgInfo[i], &Height);
    if (Status != EFI_SUCCESS)
      return Status;
    Location += Height;
  }

  OptionMenuInfo->Info.MenuType = DISPLAY_MENU_MORE_OPTION;
  OptionMenuInfo->Info.OptionNum = VERIFIED_BOOT_OPTION_NUM;

  /* Initialize the option index */
  OptionMenuInfo->Info.OptionIndex = VERIFIED_BOOT_OPTION_NUM;

  return Status;
}

/**
  Update the verified boot menu
  @param[out] OptionMenuInfo  The option info
  @retval     EFI_SUCCESS     The entry point is executed successfully.
  @retval     other           Some error occurs when executing this entry point.
 **/
EFI_STATUS
VerifiedBootMenuUpdateShowScreen (OPTION_MENU_INFO *OptionMenuInfo)
{
  CONST CHAR8 *Prompt = mWarningScreens[OptionMenuInfo->Info.MenuType].Prompt;
  EFI_STATUS Status;

  Status = DrawFastbootSelection (
      "Press power button to continue",
      GetFastbootTextWidth (Prompt, FASTBOOT_TEXT_LARGE));
  if (Status != EFI_SUCCESS)
    return Status;

  OptionMenuInfo->Info.TimeoutTime = 60;
  OptionMenuInfo->Info.MsgInfo->Action = POWEROFF;

  return Status;
}

STATIC VOID
DrawFingerprintId (UINT32 Baseline)
{
  UINT8 FingerPrint[MAX_MSG_SIZE];
  UINTN FingerPrintLen = 0;
  CHAR8 Hex[FINGERPRINT_ID_BYTES * 2 + 1];
  CHAR8 Id[MAX_RSP_SIZE];

  if (GetCertFingerPrint (FingerPrint, ARRAY_SIZE (FingerPrint),
                          &FingerPrintLen) == EFI_SUCCESS &&
      FingerPrintLen >= FINGERPRINT_ID_BYTES) {
    GetHexString (Hex, FingerPrint, FINGERPRINT_ID_BYTES);
    Hex[FINGERPRINT_ID_BYTES * 2] = '\0';
    AsciiSPrint (Id, sizeof (Id), "ID: %a", Hex);
  } else {
    AsciiSPrint (Id, sizeof (Id), "ID: unsupported");
  }

  DrawFastbootText (Id, FASTBOOT_TEXT_LARGE, FASTBOOT_TEXT_X, Baseline,
                    FASTBOOT_COLOR_WHITE);
}

/**
  Draw the verified boot menu
  @param[in]  Type              The warning menu type
  @param[out] OptionMenuInfo    The option info
  @retval     EFI_SUCCESS       The entry point is executed successfully.
  @retval     other	       Some error occurs when executing this entry point.
 **/
EFI_STATUS
VerifiedBootMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo,
                            DISPLAY_MENU_TYPE Type)
{
  CONST WARNING_SCREEN_INFO *Screen;
  EFI_STATUS Status;
  UINT32 Baseline;
  UINT32 LineHeight = GetFastbootLineHeight (FASTBOOT_TEXT_LARGE);

  if (Type >= ARRAY_SIZE (mWarningScreens))
    return EFI_INVALID_PARAMETER;

  Screen = &mWarningScreens[Type];
  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));

  FillRect (0, 0, GetScreenWidth (), GetScreenHeight (), BGR_BLACK);

  if (Screen->Prompt != NULL) {
    DrawFastbootKeyGuides (FALSE);
    DrawFastbootSelection (Screen->Prompt, 0);
  }

  Status = DrawFastbootWarningIcon (FASTBOOT_WARNING_X, FASTBOOT_WARNING_Y,
                                    Screen->Color);
  if (Status != EFI_SUCCESS)
    return Status;

  Baseline = DrawFastbootParagraph (Screen->Message, FASTBOOT_TEXT_LARGE,
                                    FASTBOOT_TEXT_BASELINE,
                                    FASTBOOT_COLOR_WHITE);
  Baseline = DrawFastbootParagraph ("\nVisit this link on another device:",
                                    FASTBOOT_TEXT_LARGE, Baseline,
                                    FASTBOOT_COLOR_WHITE);
  DrawFastbootText ("g.co/ABH", FASTBOOT_TEXT_LARGE, FASTBOOT_TEXT_X, Baseline,
                    Screen->Color);

  if (Type == DISPLAY_MENU_YELLOW)
    DrawFingerprintId (Baseline + 2 * LineHeight);

  mNoticeMsgInfo.Action = NOACTION;
  OptionMenuInfo->Info.MsgInfo = &mNoticeMsgInfo;
  OptionMenuInfo->Info.MenuType = Type;

  if (Type == DISPLAY_MENU_RED || Type == DISPLAY_MENU_EIO)
    OptionMenuInfo->Info.TimeoutTime = 30;
  else
    OptionMenuInfo->Info.TimeoutTime = 10;

  return EFI_SUCCESS;
}

/**
  Draw the verified boot menu and start to detect the key's status
  @param[in] Type     The type of the warning menu:
                      [DISPLAY_MENU_YELLOW]  ----- Yellow warning menu
                      [DISPLAY_MENU_ORANGE]  ----- Orange warning menu
                      [DISPLAY_MENU_RED]     ----- Red warning menu
                      [DISPLAY_MENU_EIO]     ----- dm-verity EIO warning menu
 @retval EFI_SUCCESS  The entry point is executed successfully.
 @retval other        Some error occurs when executing this entry point.
**/
EFI_STATUS
DisplayVerifiedBootMenu (DISPLAY_MENU_TYPE Type)
{
  EFI_STATUS Status = EFI_SUCCESS;
  OPTION_MENU_INFO *OptionMenuInfo;

  if (IsEnableDisplayMenuFlagSupported ()) {
    OptionMenuInfo = &gMenuInfo;
    DrawMenuInit ();

    /* Initialize the last_msg_type */
    OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;

    Status = VerifiedBootMenuShowScreen (OptionMenuInfo, Type);
    if (Status != EFI_SUCCESS) {
      DEBUG ((EFI_D_ERROR, "Unable to show verified menu on screen: %r\n",
              Status));
      return Status;
    }
    if (Type != DISPLAY_MENU_RED) {
      MenuKeysDetectionInit (OptionMenuInfo);
    }
  } else {
    DEBUG ((EFI_D_INFO, "Display menu is not enabled!\n"));
    Status = EFI_NOT_STARTED;
  }

  return Status;
}
#endif
